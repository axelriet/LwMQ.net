/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    api-lwmq-samples-queues.h

Abstract:

    Shared endpoint, phase-gate, and payload checks for the queue samples.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

struct QUEUE_SAMPLE
{
    LMQ_CHANNEL Sender;
    LMQ_CHANNEL Receiver;
    LMQ_SENDQUEUE GateQueue;
    HANDLE Reached;
    HANDLE Release;
};

struct QUEUE_SAMPLE_VALUE
{
    UINT32 Topic;
    UINT32 Revision;
};

inline
HRESULT
QueueSampleCreate (
    _Out_ QUEUE_SAMPLE* Sample,
    _In_ PCWSTR Address
    ) noexcept

/*++

Routine Description:

    Creates the sample channel, transport, send queue, and event.

Arguments:

    Sample  - Receives the sample state.

    Address - Supplies the endpoint address.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Sample = {};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sample->Sender));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sample->Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Sample->Sender,
                                     Address,
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddTransport(Sample->Receiver,
                                     Address,
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(Sample->Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_TIME_CRITICAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Sample->GateQueue));

    RETURN_IF_FAILED(SampleCreateEvent(&Sample->Reached));
    RETURN_IF_FAILED(SampleCreateEvent(&Sample->Release));

    return S_OK;
}

inline
HRESULT
QueueSampleWait (
    _In_ HANDLE Event
    ) noexcept

/*++

Routine Description:

    Waits for a queue sample event with a bounded timeout.

Arguments:

    Event - Supplies the event the barrier signals.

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
                     Status == 0x102,
                     "The local phase gate was not reached within five seconds.");

    return S_OK;
}

inline
HRESULT
QueueSampleOpenAndPause (
    _In_ const QUEUE_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Opens the channel and posts a barrier that pauses transmission.

Arguments:

    Sample - Supplies the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqOpenChannel(Sample->Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    RETURN_IF_FAILED(LmqOpenChannel(Sample->Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    LMQ_MESSAGEBARRIER Barrier{};

    //
    // Keep coordination on a separate nondiscarding queue. The signal
    // confirms the channel reached the barrier; it is not a peer reply.
    // The finite timeout is a fallback, not application approval.
    //

    RETURN_IF_FAILED(LmqCreateMessageBarrier(LMQ_MESSAGEBARRIER_SIGNALANDWAITBARRIER,
                                             Sample->Reached,
                                             Sample->Release,
                                             30'000,
                                             &Barrier));

    const HRESULT hr{ LmqPostMessageBarrier(Sample->GateQueue,
                                            &Barrier,
                                            0) };

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessageBarrier(&Barrier));
        RETURN_HR(hr);
    }

    RETURN_IF_FAILED(QueueSampleWait(Sample->Reached));

    return S_OK;
}

inline
HRESULT
QueueSampleResume (
    _In_ const QUEUE_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Signals the barrier event to resume transmission.

Arguments:

    Sample - Supplies the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(NtSetEvent(Sample->Release,
                                         nullptr));

    return S_OK;
}

inline
HRESULT
QueueSampleMakeMessage (
    _In_ UINT32 Topic,
    _In_ UINT32 Revision,
    _Outptr_result_nullonfailure_ PLMQ_MESSAGE Message
    ) noexcept

/*++

Routine Description:

    Creates an unposted message containing the topic and revision.

Arguments:

    Topic    - Supplies the message topic.

    Revision - Supplies the revision number for the topic.

    Message  - Receives the unposted message, or NULL on failure.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Message = nullptr;

    LMQ_MESSAGE Created{};

    RETURN_IF_FAILED(LmqCreateMessage(2,
                                      &Created));

    HRESULT hr{ LmqAppendFrame(Created,
                               &Topic,
                               sizeof(Topic),
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        hr = LmqAppendFrame(Created,
                            &Revision,
                            sizeof(Revision),
                            LMQ_TIMESTAMP_NONE);
    }

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Created));
        RETURN_HR(hr);
    }

    *Message = Created;

    return S_OK;
}

inline
HRESULT
QueueSamplePost (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT32 Topic,
    _In_ UINT32 Revision,
    _In_ LONG_PTR Tag = 0
    ) noexcept

/*++

Routine Description:

    Posts a topic revision, optionally with a tag, and destroys the message
    on failure.

Arguments:

    Queue    - Supplies the send queue handle.

    Topic    - Supplies the message topic.

    Revision - Supplies the revision number for the topic.

    Tag      - Supplies the optional queue tag, with zero for an untagged
               entry.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(QueueSampleMakeMessage(Topic,
                                            Revision,
                                            &Message));

    const HRESULT hr{ Tag == 0 ? LmqPostMessage(Queue,
                                                &Message,
                                                0)
                      : LmqPostMessageWithTag(Queue,
                                              &Message,
                                              Tag,
                                              0) };

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Message != nullptr,
                     "A successful post must clear the message handle.");

    return S_OK;
}

inline
HRESULT
QueueSampleReceive (
    _In_ const QUEUE_SAMPLE* Sample,
    _Out_ QUEUE_SAMPLE_VALUE* Value
    ) noexcept

/*++

Routine Description:

    Receives and copies a topic revision, then disposes of the message.

Arguments:

    Sample - Supplies the sample state.

    Value  - Receives the decoded topic and revision.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Value = {};

    LMQ_MESSAGE Message{};
    USHORT Frames{};

    RETURN_IF_FAILED(LmqReceiveMessage(Sample->Receiver,
                                       5'000,
                                       &Frames,
                                       nullptr,
                                       &Message));

    HRESULT hr{ S_OK };

    if (Frames != 2)
    {
        hr = E_UNEXPECTED;
    }
    else
    {
        for (USHORT Index = 0; Index < 2; Index++)
        {
            PCVOID Data{};
            UINT64 Size{};

            hr = LmqGetFrameData(Message,
                                 Index,
                                 &Data,
                                 &Size,
                                 nullptr,
                                 nullptr);

            if (FAILED(hr) || (Data == nullptr) || (Size != sizeof(UINT32)))
            {
                if (SUCCEEDED(hr))
                {
                    hr = E_UNEXPECTED;
                }

                break;
            }

            if (Index == 0)
            {
                RtlCopyMemory(&Value->Topic,
                              Data,
                              sizeof(Value->Topic));
            }
            else
            {
                RtlCopyMemory(&Value->Revision,
                              Data,
                              sizeof(Value->Revision));
            }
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

    return S_OK;
}

inline
HRESULT
QueueSampleExpectEmpty (
    _In_ const QUEUE_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Checks that no message is ready to receive.

Arguments:

    Sample - Supplies the sample state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};
    const HRESULT hr{ LmqReceiveMessage(Sample->Receiver,
                                        0,
                                        nullptr,
                                        nullptr,
                                        &Message) };

    if (SUCCEEDED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        RETURN_HR_MSG(E_UNEXPECTED,
                      "An unexpected extra message was received.");
    }

    RETURN_HR_IF(hr,
                 hr != HRESULT_FROM_WIN32(WAIT_TIMEOUT));

    return S_OK;
}

inline
HRESULT
QueueSampleClose (
    _Inout_ QUEUE_SAMPLE* Sample
    ) noexcept

/*++

Routine Description:

    Releases the barrier and closes the channel and event.

Arguments:

    Sample - Supplies and receives the sample with channel and event handles
             to release.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // Release first so shutdown cannot depend on a paused channel.
    //

    RETURN_IF_FAILED(QueueSampleResume(Sample));

    RETURN_IF_FAILED(LmqCloseChannel(Sample->Sender,
                                     5'000));

    RETURN_IF_FAILED(LmqCloseChannel(Sample->Receiver,
                                     0));

    RETURN_IF_FAILED(LmqDestroyChannel(&Sample->Sender));
    RETURN_IF_FAILED(LmqDestroyChannel(&Sample->Receiver));
    RETURN_IF_FAILED(SampleClose(Sample->Reached));
    RETURN_IF_FAILED(SampleClose(Sample->Release));

    *Sample = {};

    return S_OK;
}
