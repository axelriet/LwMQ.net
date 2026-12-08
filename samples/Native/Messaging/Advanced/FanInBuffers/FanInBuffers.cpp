/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    FanInBuffers.cpp

Abstract:

    Two independent raw producers consumed through explicit receiving transports.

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
    LMQ_TRANSPORT Transport;
    UINT32 Producer;
};

NTSTATUS
NTAPI
ProducerThread (
    _In_ PVOID Parameter
    ) noexcept

/*++

Routine Description:

    Acquires and sends raw buffers carrying the producer ID and sequence
    number.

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
        PLMQ_TRANSPORTBUFFER Buffer{};

        CHECK(LmqRawChannelGetBuffer(Context->Transport,
                                     5'000,
                                     &Buffer));

        _Analysis_assume_(Buffer != nullptr);

        if (Buffer->BufferSizeBytes < sizeof(Payload))
        {
            CHECK(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));
        }

        RtlCopyMemory(Buffer->Buffer,
                      &Payload,
                      sizeof(Payload));

        Buffer->BufferSizeBytes = sizeof(Payload);

        CHECK(LmqRawChannelSendBuffer(Context->Transport,
                                      &Buffer,
                                      FALSE));
    }

    return 0;
}

_Success_(return >= 0)
HRESULT
CreateProducer (
    _In_ LMQ_CHANNEL Receiver,
    _In_ UINT32 Producer,
    _Outptr_ LMQ_CHANNEL* Sender,
    _Outptr_ LMQ_TRANSPORT* SendPort,
    _Outptr_ LMQ_TRANSPORT* ReceivePort
    )

/*++

Routine Description:

    Connects a raw producer to the receiver and returns both transport
    handles.

Arguments:

    Receiver    - Supplies the receiving channel handle.

    Producer    - Supplies the producer identifier.

    Sender      - Receives the sending channel handle.

    SendPort    - Receives the transport handle on the sending channel.

    ReceivePort - Receives the transport handle on the receiving channel.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Uri[80]{};

    CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                  ARRAYSIZE(Uri),
                                  L"npipe://FanInBuffers-%lu-%u",
                                  GetCurrentProcessId(),
                                  Producer));

    CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                  Sender));

    CHECK_RETURN(LmqAddTransport(*Sender,
                                 &Uri[0],
                                 256,
                                 4,
                                 0,
                                 LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                 SendPort));

    CHECK_RETURN(LmqAddTransport(Receiver,
                                 &Uri[0],
                                 256,
                                 0,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                 ReceivePort));

    return S_OK;
}

VOID
Receive (
    _In_ LMQ_TRANSPORT Transport,
    _In_ UINT32 Producer,
    _In_ UINT32 Sequence
    ) noexcept

/*++

Routine Description:

    Receives a raw buffer, verifies the producer and sequence, and disposes
    of it.

Arguments:

    Transport - Supplies the transport handle.

    Producer  - Supplies the producer identifier.

    Sequence  - Supplies the message sequence number.

--*/

{
    PLMQ_TRANSPORTBUFFER Buffer{};
    PAYLOAD Payload{};

    CHECK(LmqRawChannelReceiveBuffer(Transport,
                                     5'000,
                                     &Buffer));

    _Analysis_assume_(Buffer != nullptr);

    if (Buffer->BufferSizeBytes != sizeof(Payload))
    {
        CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    RtlCopyMemory(&Payload,
                  Buffer->Buffer,
                  sizeof(Payload));

    if ((Payload.Producer != Producer) || (Payload.Sequence != Sequence))
    {
        CHECK(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
    }

    CHECK(LmqRawChannelDisposeBuffer(Transport,
                                     &Buffer,
                                     FALSE));
}

int
main (
    VOID
)
{
    printf("\nFanInBuffers 1.0 - LwMQ Many-to-One Raw Buffer Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Receiver{};
    LMQ_CHANNEL Senders[2]{};
    LMQ_TRANSPORT SendPorts[2]{};
    LMQ_TRANSPORT ReceivePorts[2]{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_MANY_TO_ONE,
                           &Receiver));

    //
    // Named pipes keep this finite demo local and need no IPC global-section
    // privilege. Each process uses distinct pipe names for its two producers.
    //

    CHECK(CreateProducer(Receiver,
                         0,
                         &Senders[0],
                         &SendPorts[0],
                         &ReceivePorts[0]));

    CHECK(CreateProducer(Receiver,
                         1,
                         &Senders[1],
                         &SendPorts[1],
                         &ReceivePorts[1]));

    //
    // Both successful setup calls created and retained their sender channels.
    //

    _Analysis_assume_(Senders[0] != nullptr);
    _Analysis_assume_(Senders[1] != nullptr);

    CHECK(LmqOpenChannel(Receiver,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    CHECK(LmqOpenChannel(Senders[0],
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    CHECK(LmqOpenChannel(Senders[1],
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    PRODUCER_CONTEXT Contexts[]{ { SendPorts[0], 0 }, { SendPorts[1], 1 } };
    HANDLE Threads[2]{};

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[0],
                             &Threads[0]));

    CHECK(SampleCreateThread(ProducerThread,
                             &Contexts[1],
                             &Threads[1]));

    //
    // Raw channels have no application message queue. The application drains
    // each receiving transport explicitly and disposes its buffers on that
    // same transport. Nothing is forwarded as it would be by a raw one-to-many
    // or raw many-to-many channel.
    //

    for (UINT32 Sequence = 0; Sequence < 100; Sequence++)
    {
        Receive(ReceivePorts[0],
                0,
                Sequence);

        Receive(ReceivePorts[1],
                1,
                Sequence);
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

    printf("Received 200 buffers from 2 independent channels, in order on each receiving transport.\n");

    CHECK(LmqCloseChannel(Senders[0],
                          0));

    CHECK(LmqCloseChannel(Senders[1],
                          0));

    CHECK(LmqCloseChannel(Receiver,
                          0));

    CHECK(LmqDestroyChannel(&Senders[0]));
    CHECK(LmqDestroyChannel(&Senders[1]));
    CHECK(LmqDestroyChannel(&Receiver));
    CHECK(LmqTerminate());

    return 0;
}
