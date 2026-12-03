/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    MultiPeerChannels.cpp

Abstract:

    A round-robin channel that hands work to several workers and sends a
    message to one of them, and a broadcast channel whose subscribers select
    messages by topic.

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

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-common.h>

constexpr ULONG JOBS{ 6 };
constexpr ULONG PEERS{ 3 };
constexpr UINT64 CLASS_NEWS{ 0x4E45575300000002ULL };
constexpr UINT64 CLASS_PRICES{ 0x5052494345530001ULL };

struct ENDPOINT
{
    LMQ_CHANNEL Channel;
    LMQ_SENDQUEUE Queue;
};

static
_Success_(return >= 0)
HRESULT
CreateEndpoint (
    _In_ LMQ_CHANNELTYPE Type,
    _In_ PCWSTR Name,
    _In_ ULONG First,
    _In_ ULONG Count,
    _Out_ ENDPOINT* Endpoint
    )

/*++

Routine Description:

    Creates a channel with one duplex named-pipe transport for each
    index from First to First + Count - 1, and a send queue. Peer N of
    a multi-peer channel is the transport of index N.

Arguments:

    Type     - Supplies the channel type.

    Name     - Supplies the name that the pipes of the demo share.

    First    - Supplies the index of the first pipe.

    Count    - Supplies the number of pipes.

    Endpoint - Receives the channel and its send queue.

Return Value:

    HRESULT

--*/

{
    *Endpoint = {};

    CHECK_RETURN(LmqCreateChannel(Type,
                                  &Endpoint->Channel));

    for (ULONG Index = First; Index < (First + Count); Index++)
    {
        WCHAR Uri[96]{};

        CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                      ARRAYSIZE(Uri),
                                      L"npipe://MultiPeerChannels-%lu-%ls-%lu",
                                      GetCurrentProcessId(),
                                      Name,
                                      Index));

        CHECK_RETURN(LmqAddTransport(Endpoint->Channel,
                                     &Uri[0],
                                     65'536,
                                     4,
                                     4,
                                     LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                     nullptr));
    }

    CHECK_RETURN(LmqAddSendQueue(Endpoint->Channel,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 &Endpoint->Queue));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
OpenEndpoint (
    _In_ const ENDPOINT* Endpoint,
    _In_ LMQ_CHANNELROLE Role
    ) noexcept

/*++

Routine Description:

    Opens a channel with an unbounded receive queue.

Arguments:

    Endpoint - Supplies the channel.

    Role     - Supplies the role of the channel.

Return Value:

    HRESULT

--*/

{
    CHECK_RETURN(LmqOpenChannel(Endpoint->Channel,
                                Role,
                                LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                LMQ_QUEUECAPACITY_UNBOUNDED));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
CloseEndpoint (
    _Inout_ ENDPOINT* Endpoint
    ) noexcept

/*++

Routine Description:

    Closes and destroys a channel.

Arguments:

    Endpoint - Supplies the channel and receives a cleared endpoint.

Return Value:

    HRESULT

--*/

{
    CHECK_RETURN(LmqCloseChannel(Endpoint->Channel,
                                 5'000));

    CHECK_RETURN(LmqDestroyChannel(&Endpoint->Channel));

    Endpoint->Queue = nullptr;

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
PostByte (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ BYTE Value,
    _In_ LMQ_PEER Peer,
    _In_opt_ PCLMQ_TOPIC Topic
    ) noexcept

/*++

Routine Description:

    Posts a message of one byte.

Arguments:

    Queue - Supplies the send queue.

    Value - Supplies the byte.

    Peer  - Supplies the destination on a round-robin channel, or
            LMQ_PEER_NONE on a channel of another type.

    Topic - Supplies the topic of the message. Optional.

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

    if (Topic != nullptr)
    {
        CHECK_RETURN(LmqSetMessageTopic(Message,
                                        Topic));
    }

    CHECK_RETURN(LmqPostMessage(Queue,
                                &Message,
                                0));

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
Connect (
    _In_ LMQ_CHANNELTYPE Type,
    _In_ PCWSTR Name,
    _Out_ ENDPOINT* Server,
    _Out_writes_(PEERS) ENDPOINT* Clients,
    _Out_writes_(PEERS) PLMQ_PEER Peers
    )

/*++

Routine Description:

    Opens a server channel with one pipe for each client, and a one-to-
    one channel for each client. Each client sends its index; the server
    records the peer that each index came from.

Arguments:

    Type    - Supplies the type of the server channel.

    Name    - Supplies the name that the pipes of the demo share.

    Server  - Receives the server channel.

    Clients - Receives the client channels.

    Peers   - Receives the peer of each client on the server channel.

Return Value:

    HRESULT

--*/

{
    CHECK_RETURN(CreateEndpoint(Type,
                                Name,
                                0,
                                PEERS,
                                Server));

    CHECK_RETURN(OpenEndpoint(Server,
                              LMQ_CHANNELROLE_SERVER));

    for (ULONG Index = 0; Index < PEERS; Index++)
    {
        CHECK_RETURN(CreateEndpoint(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                    Name,
                                    Index,
                                    1,
                                    &Clients[Index]));

        CHECK_RETURN(OpenEndpoint(&Clients[Index],
                                  LMQ_CHANNELROLE_CLIENT));

        CHECK_RETURN(PostByte(Clients[Index].Queue,
                              static_cast<BYTE>(Index),
                              LMQ_PEER_NONE,
                              nullptr));
    }

    for (ULONG Received = 0; Received < PEERS; Received++)
    {
        BYTE Index{};
        LMQ_PEER Peer{};

        CHECK_RETURN(ReceiveByte(Server->Channel,
                                 5'000,
                                 &Index,
                                 &Peer));

        if (Index >= PEERS)
        {
            CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }

        Peers[Index] = Peer;
    }

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
Disconnect (
    _Inout_ ENDPOINT* Server,
    _Inout_updates_(PEERS) ENDPOINT* Clients
    ) noexcept

/*++

Routine Description:

    Closes the client channels, then the server channel.

Arguments:

    Server  - Supplies the server channel and receives a cleared
              endpoint.

    Clients - Supplies the client channels and receives cleared
              endpoints.

Return Value:

    HRESULT

--*/

{
    for (ULONG Index = 0; Index < PEERS; Index++)
    {
        CHECK_RETURN(CloseEndpoint(&Clients[Index]));
    }

    CHECK_RETURN(CloseEndpoint(Server));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
Drain (
    _In_ const ENDPOINT* Client,
    _Out_ PULONG Count
    ) noexcept

/*++

Routine Description:

    Counts the messages that a channel receives until none arrives for
    300 ms.

Arguments:

    Client - Supplies the channel.

    Count  - Receives the number of messages.

Return Value:

    HRESULT

--*/

{
    *Count = 0;

    for (;;)
    {
        BYTE Value{};
        LMQ_PEER Peer{};

        const HRESULT hr{ ReceiveByte(Client->Channel,
                                      300,
                                      &Value,
                                      &Peer) };

        CHECK_RETURN(hr);

        if (hr == S_FALSE)
        {
            break;
        }

        ++*Count;
    }

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
RoundRobin (
    VOID
    )

/*++

Routine Description:

    Hands six jobs to three workers, then sends a message to the last
    worker only.

Return Value:

    HRESULT

--*/

{
    ULONG Total{};
    ENDPOINT Server{};
    LMQ_PEER Peers[PEERS]{};
    ENDPOINT Workers[PEERS]{};

    CHECK_RETURN(Connect(LMQ_CHANNELTYPE_ROUND_ROBIN,
                         L"Jobs",
                         &Server,
                         &Workers[0],
                         &Peers[0]));

    //
    // LMQ_PEER_ANY hands each job to the next worker that has a free buffer.
    //

    for (ULONG Job = 0; Job < JOBS; Job++)
    {
        CHECK_RETURN(PostByte(Server.Queue,
                              static_cast<BYTE>(Job),
                              LMQ_PEER_ANY,
                              nullptr));
    }

    for (ULONG Index = 0; Index < PEERS; Index++)
    {
        ULONG Count{};

        //
        // Index is less than PEERS, the extent of Workers.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(Drain(&Workers[Index],
                           &Count));

        printf("Worker %lu received %lu jobs.\n",
               Index,
               Count);

        Total += Count;
    }

    if (Total != JOBS)
    {
        CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    //
    // A message addressed to a peer goes to that peer only.
    //

    CHECK_RETURN(PostByte(Server.Queue,
                          42,
                          Peers[PEERS - 1],
                          nullptr));

    BYTE Value{};
    LMQ_PEER Peer{};

    CHECK_RETURN(ReceiveByte(Workers[PEERS - 1].Channel,
                             5'000,
                             &Value,
                             &Peer));

    if (Value != 42)
    {
        CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    printf("Worker %lu received the message addressed to it.\n",
           PEERS - 1);

    CHECK_RETURN(Disconnect(&Server,
                            &Workers[0]));

    return S_OK;
}

static
_Success_(return >= 0)
HRESULT
Broadcast (
    VOID
    )

/*++

Routine Description:

    Publishes two prices and two news items to three subscribers, each
    of which selects messages by topic.

Return Value:

    HRESULT

--*/

{
    LMQ_TOPIC News{};
    LMQ_TOPIC Prices{};
    ENDPOINT Publisher{};
    LMQ_PEER Peers[PEERS]{};
    ENDPOINT Subscribers[PEERS]{};

    CHECK_RETURN(Connect(LMQ_CHANNELTYPE_BROADCAST,
                         L"Topics",
                         &Publisher,
                         &Subscribers[0],
                         &Peers[0]));

    //
    // Subscriber 0 takes every price, subscriber 1 one news item, and
    // subscriber 2, without a subscription, every message.
    //

    Prices.QWord0 = CLASS_PRICES;
    News.QWord0 = CLASS_NEWS;
    News.QWord1 = 1;

    CHECK_RETURN(LmqSubscribeTopic(Subscribers[0].Channel,
                                   &Prices,
                                   LMQ_TOPICMATCH_CLASS));

    CHECK_RETURN(LmqSubscribeTopic(Subscribers[1].Channel,
                                   &News,
                                   LMQ_TOPICMATCH_EXACT));

    for (UINT64 Item = 1; Item <= 2; Item++)
    {
        LMQ_TOPIC Topic{};

        Topic.QWord0 = CLASS_PRICES;
        Topic.QWord1 = Item;

        CHECK_RETURN(PostByte(Publisher.Queue,
                              static_cast<BYTE>(Item),
                              LMQ_PEER_NONE,
                              &Topic));

        Topic.QWord0 = CLASS_NEWS;

        CHECK_RETURN(PostByte(Publisher.Queue,
                              static_cast<BYTE>(Item),
                              LMQ_PEER_NONE,
                              &Topic));
    }

    const ULONG Expected[PEERS]{ 2, 1, 4 };

    for (ULONG Index = 0; Index < PEERS; Index++)
    {
        ULONG Count{};

        //
        // Index is less than PEERS, the extent of Subscribers and Expected.
        //

#pragma warning(suppress: 26446 26482)
        CHECK_RETURN(Drain(&Subscribers[Index],
                           &Count));

        printf("Subscriber %lu received %lu of 4 messages.\n",
               Index,
               Count);

#pragma warning(suppress: 26446 26482)
        if (Count != Expected[Index])
        {
            CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }
    }

    CHECK_RETURN(Disconnect(&Publisher,
                            &Subscribers[0]));

    return S_OK;
}

int
main (
    VOID
    )

/*++

Routine Description:

    Runs the round-robin demo, then the broadcast demo.

Return Value:

    int

    Zero on success. The CHECK macro ends the process on a failure.

--*/

{
    printf("\nMultiPeerChannels 1.0 - LwMQ Round-Robin and Broadcast Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    CHECK(RoundRobin());
    CHECK(Broadcast());

    CHECK(LmqTerminate());

    return 0;
}
