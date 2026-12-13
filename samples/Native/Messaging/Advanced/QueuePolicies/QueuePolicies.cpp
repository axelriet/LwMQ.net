/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    QueuePolicies.cpp

Abstract:

    Bounded blocking, discard policies, tagged replacement, and ownership.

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

HRESULT
RunPolicy (
    _In_ PCSTR Name,
    _In_ LMQ_SENDQUEUETYPE Type,
    _In_ BOOL Blocking,
    _In_ BOOL Tagged,
    _In_ UINT32 FirstExpected,
    _In_ UINT32 SecondExpected
    ) noexcept

/*++

Routine Description:

    Fills a paused send queue and verifies delivery under the selected queue
    policy.

Arguments:

    Name           - Supplies the name used by the sample.

    Type           - Supplies the send queue policy to exercise.

    Blocking       - Specifies whether the queue can block on a full
                     submission.

    Tagged         - Specifies whether to exercise tagged posts.

    FirstExpected  - Supplies the first expected revision.

    SecondExpected - Supplies the second expected revision.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};

    RETURN_IF_FAILED(QueueSampleCreate(&Sample,
                                       L"inproc://QueuePolicies-v1"));

    RETURN_IF_FAILED(LmqAddSendQueue(Sample.Sender,
                                     Type,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     2,
                                     &Queue));

    RETURN_IF_FAILED(QueueSampleOpenAndPause(&Sample));

    RETURN_IF_FAILED(QueueSamplePost(Queue,
                                     1,
                                     1,
                                     Tagged ? 1 : 0));

    RETURN_IF_FAILED(QueueSamplePost(Queue,
                                     2,
                                     2,
                                     Tagged ? 2 : 0));

    if (Blocking != FALSE)
    {
        LMQ_MESSAGE Message{};

        RETURN_IF_FAILED(QueueSampleMakeMessage(3,
                                                3,
                                                &Message));

        //
        // A full blocking tagged queue replaces a pending entry of the same
        // tag. A tag that is not pending waits for room and times out. A
        // failed post retains ownership; destroy the sealed message.
        //

        const HRESULT hr{ Tagged ? LmqPostMessageWithTag(Queue,
                                                         &Message,
                                                         3,
                                                         0)
                          : LmqPostMessage(Queue,
                                           &Message,
                                           0) };

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         (hr != HRESULT_FROM_WIN32(WAIT_TIMEOUT)) || (Message == nullptr),
                         "Expected a queue timeout with caller ownership retained.");

        RETURN_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
    }
    else
    {
        RETURN_IF_FAILED(QueueSamplePost(Queue,
                                         3,
                                         3,
                                         Tagged ? 3 : 0));
    }

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    QUEUE_SAMPLE_VALUE First{};
    QUEUE_SAMPLE_VALUE Second{};

    RETURN_IF_FAILED(QueueSampleReceive(&Sample,
                                        &First));

    RETURN_IF_FAILED(QueueSampleReceive(&Sample,
                                        &Second));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (First.Revision != FirstExpected) || (Second.Revision != SecondExpected),
                     "The queue policy produced unexpected values.");

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));

    printf("%-27s kept %u, %u. Verified.\n",
           Name,
           First.Revision,
           Second.Revision);

    return S_OK;
}

int
main (
    VOID
)
{
    printf("\nQueuePolicies 1.0 - LwMQ Queue Capacity and Overflow Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    CHECK(RunPolicy("Single producer / blocking",
                    LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                    TRUE,
                    FALSE,
                    1,
                    2));

    CHECK(RunPolicy("Multiple producers / block",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED,
                    TRUE,
                    FALSE,
                    1,
                    2));

    CHECK(RunPolicy("Tagged / blocking",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED_TAGGED,
                    TRUE,
                    TRUE,
                    1,
                    2));

    CHECK(RunPolicy("Discard oldest",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_DISCARD_OLDEST,
                    FALSE,
                    FALSE,
                    2,
                    3));

    CHECK(RunPolicy("Discard newest",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_DISCARD_NEWEST,
                    FALSE,
                    FALSE,
                    1,
                    2));

    CHECK(RunPolicy("Tagged / discard oldest",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_OLDEST,
                    FALSE,
                    TRUE,
                    2,
                    3));

    CHECK(RunPolicy("Tagged / discard newest",
                    LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_NEWEST,
                    FALSE,
                    TRUE,
                    1,
                    2));

    CHECK(LmqTerminate());

    printf("\nAll seven queue policies verified. TaggedTopics demonstrates replacement.\n");

    return 0;
}
