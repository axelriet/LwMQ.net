/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    PeerAdmission.cpp

Abstract:

    A round-robin channel with a TCP listener. Its peer callback admits the
    peers that connect from the loopback address, and reports the peers
    that leave. The server lists its peers with their addresses. The option
    -port selects the TCP port.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (29-Nov-2026)

Environment:

    User Mode.

--*/

#include <winsock2.h>
#include <ws2ipdef.h>

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-common.h>

#include <stdlib.h>

constexpr ULONG JOBS{ 6 };
constexpr ULONG CLIENTS{ 3 };
constexpr USHORT DEFAULT_PORT{ 5557 };

struct ADMISSION
{
    volatile LONG Admitted;
    volatile LONG Left;
    HANDLE LeftEvent;
};

struct CLIENT
{
    LMQ_CHANNEL Channel;
    LMQ_SENDQUEUE Queue;
};

static
BOOL
IsLoopback (
    _In_reads_bytes_(AddressBytes) PCVOID Address,
    _In_ ULONG AddressBytes
    ) noexcept

/*++

Routine Description:

    Tells whether an IPv4 or IPv6 address is a loopback address.

Arguments:

    Address      - Supplies a SOCKADDR_IN or a SOCKADDR_IN6.

    AddressBytes - Supplies the size of the address.

Return Value:

    BOOL

--*/

{
    if (AddressBytes >= sizeof(SOCKADDR_IN6))
    {
        const auto Ipv6{ static_cast<const SOCKADDR_IN6*>(Address) };

        constexpr BYTE Loopback[16]{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

        return (Ipv6->sin6_family == AF_INET6) && RtlEqualMemory(&Ipv6->sin6_addr,
                                                                 &Loopback[0],
                                                                 sizeof(Loopback));
    }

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

    Admits the peers that connect from the loopback address, and counts
    the peers that leave.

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

    if (IsLoopback(PeerAddress,
                   PeerAddressSizeBytes) == FALSE)
    {
        printf("Peer 0x%016llx denied: not a loopback address.\n",
               Peer);

        return LMQ_PEERADMISSION_DENY;
    }

    printf("Peer 0x%016llx admitted.\n",
           Peer);

    InterlockedIncrement(&Admission->Admitted);

    return LMQ_PEERADMISSION_ALLOW;
}

static
_Success_(return >= 0)
HRESULT
PostByte (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ BYTE Value,
    _In_ LMQ_PEER Peer
    ) noexcept

/*++

Routine Description:

    Posts a message of one byte.

Arguments:

    Queue - Supplies the send queue.

    Value - Supplies the byte.

    Peer  - Supplies the destination on a round-robin channel, or
            LMQ_PEER_NONE on a channel of another type.

Return Value:

    HRESULT

--*/

{
    LMQ_MESSAGE Message{};

    CHECK_RETURN(LmqCreateMessage(1,
                                  &Message));

    CHECK_RETURN(LmqAppendFrame(Message,
                                &Value,
                                sizeof(Value),
                                LMQ_TIMESTAMP_NONE));

    if (Peer != LMQ_PEER_NONE)
    {
        CHECK_RETURN(LmqSetMessagePeer(Message,
                                       Peer));
    }

    const HRESULT hr{ LmqPostMessage(Queue,
                                     &Message,
                                     0) };

    if (FAILED(hr))
    {
        //
        // The caller keeps a message that was not posted.
        //

        CHECK_RETURN(LmqDestroyUnpostedMessage(&Message));

        return hr;
    }

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
ReceiveByte (
    _In_ LMQ_CHANNEL Channel,
    _In_ UINT32 TimeoutMs,
    _Out_ PBYTE Value,
    _Out_ PLMQ_PEER Peer
    ) noexcept

/*++

Routine Description:

    Receives a message of one byte.

Arguments:

    Channel   - Supplies the channel.

    TimeoutMs - Supplies the longest wait for a message.

    Value     - Receives the byte.

    Peer      - Receives the peer that the message came from.

Return Value:

    HRESULT

    S_FALSE when no message arrives within TimeoutMs.

--*/

{
    PCVOID Data{};
    UINT64 Size{};
    LMQ_MESSAGE Message{};

    *Value = 0;
    *Peer = LMQ_PEER_NONE;

    const HRESULT hr{ LmqReceiveMessage(Channel,
                                        TimeoutMs,
                                        nullptr,
                                        nullptr,
                                        &Message) };

    if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
    {
        return S_FALSE;
    }

    CHECK_RETURN(hr);

    CHECK_RETURN(LmqGetFrameData(Message,
                                 0,
                                 &Data,
                                 &Size,
                                 nullptr,
                                 nullptr));

    if ((Data == nullptr) || (Size != 1))
    {
        CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    _Analysis_assume_(Data != nullptr);

    *Value = *static_cast<const BYTE*>(Data);

    CHECK_RETURN(LmqGetMessagePeer(Message,
                                   Peer));

    CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
OpenChannel (
    _In_ LMQ_CHANNEL Channel,
    _In_ LMQ_CHANNELROLE Role
    ) noexcept

/*++

Routine Description:

    Opens a channel with an unbounded receive queue.

Arguments:

    Channel - Supplies the channel.

    Role    - Supplies the role of the channel.

Return Value:

    HRESULT

--*/

{
    CHECK_RETURN(LmqOpenChannel(Channel,
                                Role,
                                LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                LMQ_QUEUECAPACITY_UNBOUNDED));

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

    Creates and opens a one-to-one TCP client channel with a send queue.

Arguments:

    Uri    - Supplies the address of the listener.

    Client - Receives the channel and its send queue.

Return Value:

    HRESULT

--*/

{
    *Client = {};

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                  &Client->Channel));

    CHECK_RETURN(LmqAddTransport(Client->Channel,
                                 Uri,
                                 65'536,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                 nullptr));

    CHECK_RETURN(LmqAddSendQueue(Client->Channel,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 &Client->Queue));

    CHECK_RETURN(OpenChannel(Client->Channel,
                             LMQ_CHANNELROLE_CLIENT));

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
ListPeers (
    _In_ LMQ_CHANNEL Server
    )

/*++

Routine Description:

    Prints the peers of the server, four at a time, with their IPv4
    address and the messages that wait for each of them.

Arguments:

    Server - Supplies the server channel.

Return Value:

    HRESULT

--*/

{
    HRESULT hr{ S_FALSE };
    LMQ_PEER Last{ LMQ_PEER_NONE };

    //
    // S_FALSE: more peers follow the last one returned.
    //

    while (hr == S_FALSE)
    {
        ULONG BytesReturned{};
        LMQ_PEER Batch[4]{};

        hr = LmqChannelControl(Server,
                               LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS,
                               &Last,
                               sizeof(Last),
                               &Batch[0],
                               sizeof(Batch),
                               &BytesReturned);

        CHECK_RETURN(hr);

        const ULONG Count{ BytesReturned / ULONG{ sizeof(LMQ_PEER) } };

        for (ULONG Index = 0; (Index < Count) && (Index < ARRAYSIZE(Batch)); Index++)
        {
            LMQ_PEERINFO Info{};

            //
            // Index is less than ARRAYSIZE(Batch).
            //

#pragma warning(suppress: 26446 26482)
            Last = Batch[Index];

            CHECK_RETURN(LmqChannelControl(Server,
                                           LMQ_CHANNELCONTROLCODE_GETPEERINFO,
                                           &Last,
                                           sizeof(Last),
                                           &Info,
                                           sizeof(Info),
                                           nullptr));

            const auto Address{ reinterpret_cast<const SOCKADDR_IN*>(&Info.Address[0]) };

            if ((Info.AddressSizeBytes >= sizeof(SOCKADDR_IN)) && (Address->sin_family == AF_INET))
            {
                printf("Peer 0x%016llx at %u.%u.%u.%u:%u, %llu messages parked.\n",
                       Info.Peer,
                       static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b1),
                       static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b2),
                       static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b3),
                       static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b4),
                       static_cast<UINT>(_byteswap_ushort(Address->sin_port)),
                       Info.MessagesParked);
            }
        }
    }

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

    Opens the server, connects three clients, sends a message to each
    client, hands six jobs to the clients, closes one client, and lists
    the peers that remain.

Arguments:

    Port - Supplies the TCP port of the listener.

Return Value:

    HRESULT

--*/

{
    ULONG Total{};
    WCHAR Uri[64]{};
    BYTE Values[3]{};
    LMQ_CHANNEL Server{};
    ADMISSION Admission{};
    LMQ_SENDQUEUE Queue{};
    CLIENT Clients[CLIENTS]{};
    LMQ_PEER Peers[CLIENTS]{};

    CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                  ARRAYSIZE(Uri),
                                  L"tcp://127.0.0.1:%hu",
                                  Port));

    CHECK_RETURN(SampleCreateEvent(&Admission.LeftEvent));

    //
    // The server: a round-robin channel with a listener and the peer
    // callback that the listener requires.
    //

    const LMQ_PEERCALLBACKREGISTRATION Registration{ PeerCallback,
                                                     &Admission };

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_ROUND_ROBIN,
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
                                 65'536,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE | LMQ_TRANSPORTCREATIONFLAGS_LISTENER,
                                 nullptr));

    CHECK_RETURN(LmqAddSendQueue(Server,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 &Queue));

    CHECK_RETURN(OpenChannel(Server,
                             LMQ_CHANNELROLE_SERVER));

    //
    // Each client says hello with its index: the server learns the peer of
    // each client from the message.
    //

    for (ULONG Index = 0; Index < CLIENTS; Index++)
    {
        //
        // Index is less than CLIENTS, the extent of the arrays it indexes.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(CreateClient(&Uri[0],
                                  &Clients[Index]));

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(PostByte(Clients[Index].Queue,
                              static_cast<BYTE>(Index),
                              LMQ_PEER_NONE));
    }

    for (ULONG Received = 0; Received < CLIENTS; Received++)
    {
        BYTE Index{};
        LMQ_PEER Peer{};

        CHECK_RETURN(ReceiveByte(Server,
                                 10'000,
                                 &Index,
                                 &Peer));

        if (Index >= CLIENTS)
        {
            CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }

        Peers[Index] = Peer;
    }

    //
    // A message addressed to each client, then six jobs for the next ready
    // client.
    //

    for (ULONG Index = 0; Index < CLIENTS; Index++)
    {
        //
        // Index is less than CLIENTS, the extent of the arrays it indexes.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(PostByte(Queue,
                              static_cast<BYTE>(100 + Index),
                              Peers[Index]));
    }

    for (ULONG Job = 0; Job < JOBS; Job++)
    {
        CHECK_RETURN(PostByte(Queue,
                              static_cast<BYTE>(Job),
                              LMQ_PEER_ANY));
    }

    for (ULONG Index = 0; Index < CLIENTS; Index++)
    {
        ULONG Jobs{};
        BYTE Value{};
        LMQ_PEER Peer{};

        //
        // Index is less than CLIENTS, the extent of the arrays it indexes.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(ReceiveByte(Clients[Index].Channel,
                                 10'000,
                                 &Values[Index],
                                 &Peer));

#pragma warning(suppress: 26446 26482)
        while (ReceiveByte(Clients[Index].Channel,
                           300,
                           &Value,
                           &Peer) == S_OK)
        {
            ++Jobs;
        }

#pragma warning(suppress: 26446 26482)
        printf("Client %lu received message %u and %lu jobs.\n",
               Index,
               static_cast<UINT>(Values[Index]),
               Jobs);

        Total += Jobs;
    }

    if ((Total != JOBS) || (Values[0] != 100) || (Values[1] != 101) || (Values[2] != 102))
    {
        CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    //
    // Client 0 leaves. Once the callback reported it, its peer value names
    // no peer.
    //

    CHECK_RETURN(CloseChannel(&Clients[0].Channel));
    CHECK_RETURN(SampleWait(Admission.LeftEvent));

    const HRESULT Gone{ PostByte(Queue,
                                 1,
                                 Peers[0]) };

    if (Gone != HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED))
    {
        CHECK_RETURN(E_UNEXPECTED);
    }

    printf("A message to the departed client fails with 0x%08lx (ERROR_CONNECTION_ABORTED).\n",
           Gone);

    CHECK_RETURN(ListPeers(Server));

    CHECK_RETURN(CloseChannel(&Clients[1].Channel));
    CHECK_RETURN(CloseChannel(&Clients[2].Channel));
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
    printf("Usage: PeerAdmission [-port PORT]\n\n"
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
    printf("\nPeerAdmission 1.0 - LwMQ Listener and Peer Callback Demo.\n\n");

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
