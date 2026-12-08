/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    PeerRecovery.cpp

Abstract:

    A receiver leaves and returns while a sender channel stays open. The
    sender channel keeps its handle, reconnects by itself, and the message
    flow resumes. The sample posts numbered messages and reports what arrives.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    See docs/guide/samples.rst for environment variables and build steps.
    The sample uses a TCP loopback endpoint. It needs no elevation. Windows
    Firewall can prompt for a listening socket on first use.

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

constexpr PCWSTR ENDPOINT{ L"tcp://127.0.0.1:5601" };
constexpr UINT32 BATCH_SIZE{ 20 };
constexpr UINT32 TRANSPORT_BUFFER_BYTES{ 65'536 };
constexpr UINT32 TRANSPORT_BUFFER_COUNT{ 8 };
constexpr UINT32 STEADY_TIMEOUT_MS{ 5'000 };
constexpr UINT32 POLL_TIMEOUT_MS{ 100 };
constexpr UINT32 DRAIN_TIMEOUT_MS{ 500 };
constexpr UINT32 AWAY_PACE_MS{ 20 };
constexpr UINT32 RESUME_LIMIT_MS{ 30'000 };

struct RECOVERY_SAMPLE
{
    LMQ_CHANNEL Sender;
    LMQ_SENDQUEUE Queue;
    LMQ_CHANNEL Receiver;
    HANDLE Delay;
    UINT32 Next;
};

static
HRESULT
OpenReceiver (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Creates and opens the receiver side of the recovery sample.

    The receiver is the peer that comes and goes. Each call builds a new
    receiving channel on the same endpoint, as a restarted process would.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sample->Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Sample->Receiver,
                                     ENDPOINT,
                                     TRANSPORT_BUFFER_BYTES,
                                     0,
                                     TRANSPORT_BUFFER_COUNT,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqOpenChannel(Sample->Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    return S_OK;
}

static
HRESULT
CloseReceiver (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Closes and destroys the receiver to simulate a peer going away.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqCloseChannel(Sample->Receiver,
                                     0));

    RETURN_IF_FAILED(LmqDestroyChannel(&Sample->Receiver));

    return S_OK;
}

static
HRESULT
OpenSender (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Creates and opens the sender and its queue.

    The sender channel opens once. It stays open for the whole run.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sample->Sender));

    RETURN_IF_FAILED(LmqAddTransport(Sample->Sender,
                                     ENDPOINT,
                                     TRANSPORT_BUFFER_BYTES,
                                     TRANSPORT_BUFFER_COUNT,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(Sample->Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Sample->Queue));

    RETURN_IF_FAILED(LmqOpenChannel(Sample->Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    return S_OK;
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
PostNext (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Posts the next sequence number from the recovery sample.

    A message has one frame with its sequence number. The post transfers the
    message to the channel. A failed post leaves the message with the
    caller.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(LmqCreateMessage(1,
                                      &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &Sample->Next,
                               sizeof(Sample->Next),
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(Sample->Queue,
                            &Message,
                            0);
    }

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    RETURN_IF_FAILED(UIntAdd(Sample->Next,
                             1,
                             &Sample->Next));

    return S_OK;
}

static
HRESULT
ReceiveNext (
    _In_ const RECOVERY_SAMPLE* Sample,
    _In_ UINT32 TimeoutMs,
    _Out_ bool* Received,
    _Out_ UINT32* Sequence
    ) noexcept

/*++

Routine Description:

    Waits for a sequence and reports whether a message arrived before the
    timeout.

    A timeout is a normal result: no message arrived in the interval. The
    loss of a peer is not an error either. The call waits for the next peer.

Arguments:

    Sample    - Supplies the sample state.

    TimeoutMs - Supplies the timeout in milliseconds.

    Received  - Receives a flag indicating whether a message arrived before
                the timeout.

    Sequence  - Receives the message sequence number.

Return Value:

    HRESULT

    S_OK if the receive succeeded or timed out, or an HRESULT failure.

--*/

{
    *Received = false;
    *Sequence = 0;

    LMQ_MESSAGE Message{};
    USHORT Frames{};

    const HRESULT hr{ LmqReceiveMessage(Sample->Receiver,
                                        TimeoutMs,
                                        &Frames,
                                        nullptr,
                                        &Message) };

    if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
    {
        return S_OK;
    }

    RETURN_IF_FAILED(hr);

    PCVOID Data{};
    UINT64 Size{};

    HRESULT Decoded{ LmqGetFrameData(Message,
                                     0,
                                     &Data,
                                     &Size,
                                     nullptr,
                                     nullptr) };

    if (SUCCEEDED(Decoded) && ((Frames != 1) || (Data == nullptr) || (Size != sizeof(UINT32))))
    {
        Decoded = E_UNEXPECTED;
    }

    if (SUCCEEDED(Decoded))
    {
        RtlCopyMemory(Sequence,
                      Data,
                      sizeof(*Sequence));

        *Received = true;
    }

    const HRESULT Disposed{ LmqDisposeReceivedMessage(&Message) };

    RETURN_IF_FAILED(Decoded);
    RETURN_IF_FAILED(Disposed);

    return S_OK;
}

static
HRESULT
RunConnected (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Exchanges the initial sequence while the receiver is connected.

    Phase 1. Both peers are connected. Every message arrives, in order.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (UINT32 Index = 0; Index < BATCH_SIZE; Index++)
    {
        const UINT32 Expected{ Sample->Next };
        bool Received{};
        UINT32 Sequence{};

        RETURN_IF_FAILED(PostNext(Sample));

        RETURN_IF_FAILED(ReceiveNext(Sample,
                                     STEADY_TIMEOUT_MS,
                                     &Received,
                                     &Sequence));

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         !Received || (Sequence != Expected),
                         "Message %u did not arrive in order while both peers were connected.",
                         Expected);
    }

    printf("Phase 1: %u of %u messages received in order. Both peers connected.\n",
           BATCH_SIZE,
           BATCH_SIZE);

    return S_OK;
}

static
HRESULT
RunPeerAway (
    _Inout_ RECOVERY_SAMPLE* Sample,
    _Out_ UINT32* FirstAway
    ) noexcept

/*++

Routine Description:

    Closes the receiver and posts while the peer is absent.

    Phase 2. The receiver leaves. The sender channel stays open and keeps
    accepting posts while it waits for a peer.

Arguments:

    Sample    - Supplies and receives the sample state.

    FirstAway - Receives the first sequence posted while the peer was
                absent.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *FirstAway = Sample->Next;

    RETURN_IF_FAILED(CloseReceiver(Sample));

    printf("Phase 2: receiver closed. Sender channel stays open.\n");

    for (UINT32 Index = 0; Index < BATCH_SIZE; Index++)
    {
        RETURN_IF_FAILED(PostNext(Sample));

        RETURN_IF_FAILED(Pause(Sample->Delay,
                               AWAY_PACE_MS));
    }

    printf("Phase 2: %u posts succeeded while no peer was connected.\n",
           BATCH_SIZE);

    return S_OK;
}

static
HRESULT
RunPeerReturns (
    _Inout_ RECOVERY_SAMPLE* Sample,
    _In_ UINT32 FirstAway,
    _Out_ UINT32* Delivered
    ) noexcept

/*++

Routine Description:

    Reopens the receiver, waits for delivery to resume, and counts the
    messages received from the batch posted while the peer was away.

    Phase 3. A new receiver opens on the same endpoint. The sender posts a
    probe every poll interval until a message arrives. Messages posted while
    the peer was away are best effort: report how many arrive.

Arguments:

    Sample    - Supplies and receives the sample state.

    FirstAway - Supplies the first sequence posted while the peer was
                absent.

    Delivered - Receives the number of messages delivered from the batch
                posted while the peer was away.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Delivered = 0;

    RETURN_IF_FAILED(OpenReceiver(Sample));

    printf("Phase 3: new receiver opened on the same endpoint.\n");

    const ULONGLONG Start{ SampleGetSystemTime() };
    ULONGLONG ResumedAt{};
    bool Resumed{};
    UINT32 AwayEnd{};

    RETURN_IF_FAILED(UIntAdd(FirstAway,
                             BATCH_SIZE,
                             &AwayEnd));

    while (!Resumed)
    {
        bool Received{};
        UINT32 Sequence{};

        RETURN_IF_FAILED(PostNext(Sample));

        RETURN_IF_FAILED(ReceiveNext(Sample,
                                     POLL_TIMEOUT_MS,
                                     &Received,
                                     &Sequence));

        if (Received)
        {
            Resumed = true;
            ResumedAt = SampleGetSystemTime();

            if ((Sequence >= FirstAway) && (Sequence < AwayEnd))
            {
                (*Delivered)++;
            }
        }
        else
        {
            RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                             ((SampleGetSystemTime() - Start) / 10'000) > RESUME_LIMIT_MS,
                             "The message flow did not resume within %u ms.",
                             RESUME_LIMIT_MS);
        }
    }

    //
    // Messages arrive in order. Read until the queue stays empty.
    //

    bool Received{ true };

    while (Received)
    {
        UINT32 Sequence{};

        RETURN_IF_FAILED(ReceiveNext(Sample,
                                     DRAIN_TIMEOUT_MS,
                                     &Received,
                                     &Sequence));

        if (Received && (Sequence >= FirstAway) && (Sequence < AwayEnd))
        {
            (*Delivered)++;
        }
    }

    printf("Phase 3: flow resumed %llu ms after the receiver opened.\n",
           (ResumedAt - Start) / 10'000);

    return S_OK;
}

static
HRESULT
RunResumed (
    _Inout_ RECOVERY_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Verifies that normal delivery resumes after the peer reconnects.

    Phase 4. The flow is back to normal. Every message arrives, in order.

Arguments:

    Sample - Supplies and receives the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (UINT32 Index = 0; Index < BATCH_SIZE; Index++)
    {
        const UINT32 Expected{ Sample->Next };
        bool Received{};
        UINT32 Sequence{};

        RETURN_IF_FAILED(PostNext(Sample));

        RETURN_IF_FAILED(ReceiveNext(Sample,
                                     STEADY_TIMEOUT_MS,
                                     &Received,
                                     &Sequence));

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         !Received || (Sequence != Expected),
                         "Message %u did not arrive in order after recovery.",
                         Expected);
    }

    printf("Phase 4: %u of %u messages received in order after recovery.\n",
           BATCH_SIZE,
           BATCH_SIZE);

    return S_OK;
}

static
HRESULT
CheckNoFailure (
    _In_ LMQ_CHANNEL Channel
    ) noexcept

/*++

Routine Description:

    Queries the channel and verifies that it reports no failure.

    A lost peer is not a failure. The failure status reports permanent
    transport failures only, and it stays clear.

Arguments:

    Channel - Supplies the channel handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_CHANNELFAILURESTATUS Status{};

    RETURN_IF_FAILED(LmqChannelControl(Channel,
                                       LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS,
                                       nullptr,
                                       0,
                                       &Status,
                                       sizeof(Status),
                                       nullptr));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     FAILED(Status.SendFailure),
                     "The sender channel reports a permanent failure: 0x%08lx.",
                     Status.SendFailure);

    return S_OK;
}

int
main (
    VOID
)
{
    printf("\nPeerRecovery 1.0 - LwMQ Peer Loss and Recovery Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    RECOVERY_SAMPLE Sample{};
    UINT32 FirstAway{};
    UINT32 Delivered{};

    Sample.Next = 1;

    CHECK(SampleCreateEvent(&Sample.Delay));

    CHECK(OpenReceiver(&Sample));
    CHECK(OpenSender(&Sample));

    CHECK(RunConnected(&Sample));
    CHECK(RunPeerAway(&Sample,
                      &FirstAway));

    CHECK(RunPeerReturns(&Sample,
                         FirstAway,
                         &Delivered));

    CHECK(RunResumed(&Sample));
#pragma warning(suppress: 6387) // OpenSender stored the sender channel handle.
    CHECK(CheckNoFailure(Sample.Sender));

    printf("\n%u of %u messages posted while the peer was away arrived after it returned.\n",
           Delivered,
           BATCH_SIZE);

    printf("Messages in flight when a connection closes are best effort. Use sequence\n"
           "numbers and acknowledgments for the messages that must arrive.\n");

    CHECK(LmqCloseChannel(Sample.Sender,
                          0));

    CHECK(LmqDestroyChannel(&Sample.Sender));
    CHECK(CloseReceiver(&Sample));
    CHECK(SampleClose(Sample.Delay));
    CHECK(LmqTerminate());

    return 0;
}
