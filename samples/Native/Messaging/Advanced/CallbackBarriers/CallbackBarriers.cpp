/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CallbackBarriers.cpp

Abstract:

    Signal, wait, callback, APC, work-item, and tagged barriers at a queue position.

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

constexpr UINT32 TOPIC_BEFORE{ 1 };
constexpr UINT32 TOPIC_AFTER{ 2 };
constexpr LONG_PTR CHECKPOINT_TAG{ 7 };

//
// Each callback barrier records the thread that ran it. The record and its
// event outlive the barrier: an APC or a work item can run after the channel
// released the barrier, so the application waits for the event before it
// leaves the scope.
//

struct BARRIER_RECORD
{
    LONG Runs;
    DWORD ThreadId;
    HANDLE Done;
};

VOID
REENTRANT_CALLBACK
RecordBarrier (
    _In_ ULONG_PTR Context
    ) noexcept

/*++

Routine Description:

    Records the thread and invocation count and signals the callback event.

Arguments:

    Context - Supplies the address of the barrier record encoded as an
              integer.

--*/

{
    const auto Record{ reinterpret_cast<BARRIER_RECORD*>(Context) };

    Record->ThreadId = GetCurrentThreadId();

    InterlockedIncrement(&Record->Runs);

#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
    LOG_IF_NTSTATUS_FAILED(NtSetEvent(Record->Done,
                                      nullptr));
}

HRESULT
RecordCreate (
    _Out_ BARRIER_RECORD* Record
    ) noexcept

/*++

Routine Description:

    Initializes the barrier callback record and creates its event.

Arguments:

    Record - Receives the sample record.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Record = {};

    RETURN_IF_FAILED(SampleCreateEvent(&Record->Done));

    return S_OK;
}

HRESULT
RecordClose (
    _Inout_ BARRIER_RECORD* Record
    ) noexcept

/*++

Routine Description:

    Closes the event held by a barrier callback record.

Arguments:

    Record - Supplies and receives the sample record.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(SampleClose(Record->Done));

    *Record = {};

    return S_OK;
}

HRESULT
WaitForBarrier (
    _In_ HANDLE Event
    ) noexcept

/*++

Routine Description:

    Waits for the barrier event with a bounded timeout.

Arguments:

    Event - Supplies the event handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // Fixed five-second observation timeout in native 100-nanosecond units.
    //

    LARGE_INTEGER Timeout{ .QuadPart = -50'000'000 };
    const NTSTATUS Status{ NtWaitForSingleObject(Event,
                                                 FALSE,
                                                 &Timeout) };

    RETURN_IF_NTSTATUS_FAILED(Status);

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                     Status == static_cast<NTSTATUS>(STATUS_TIMEOUT),
                     "The barrier did not complete within five seconds.");

    return S_OK;
}

HRESULT
PostBarrier (
    _In_ LMQ_SENDQUEUE Queue,
    _Inout_ PLMQ_MESSAGEBARRIER Barrier,
    _In_ LONG_PTR Tag
    ) noexcept

/*++

Routine Description:

    Posts a barrier with an optional tag and destroys it if the post fails.

Arguments:

    Queue   - Supplies the send queue handle.

    Barrier - Supplies the barrier and receives the cleared handle when
              ownership is consumed.

    Tag     - Supplies the optional queue tag, with zero for an untagged
              entry.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    const HRESULT hr{ Tag == 0 ? LmqPostMessageBarrier(Queue,
                                                       Barrier,
                                                       0)
                      : LmqPostMessageBarrierWithTag(Queue,
                                                     Barrier,
                                                     Tag,
                                                     0) };

    if (FAILED(hr))
    {
        //
        // A failed post leaves the barrier with the caller.
        //

#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessageBarrier(Barrier));
        RETURN_HR(hr);
    }

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     *Barrier != nullptr,
                     "A successful post must clear the barrier handle.");

    return S_OK;
}

HRESULT
PostRange (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT32 Topic,
    _In_ UINT32 First,
    _In_ UINT32 Last
    ) noexcept

/*++

Routine Description:

    Posts the inclusive range of revisions for one topic.

Arguments:

    Queue - Supplies the send queue handle.

    Topic - Supplies the message topic.

    First - Supplies the first revision in the range.

    Last  - Supplies the last revision in the range.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (UINT32 Revision = First; Revision <= Last; Revision++)
    {
        RETURN_IF_FAILED(QueueSamplePost(Queue,
                                         Topic,
                                         Revision));
    }

    return S_OK;
}

HRESULT
ReceiveExpected (
    _In_ const QUEUE_SAMPLE* Sample,
    _In_ UINT32 Topic,
    _In_ UINT32 Revision
    ) noexcept

/*++

Routine Description:

    Receives one topic revision and verifies its fields.

Arguments:

    Sample   - Supplies the sample state.

    Topic    - Supplies the message topic.

    Revision - Supplies the revision number for the topic.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE_VALUE Value{};

    RETURN_IF_FAILED(QueueSampleReceive(Sample,
                                        &Value));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Value.Topic != Topic) || (Value.Revision != Revision),
                     "A message arrived out of order.");

    return S_OK;
}

HRESULT
ReceiveRange (
    _In_ const QUEUE_SAMPLE* Sample,
    _In_ UINT32 Topic,
    _In_ UINT32 First,
    _In_ UINT32 Last
    ) noexcept

/*++

Routine Description:

    Receives and verifies the inclusive range of revisions for one topic.

Arguments:

    Sample - Supplies the sample state.

    Topic  - Supplies the message topic.

    First  - Supplies the first revision in the range.

    Last   - Supplies the last revision in the range.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (UINT32 Revision = First; Revision <= Last; Revision++)
    {
        RETURN_IF_FAILED(ReceiveExpected(Sample,
                                         Topic,
                                         Revision));
    }

    return S_OK;
}

HRESULT
OpenScenario (
    _Out_ QUEUE_SAMPLE* Sample,
    _In_ LMQ_SENDQUEUETYPE Type,
    _Outptr_result_nullonfailure_ PLMQ_SENDQUEUE Queue
    ) noexcept

/*++

Routine Description:

    Creates the configured send queue and pauses transmission before the
    test.

Arguments:

    Sample - Receives the sample state.

    Type   - Supplies the send queue policy for the barrier test.

    Queue  - Receives the send queue handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Queue = nullptr;

    LMQ_SENDQUEUE Created{};

    RETURN_IF_FAILED(QueueSampleCreate(Sample,
                                       L"inproc://CallbackBarriers-v1"));

    RETURN_IF_FAILED(LmqAddSendQueue(Sample->Sender,
                                     Type,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Created));

    //
    // The channel pauses at the gate: every entry is queued before any is processed.
    //

    RETURN_IF_FAILED(QueueSampleOpenAndPause(Sample));

    *Queue = Created;

    return S_OK;
}

HRESULT
RunSignalBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies that the signal barrier sets the event at the expected point in
    the send queue.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    HANDLE Signaled{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                  &Queue));

    RETURN_IF_FAILED(SampleCreateEvent(&Signaled));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_BEFORE,
                               1,
                               3));

    RETURN_IF_FAILED(LmqCreateMessageBarrier(LMQ_MESSAGEBARRIER_SIGNALBARRIER,
                                             Signaled,
                                             nullptr,
                                             0,
                                             &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 0));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_AFTER,
                               4,
                               6));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    //
    // The channel sets the event when it has processed messages 1-3 from
    // this queue. It does not wait for the application before it continues
    // with messages 4-6. The signal is not a delivery confirmation.
    //

    RETURN_IF_FAILED(WaitForBarrier(Signaled));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  3));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_AFTER,
                                  4,
                                  6));

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));
    RETURN_IF_FAILED(SampleClose(Signaled));

    printf("Signal barrier:    the event was set after 1-3; 4-6 followed without waiting for the application.\n");

    return S_OK;
}

HRESULT
RunWaitBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies that a wait barrier holds later messages until its event is
    signaled.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    HANDLE Approval{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                  &Queue));

    RETURN_IF_FAILED(SampleCreateEvent(&Approval));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_BEFORE,
                               1,
                               3));

    //
    // A wait barrier holds every send queue of the channel until its handle
    // is signaled or its timeout expires. The timeout is a fallback: it
    // resumes sending without application approval.
    //

    RETURN_IF_FAILED(LmqCreateMessageBarrier(LMQ_MESSAGEBARRIER_WAITBARRIER,
                                             nullptr,
                                             Approval,
                                             30'000,
                                             &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 0));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_AFTER,
                               4,
                               6));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  3));

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));

    RETURN_IF_NTSTATUS_FAILED(NtSetEvent(Approval,
                                         nullptr));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_AFTER,
                                  4,
                                  6));

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));
    RETURN_IF_FAILED(SampleClose(Approval));

    printf("Wait barrier:      1-3 were sent; 4-6 were held until the approval event was set.\n");

    return S_OK;
}

HRESULT
RunCallbackBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies callback execution and the delivery order across the barrier.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    BARRIER_RECORD Record{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                  &Queue));

    RETURN_IF_FAILED(RecordCreate(&Record));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_BEFORE,
                               1,
                               3));

    RETURN_IF_FAILED(LmqCreateCallbackMessageBarrier(RecordBarrier,
                                                     reinterpret_cast<ULONG_PTR>(&Record),
                                                     &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 0));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_AFTER,
                               4,
                               6));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  3));

    //
    // The callback runs on the channel's sending thread, and sending resumes
    // when it returns. Messages 4-6 therefore always arrive after it ran.
    // Keep such a callback short, and never wait in it for this channel.
    //

    for (UINT32 Revision = 4; Revision <= 6; Revision++)
    {
        RETURN_IF_FAILED(ReceiveExpected(&Sample,
                                         TOPIC_AFTER,
                                         Revision));

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         ReadAcquire(&Record.Runs) != 1,
                         "A message after the callback barrier arrived before the callback returned.");
    }

    RETURN_IF_FAILED(WaitForBarrier(Record.Done));
    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));

    const DWORD Thread{ Record.ThreadId };

    RETURN_IF_FAILED(RecordClose(&Record));

    printf("Callback barrier:  ran on channel thread %lu after 1-3; 4-6 were sent after it returned.\n",
           Thread);

    return S_OK;
}

HRESULT
RunApcBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies that the APC barrier runs on the designated thread.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    BARRIER_RECORD Record{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                  &Queue));

    RETURN_IF_FAILED(RecordCreate(&Record));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_BEFORE,
                               1,
                               3));

    //
    // A null thread handle selects the thread that creates the barrier: this
    // thread. The channel queues the APC when it reaches the barrier, then
    // continues with messages 4-6.
    //

    RETURN_IF_FAILED(LmqCreateApcMessageBarrier(nullptr,
                                                RecordBarrier,
                                                reinterpret_cast<ULONG_PTR>(&Record),
                                                QUEUE_USER_APC_FLAGS_NONE,
                                                &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 0));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_AFTER,
                               4,
                               6));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  3));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_AFTER,
                                  4,
                                  6));

    //
    // A regular APC runs only when its thread is in an alertable wait. The
    // receive calls above did not enter one, so the APC is still pending.
    // STATUS_USER_APC reports that the APC ran and ended this wait.
    //

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     ReadAcquire(&Record.Runs) != 0,
                     "The APC ran before an alertable wait.");

    LARGE_INTEGER Timeout{ .QuadPart = -50'000'000 };
    const NTSTATUS Status{ NtWaitForSingleObject(Record.Done,
                                                 TRUE,
                                                 &Timeout) };

    RETURN_IF_NTSTATUS_FAILED(Status);

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Status != static_cast<NTSTATUS>(STATUS_USER_APC),
                     "The alertable wait did not deliver the APC.");

    RETURN_IF_FAILED(WaitForBarrier(Record.Done));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (ReadAcquire(&Record.Runs) != 1) || (Record.ThreadId != GetCurrentThreadId()),
                     "The APC did not run once on this thread.");

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));

    const DWORD Thread{ Record.ThreadId };

    RETURN_IF_FAILED(RecordClose(&Record));

    printf("APC barrier:       queued to thread %lu after 1-3; 4-6 did not wait; it ran in the alertable wait.\n",
           Thread);

    return S_OK;
}

HRESULT
RunWorkItemBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies that the work-item barrier runs its callback.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    BARRIER_RECORD Record{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                  &Queue));

    RETURN_IF_FAILED(RecordCreate(&Record));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_BEFORE,
                               1,
                               3));

    RETURN_IF_FAILED(LmqCreateUserWorkItemMessageBarrier(RecordBarrier,
                                                         reinterpret_cast<ULONG_PTR>(&Record),
                                                         WT_EXECUTEDEFAULT,
                                                         &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 0));

    RETURN_IF_FAILED(PostRange(Queue,
                               TOPIC_AFTER,
                               4,
                               6));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  3));

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_AFTER,
                                  4,
                                  6));

    //
    // The work item runs on a thread pool thread at its own pace, and work
    // items can overlap. The record must stay valid until it has run.
    //

    RETURN_IF_FAILED(WaitForBarrier(Record.Done));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (ReadAcquire(&Record.Runs) != 1) || (Record.ThreadId == GetCurrentThreadId()),
                     "The work item did not run once on a thread pool thread.");

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));

    const DWORD Thread{ Record.ThreadId };

    RETURN_IF_FAILED(RecordClose(&Record));

    printf("Work-item barrier: ran on pool thread %lu; 4-6 did not wait for it.\n",
           Thread);

    return S_OK;
}

HRESULT
RunTaggedBarrier (
    VOID
) noexcept

/*++

Routine Description:

    Verifies the interaction between a tagged barrier and tagged messages.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Queue{};
    BARRIER_RECORD Replaced{};
    HANDLE Approval{};
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(OpenScenario(&Sample,
                                  LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED_TAGGED,
                                  &Queue));

    RETURN_IF_FAILED(RecordCreate(&Replaced));
    RETURN_IF_FAILED(SampleCreateEvent(&Approval));

    //
    // On a tagged queue, a barrier with a pending tag replaces the pending
    // entry with that tag and takes the tail position. The tag selects the
    // entry, not the barrier type: here a wait barrier replaces a callback
    // barrier. The replaced barrier never runs. Untagged messages are never
    // replaced.
    //

    RETURN_IF_FAILED(QueueSamplePost(Queue,
                                     TOPIC_BEFORE,
                                     1));

    RETURN_IF_FAILED(LmqCreateCallbackMessageBarrier(RecordBarrier,
                                                     reinterpret_cast<ULONG_PTR>(&Replaced),
                                                     &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 CHECKPOINT_TAG));

    RETURN_IF_FAILED(QueueSamplePost(Queue,
                                     TOPIC_BEFORE,
                                     2));

    RETURN_IF_FAILED(LmqCreateMessageBarrier(LMQ_MESSAGEBARRIER_WAITBARRIER,
                                             nullptr,
                                             Approval,
                                             30'000,
                                             &Barrier));

    RETURN_IF_FAILED(PostBarrier(Queue,
                                 &Barrier,
                                 CHECKPOINT_TAG));

    RETURN_IF_FAILED(QueueSamplePost(Queue,
                                     TOPIC_AFTER,
                                     3));

    RETURN_IF_FAILED(QueueSampleResume(&Sample));

    //
    // The wait barrier holds message 3 from the tail position, after message
    // 2. A barrier that kept the position of the replaced entry would hold
    // message 2 too.
    //

    RETURN_IF_FAILED(ReceiveRange(&Sample,
                                  TOPIC_BEFORE,
                                  1,
                                  2));

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     ReadAcquire(&Replaced.Runs) != 0,
                     "The replaced barrier ran.");

    RETURN_IF_NTSTATUS_FAILED(NtSetEvent(Approval,
                                         nullptr));

    RETURN_IF_FAILED(ReceiveExpected(&Sample,
                                     TOPIC_AFTER,
                                     3));

    RETURN_IF_FAILED(QueueSampleExpectEmpty(&Sample));
    RETURN_IF_FAILED(QueueSampleClose(&Sample));
    RETURN_IF_FAILED(RecordClose(&Replaced));
    RETURN_IF_FAILED(SampleClose(Approval));

    printf("Tagged barrier:    the wait barrier with the same tag replaced the callback barrier; it held 3 after 1-2.\n");

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nCallbackBarriers 1.0 - LwMQ Callback and Tagged Barrier Demo.\n\n");

    if (Count > 1)
    {
        const BOOL Help{ (Count == 2) &&
                         ((CompareStringOrdinal(Arguments[1],
                                                -1,
                                                L"-help",
                                                -1,
                                                TRUE) == CSTR_EQUAL) ||
                          (CompareStringOrdinal(Arguments[1],
                                                -1,
                                                L"-?",
                                                -1,
                                                TRUE) == CSTR_EQUAL)) };

        printf("Usage: CallbackBarriers [-help]\n\n"
               "The sample has no other options. It runs both endpoints in one process\n"
               "over inproc:// and needs no elevation or network configuration.\n");

        return Help ? 0 : 1;
    }

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    printf("Main thread %lu. Each run pauses the channel, queues messages around one barrier, then releases it.\n\n",
           GetCurrentThreadId());

    CHECK(RunSignalBarrier());
    CHECK(RunWaitBarrier());
    CHECK(RunCallbackBarrier());
    CHECK(RunApcBarrier());
    CHECK(RunWorkItemBarrier());
    CHECK(RunTaggedBarrier());
    CHECK(LmqTerminate());

    printf("\nEvery barrier ran at its queue position, after the entries posted before it.\n"
           "Wait and callback barriers hold the entries after them; signal, APC, and work-item barriers do not.\n");

    return 0;
}
