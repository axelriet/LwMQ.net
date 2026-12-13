/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    AutoIncrementBarrier.cpp

Abstract:

    An auto-increment barrier adds one to a 64-bit counter at a position in a
    send queue. The sample counts batches handed to the local transport and
    waits on the address of the counter.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    See docs/guide/samples.rst for environment variables and build steps.
    This in-process example needs no elevation or network configuration.

Author:

    Axel Rietschin (11-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-queues.h>

extern "C"
{
    NTSYSAPI
    NTSTATUS
    NTAPI
    RtlWaitOnAddress (
        _In_reads_bytes_ (AddressSize) volatile VOID* Address,
        _In_reads_bytes_ (AddressSize) PVOID CompareAddress,
        _In_ SIZE_T AddressSize,
        _In_opt_ PLARGE_INTEGER Timeout
        );
}

struct FLAG_CASE
{
    UINT32 Flags;
    PCWSTR Name;
};

static const FLAG_CASE g_FlagCases[]
{
    { LMQ_AUTOINCREMENT_NONE, L"plain" },
    { LMQ_AUTOINCREMENT_WAKE_SINGLE, L"plain, wake single" },
    { LMQ_AUTOINCREMENT_WAKE_ALL, L"plain, wake all" },
    { LMQ_AUTOINCREMENT_INTERLOCKED, L"interlocked" },
    { LMQ_AUTOINCREMENT_INTERLOCKED | LMQ_AUTOINCREMENT_WAKE_SINGLE, L"interlocked, wake single" },
    { LMQ_AUTOINCREMENT_INTERLOCKED | LMQ_AUTOINCREMENT_WAKE_ALL, L"interlocked, wake all" }
};

//
// The progress counter that the barriers increment. Aligned on 8 bytes.
//

alignas(8) static UINT64 g_Progress{};

static
LONG64
ReadProgress (
    VOID
    ) noexcept

/*++

Routine Description:

    Reads the progress counter with acquire semantics.

Return Value:

    LONG64

    The value of the counter.

--*/

{
    return ReadAcquire64(reinterpret_cast<volatile LONG64*>(&g_Progress));
}

static
HRESULT
PostAutoIncrement (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT32 Flags
    ) noexcept

/*++

Routine Description:

    Creates an auto-increment barrier on the progress counter and posts it to
    a send queue. Destroys the barrier when the post fails. The counter stays
    valid until the channel executes the barrier.

Arguments:

    Queue - Supplies the send queue handle.

    Flags - Supplies the LMQ_AUTOINCREMENT_FLAGS.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGEBARRIER Barrier{};

    RETURN_IF_FAILED(LmqCreateAutoIncrementMessageBarrier(&g_Progress,
                                                          Flags,
                                                          &Barrier));

    const HRESULT hr{ LmqPostMessageBarrier(Queue,
                                            &Barrier,
                                            0) };

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessageBarrier(&Barrier));
        RETURN_HR(hr);
    }

    return S_OK;
}

static
HRESULT
WaitForProgress (
    _In_ LONG64 Target,
    _In_ BOOL BarrierWakes
    ) noexcept

/*++

Routine Description:

    Waits until the progress counter reaches a value. The wait is on the address of the
    counter: RtlWaitOnAddress() is the native form of WaitOnAddress().

    A barrier with a wake flag wakes the wait, so one wait of up to five
    seconds is enough. A barrier without a wake flag wakes nobody: the
    function reads the counter again after each 10 ms wait.

Arguments:

    Target       - Supplies the value to wait for.

    BarrierWakes - Supplies TRUE when the barrier has a wake flag.

Return Value:

    HRESULT

    S_OK when the counter reached the value, or an HRESULT failure. A wake
    barrier that did not wake the wait within five seconds fails with the
    HRESULT for WAIT_TIMEOUT.

--*/

{
    LARGE_INTEGER Timeout{ .QuadPart = BarrierWakes != FALSE ? -50'000'000 : -100'000 };

    for (UINT32 Attempt = 0; Attempt < 500; Attempt++)
    {
        LONG64 Current{ ReadProgress() };

        if (Current >= Target)
        {
            return S_OK;
        }

        //
        // The wait returns at once when the counter no longer holds the
        // compared value.
        //

        const NTSTATUS Status{ RtlWaitOnAddress(&g_Progress,
                                                &Current,
                                                sizeof(Current),
                                                &Timeout) };

        RETURN_IF_NTSTATUS_FAILED(Status);

        RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                         (BarrierWakes != FALSE) && (Status == 0x102),
                         "The barrier did not wake the wait within five seconds.");
    }

    RETURN_HR_MSG(HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                  "The counter did not reach %I64d within five seconds.",
                  Target);
}

int
main (
    VOID
)
{
    printf("\nAutoIncrementBarrier 1.0 - LwMQ Auto-Increment Barrier Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    QUEUE_SAMPLE Sample{};
    LMQ_SENDQUEUE Batches{};

    CHECK(QueueSampleCreate(&Sample,
                            L"inproc://AutoIncrementBarrier-v1"));

    CHECK(LmqAddSendQueue(Sample.Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &Batches));

    CHECK(QueueSampleOpenAndPause(&Sample));

    //
    // Three batches of two messages, each followed by an auto-increment
    // barrier that wakes the waiting thread. The counter is a progress count:
    // it holds the number of batches that the channel handed to the local
    // transport. It does not report receipt by the peer.
    //

    for (UINT32 Batch = 1; Batch <= 3; Batch++)
    {
        CHECK(QueueSamplePost(Batches,
                              Batch,
                              1));

        CHECK(QueueSamplePost(Batches,
                              Batch,
                              2));

        CHECK(PostAutoIncrement(Batches,
                                LMQ_AUTOINCREMENT_INTERLOCKED | LMQ_AUTOINCREMENT_WAKE_ALL));
    }

    CHECK(ReadProgress() == 0 ? S_OK : E_UNEXPECTED);

    printf("Three batches queued behind the paused gate. Progress counter: 0.\n");

    CHECK(QueueSampleResume(&Sample));
    CHECK(WaitForProgress(3,
                          TRUE));

    printf("Gate released. Progress counter: %I64d.\n",
           ReadProgress());

    for (UINT32 Batch = 1; Batch <= 3; Batch++)
    {
        for (UINT32 Item = 1; Item <= 2; Item++)
        {
            QUEUE_SAMPLE_VALUE Value{};

            CHECK(QueueSampleReceive(&Sample,
                                     &Value));

            CHECK((Value.Topic == Batch) && (Value.Revision == Item) ? S_OK : E_UNEXPECTED);
        }
    }

    CHECK(QueueSampleExpectEmpty(&Sample));

    //
    // Every combination of the flags. A message and a barrier per case, on
    // the same counter. The wait uses the address of the counter and, without
    // a wake flag, short waits that read the counter again.
    //

    printf("\nFlag combinations:\n");

    UINT32 Expected{ 3 };

    for (const FLAG_CASE& Case : g_FlagCases)
    {
        const BOOL BarrierWakes{ (Case.Flags & (LMQ_AUTOINCREMENT_WAKE_SINGLE | LMQ_AUTOINCREMENT_WAKE_ALL)) != 0 ? TRUE : FALSE };

        Expected++;

        CHECK(QueueSamplePost(Batches,
                              100,
                              Expected));

        CHECK(PostAutoIncrement(Batches,
                                Case.Flags));

        CHECK(WaitForProgress(LONG64{ Expected },
                              BarrierWakes));

        QUEUE_SAMPLE_VALUE Value{};

        CHECK(QueueSampleReceive(&Sample,
                                 &Value));

        CHECK((Value.Topic == 100) && (Value.Revision == Expected) ? S_OK : E_UNEXPECTED);

        printf("  %-26ls counter = %I64d\n",
               Case.Name,
               ReadProgress());
    }

    CHECK(ReadProgress() == LONG64{ Expected } ? S_OK : E_UNEXPECTED);
    CHECK(QueueSampleExpectEmpty(&Sample));
    CHECK(QueueSampleClose(&Sample));
    CHECK(LmqTerminate());

    printf("\nAll barriers executed in queue order; the counter and the messages verified.\n");

    return 0;
}
