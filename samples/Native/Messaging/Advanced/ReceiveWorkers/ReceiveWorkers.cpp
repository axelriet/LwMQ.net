/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    ReceiveWorkers.cpp

Abstract:

    Two consumers share one receive queue. Each task is checked once.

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

constexpr UINT32 TASK_COUNT{ 64 };

struct WORKER_CONTEXT
{
    LMQ_CHANNEL Receiver;

    _Field_size_(TASK_COUNT) LONG* Seen;

    UINT32 Completed;
    HRESULT Result;
};

HRESULT
PostTask (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT32 Task
    ) noexcept

/*++

Routine Description:

    Posts a task number to the shared receiver.

Arguments:

    Queue - Supplies the send queue handle.

    Task  - Supplies the task number.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(LmqCreateMessage(1,
                                      &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &Task,
                               sizeof(Task),
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(Queue,
                            &Message,
                            5'000);
    }

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    return S_OK;
}

HRESULT
ReceiveTasks (
    _Inout_ WORKER_CONTEXT* Context
    ) noexcept

/*++

Routine Description:

    Consumes tasks on one worker and records the results in its context.

Arguments:

    Context - Supplies and receives the context supplied by the caller.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (;;)
    {
        LMQ_MESSAGE Message{};
        USHORT Frames{};

        RETURN_IF_FAILED(LmqReceiveMessage(Context->Receiver,
                                           5'000,
                                           &Frames,
                                           nullptr,
                                           &Message));

        PCVOID Data{};

        UINT64 Size{};
        UINT32 Task{};
        HRESULT hr{ LmqGetFrameData(Message,
                                    0,
                                    &Data,
                                    &Size,
                                    nullptr,
                                    nullptr) };

        if (SUCCEEDED(hr))
        {
            if ((Frames != 1) || (Data == nullptr) || (Size != sizeof(Task)))
            {
                hr = E_UNEXPECTED;
            }
            else
            {
                RtlCopyMemory(&Task,
                              Data,
                              sizeof(Task));
            }
        }

        const HRESULT DisposeResult{ LmqDisposeReceivedMessage(&Message) };

        if (FAILED(hr))
        {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
            LOG_IF_FAILED(DisposeResult);
            RETURN_HR(hr);
        }

        RETURN_IF_FAILED(DisposeResult);

        //
        // The application reserves this task ID as a worker stop marker.
        //

        if (Task == TASK_COUNT)
        {
            return S_OK;
        }

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         Task >= TASK_COUNT,
                         "Unexpected task ID.");

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         InterlockedIncrement(Context->Seen + Task) != 1,
                         "A task was received more than once.");

        Context->Completed++;
    }
}

NTSTATUS
NTAPI
WorkerThread (
    _In_ PVOID Parameter
    ) noexcept

/*++

Routine Description:

    Runs the receive loop for one worker.

Arguments:

    Parameter - Supplies the context passed to the thread.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    const auto Context{ static_cast<WORKER_CONTEXT*>(Parameter) };

    Context->Result = ReceiveTasks(Context);

#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
    LOG_IF_FAILED(Context->Result);

    return 0;
}

int
main (
    VOID
)
{
    printf("\nReceiveWorkers 1.0 - LwMQ Shared Receive Queue Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Sender{};
    LMQ_CHANNEL Receiver{};
    LMQ_SENDQUEUE Queue{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Sender));

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Receiver));

    CHECK(LmqAddTransport(Sender,
                          L"inproc://ReceiveWorkers-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_SEND,
                          nullptr));

    CHECK(LmqAddTransport(Receiver,
                          L"inproc://ReceiveWorkers-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                          nullptr));

    CHECK(LmqAddSendQueue(Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          16,
                          &Queue));

    CHECK(LmqOpenChannel(Receiver,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    CHECK(LmqOpenChannel(Sender,
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    LONG Seen[TASK_COUNT]{};

    WORKER_CONTEXT Contexts[]{ { Receiver, &Seen[0], 0, E_PENDING }, { Receiver, &Seen[0], 0, E_PENDING } };
    HANDLE Threads[2]{};

    CHECK(SampleCreateThread(WorkerThread,
                             &Contexts[0],
                             &Threads[0]));

    CHECK(SampleCreateThread(WorkerThread,
                             &Contexts[1],
                             &Threads[1]));

    for (UINT32 Task = 0; Task < TASK_COUNT; Task++)
    {
        CHECK(PostTask(Queue,
                       Task));
    }

    //
    // Stop markers follow all work in the same send queue. Each worker
    // exits after its first stop marker, leaving the other for its peer.
    // Joining both threads waits for any earlier in-flight task to finish.
    //

    CHECK(PostTask(Queue,
                   TASK_COUNT));

    CHECK(PostTask(Queue,
                   TASK_COUNT));

    CHECK(SampleWaitAll(&Threads[0],
                        ARRAYSIZE(Threads)));

    _Analysis_assume_(Threads[0] != nullptr);
    _Analysis_assume_(Threads[1] != nullptr);

    CHECK(SampleClose(Threads[0]));
    CHECK(SampleClose(Threads[1]));
    CHECK(Contexts[0].Result);
    CHECK(Contexts[1].Result);

    for (const LONG Count : Seen)
    {
        CHECK(Count == 1 ? S_OK : E_UNEXPECTED);
    }

    printf("Worker A: %u tasks. Worker B: %u tasks.\n",
           Contexts[0].Completed,
           Contexts[1].Completed);

    printf("All 64 tasks were consumed once in this run. The split can vary.\n");

    CHECK(LmqCloseChannel(Sender,
                          5'000));

    CHECK(LmqCloseChannel(Receiver,
                          0));

    CHECK(LmqDestroyChannel(&Sender));
    CHECK(LmqDestroyChannel(&Receiver));
    CHECK(LmqTerminate());

    return 0;
}
