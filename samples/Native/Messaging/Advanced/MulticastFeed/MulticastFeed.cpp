/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    MulticastFeed.cpp

Abstract:

    One publisher sends one MUDP multicast feed. Three subscribers join the
    group and select messages by topic: one exact topic, one topic class, and
    every message. Each message has a 16-byte topic that the subscriber channel
    matches before it allocates the message.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    See docs/guide/samples.rst for environment variables and build steps.
    The sample needs a multicast-capable network interface and a firewall
    rule that permits UDP port 5602 for incoming traffic. It needs no
    elevation. Start the subscribers before the publisher: a late joiner
    receives the live feed after it joins.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

//
// The Windows C helpers have no C++ exception paths. Their declarations do
// not express noexcept.
//

#pragma warning(disable: 26447)

constexpr PCWSTR MULTICAST_GROUP{ L"mudp://239.255.42.99:5602" };
constexpr UINT32 TRANSPORT_BUFFER_BYTES{ 1'400 };
constexpr UINT32 TRANSPORT_BUFFER_COUNT{ 16 };
constexpr UINT32 MESSAGES_PER_TOPIC{ 10 };
constexpr UINT32 PUBLISH_PACE_MS{ 5 };
constexpr UINT32 QUIET_TIMEOUT_MS{ 1'000 };
constexpr UINT32 JOIN_SETTLE_MS{ 500 };

//
// Topic classes and items of the feed. A class groups related items, as
// quotes and events. The publisher sends the three topics below.
//

constexpr UINT64 CLASS_QUOTES{ 1 };
constexpr UINT64 CLASS_EVENTS{ 2 };

enum class FILTER
{
    ExactTopic,
    TopicClass,
    Everything
};

struct SUBSCRIBER
{
    PCSTR Name;
    FILTER Filter;
    LMQ_CHANNEL Channel;
    UINT32 Expected;
    UINT32 Received;
};

static constexpr
LMQ_TOPIC
MakeTopic (
    _In_ UINT64 Class,
    _In_ UINT64 Item
    ) noexcept

/*++

Routine Description:

    Forms a topic from a class and an item.

Arguments:

    Class - Supplies the class identifier for the topic.

    Item  - Supplies the item identifier within the topic class.

Return Value:

    LMQ_TOPIC

    The topic containing the class and item identifiers.

--*/

{
    LMQ_TOPIC Topic{};

    Topic.QWord0 = Class;
    Topic.QWord1 = Item;

    return Topic;
}

static
bool
Matches (
    _In_ FILTER Filter,
    _In_ const LMQ_TOPIC& Topic
    ) noexcept

/*++

Routine Description:

    Checks whether a topic satisfies the subscriber's filter.

Arguments:

    Filter - Supplies the subscriber's topic selection.

    Topic  - Supplies the message topic.

Return Value:

    bool

    true if the topic matches the filter, or false otherwise.

--*/

{
    switch (Filter)
    {
    case FILTER::ExactTopic:
        return (Topic.QWord0 == CLASS_QUOTES) && (Topic.QWord1 == 1);

    case FILTER::TopicClass:
        return Topic.QWord0 == CLASS_QUOTES;

    default:
        return true;
    }
}

static
HRESULT
Pause (
    _In_ HANDLE Delay,
    _In_ UINT32 Milliseconds
    ) noexcept

/*++

Routine Description:

    Waits for the pacing interval using the sample's delay event.

Arguments:

    Delay        - Supplies the event used for the timed wait.

    Milliseconds - Supplies the delay in milliseconds.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    ULONGLONG Ticks{};

    RETURN_IF_FAILED(ULongLongMult(Milliseconds,
                                   10'000,
                                   &Ticks));

    LONGLONG SignedTicks{};

    RETURN_IF_FAILED(ULongLongToLongLong(Ticks,
                                         &SignedTicks));

    LARGE_INTEGER Timeout{};

    Timeout.QuadPart = -SignedTicks;

    RETURN_IF_NTSTATUS_FAILED(NtWaitForSingleObject(Delay,
                                                    FALSE,
                                                    &Timeout));

    return S_OK;
}

static
HRESULT
OpenSubscriber (
    _Inout_ SUBSCRIBER* Subscriber
    ) noexcept

/*++

Routine Description:

    Opens the receiving channel and installs the subscriber's topic filter.

    A subscriber channel receives from the group. Its subscriptions select
    the messages it delivers; the publisher sends every message to every
    peer.

Arguments:

    Subscriber - Supplies and receives the subscriber state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Subscriber->Channel));

    RETURN_IF_FAILED(LmqAddTransport(Subscriber->Channel,
                                     MULTICAST_GROUP,
                                     TRANSPORT_BUFFER_BYTES,
                                     0,
                                     TRANSPORT_BUFFER_COUNT,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    if (Subscriber->Filter == FILTER::ExactTopic)
    {
        const LMQ_TOPIC Topic{ MakeTopic(CLASS_QUOTES,
                                         1) };

        RETURN_IF_FAILED(LmqSubscribeTopic(Subscriber->Channel,
                                           &Topic,
                                           LMQ_TOPICMATCH_EXACT));
    }
    else if (Subscriber->Filter == FILTER::TopicClass)
    {
        const LMQ_TOPIC Topic{ MakeTopic(CLASS_QUOTES,
                                         0) };

        RETURN_IF_FAILED(LmqSubscribeTopic(Subscriber->Channel,
                                           &Topic,
                                           LMQ_TOPICMATCH_CLASS));
    }

    RETURN_IF_FAILED(LmqOpenChannel(Subscriber->Channel,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    return S_OK;
}

static
HRESULT
OpenPublisher (
    _Out_ LMQ_CHANNEL* Channel,
    _Out_ LMQ_SENDQUEUE* Queue
    ) noexcept

/*++

Routine Description:

    Opens the multicast sender and creates its send queue.

    The publisher has one send-only multicast transport. The network copies
    each packet to every receiver in the group.

Arguments:

    Channel - Receives the channel handle.

    Queue   - Receives the send queue handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Channel = nullptr;
    *Queue = nullptr;

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      Channel));

    RETURN_IF_FAILED(LmqAddTransport(*Channel,
                                     MULTICAST_GROUP,
                                     TRANSPORT_BUFFER_BYTES,
                                     TRANSPORT_BUFFER_COUNT,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(*Channel,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     Queue));

    RETURN_IF_FAILED(LmqOpenChannel(*Channel,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    return S_OK;
}

static
HRESULT
Publish (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ const LMQ_TOPIC& Topic,
    _In_ UINT32 Sequence
    ) noexcept

/*++

Routine Description:

    Posts a sequence number with its multicast topic.

Arguments:

    Queue    - Supplies the send queue handle.

    Topic    - Supplies the message topic.

    Sequence - Supplies the message sequence number.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(LmqCreateMessage(1,
                                      &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &Sequence,
                               sizeof(Sequence),
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        hr = LmqSetMessageTopic(Message,
                                &Topic);
    }

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(Queue,
                            &Message,
                            0);
    }

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    return S_OK;
}

static
HRESULT
CountMessages (
    _Inout_ SUBSCRIBER* Subscriber
    ) noexcept

/*++

Routine Description:

    Counts the received messages and verifies their topics against the
    subscription.

    Read until the feed is quiet. Every delivered message must match the
    subscriber's selection.

Arguments:

    Subscriber - Supplies and receives the subscriber state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (;;)
    {
        LMQ_MESSAGE Message{};

        const HRESULT hr{ LmqReceiveMessage(Subscriber->Channel,
                                            QUIET_TIMEOUT_MS,
                                            nullptr,
                                            nullptr,
                                            &Message) };

        if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
        {
            return S_OK;
        }

        RETURN_IF_FAILED(hr);

        LMQ_TOPIC Topic{};

        const HRESULT TopicResult{ LmqGetMessageTopic(Message,
                                                      &Topic) };

        const HRESULT Disposed{ LmqDisposeReceivedMessage(&Message) };

        RETURN_IF_FAILED(TopicResult);
        RETURN_IF_FAILED(Disposed);

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         (TopicResult != S_OK) || !Matches(Subscriber->Filter,
                                                           Topic),
                         "The %hs subscriber received a message outside its selection.",
                         Subscriber->Name);

        Subscriber->Received++;
    }
}

int
main (
    VOID
)
{
    printf("\nMulticastFeed 1.0 - LwMQ Multicast Pub/Sub Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    HANDLE Delay{};

    CHECK(SampleCreateEvent(&Delay));

    SUBSCRIBER Subscribers[]{
        { "Terminal (exact topic quotes/1)", FILTER::ExactTopic, nullptr, MESSAGES_PER_TOPIC, 0 },
        { "Analytics (class quotes)", FILTER::TopicClass, nullptr, MESSAGES_PER_TOPIC * 2, 0 },
        { "Audit (every message)", FILTER::Everything, nullptr, MESSAGES_PER_TOPIC * 3, 0 }
    };

    for (SUBSCRIBER& Subscriber : Subscribers)
    {
        CHECK(OpenSubscriber(&Subscriber));
    }

    LMQ_CHANNEL Publisher{};
    LMQ_SENDQUEUE Queue{};

    CHECK(OpenPublisher(&Publisher,
                        &Queue));

    CHECK(Pause(Delay,
                JOIN_SETTLE_MS));

    const LMQ_TOPIC Topics[]{
        MakeTopic(CLASS_QUOTES,
                  1),
        MakeTopic(CLASS_QUOTES,
                  2),
        MakeTopic(CLASS_EVENTS,
                  1)
    };

    printf("Publishing %u messages on each of three topics.\n",
           MESSAGES_PER_TOPIC);

    for (UINT32 Sequence = 1; Sequence <= MESSAGES_PER_TOPIC; Sequence++)
    {
        for (const LMQ_TOPIC& Topic : Topics)
        {
            CHECK(Publish(Queue,
                          Topic,
                          Sequence));

            CHECK(Pause(Delay,
                        PUBLISH_PACE_MS));
        }
    }

    CHECK(LmqFlushChannel(Publisher,
                          5'000));

    bool Complete{ true };

    for (SUBSCRIBER& Subscriber : Subscribers)
    {
        CHECK(CountMessages(&Subscriber));

        printf("%-34s received %2u of %2u.\n",
               Subscriber.Name,
               Subscriber.Received,
               Subscriber.Expected);

        Complete = Complete && (Subscriber.Received == Subscriber.Expected);
    }

    if (!Complete)
    {
        printf("\nA subscriber received fewer messages than published.\n"
               "MUDP leaves loss recovery to the application. Check that a multicast-capable\n"
               "interface is up and that the firewall permits incoming UDP on port 5602.\n");

        LOG_HR_MSG(E_UNEXPECTED,
                   "The multicast feed was incomplete. Check multicast support on the interface and the firewall rule for UDP port 5602.");

        return 1;
    }

    printf("\nEvery subscriber received exactly the messages that match its selection.\n"
           "The network copied each packet to the group. Selection happened in each subscriber.\n");

    CHECK(LmqCloseChannel(Publisher,
                          0));

    CHECK(LmqDestroyChannel(&Publisher));

    for (SUBSCRIBER& Subscriber : Subscribers)
    {
        CHECK(LmqCloseChannel(Subscriber.Channel,
                              0));

        CHECK(LmqDestroyChannel(&Subscriber.Channel));
    }

    CHECK(SampleClose(Delay));
    CHECK(LmqTerminate());

    return 0;
}
