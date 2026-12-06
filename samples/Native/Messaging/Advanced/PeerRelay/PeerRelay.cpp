/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    PeerRelay.cpp

Abstract:

    A relay on a raw broadcast channel with a TCP listener. The peer callback
    admits the peers that connect from the loopback address with their gate
    closed: they receive nothing of the shared traffic. A peer whose first
    buffer is the greeting has its gate opened; any other peer is
    disconnected. The relay sends every other buffer that it receives to
    every peer whose gate is open, except the peer that sent it. The option
    -port selects the TCP port.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (30-Nov-2026)

Environment:

    User Mode.

--*/

#include <winsock2.h>
#include <ws2ipdef.h>

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-common.h>

#include <stdlib.h>

constexpr ULONG CLIENTS{ 3 };
constexpr USHORT DEFAULT_PORT{ 5558 };
constexpr CHAR GREETING[]{ "hello" };

struct ADMISSION
{
    volatile LONG Admitted;
    volatile LONG Left;
    HANDLE LeftEvent;
};

struct CLIENT
{
    LMQ_CHANNEL Channel;
    LMQ_TRANSPORT Transport;
};

static
BOOL
IsLoopback (
    _In_reads_bytes_(AddressBytes) PCVOID Address,
    _In_ ULONG AddressBytes
    ) noexcept

/*++

Routine Description:

    Tells whether a peer address is an IPv4 loopback address.

Arguments:

    Address      - Supplies the address, as the peer callback received it.

    AddressBytes - Supplies its size.

Return Value:

    BOOL

--*/

{
    if (AddressBytes >= sizeof(SOCKADDR_IN))
    {
        const auto Ipv4{ static_cast<const SOCKADDR_IN*>(Address) };

        return (Ipv4->sin_family == AF_INET) && (Ipv4->sin_addr.S_un.S_un_b.s_b1 == 127);
    }

    return FALSE;
}

static
LMQ_PEERADMISSION
CALLBACK
PeerCallback (
    _In_ LMQ_CHANNEL Channel,
    _In_ LMQ_PEEREVENT Event,
    _In_ LMQ_PEER Peer,
    _In_ LMQ_TRANSPORT Listener,
    _In_ HRESULT Reason,
    _In_reads_bytes_(PeerAddressSizeBytes) PCVOID PeerAddress,
    _In_ ULONG PeerAddressSizeBytes,
    _In_opt_ PVOID Context
    ) noexcept

/*++

Routine Description:

    Admits, with their gate closed, the first peers that connect from the
    loopback address, and reports the peers that leave. The relay serves
    CLIENTS peers: a client that connects again after it was disconnected
    is denied.

Arguments:

    Channel              - Supplies the channel.

    Event                - Supplies LMQ_PEEREVENT_ARRIVE or
                           LMQ_PEEREVENT_LEAVE.

    Peer                 - Supplies the peer.

    Listener             - Supplies the listener of the peer.

    Reason               - Supplies why the peer left: S_OK on arrival.

    PeerAddress          - Supplies the address of the peer.

    PeerAddressSizeBytes - Supplies the size of the address.

    Context              - Supplies the ADMISSION counters.

Return Value:

    LMQ_PEERADMISSION

--*/

{
    UNREFERENCED_PARAMETER(Channel);
    UNREFERENCED_PARAMETER(Listener);

    const auto Admission{ static_cast<ADMISSION*>(Context) };

    if (Admission == nullptr)
    {
        return LMQ_PEERADMISSION_DENY;
    }

    if (Event == LMQ_PEEREVENT_LEAVE)
    {
        printf("Peer 0x%016llx left (0x%08lx).\n",
               Peer,
               Reason);

        InterlockedIncrement(&Admission->Left);

        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_NTSTATUS_FAILED(NtSetEvent(Admission->LeftEvent,
                                          nullptr));

        return LMQ_PEERADMISSION_DENY;
    }

    if ((IsLoopback(PeerAddress,
                    PeerAddressSizeBytes) == FALSE) ||
        (ReadAcquire(&Admission->Admitted) >= LONG{ CLIENTS }))
    {
        printf("Peer 0x%016llx denied.\n",
               Peer);

        return LMQ_PEERADMISSION_DENY;
    }

    printf("Peer 0x%016llx admitted, gate closed.\n",
           Peer);

    InterlockedIncrement(&Admission->Admitted);

    return LMQ_PEERADMISSION_ALLOW_GATED;
}

static
_Success_(return >= 0)
HRESULT
SendText (
    _In_ LMQ_TRANSPORT Transport,
    _In_z_ PCSTR Text
    )

/*++

Routine Description:

    Sends a text, without its terminating zero, in one buffer of a raw
    one-to-one client.

Arguments:

    Transport - Supplies the transport of the client.

    Text      - Supplies the text.

Return Value:

    HRESULT

--*/

{
    SIZE_T Length{};
    PLMQ_TRANSPORTBUFFER Buffer{};

    CHECK_RETURN(StringCchLengthA(Text,
                                  STRSAFE_MAX_CCH,
                                  &Length));

    CHECK_RETURN(LmqRawChannelGetBuffer(Transport,
                                        10'000,
                                        &Buffer));

    _Analysis_assume_(Buffer != nullptr);

    if (Buffer->BufferSizeBytes < Length)
    {
        CHECK_RETURN(LmqRawChannelDisposeBuffer(Transport,
                                                &Buffer,
                                                FALSE));

        CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
    }

    RtlCopyMemory(Buffer->Buffer,
                  Text,
                  Length);

    Buffer->BufferSizeBytes = Length;

    CHECK_RETURN(LmqRawChannelSendBuffer(Transport,
                                         &Buffer,
                                         FALSE));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
ReceiveText (
    _In_ LMQ_TRANSPORT Transport,
    _In_ UINT32 TimeoutMs,
    _Out_writes_z_(TextCount) PSTR Text,
    _In_ SIZE_T TextCount
    )

/*++

Routine Description:

    Receives a text in one buffer of a raw one-to-one client.

Arguments:

    Transport - Supplies the transport of the client.

    TimeoutMs - Supplies the longest wait.

    Text      - Receives the text.

    TextCount - Supplies the size of Text, in characters.

Return Value:

    HRESULT

    S_FALSE when nothing arrives within TimeoutMs.

--*/

{
    Text[0] = '\0';

    PLMQ_TRANSPORTBUFFER Buffer{};

    const HRESULT hr{ LmqRawChannelReceiveBuffer(Transport,
                                                 TimeoutMs,
                                                 &Buffer) };

    if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
    {
        return S_FALSE;
    }

    CHECK_RETURN(hr);

    _Analysis_assume_(Buffer != nullptr);

    const HRESULT Copied{ StringCchCopyNA(Text,
                                          TextCount,
                                          reinterpret_cast<PCSTR>(Buffer->Buffer),
                                          Buffer->BufferSizeBytes) };

    CHECK_RETURN(LmqRawChannelDisposeBuffer(Transport,
                                            &Buffer,
                                            FALSE));

    CHECK_RETURN(Copied);

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
CreateClient (
    _In_ PCWSTR Uri,
    _Out_ CLIENT* Client
    ) noexcept

/*++

Routine Description:

    Creates and opens a raw one-to-one TCP client channel.

Arguments:

    Uri    - Supplies the address of the listener.

    Client - Receives the channel and its transport.

Return Value:

    HRESULT

--*/

{
    *Client = {};

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                  &Client->Channel));

    CHECK_RETURN(LmqAddTransport(Client->Channel,
                                 Uri,
                                 4'096,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                 &Client->Transport));

    CHECK_RETURN(LmqOpenChannel(Client->Channel,
                                LMQ_CHANNELROLE_CLIENT,
                                LMQ_RECEIVEQUEUETYPE_NA,
                                LMQ_QUEUECAPACITY_NA));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
CloseChannel (
    _Inout_ LMQ_CHANNEL* Channel
    ) noexcept

/*++

Routine Description:

    Closes and destroys a channel.

Arguments:

    Channel - Supplies the channel and receives null.

Return Value:

    HRESULT

--*/

{
    CHECK_RETURN(LmqCloseChannel(*Channel,
                                 5'000));

    CHECK_RETURN(LmqDestroyChannel(Channel));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
Relay (
    _In_ LMQ_CHANNEL Server
    ) noexcept

/*++

Routine Description:

    Receives one buffer from any peer and handles it: the first buffer
    of a gated peer is its confirmation, which opens its gate or disconnects
    it; any other buffer goes to every other peer whose gate is open.

Arguments:

    Server - Supplies the relay channel.

Return Value:

    HRESULT

--*/

{
    LMQ_PEER From{};
    LMQ_PEERINFO Info{};
    PLMQ_TRANSPORTBUFFER Buffer{};

    CHECK_RETURN(LmqRawChannelReceivePeerBuffer(Server,
                                                LMQ_PEER_ANY,
                                                10'000,
                                                &From,
                                                &Buffer));

    _Analysis_assume_(Buffer != nullptr);

    CHECK_RETURN(LmqChannelControl(Server,
                                   LMQ_CHANNELCONTROLCODE_GETPEERINFO,
                                   &From,
                                   sizeof(From),
                                   &Info,
                                   sizeof(Info),
                                   nullptr));

    if ((Info.Flags & LMQ_PEERINFO_FLAG_GATED) != 0)
    {
        //
        // The confirmation of a gated peer: the greeting opens its gate.
        //

        const BOOL Confirmed{ (Buffer->BufferSizeBytes == (sizeof(GREETING) - 1)) &&
                           RtlEqualMemory(Buffer->Buffer,
                                          &GREETING[0],
                                          sizeof(GREETING) - 1) };

        if (Confirmed != FALSE)
        {
            const LMQ_PEERGATE Gate{ From,
                                     TRUE,
                                     0 };

            CHECK_RETURN(LmqChannelControl(Server,
                                           LMQ_CHANNELCONTROLCODE_SETPEERGATE,
                                           const_cast<LMQ_PEERGATE*>(&Gate),
                                           sizeof(Gate),
                                           nullptr,
                                           0,
                                           nullptr));

            printf("Peer 0x%016llx said hello: gate open.\n",
                   From);
        }
        else
        {
            CHECK_RETURN(LmqChannelControl(Server,
                                           LMQ_CHANNELCONTROLCODE_DISCONNECTPEER,
                                           &From,
                                           sizeof(From),
                                           nullptr,
                                           0,
                                           nullptr));

            printf("Peer 0x%016llx did not say hello: disconnected.\n",
                   From);
        }
    }
    else
    {
        LMQ_BROADCASTRESULT Result{};

        CHECK_RETURN(LmqRawChannelBroadcast(Server,
                                            Buffer->Buffer,
                                            Buffer->BufferSizeBytes,
                                            From,
                                            0,
                                            &Result));

        printf("Peer 0x%016llx sent %llu bytes, relayed to %lu peers.\n",
               From,
               UINT64{ Buffer->BufferSizeBytes },
               Result.PeersSent);
    }

    //
    // The buffer goes back, also when its peer was disconnected.
    //

    CHECK_RETURN(LmqRawChannelDisposePeerBuffer(Server,
                                                From,
                                                &Buffer,
                                                FALSE));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
Run (
    _In_ USHORT Port
    )

/*++

Routine Description:

    Opens the relay, connects three clients (two say hello, one does
    not), relays a message of client 0, and prints what each client
    received.

Arguments:

    Port - Supplies the TCP port of the listener.

Return Value:

    HRESULT

--*/

{
    WCHAR Uri[64]{};
    CHAR Text[64]{};
    LMQ_CHANNEL Server{};
    ADMISSION Admission{};
    CLIENT Clients[CLIENTS]{};

    CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                  ARRAYSIZE(Uri),
                                  L"tcp://127.0.0.1:%hu",
                                  Port));

    CHECK_RETURN(SampleCreateEvent(&Admission.LeftEvent));

    //
    // The relay: a raw broadcast channel with a listener and the peer
    // callback that the listener requires. It has no queues: it moves the
    // buffers itself.
    //

    const LMQ_PEERCALLBACKREGISTRATION Registration{ PeerCallback,
                                                     &Admission };

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_BROADCAST,
                                  &Server));

    CHECK_RETURN(LmqChannelControl(Server,
                                   LMQ_CHANNELCONTROLCODE_PEERCALLBACK,
                                   const_cast<LMQ_PEERCALLBACKREGISTRATION*>(&Registration),
                                   sizeof(Registration),
                                   nullptr,
                                   0,
                                   nullptr));

    CHECK_RETURN(LmqAddTransport(Server,
                                 &Uri[0],
                                 4'096,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE | LMQ_TRANSPORTCREATIONFLAGS_LISTENER,
                                 nullptr));

    CHECK_RETURN(LmqOpenChannel(Server,
                                LMQ_CHANNELROLE_SERVER,
                                LMQ_RECEIVEQUEUETYPE_NA,
                                LMQ_QUEUECAPACITY_NA));

    //
    // Clients 0 and 1 say hello; client 2 does not.
    //

    for (ULONG Index = 0; Index < CLIENTS; Index++)
    {
        //
        // Index is less than CLIENTS, the extent of the array it indexes.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(CreateClient(&Uri[0],
                                  &Clients[Index]));

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(SendText(Clients[Index].Transport,
                              (Index < 2) ? &GREETING[0] : "guess"));
    }

    for (ULONG Confirmation = 0; Confirmation < CLIENTS; Confirmation++)
    {
        CHECK_RETURN(Relay(Server));
    }

    //
    // The disconnected client would connect again, as an LwMQ client does
    // after a lost connection, and be denied each time: it closes.
    //

    CHECK_RETURN(SampleWait(Admission.LeftEvent));
    CHECK_RETURN(CloseChannel(&Clients[2].Channel));

    //
    // Client 0 sends a message: client 1 receives it, client 0 does not
    // receive its own message back.
    //

    CHECK_RETURN(SendText(Clients[0].Transport,
                          "Message from client 0."));

    CHECK_RETURN(Relay(Server));

    CHECK_RETURN(ReceiveText(Clients[1].Transport,
                             10'000,
                             &Text[0],
                             ARRAYSIZE(Text)));

    printf("Client 1 received: %s\n",
           &Text[0]);

    if (ReceiveText(Clients[0].Transport,
                    300,
                    &Text[0],
                    ARRAYSIZE(Text)) == S_FALSE)
    {
        printf("Client 0 received nothing back.\n");
    }

    CHECK_RETURN(CloseChannel(&Clients[0].Channel));
    CHECK_RETURN(CloseChannel(&Clients[1].Channel));

    CHECK_RETURN(CloseChannel(&Server));

    _Analysis_assume_(Admission.LeftEvent != nullptr);

    CHECK_RETURN(SampleClose(Admission.LeftEvent));

    printf("%ld peers admitted, %ld peers left.\n",
           Admission.Admitted,
           Admission.Left);

    return S_OK;
}

static
VOID
PrintUsage (
    VOID
    ) noexcept

/*++

Routine Description:

    Prints the options of the sample.

--*/

{
    printf("Usage: PeerRelay [-port PORT]\n\n"
           "  -port PORT   The TCP port of the listener (default %hu).\n"
           "  -help, -?    Print this text.\n",
           DEFAULT_PORT);
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )

/*++

Routine Description:

    Parses the options and runs the demo.

Arguments:

    Count     - Supplies the number of arguments.

    Arguments - Supplies the arguments.

Return Value:

    int

    Zero on success.

--*/

{
    printf("\nPeerRelay 1.0 - LwMQ Raw Broadcast Relay with Peer Gates Demo.\n\n");

    USHORT Port{ DEFAULT_PORT };

    for (int Index = 1; Index < Count; Index++)
    {
        if ((CompareStringOrdinal(Arguments[Index],
                                  -1,
                                  L"-port",
                                  -1,
                                  TRUE) == CSTR_EQUAL) &&
            ((Index + 1) < Count))
        {
            UINT64 Value{};

            Index++;

            if (FAILED(LOG_IF_FAILED(SampleParsePositiveInteger(Arguments[Index],
                                                                &Value))) ||
                FAILED(LOG_IF_FAILED(ULongLongToUShort(Value,
                                                       &Port))))
            {
                printf("The port must be a number from 1 to 65535.\n\n");
                PrintUsage();

                return 1;
            }
        }
        else if ((CompareStringOrdinal(Arguments[Index],
                                       -1,
                                       L"-help",
                                       -1,
                                       TRUE) == CSTR_EQUAL) ||
                 (CompareStringOrdinal(Arguments[Index],
                                       -1,
                                       L"-?",
                                       -1,
                                       TRUE) == CSTR_EQUAL))
        {
            PrintUsage();

            return 0;
        }
        else
        {
            PrintUsage();

            return 1;
        }
    }

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    const HRESULT Result{ LOG_IF_FAILED(Run(Port)) };

    if (FAILED(Result))
    {
        printf("The demo failed (HRESULT 0x%08lx). If the TCP port is in use, select another port with -port.\n",
               Result);
    }

    CHECK(LmqTerminate());

    if (FAILED(Result))
    {
        return 1;
    }

    return 0;
}
