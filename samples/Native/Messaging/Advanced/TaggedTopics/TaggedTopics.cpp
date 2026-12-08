/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    TaggedTopics.cpp

Abstract:

    Last pending value per topic, separate wire identifiers, and untagged events.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    See docs/guide/samples.rst for environment variables and build steps.
    This in-process example needs no elevation or network configuration.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-queues.h>

int
main (
    VOID
)
{
    printf("\nTaggedTopics 1.0 - LwMQ Current-Value Topic Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};

    CHECK(QueueSampleCreate(&Sample,
                            L"inproc://TaggedTopics-v1"));

    CHECK(LmqAddSendQueue(Sample.Sender,
                          LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_NEWEST,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          4,
                          &Queue));

    CHECK(QueueSampleOpenAndPause(&Sample));

    //
    // The transport is paused so all four revisions remain pending.
    // Topics 1 and 2 are both frame data AND separate local queue tags.
    // Each update is absolute state; intermediate values may be replaced.
    //

    for (UINT32 Revision = 1; Revision <= 4; Revision++)
    {
        LMQ_MESSAGE First{};
        LMQ_MESSAGE Second{};

        CHECK(QueueSampleMakeMessage(1,
                                     Revision,
                                     &First));

        CHECK(QueueSampleMakeMessage(2,
                                     Revision,
                                     &Second));

        CHECK(LmqPostMessageWithTag(Queue,
                                    &First,
                                    1,
                                    0));

        CHECK(LmqPostMessageWithTag(Queue,
                                    &Second,
                                    2,
                                    0));
    }

    //
    // Tag zero means no replacement. Two event entries with the same
    // payload topic remain distinct. Capacity allows both topics and both
    // events; a discard policy is not a must-preserve event log.
    //

    CHECK(QueueSamplePost(Queue,
                          99,
                          1));

    CHECK(QueueSamplePost(Queue,
                          99,
                          2));

    //
    // Even at capacity, a matching tag can replace a pending entry here.
    //

    CHECK(QueueSamplePost(Queue,
                          1,
                          5,
                          1));

    CHECK(QueueSampleResume(&Sample));

    constexpr QUEUE_SAMPLE_VALUE Expected[]{ { 2, 4 }, { 99, 1 }, { 99, 2 }, { 1, 5 } };

    for (const auto& Item : Expected)
    {
        QUEUE_SAMPLE_VALUE Received{};

        CHECK(QueueSampleReceive(&Sample,
                                 &Received));

        CHECK(Received.Topic == Item.Topic && Received.Revision == Item.Revision ? S_OK : E_UNEXPECTED);

        printf("Topic %u, revision %u. Verified.\n",
               Received.Topic,
               Received.Revision);
    }

    CHECK(QueueSampleExpectEmpty(&Sample));
    CHECK(QueueSampleClose(&Sample));
    CHECK(LmqTerminate());

    printf("\nTwo current topic values and two distinct untagged events received.\n");
    printf("Queue tags stay local; the topic and revision travel in message frames.\n");

    return 0;
}
