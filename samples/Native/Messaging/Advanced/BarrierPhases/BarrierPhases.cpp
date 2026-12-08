/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    BarrierPhases.cpp

Abstract:

    A local phase gate pauses two send queues until application approval.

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
    printf("\nBarrierPhases 1.0 - LwMQ Local Phase Coordination Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Commands{};
    LMQ_SENDQUEUE Background{};

    CHECK(QueueSampleCreate(&Sample,
                            L"inproc://BarrierPhases-v1"));

    CHECK(LmqAddSendQueue(Sample.Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_ABOVE_NORMAL,
                          4,
                          &Commands));

    CHECK(LmqAddSendQueue(Sample.Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_BELOW_NORMAL,
                          4,
                          &Background));

    CHECK(QueueSampleOpenAndPause(&Sample));

    printf("Local phase gate reached. Sending is paused for the channel.\n");

    //
    // This is local approval, not a remote completion acknowledgment.
    // Dependent commands are not posted before approval: the barrier's
    // timeout would otherwise let them proceed without approval.
    // A real controller can use a separate control/reply channel here.
    //

    const BOOL Approved{ TRUE };

    CHECK(Approved != FALSE ? S_OK : E_ACCESSDENIED);

    CHECK(QueueSamplePost(Commands,
                          1,
                          1));

    CHECK(QueueSamplePost(Background,
                          2,
                          1));

    CHECK(QueueSampleExpectEmpty(&Sample));

    printf("Approved work is queued. Neither queue has sent through the gate.\n");

    CHECK(QueueSampleResume(&Sample));

    BOOL CommandSeen{ FALSE };
    BOOL BackgroundSeen{ FALSE };

    for (int Index = 0; Index < 2; Index++)
    {
        QUEUE_SAMPLE_VALUE Value{};

        CHECK(QueueSampleReceive(&Sample,
                                 &Value));

        CHECK(Value.Revision == 1 ? S_OK : E_UNEXPECTED);

        if (Value.Topic == 1 && CommandSeen == FALSE)
        {
            CommandSeen = TRUE;
        }
        else if (Value.Topic == 2 && BackgroundSeen == FALSE)
        {
            BackgroundSeen = TRUE;
        }
        else
        {
            CHECK(E_UNEXPECTED);
        }
    }

    CHECK(CommandSeen && BackgroundSeen ? S_OK : E_UNEXPECTED);
    CHECK(QueueSampleExpectEmpty(&Sample));
    CHECK(QueueSampleClose(&Sample));
    CHECK(LmqTerminate());

    //
    // Priorities are service preferences, not a total order across queues.
    //

    printf("\nBoth queues resumed; both approved messages received and verified.\n");

    return 0;
}
