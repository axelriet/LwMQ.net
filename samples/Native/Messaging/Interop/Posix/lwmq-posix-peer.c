/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    lwmq-posix-peer.c

Abstract:

    A minimal POSIX peer of an LwMQ message channel on Windows, over
    tcp://, udp:// and, on Linux, AF_VSOCK (the hvsocket:// transport of
    LwMQ). It connects to an LwMQ endpoint or accepts one, decodes the
    messages it receives and sends messages that the LwMQ side decodes.

    This program is a sample of interoperability, not a port
    of LwMQ. It has one peer, one thread and blocking sockets. It has no
    queues, no locator, no switch and no TLS, and it exits when its peer
    is lost.

    The exchange is the one of the SwitchMessages sample, which is the
    Windows peer: 100 request/reply messages of two frames, a four-byte
    sequence number and a text, each with the sequence number as its
    timestamp.

        SwitchMessages server tcp://0.0.0.0:5555
        lwmq-posix-peer client tcp://windows-host:5555

        lwmq-posix-peer server udp://0.0.0.0:5555
        SwitchMessages client udp://linux-host:5555

Build:

    cc -std=c99 -O2 -Wall -Wextra -o lwmq-posix-peer lwmq-posix-peer.c

Author:

    Axel Rietschin (16-Nov-2026)

Environment:

    POSIX. AF_VSOCK needs Linux.

--*/

#define _POSIX_C_SOURCE 200809L

#include <errno.h>
#include <fcntl.h>
#include <netdb.h>
#include <poll.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#include <sys/types.h>
#include <sys/socket.h>
#include <netinet/in.h>
#include <netinet/tcp.h>

#ifdef __linux__
#include <linux/vm_sockets.h>
#endif

#include "lwmq-wire.h"

//
// The largest transport buffer that this peer accepts. A stream peer learns
// it from the preamble. UDP does not negotiate: a datagram holds up to
// 65,507 bytes, and the LwMQ endpoint drops a buffer larger than its own.
//

#define BUFFER_CAPACITY             65536

#define DEFAULT_EXCHANGE_COUNT      100
#define MAX_FRAMES                  16

//
// Timeouts and intervals, in milliseconds. The UDP values are the defaults of
// the LwMQ transport.
//

#define CONNECT_TIMEOUT_MS          30000
#define CONNECT_RETRY_INTERVAL_MS   100
#define RECEIVE_TIMEOUT_MS          30000
#define CLOSE_TIMEOUT_MS            2000
#define UDP_HELLO_INTERVAL_MS       100
#define UDP_HEARTBEAT_INTERVAL_MS   250
#define UDP_PEER_TIMEOUT_MS         2000

//
// The second frame of each message of the exchange, with its terminator.
//

static const char ExchangeText[] = "Switch message";

enum
{
    LINK_TCP,
    LINK_UDP,
    LINK_VSOCK
};

//
// The connection to the peer, and the transport buffers: the one that was
// received last, and the one to send. A stream frame header precedes the
// buffer to send, and a datagram trailer follows it.
//

typedef struct _LINK
{
    int Kind;
    int Server;
    int Socket;
    const char* PreambleMagic;
    const char* FrameMagic;
    uint32_t PeerBufferSizeBytes;
    uint32_t SessionId;
    uint32_t PeerSessionId;
    uint32_t SendSequence;
    uint32_t LastReceivedSequence;
    uint64_t LostDatagrams;
    int64_t LastSendMs;
    int64_t LastReceiveMs;
    size_t ReceivedSizeBytes;
    size_t ReceivedOffset;
    uint8_t Received[BUFFER_CAPACITY + LMQW_UDP_TRAILER_SIZE];
    uint8_t Send[LMQW_STREAM_FRAME_HEADER_SIZE + BUFFER_CAPACITY + LMQW_UDP_TRAILER_SIZE];
}
LINK;

static LINK Link;

static
int64_t
NowMs (
    void
    )

/*++

Routine Description:

    Reads the monotonic clock in milliseconds.

Return Value:

    int64_t

    The monotonic time in milliseconds.

--*/

{
    struct timespec Now;

    clock_gettime(CLOCK_MONOTONIC,
                  &Now);

    return ((int64_t)Now.tv_sec * 1000) + (Now.tv_nsec / 1000000);
}

static
void
SleepMs (
    long Milliseconds
    )

/*++

Routine Description:

    Pauses the current thread for the requested interval.

Arguments:

    Milliseconds - Supplies the delay in milliseconds.

--*/

{
    struct timespec Delay = { Milliseconds / 1000, (Milliseconds % 1000) * 1000000L };

    nanosleep(&Delay,
              NULL);
}

static
int
WaitReadable (
    int Socket,
    int64_t TimeoutMs
    )

/*++

Routine Description:

    Waits until a socket has data or an event to read.

Arguments:

    Socket    - Supplies the socket descriptor.

    TimeoutMs - Supplies the timeout in milliseconds.

Return Value:

    int

    1 for readiness, 0 for timeout or interruption, or -1 on failure.

--*/

{
    struct pollfd Poll = { Socket, POLLIN, 0 };

    if (TimeoutMs < 0)
    {
        TimeoutMs = 0;
    }

    const int Result = poll(&Poll,
                            1,
                            (int)TimeoutMs);

    if (Result < 0)
    {
        return (errno == EINTR) ? 0 : -1;
    }

    return (Result > 0) ? 1 : 0;
}

static
int
SendAll (
    int Socket,
    const uint8_t* Data,
    size_t SizeBytes
    )

/*++

Routine Description:

    Sends the entire byte buffer on a stream socket.

Arguments:

    Socket    - Supplies the socket descriptor.

    Data      - Supplies the data buffer.

    SizeBytes - Supplies the number of bytes in the buffer.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    while (SizeBytes != 0)
    {
        const ssize_t Sent = send(Socket,
                                  Data,
                                  SizeBytes,
                                  MSG_NOSIGNAL);

        if (Sent < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }

            fprintf(stderr,
                    "Cannot send: %s.\n",
                    strerror(errno));

            return -1;
        }

        Data += Sent;
        SizeBytes -= (size_t)Sent;
    }

    return 0;
}

static
int
ReceiveAll (
    int Socket,
    uint8_t* Data,
    size_t SizeBytes,
    int64_t DeadlineMs
    )

/*++

Routine Description:

    Reads exactly the requested byte count from a stream before the
    deadline.

    Receives exactly SizeBytes from a stream: a read can hold a part of a
    header, a part of a payload, or several frames.

Arguments:

    Socket     - Supplies the socket descriptor.

    Data       - Receives the data buffer.

    SizeBytes  - Supplies the number of bytes in the buffer.

    DeadlineMs - Supplies the absolute monotonic deadline in milliseconds.

Return Value:

    int

    1 when the buffer is full, 0 if the peer closed the stream, or -1 on
    failure or timeout.

--*/

{
    while (SizeBytes != 0)
    {
        const int Readable = WaitReadable(Socket,
                                          DeadlineMs - NowMs());

        if (Readable < 0)
        {
            fprintf(stderr,
                    "Cannot wait for the peer: %s.\n",
                    strerror(errno));

            return -1;
        }

        if (Readable == 0)
        {
            if (NowMs() >= DeadlineMs)
            {
                fprintf(stderr,
                        "Nothing came from the peer in time.\n");

                return -1;
            }

            continue;
        }

        const ssize_t Received = recv(Socket,
                                      Data,
                                      SizeBytes,
                                      0);

        if (Received == 0)
        {
            return 0;
        }

        if (Received < 0)
        {
            if (errno == EINTR)
            {
                continue;
            }

            if (errno == ECONNRESET)
            {
                return 0;
            }

            fprintf(stderr,
                    "Cannot receive: %s.\n",
                    strerror(errno));

            return -1;
        }

        Data += Received;
        SizeBytes -= (size_t)Received;
    }

    return 1;
}

static
uint32_t
GenerateSessionId (
    void
    )

/*++

Routine Description:

    Uses random bytes for a session identifier and falls back to a value
    derived from the monotonic clock and process ID.

Return Value:

    uint32_t

    A nonzero session identifier.

--*/

{
    uint32_t SessionId = 0;

    const int Random = open("/dev/urandom",
                            O_RDONLY);

    if (Random >= 0)
    {
        if (read(Random,
                 &SessionId,
                 sizeof(SessionId)) != (ssize_t)sizeof(SessionId))
        {
            SessionId = 0;
        }

        close(Random);
    }

    if (SessionId == 0)
    {
        SessionId = (uint32_t)NowMs() ^ ((uint32_t)getpid() << 16);
    }

    return (SessionId != 0) ? SessionId : 1;
}

static
int
ParseDescriptor (
    const char* Descriptor,
    int* Kind,
    char* Address,
    size_t AddressSize,
    char* Port,
    size_t PortSize
    )

/*++

Routine Description:

    Splits a transport descriptor into its scheme, address, and port.

    Splits scheme://address:port. The address can be an IPv6 address in
    brackets. Returns zero if the descriptor is not one of this program.

Arguments:

    Descriptor  - Supplies the transport descriptor.

    Kind        - Receives the transport kind identified by the scheme.

    Address     - Receives the address text without IPv6 brackets.

    AddressSize - Supplies the capacity of the address string buffer in
                  bytes.

    Port        - Receives the port text.

    PortSize    - Supplies the capacity of the port string buffer in bytes.

Return Value:

    int

    1 for a supported descriptor or 0 for an invalid one.

--*/

{
    const char* Rest;

    if (strncmp(Descriptor,
                "tcp://",
                6) == 0)
    {
        *Kind = LINK_TCP;
        Rest = Descriptor + 6;
    }
    else if (strncmp(Descriptor,
                     "udp://",
                     6) == 0)
    {
        *Kind = LINK_UDP;
        Rest = Descriptor + 6;
    }
    else if (strncmp(Descriptor,
                     "vsock://",
                     8) == 0)
    {
        *Kind = LINK_VSOCK;
        Rest = Descriptor + 8;
    }
    else
    {
        return 0;
    }

    const char* Colon = strrchr(Rest,
                                ':');

    if ((Colon == NULL) || (Colon == Rest) || (Colon[1] == '\0'))
    {
        return 0;
    }

    const char* AddressEnd = Colon;

    if ((Rest[0] == '[') && (Colon[-1] == ']'))
    {
        Rest++;
        AddressEnd--;
    }

    const size_t AddressLength = (size_t)(AddressEnd - Rest);
    const size_t PortLength = strlen(Colon + 1);

    if ((AddressLength == 0) || (AddressLength >= AddressSize) || (PortLength >= PortSize))
    {
        return 0;
    }

    memcpy(Address,
           Rest,
           AddressLength);

    Address[AddressLength] = '\0';

    memcpy(Port,
           Colon + 1,
           PortLength + 1);

    return 1;
}

static
struct addrinfo*
ResolveAddress (
    int Server,
    int SocketType,
    const char* Address,
    const char* Port
    )

/*++

Routine Description:

    Resolves a TCP or UDP address for binding or connecting.

    Resolves the address of a tcp:// or udp:// descriptor. A server can use
    * for all its IPv4 addresses, or [::] for IPv6.

Arguments:

    Server     - Specifies whether to resolve an address for binding.

    SocketType - Supplies the requested socket type.

    Address    - Supplies the endpoint address.

    Port       - Supplies the transport port.

Return Value:

    addrinfo*

    The address list to free with freeaddrinfo, or NULL on failure.

--*/

{
    struct addrinfo Hints;
    struct addrinfo* Result = NULL;

    memset(&Hints,
           0,
           sizeof(Hints));

    Hints.ai_socktype = SocketType;
    Hints.ai_family = AF_UNSPEC;

    const int Wildcard = Server && (strcmp(Address,
                                           "*") == 0);

    if (Wildcard)
    {
        Hints.ai_family = AF_INET;
        Hints.ai_flags = AI_PASSIVE;
    }

    const int Error = getaddrinfo(Wildcard ? NULL : Address,
                                  Port,
                                  &Hints,
                                  &Result);

    if (Error != 0)
    {
        fprintf(stderr,
                "Cannot resolve %s:%s: %s.\n",
                Address,
                Port,
                gai_strerror(Error));

        return NULL;
    }

    return Result;
}

static
int
StreamHandshake (
    void
    )

/*++

Routine Description:

    Exchanges the stream preambles before sending or receiving frames.

    Stream transports: both ends send their preamble first, without waiting
    for the one of the other end, then read the one of the peer.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    uint8_t Ours[LMQW_STREAM_PREAMBLE_SIZE];
    uint8_t Theirs[LMQW_STREAM_PREAMBLE_SIZE];
    LMQW_STREAM_PREAMBLE Preamble;

    LmqwWriteStreamPreamble(Ours,
                            Link.PreambleMagic,
                            LMQW_STREAM_FLAG_CAN_SEND | LMQW_STREAM_FLAG_CAN_RECEIVE,
                            BUFFER_CAPACITY);

    if (SendAll(Link.Socket,
                Ours,
                sizeof(Ours)) != 0)
    {
        return -1;
    }

    const int Received = ReceiveAll(Link.Socket,
                                    Theirs,
                                    sizeof(Theirs),
                                    NowMs() + CONNECT_TIMEOUT_MS);

    if (Received == 0)
    {
        fprintf(stderr,
                "The peer closed the connection before its preamble.\n");
    }

    if (Received != 1)
    {
        return -1;
    }

    if (!LmqwReadStreamPreamble(Theirs,
                                Link.PreambleMagic,
                                &Preamble))
    {
        fprintf(stderr,
                "The peer is not an LwMQ endpoint of this transport: its preamble is not valid.\n");

        return -1;
    }

    if ((Preamble.Flags & (LMQW_STREAM_FLAG_CAN_SEND | LMQW_STREAM_FLAG_CAN_RECEIVE)) !=
        (LMQW_STREAM_FLAG_CAN_SEND | LMQW_STREAM_FLAG_CAN_RECEIVE))
    {
        fprintf(stderr,
                "The peer does not both send and receive: this exchange needs both directions.\n");

        return -1;
    }

    Link.PeerBufferSizeBytes = Preamble.BufferSizeBytes;

    printf("Preambles exchanged: the peer accepts buffers of up to %u bytes.\n",
           (unsigned)Preamble.BufferSizeBytes);

    return 0;
}

static
int
OpenStream (
    int Family,
    const struct sockaddr* Address,
    socklen_t AddressSize
    )

/*++

Routine Description:

    Accepts one stream peer or connects to a stream listener.

    Connects to a stream server, or accepts one client. A client retries
    while the server is not there yet.

Arguments:

    Family      - Supplies the socket address family.

    Address     - Supplies the resolved socket address to bind or connect.

    AddressSize - Supplies the size of the socket address in bytes.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    if (Link.Server)
    {
        const int Listener = socket(Family,
                                    SOCK_STREAM,
                                    0);

        if (Listener < 0)
        {
            fprintf(stderr,
                    "Cannot create a socket: %s.\n",
                    strerror(errno));

            return -1;
        }

        const int On = 1;

        setsockopt(Listener,
                   SOL_SOCKET,
                   SO_REUSEADDR,
                   &On,
                   sizeof(On));

        if ((bind(Listener,
                  Address,
                  AddressSize) != 0) || (listen(Listener,
                                                1) != 0))
        {
            fprintf(stderr,
                    "Cannot listen: %s.\n",
                    strerror(errno));

            close(Listener);

            return -1;
        }

        printf("Waiting for a connection...\n");

        do
        {
            Link.Socket = accept(Listener,
                                 NULL,
                                 NULL);
        }
        while ((Link.Socket < 0) && (errno == EINTR));

        close(Listener);

        if (Link.Socket < 0)
        {
            fprintf(stderr,
                    "Cannot accept a connection: %s.\n",
                    strerror(errno));

            return -1;
        }
    }
    else
    {
        const int64_t DeadlineMs = NowMs() + CONNECT_TIMEOUT_MS;

        printf("Connecting...\n");

        for (;;)
        {
            Link.Socket = socket(Family,
                                 SOCK_STREAM,
                                 0);

            if (Link.Socket < 0)
            {
                fprintf(stderr,
                        "Cannot create a socket: %s.\n",
                        strerror(errno));

                return -1;
            }

            if (connect(Link.Socket,
                        Address,
                        AddressSize) == 0)
            {
                break;
            }

            const int Error = errno;

            close(Link.Socket);

            Link.Socket = -1;

            if (NowMs() >= DeadlineMs)
            {
                fprintf(stderr,
                        "Cannot connect: %s.\n",
                        strerror(Error));

                return -1;
            }

            SleepMs(CONNECT_RETRY_INTERVAL_MS);
        }
    }

    if (Link.Kind == LINK_TCP)
    {
        const int On = 1;

        setsockopt(Link.Socket,
                   IPPROTO_TCP,
                   TCP_NODELAY,
                   &On,
                   sizeof(On));
    }

    return StreamHandshake();
}

static
int
OpenTcp (
    const char* Address,
    const char* Port
    )

/*++

Routine Description:

    Resolves a TCP endpoint and opens its stream connection.

Arguments:

    Address - Supplies the endpoint address.

    Port    - Supplies the transport port.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    struct addrinfo* Resolved = ResolveAddress(Link.Server,
                                               SOCK_STREAM,
                                               Address,
                                               Port);

    if (Resolved == NULL)
    {
        return -1;
    }

    Link.PreambleMagic = LMQW_TCP_PREAMBLE_MAGIC;
    Link.FrameMagic = LMQW_TCP_FRAME_MAGIC;

    const int Result = OpenStream(Resolved->ai_family,
                                  Resolved->ai_addr,
                                  Resolved->ai_addrlen);

    freeaddrinfo(Resolved);

    return Result;
}

static
int
OpenVsock (
    const char* Address,
    const char* Port
    )

/*++

Routine Description:

    Opens the corresponding Hyper-V socket endpoint from Linux.

    AF_VSOCK is the Linux face of a Hyper-V socket. A port is the first
    field of the service id that the Windows side derives from it: port 5000
    is service 00001388-facb-11e6-bd58-64006a7986d3, hvsocket://vm:5000 in
    LwMQ. The address is a context id (CID): host is the Windows host of
    this VM, any is every CID for a server.

Arguments:

    Address - Supplies the VM context identifier or a supported alias.

    Port    - Supplies the Hyper-V service port in decimal.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
#if defined(__linux__) && defined(AF_VSOCK)

    struct sockaddr_vm Vm;
    char* End;

    memset(&Vm,
           0,
           sizeof(Vm));

    Vm.svm_family = AF_VSOCK;

    Vm.svm_port = (unsigned)strtoul(Port,
                                    &End,
                                    10);

    if ((*End != '\0') || (Vm.svm_port > 0x7fffffff))
    {
        fprintf(stderr,
                "The port of a vsock:// descriptor is a number, 0 to 2147483647.\n");

        return -1;
    }

    if (strcmp(Address,
               "host") == 0)
    {
        Vm.svm_cid = VMADDR_CID_HOST;
    }
    else if ((strcmp(Address,
                     "any") == 0) || (strcmp(Address,
                                             "*") == 0))
    {
        Vm.svm_cid = VMADDR_CID_ANY;
    }
    else
    {
        Vm.svm_cid = (unsigned)strtoul(Address,
                                       &End,
                                       10);

        if (*End != '\0')
        {
            fprintf(stderr,
                    "The address of a vsock:// descriptor is host, any or a context id.\n");

            return -1;
        }
    }

    if (!Link.Server && (Vm.svm_cid == VMADDR_CID_ANY))
    {
        fprintf(stderr,
                "A client cannot connect to any: use host or a context id.\n");

        return -1;
    }

    Link.PreambleMagic = LMQW_HVSOCKET_PREAMBLE_MAGIC;
    Link.FrameMagic = LMQW_HVSOCKET_FRAME_MAGIC;

    return OpenStream(AF_VSOCK,
                      (const struct sockaddr*)&Vm,
                      sizeof(Vm));

#else

    (void)Address;
    (void)Port;

    fprintf(stderr,
            "This build has no AF_VSOCK support: vsock:// needs Linux.\n");

    return -1;

#endif
}

static
int
SendUdpControl (
    uint8_t Kind,
    uint32_t Sequence
    )

/*++

Routine Description:

    Sends a UDP control datagram for the current session.

Arguments:

    Kind     - Supplies the UDP control kind to send.

    Sequence - Supplies the value to encode in the UDP trailer's sequence
               field.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    uint8_t Trailer[LMQW_UDP_TRAILER_SIZE];

    LmqwWriteUdpTrailer(Trailer,
                        Kind,
                        Link.SessionId,
                        Sequence);

    //
    // A datagram that cannot be sent is a lost datagram: the peer of a client
    // can be down, which a connected UDP socket reports here.
    //

    if (send(Link.Socket,
             Trailer,
             sizeof(Trailer),
             MSG_NOSIGNAL) < 0)
    {
        if ((errno != ECONNREFUSED) && (errno != EINTR))
        {
            fprintf(stderr,
                    "Cannot send: %s.\n",
                    strerror(errno));

            return -1;
        }
    }

    Link.LastSendMs = NowMs();

    return 0;
}

static
int
OpenUdp (
    const char* Address,
    const char* Port
    )

/*++

Routine Description:

    Establishes a UDP session with a peer.

    The UDP handshake. A client says HELLO with its session id until the
    server answers HELLO_ACK, which carries the session id of the server and
    echoes the one of the client in Sequence. The client then says
    HEARTBEAT, with the session id of the server in Sequence, until it hears
    the server. A server answers the HELLO of a client, and starts the
    session when the HEARTBEAT comes that echoes its session id from the
    address of the HELLO: a HELLO alone does not show that the client
    receives at its source address.

Arguments:

    Address - Supplies the endpoint address.

    Port    - Supplies the transport port.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    struct addrinfo* Resolved = ResolveAddress(Link.Server,
                                               SOCK_DGRAM,
                                               Address,
                                               Port);

    if (Resolved == NULL)
    {
        return -1;
    }

    Link.Socket = socket(Resolved->ai_family,
                         SOCK_DGRAM,
                         0);

    if (Link.Socket < 0)
    {
        fprintf(stderr,
                "Cannot create a socket: %s.\n",
                strerror(errno));

        freeaddrinfo(Resolved);

        return -1;
    }

    const int Bound = Link.Server ? bind(Link.Socket,
                                         Resolved->ai_addr,
                                         Resolved->ai_addrlen) : connect(Link.Socket,
                                                                         Resolved->ai_addr,
                                                                         Resolved->ai_addrlen);

    freeaddrinfo(Resolved);

    if (Bound != 0)
    {
        fprintf(stderr,
                "Cannot %s: %s.\n",
                Link.Server ? "bind" : "set the destination",
                strerror(errno));

        return -1;
    }

    Link.SessionId = GenerateSessionId();

    LMQW_UDP_TRAILER Trailer;

    if (Link.Server)
    {
        printf("Waiting for the HELLO of a client...\n");

        struct sockaddr_storage Client;
        socklen_t ClientSize = 0;
        uint32_t ClientSessionId = 0;

        for (;;)
        {
            struct sockaddr_storage From;
            socklen_t FromSize = sizeof(From);

            const ssize_t Received = recvfrom(Link.Socket,
                                              Link.Received,
                                              sizeof(Link.Received),
                                              0,
                                              (struct sockaddr*)&From,
                                              &FromSize);

            if (Received < 0)
            {
                if (errno == EINTR)
                {
                    continue;
                }

                fprintf(stderr,
                        "Cannot receive: %s.\n",
                        strerror(errno));

                return -1;
            }

            if ((Received != LMQW_UDP_TRAILER_SIZE) ||
                !LmqwReadUdpTrailer(Link.Received,
                                    (size_t)Received,
                                    &Trailer))
            {
                continue;
            }

            if (Trailer.Kind == LMQW_UDP_KIND_HELLO)
            {
                //
                // Answer, and remember who said it. No session starts yet.
                //

                uint8_t Ack[LMQW_UDP_TRAILER_SIZE];

                LmqwWriteUdpTrailer(Ack,
                                    LMQW_UDP_KIND_HELLO_ACK,
                                    Link.SessionId,
                                    Trailer.SessionId);

                if (sendto(Link.Socket,
                           Ack,
                           sizeof(Ack),
                           MSG_NOSIGNAL,
                           (const struct sockaddr*)&From,
                           FromSize) >= 0)
                {
                    Client = From;
                    ClientSize = FromSize;
                    ClientSessionId = Trailer.SessionId;
                }

                continue;
            }

            //
            // The HEARTBEAT of that client, which echoes the session id of the
            // answer: the client receives what is sent to its address.
            //

            if ((Trailer.Kind != LMQW_UDP_KIND_HEARTBEAT) ||
                (ClientSize == 0) ||
                (FromSize != ClientSize) ||
                (memcmp(&From,
                        &Client,
                        FromSize) != 0) ||
                (Trailer.SessionId != ClientSessionId) ||
                (Trailer.Sequence != Link.SessionId))
            {
                continue;
            }

            //
            // From now on the socket takes datagrams from this client only.
            //

            if (connect(Link.Socket,
                        (const struct sockaddr*)&From,
                        FromSize) != 0)
            {
                fprintf(stderr,
                        "Cannot set the destination: %s.\n",
                        strerror(errno));

                return -1;
            }

            Link.PeerSessionId = ClientSessionId;

            //
            // The client says its HEARTBEAT until it hears the server.
            //

            if (SendUdpControl(LMQW_UDP_KIND_HEARTBEAT,
                               Link.PeerSessionId) != 0)
            {
                return -1;
            }

            break;
        }
    }
    else
    {
        const int64_t DeadlineMs = NowMs() + CONNECT_TIMEOUT_MS;

        printf("Saying HELLO to the server...\n");

        for (;;)
        {
            if (SendUdpControl(LMQW_UDP_KIND_HELLO,
                               0) != 0)
            {
                return -1;
            }

            if (WaitReadable(Link.Socket,
                             UDP_HELLO_INTERVAL_MS) == 1)
            {
                const ssize_t Received = recv(Link.Socket,
                                              Link.Received,
                                              sizeof(Link.Received),
                                              0);

                if ((Received == LMQW_UDP_TRAILER_SIZE) &&
                    LmqwReadUdpTrailer(Link.Received,
                                       (size_t)Received,
                                       &Trailer) &&
                    (Trailer.Kind == LMQW_UDP_KIND_HELLO_ACK) &&
                    (Trailer.Sequence == Link.SessionId))
                {
                    Link.PeerSessionId = Trailer.SessionId;

                    break;
                }

                if (Received < 0)
                {
                    //
                    // Nobody listens yet. Do not spin on the error.
                    //

                    SleepMs(UDP_HELLO_INTERVAL_MS);
                }
            }

            if (NowMs() >= DeadlineMs)
            {
                fprintf(stderr,
                        "The server did not answer HELLO.\n");

                return -1;
            }
        }

        //
        // The server starts the session when the HEARTBEAT comes that echoes
        // its session id. Say it until the server is heard in the session. The
        // datagram that shows it stays in the socket for the receive loop.
        //

        for (;;)
        {
            if (SendUdpControl(LMQW_UDP_KIND_HEARTBEAT,
                               Link.PeerSessionId) != 0)
            {
                return -1;
            }

            if (WaitReadable(Link.Socket,
                             UDP_HELLO_INTERVAL_MS) == 1)
            {
                const ssize_t Peeked = recv(Link.Socket,
                                            Link.Received,
                                            sizeof(Link.Received),
                                            MSG_PEEK);

                if ((Peeked >= LMQW_UDP_TRAILER_SIZE) &&
                    LmqwReadUdpTrailer(Link.Received,
                                       (size_t)Peeked,
                                       &Trailer) &&
                    (Trailer.Kind != LMQW_UDP_KIND_HELLO_ACK) &&
                    (Trailer.SessionId == Link.PeerSessionId))
                {
                    break;
                }

                if (Peeked >= 0)
                {
                    //
                    // Another answer to HELLO, or a datagram of no session.
                    //

                    (void)recv(Link.Socket,
                               Link.Received,
                               sizeof(Link.Received),
                               0);
                }
                else
                {
                    SleepMs(UDP_HELLO_INTERVAL_MS);
                }
            }

            if (NowMs() >= DeadlineMs)
            {
                fprintf(stderr,
                        "The server did not start the session.\n");

                return -1;
            }
        }
    }

    Link.LastReceiveMs = NowMs();

    printf("Session established: local id %08x, peer id %08x.\n",
           (unsigned)Link.SessionId,
           (unsigned)Link.PeerSessionId);

    return 0;
}

static
int
ReceiveUdpBuffer (
    int64_t TimeoutMs,
    int Quiet
    )

/*++

Routine Description:

    Receives the next UDP transport buffer and services the session
    heartbeat.

    Receives the next transport buffer of a UDP session, and keeps the
    session alive meanwhile: a HEARTBEAT goes to the peer when nothing was
    sent for the heartbeat interval, and the peer is lost when nothing came
    from it for the peer timeout. HEARTBEAT and BYE carry the session id of
    their receiver in Sequence.

Arguments:

    TimeoutMs - Supplies the timeout in milliseconds.

    Quiet     - Specifies whether to suppress timeout diagnostics.

Return Value:

    int

    1 with a buffer, 0 if the peer sent BYE, or -1 on failure, peer loss, or
    timeout.

--*/

{
    const int64_t DeadlineMs = NowMs() + TimeoutMs;

    for (;;)
    {
        int64_t Now = NowMs();

        if ((Now - Link.LastReceiveMs) > UDP_PEER_TIMEOUT_MS)
        {
            if (!Quiet)
            {
                fprintf(stderr,
                        "The peer is lost: nothing came from it for %d ms.\n",
                        UDP_PEER_TIMEOUT_MS);
            }

            return -1;
        }

        if (Now >= DeadlineMs)
        {
            if (!Quiet)
            {
                fprintf(stderr,
                        "Nothing came from the peer in time: UDP can lose a datagram.\n");
            }

            return -1;
        }

        if ((Now - Link.LastSendMs) >= UDP_HEARTBEAT_INTERVAL_MS)
        {
            if (SendUdpControl(LMQW_UDP_KIND_HEARTBEAT,
                               Link.PeerSessionId) != 0)
            {
                return -1;
            }
        }

        int64_t WaitMs = UDP_HEARTBEAT_INTERVAL_MS - (Now - Link.LastSendMs);

        if (WaitMs > (DeadlineMs - Now))
        {
            WaitMs = DeadlineMs - Now;
        }

        if (WaitReadable(Link.Socket,
                         WaitMs) != 1)
        {
            continue;
        }

        const ssize_t Received = recv(Link.Socket,
                                      Link.Received,
                                      sizeof(Link.Received),
                                      0);

        LMQW_UDP_TRAILER Trailer;

        if ((Received < 0) || !LmqwReadUdpTrailer(Link.Received,
                                                  (size_t)Received,
                                                  &Trailer))
        {
            continue;
        }

        Now = NowMs();

        switch (Trailer.Kind)
        {
            case LMQW_UDP_KIND_DATA:

                if ((Trailer.SessionId != Link.PeerSessionId) || (Received == LMQW_UDP_TRAILER_SIZE))
                {
                    break;
                }

                Link.LastReceiveMs = Now;

                //
                // Sequence starts at one and advances with each buffer: a gap
                // is a loss. A late datagram is still a whole buffer.
                //

                if (Trailer.Sequence > Link.LastReceivedSequence)
                {
                    if (Link.LastReceivedSequence != 0)
                    {
                        Link.LostDatagrams += Trailer.Sequence - Link.LastReceivedSequence - 1;
                    }

                    Link.LastReceivedSequence = Trailer.Sequence;
                }

                Link.ReceivedSizeBytes = (size_t)Received - LMQW_UDP_TRAILER_SIZE;

                return 1;

            case LMQW_UDP_KIND_HEARTBEAT:
            case LMQW_UDP_KIND_BYE:

                if ((Trailer.SessionId != Link.PeerSessionId) ||
                    (Trailer.Sequence != Link.SessionId) ||
                    (Received != LMQW_UDP_TRAILER_SIZE))
                {
                    break;
                }

                if (Trailer.Kind == LMQW_UDP_KIND_BYE)
                {
                    return 0;
                }

                Link.LastReceiveMs = Now;

                break;

            case LMQW_UDP_KIND_HELLO:

                //
                // The client did not hear the server in the session: say the
                // answer to its HELLO again, and then a HEARTBEAT of the session.
                //

                if (Link.Server && (Trailer.SessionId == Link.PeerSessionId) && (Received == LMQW_UDP_TRAILER_SIZE))
                {
                    Link.LastReceiveMs = Now;

                    if (SendUdpControl(LMQW_UDP_KIND_HELLO_ACK,
                                       Link.PeerSessionId) != 0)
                    {
                        return -1;
                    }

                    if (SendUdpControl(LMQW_UDP_KIND_HEARTBEAT,
                                       Link.PeerSessionId) != 0)
                    {
                        return -1;
                    }
                }

                break;

            default:

                break;
        }
    }
}

static
int
ReceiveStreamBuffer (
    int64_t TimeoutMs
    )

/*++

Routine Description:

    Reads a stream frame header and its transport buffer.

    Receives the next transport buffer of a stream: a frame header, then the
    payload, which is the buffer.

Arguments:

    TimeoutMs - Supplies the timeout in milliseconds.

Return Value:

    int

    1 with a buffer, 0 if the peer closed the stream, or -1 on failure or
    timeout.

--*/

{
    uint8_t Header[LMQW_STREAM_FRAME_HEADER_SIZE];
    uint32_t PayloadSizeBytes;

    const int64_t DeadlineMs = NowMs() + TimeoutMs;

    int Received = ReceiveAll(Link.Socket,
                              Header,
                              sizeof(Header),
                              DeadlineMs);

    if (Received != 1)
    {
        return Received;
    }

    if (!LmqwReadStreamFrameHeader(Header,
                                   Link.FrameMagic,
                                   &PayloadSizeBytes) || (PayloadSizeBytes > BUFFER_CAPACITY))
    {
        fprintf(stderr,
                "The peer sent a frame header that is not valid.\n");

        return -1;
    }

    Received = ReceiveAll(Link.Socket,
                          Link.Received,
                          PayloadSizeBytes,
                          DeadlineMs);

    if (Received == 1)
    {
        Link.ReceivedSizeBytes = PayloadSizeBytes;
    }

    return Received;
}

static
int
OpenLink (
    const char* Descriptor
    )

/*++

Routine Description:

    Opens the sample transport selected by the descriptor.

Arguments:

    Descriptor - Supplies the transport descriptor.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    char Address[256];
    char Port[32];

    Link.Socket = -1;

    if (!ParseDescriptor(Descriptor,
                         &Link.Kind,
                         Address,
                         sizeof(Address),
                         Port,
                         sizeof(Port)))
    {
        fprintf(stderr,
                "The descriptor is not valid: %s\n",
                Descriptor);

        return -1;
    }

    switch (Link.Kind)
    {
        case LINK_TCP:

            return OpenTcp(Address,
                           Port);

        case LINK_UDP:

            return OpenUdp(Address,
                           Port);

        default:

            return OpenVsock(Address,
                             Port);
    }
}

static
void
CloseLink (
    void
    )

/*++

Routine Description:

    Ends the exchange and closes the transport socket.

    Gives the peer the time to take what was sent and to close its end, then
    closes. A UDP peer is told with BYE.

--*/

{
    if (Link.Socket < 0)
    {
        return;
    }

    const int64_t DeadlineMs = NowMs() + CLOSE_TIMEOUT_MS;

    if (Link.Kind == LINK_UDP)
    {
        if (Link.PeerSessionId != 0)
        {
            while ((NowMs() < DeadlineMs) && (ReceiveUdpBuffer(DeadlineMs - NowMs(),
                                                               1) == 1))
            {
            }

            SendUdpControl(LMQW_UDP_KIND_BYE,
                           Link.PeerSessionId);
        }
    }
    else if (Link.PeerBufferSizeBytes != 0)
    {
        while (WaitReadable(Link.Socket,
                            DeadlineMs - NowMs()) == 1)
        {
            if (recv(Link.Socket,
                     Link.Received,
                     sizeof(Link.Received),
                     0) <= 0)
            {
                break;
            }
        }
    }

    close(Link.Socket);

    Link.Socket = -1;
}

static
int
SendMessage (
    const LMQW_FRAME* Frames,
    size_t FrameCount
    )

/*++

Routine Description:

    Encodes a message and sends it inside a stream frame or datagram.

    Encodes a message into the transport buffer to send, and sends the
    buffer: after a frame header on a stream, before a trailer in a
    datagram.

Arguments:

    Frames     - Supplies the array of frame descriptors.

    FrameCount - Supplies the number of message frames.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    const int Stream = (Link.Kind != LINK_UDP);

    uint8_t* Buffer = Link.Send + (Stream ? LMQW_STREAM_FRAME_HEADER_SIZE : 0);
    size_t Capacity = BUFFER_CAPACITY;

    if (Stream && (Link.PeerBufferSizeBytes < Capacity))
    {
        Capacity = Link.PeerBufferSizeBytes;
    }

    const size_t SizeBytes = LmqwEncodeMessage(Buffer,
                                               Capacity,
                                               Frames,
                                               FrameCount);

    if (SizeBytes == 0)
    {
        fprintf(stderr,
                "The message does not fit in a transport buffer of %zu bytes.\n",
                Capacity);

        return -1;
    }

    if (Stream)
    {
        LmqwWriteStreamFrameHeader(Link.Send,
                                   Link.FrameMagic,
                                   (uint32_t)SizeBytes);

        return SendAll(Link.Socket,
                       Link.Send,
                       LMQW_STREAM_FRAME_HEADER_SIZE + SizeBytes);
    }

    LmqwWriteUdpTrailer(Buffer + SizeBytes,
                        LMQW_UDP_KIND_DATA,
                        Link.SessionId,
                        ++Link.SendSequence);

    if (send(Link.Socket,
             Link.Send,
             SizeBytes + LMQW_UDP_TRAILER_SIZE,
             MSG_NOSIGNAL) < 0)
    {
        fprintf(stderr,
                "Cannot send: %s.\n",
                strerror(errno));

        return -1;
    }

    Link.LastSendMs = NowMs();

    return 0;
}

static
int
ReceiveMessage (
    LMQW_FRAME* Frames,
    size_t FrameCapacity,
    size_t* FrameCount
    )

/*++

Routine Description:

    Decodes the next message from the current or next transport buffer.

    Decodes the next message. A transport buffer can hold several messages:
    the next buffer is received when the current one is consumed.

Arguments:

    Frames        - Receives the array of frame descriptors.

    FrameCapacity - Supplies the number of entries available in the frame
                    array.

    FrameCount    - Receives the number of message frames.

Return Value:

    int

    1 with a decoded message, 0 if the peer closed, or -1 on failure.

--*/

{
    for (;;)
    {
        if (Link.ReceivedOffset == Link.ReceivedSizeBytes)
        {
            Link.ReceivedOffset = 0;
            Link.ReceivedSizeBytes = 0;

            const int Received = (Link.Kind == LINK_UDP) ? ReceiveUdpBuffer(RECEIVE_TIMEOUT_MS,
                                                                            0) : ReceiveStreamBuffer(RECEIVE_TIMEOUT_MS);

            if (Received != 1)
            {
                if (Received == 0)
                {
                    fprintf(stderr,
                            "The peer closed the connection.\n");
                }

                return Received;
            }
        }

        size_t ConsumedBytes;

        const int Decoded = LmqwDecodeMessage(Link.Received + Link.ReceivedOffset,
                                              Link.ReceivedSizeBytes - Link.ReceivedOffset,
                                              Frames,
                                              FrameCapacity,
                                              FrameCount,
                                              &ConsumedBytes);

        if (Decoded < 0)
        {
            fprintf(stderr,
                    (Decoded == LMQW_DECODE_TOO_MANY_FRAMES) ? "The message has more than %d frames.\n" :
                                                               "The transport buffer is malformed (limit: %d frames).\n",
                    MAX_FRAMES);

            return -1;
        }

        Link.ReceivedOffset += ConsumedBytes;

        if (Decoded == LMQW_DECODE_MESSAGE)
        {
            return 1;
        }
    }
}

static
void
PrintMessage (
    const char* Direction,
    const LMQW_FRAME* Frames,
    size_t FrameCount
    )

/*++

Routine Description:

    Prints a decoded message's frame sizes, timestamps, and contents.

    Prints a decoded message: each frame with its size, its timestamp if it
    has one, and its data as text if it is text, or else its first bytes.

Arguments:

    Direction  - Supplies the display label for the direction of the
                 message.

    Frames     - Supplies the array of frame descriptors.

    FrameCount - Supplies the number of message frames.

--*/

{
    printf("%s: %zu frame%s",
           Direction,
           FrameCount,
           (FrameCount == 1) ? "" : "s");

    for (size_t Index = 0; Index < FrameCount; Index++)
    {
        const LMQW_FRAME* Frame = &Frames[Index];

        printf("; [%zu] %llu bytes",
               Index,
               (unsigned long long)Frame->Size);

        if (Frame->Timestamp != 0)
        {
            printf(", timestamp %llu",
                   (unsigned long long)Frame->Timestamp);
        }

        //
        // Text can end with its terminator.
        //

        size_t TextLength = (size_t)Frame->Size;

        if ((TextLength != 0) && (Frame->Data[TextLength - 1] == '\0'))
        {
            TextLength--;
        }

        int IsText = (TextLength != 0);

        for (size_t Offset = 0; Offset < TextLength; Offset++)
        {
            if ((Frame->Data[Offset] < 0x20) || (Frame->Data[Offset] > 0x7e))
            {
                IsText = 0;

                break;
            }
        }

        if (IsText)
        {
            printf(", \"%.*s\"",
                   (int)((TextLength > 64) ? 64 : TextLength),
                   (const char*)Frame->Data);
        }
        else
        {
            for (size_t Offset = 0; (Offset < Frame->Size) && (Offset < 16); Offset++)
            {
                printf("%s%02x",
                       (Offset == 0) ? ", " : " ",
                       Frame->Data[Offset]);
            }
        }
    }

    printf("\n");
}

static
int
SendExchangeMessage (
    uint32_t Sequence,
    int Verbose
    )

/*++

Routine Description:

    Sends the numbered two-frame message used in the sample exchange.

    The message of the exchange: the sequence number in four little-endian
    bytes, then the text. Both frames have the sequence number as their
    timestamp. A zero timestamp is not encoded.

Arguments:

    Sequence - Supplies the message sequence number.

    Verbose  - Specifies whether to print the exchanged message.

Return Value:

    int

    0 on success or -1 on failure.

--*/

{
    uint8_t Counter[4];

    LmqwPutLe(Counter,
              Sequence,
              sizeof(Counter));

    const LMQW_FRAME Frames[2] =
    {
        { Counter, sizeof(Counter), Sequence },
        { (const uint8_t*)ExchangeText, sizeof(ExchangeText), Sequence }
    };

    if (Verbose)
    {
        PrintMessage("Sent    ",
                     Frames,
                     2);
    }

    return SendMessage(Frames,
                       2);
}

static
int
ReceiveExchangeMessage (
    uint32_t Sequence,
    int Verbose
    )

/*++

Routine Description:

    Receives and validates the expected numbered message.

Arguments:

    Sequence - Supplies the message sequence number.

    Verbose  - Specifies whether to print the exchanged message.

Return Value:

    int

    0 on success or -1 if receiving or validating the message fails.

--*/

{
    LMQW_FRAME Frames[MAX_FRAMES];
    size_t FrameCount;

    if (ReceiveMessage(Frames,
                       MAX_FRAMES,
                       &FrameCount) != 1)
    {
        return -1;
    }

    if (Verbose)
    {
        PrintMessage("Received",
                     Frames,
                     FrameCount);
    }

    if ((FrameCount != 2) ||
        (Frames[0].Size != 4) ||
        (Frames[0].Timestamp != Sequence) ||
        (LmqwGetLe(Frames[0].Data,
                   4) != Sequence) ||
        (Frames[1].Size != sizeof(ExchangeText)) ||
        (Frames[1].Timestamp != Sequence) ||
        (memcmp(Frames[1].Data,
                ExchangeText,
                sizeof(ExchangeText)) != 0))
    {
        fprintf(stderr,
                "Message %u is not the expected one.\n",
                (unsigned)Sequence);

        return -1;
    }

    return 0;
}

static
void
Usage (
    void
    )

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: lwmq-posix-peer <server|client> <descriptor> [-count N] [-quiet]\n\n"
           "A server listens and replies to each request. A client connects and sends\n"
           "the requests. The LwMQ peer is the SwitchMessages sample in the other role,\n"
           "with the matching descriptor.\n\n"
           "Descriptors:\n\n"
           "    tcp://address:port      LwMQ tcp:// (a server can use * as its address)\n"
           "    udp://address:port      LwMQ udp://\n"
           "    vsock://cid:port        LwMQ hvsocket://vm:port, Linux only. The context\n"
           "                            id is host, any (a server), or a number.\n\n"
           "Options:\n\n"
           "    -count N                Number of request/reply messages (default: %d,\n"
           "                            which is what SwitchMessages exchanges)\n"
           "    -quiet                  Print the result only\n\n"
           "Examples:\n\n"
           "    lwmq-posix-peer client tcp://192.168.1.10:5555\n"
           "    lwmq-posix-peer server udp://*:5555\n"
           "    lwmq-posix-peer client vsock://host:5000\n",
           DEFAULT_EXCHANGE_COUNT);
}

int
main (
    int Argc,
    char* Argv[]
    )
{
    //
    // Keep the output in order when it goes to a file or a pipe.
    //

    setvbuf(stdout,
            NULL,
            _IOLBF,
            0);

    printf("\nlwmq-posix-peer 1.0 - LwMQ POSIX Interoperability Sample.\n\n");

    if ((Argc < 3) || ((strcmp(Argv[1],
                               "server") != 0) && (strcmp(Argv[1],
                                                          "client") != 0)))
    {
        Usage();

        return 1;
    }

    long Count = DEFAULT_EXCHANGE_COUNT;
    int Verbose = 1;

    for (int Index = 3; Index < Argc; Index++)
    {
        if ((strcmp(Argv[Index],
                    "-count") == 0) && ((Index + 1) < Argc))
        {
            char* End;

            Count = strtol(Argv[++Index],
                           &End,
                           10);

            if ((*End != '\0') || (Count < 1) || (Count > 1000000000L))
            {
                Usage();

                return 1;
            }
        }
        else if (strcmp(Argv[Index],
                        "-quiet") == 0)
        {
            Verbose = 0;
        }
        else
        {
            printf("Unknown option: %s\n\n",
                   Argv[Index]);

            Usage();

            return 1;
        }
    }

    Link.Server = (strcmp(Argv[1],
                          "server") == 0);

    int Result = OpenLink(Argv[2]);

    for (uint32_t Sequence = 0; (Result == 0) && (Sequence < (uint32_t)Count); Sequence++)
    {
        if (Link.Server)
        {
            Result = ReceiveExchangeMessage(Sequence,
                                            Verbose);
        }

        if (Result == 0)
        {
            Result = SendExchangeMessage(Sequence,
                                         Verbose);
        }

        if ((Result == 0) && !Link.Server)
        {
            Result = ReceiveExchangeMessage(Sequence,
                                            Verbose);
        }
    }

    CloseLink();

    if (Result != 0)
    {
        printf("The exchange failed.\n");

        return 1;
    }

    if (Link.LostDatagrams != 0)
    {
        printf("%llu datagrams of the peer were lost.\n",
               (unsigned long long)Link.LostDatagrams);
    }

    printf("%ld request/reply messages completed; frames and timestamps verified.\n",
           Count);

    return 0;
}
