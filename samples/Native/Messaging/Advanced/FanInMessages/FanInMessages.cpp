/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    FanInMessages.cpp

Abstract:

    Two independent producer channels feeding one application message queue.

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

struct PAYLOAD
{
    UINT32 Producer;
    UINT32 Sequence;
};

struct PRODUCER_CONTEXT
{
    LMQ_SENDQUEUE Queue;
    UINT32 Producer;
    HANDLE Posted;
    HANDLE ShutdownComplete;
};

NTSTATUS
NTAPI
ProducerThread (
    _In_ PVOID Parameter
    ) noexcept

/*++

Routine Description:

    Posts the producer's numbered messages and signals completion.

Arguments:

    Parameter - Supplies the context passed to the thread.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    const auto Context{ static_cast<const PRODUCER_CONTEXT*>(Parameter) };

    for (UINT32 Sequence = 0; Sequence < 100; Sequence++)
    {
        const PAYLOAD Payload{ Context->Producer, Sequence };
        LMQ_MESSAGE Message{};

        CHECK(LmqCreateMessage(1,
                               &Message));

        CHECK(LmqAppendFrame(Message,
                             &Payload,
                             sizeof(Payload),
                             LMQ_TIMESTAMP_NONE));

        CHECK(LmqPostMessage(Context->Queue,
                             &Message,
                             0));
    }

    CHECK_NT(NtSetEvent(Context->Posted,
                        nullptr));

    CHECK(SampleWait(Context->ShutdownComplete));

    return 0;
}

_Success_(return >= 0)
HRESULT
CreateProducer (
    _In_ LMQ_CHANNEL Receiver,
    _In_ UINT32 Producer,
    _Outptr_ LMQ_CHANNEL* Sender,
    _Outptr_ LMQ_SENDQUEUE* Queue
    )

/*++

Routine Description:

    Connects a message producer to the receiver and creates the send queue.

Arguments:

    Receiver - Supplies the receiving channel handle.

    Producer - Supplies the producer identifier.

    Sender   - Receives the sending channel handle.

    Queue    - Receives the send queue handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Uri[80]{};

    CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                  ARRAYSIZE(Uri),
                                  L"inproc://FanInMessages-%lu-%u",
                                  GetCurrentProcessId(),
                                  Producer));

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                  Sender));

    CHECK_RETURN(LmqAddTransport(*Sender,
                                 &Uri[0],
                                 0,
                                 0,
                                 0,
                                 LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                 nullptr));

    CHECK_RETURN(LmqAddTransport(Receiver,
                                 &Uri[0],
                                 0,
                                 0,
                                 0,
                                 LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                 nullptr));

    CHECK_RETURN(LmqAddSendQueue(*Sender,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 Queue));

    return S_OK;
}

int
main (
    VOID
)
{
    printf("\nFanInMessages 1.0 - LwMQ Many-to-One Message Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Receiver{};
    LMQ_CHANNEL Senders[2]{};
    LMQ_SENDQUEUE Queues[2]{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_MANY_TO_ONE,
                           &Receiver));

    //
    // Two independent in-process producer channels feed the same application
    // receive queue. Each producer has its own channel and send queue.
    // A many-to-one endpoint consumes messages locally. One-to-many and
    // many-to-many channels instead forward received data to other ports.
    //

    CHECK(CreateProducer(Receiver,
                         0,
                         &Senders[0],
                         &Queues[0]));

    CHECK(CreateProducer(Receiver,
                         1,
                         &Senders[1],
                         &Queues[1]));

    //
    // Both successful setup calls created and retained their sender channels.
    //

    _Analysis_assume_(Senders[0] != nullptr);
    _Analysis_assume_(Senders[1] != nullptr);

    CHECK(LmqOpenChannel(Receiver,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    CHECK(LmqOpenChannel(Senders[0],
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    CHECK(LmqOpenChannel(Senders[1],
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    HANDLE Posted[2]{};
    HANDLE ShutdownComplete{};
    HANDLE Threads[2]{};

    CHECK(SampleCreateEvent(&Posted[0]));
    CHECK(SampleCreateEvent(&Posted[1]));
    CHECK(SampleCreateEvent(&ShutdownComplete));

    PRODUCER_CONTEXT Contexts[]{ { Queues[0], 0, Posted[0], ShutdownComplete },
                                 { Queues[1], 1, Posted[1], ShutdownComplete } };

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[0],
                             &Threads[0]));

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[1],
                             &Threads[1]));

    UINT32 Next[2]{};

    for (UINT32 Index = 0; Index < 200; Index++)
    {
        LMQ_MESSAGE Message{};
        USHORT Frames{};
        UINT64 Bytes{};
        PCVOID Data{};
        UINT64 Size{};
        PAYLOAD Payload{};

        CHECK(LmqReceiveMessage(Receiver,
                                5'000,
                                &Frames,
                                &Bytes,
                                &Message));

        CHECK(LmqGetFrameData(Message,
                              0,
                              &Data,
                              &Size,
                              nullptr,
                              nullptr));

        if ((Frames != 1) || (Bytes != sizeof(Payload)) || (Data == nullptr) || (Size != sizeof(Payload)))
        {
            CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }

        _Analysis_assume_(Data != nullptr);

        RtlCopyMemory(&Payload,
                      Data,
                      sizeof(Payload));

        if (Payload.Producer >= ARRAYSIZE(Next))
        {
            CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }

        UINT32& Expected{ Payload.Producer == 0 ? Next[0] : Next[1] };

        if (Payload.Sequence != Expected)
        {
            CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
        }

        ++Expected;

        CHECK(LmqDisposeReceivedMessage(&Message));
    }

    if ((Next[0] != 100) || (Next[1] != 100))
    {
        CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    //
    // Each producer reports that it has finished using its queue, then waits
    // while the main thread closes the channels and releases queued storage.
    // Join the producers before terminating the library.
    //

    CHECK(SampleWaitAll(&Posted[0],
                        ARRAYSIZE(Posted)));

    CHECK(LmqCloseChannel(Senders[0],
                          5'000));

    CHECK(LmqCloseChannel(Senders[1],
                          5'000));

    CHECK(LmqCloseChannel(Receiver,
                          0));

    CHECK(LmqDestroyChannel(&Senders[0]));
    CHECK(LmqDestroyChannel(&Senders[1]));
    CHECK(LmqDestroyChannel(&Receiver));

    CHECK_NT(NtSetEvent(ShutdownComplete,
                        nullptr));

    CHECK(SampleWaitAll(&Threads[0],
                        ARRAYSIZE(Threads)));

    //
    // The successful creates returned these handles; the waits only borrow them.
    //

    _Analysis_assume_(Threads[0] != nullptr);
    _Analysis_assume_(Threads[1] != nullptr);
    _Analysis_assume_(Posted[0] != nullptr);
    _Analysis_assume_(Posted[1] != nullptr);
    _Analysis_assume_(ShutdownComplete != nullptr);

    CHECK(SampleClose(Threads[0]));
    CHECK(SampleClose(Threads[1]));
    CHECK(SampleClose(Posted[0]));
    CHECK(SampleClose(Posted[1]));
    CHECK(SampleClose(ShutdownComplete));

    printf("Received 200 messages from 2 independent channels, in order for each producer.\n");

    CHECK(LmqTerminate());

    return 0;
}
