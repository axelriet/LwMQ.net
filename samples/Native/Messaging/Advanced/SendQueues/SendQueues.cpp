/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    SendQueues.cpp

Abstract:

    Concurrent producers, separate input queues, and per-producer message order.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

VOID
Produce (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT64 Producer
    ) noexcept

/*++

Routine Description:

    Creates and posts the numbered messages assigned to one producer.

Arguments:

    Queue    - Supplies the send queue handle.

    Producer - Supplies the producer identifier.

--*/

{
    for (UINT64 Sequence = 0; Sequence < 100; Sequence++)
    {
        const UINT64 Value{ (Producer << 32) | Sequence };
        LMQ_MESSAGE Message{};

        CHECK(LmqCreateMessage(1,
                               &Message));

        CHECK(LmqAppendFrame(Message,
                             &Value,
                             sizeof(Value),
                             LMQ_TIMESTAMP_NONE));

        CHECK(LmqPostMessage(Queue,
                             &Message,
                             0));
    }
}

struct PRODUCER_CONTEXT
{
    LMQ_SENDQUEUE Queue;
    UINT64 Producer;
};

NTSTATUS
NTAPI
ProducerThread (
    _In_ PVOID Parameter
    ) noexcept

/*++

Routine Description:

    Runs one producer on the send queue in its thread context.

Arguments:

    Parameter - Supplies the context passed to the thread.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    const auto Context{ static_cast<const PRODUCER_CONTEXT*>(Parameter) };

    Produce(Context->Queue,
            Context->Producer);

    return 0;
}

int
main (
    VOID
)
{
    printf("\nSendQueues 1.0 - LwMQ Concurrent Send Queues Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Sender{};
    LMQ_CHANNEL Receiver{};
    LMQ_SENDQUEUE SharedQueue{};
    LMQ_SENDQUEUE PrivateQueue{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Sender));

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Receiver));

    CHECK(LmqAddTransport(Sender,
                          L"inproc://SendQueues-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_SEND,
                          nullptr));

    CHECK(LmqAddTransport(Receiver,
                          L"inproc://SendQueues-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                          nullptr));

    CHECK(LmqAddSendQueue(Sender,
                          LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &SharedQueue));

    CHECK(LmqAddSendQueue(Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &PrivateQueue));

    CHECK(LmqOpenChannel(Receiver,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    CHECK(LmqOpenChannel(Sender,
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    //
    // Two threads share the multiproducer queue. The main thread owns the
    // single-producer queue. The scheduler services both input queues.
    //

    PRODUCER_CONTEXT Contexts[]{ { SharedQueue, 1 }, { SharedQueue, 2 } };
    HANDLE Threads[2]{};

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[0],
                             &Threads[0]));

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[1],
                             &Threads[1]));

    Produce(PrivateQueue,
            0);

    UINT64 Next[3]{};

    for (int Index = 0; Index < 300; Index++)
    {
        LMQ_MESSAGE Message{};
        PCVOID Data{};
        UINT64 Size{};
        UINT64 Value{};

        CHECK(LmqReceiveMessage(Receiver,
                                5'000,
                                nullptr,
                                nullptr,
                                &Message));

        CHECK(LmqGetFrameData(Message,
                              0,
                              &Data,
                              &Size,
                              nullptr,
                              nullptr));

        if (Size != sizeof(Value))
        {
            PRINT_HR(E_UNEXPECTED);

            return 1;
        }

        _Analysis_assume_(Data != nullptr);

        memcpy(&Value,
               Data,
               sizeof(Value));

        const UINT64 Producer{ Value >> 32 };
        const UINT64 Sequence{ Value & 0xFFFFFFFF };

        if ((Producer >= ARRAYSIZE(Next)) || (Sequence != (*(&Next[0] + Producer))++))
        {
            PRINT_HR(E_UNEXPECTED);

            return 1;
        }

        CHECK(LmqDisposeReceivedMessage(&Message));
    }

    CHECK(SampleWaitAll(&Threads[0],
                        ARRAYSIZE(Threads)));

    //
    // The successful creates returned both handles; the wait only borrows them.
    //

    _Analysis_assume_(Threads[0] != nullptr);
    _Analysis_assume_(Threads[1] != nullptr);

    CHECK(SampleClose(Threads[0]));
    CHECK(SampleClose(Threads[1]));

    printf("Received 300 messages from 3 producers, in order for each producer.\n");

    CHECK(LmqCloseChannel(Sender,
                          5'000));

    CHECK(LmqCloseChannel(Receiver,
                          0));

    CHECK(LmqDestroyChannel(&Sender));
    CHECK(LmqDestroyChannel(&Receiver));
    CHECK(LmqTerminate());

    return 0;
}
