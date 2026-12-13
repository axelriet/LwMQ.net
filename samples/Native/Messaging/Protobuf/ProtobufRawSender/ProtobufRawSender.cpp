/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    ProtobufRawSender.cpp

Abstract:

    Sends a Protocol Buffers message in an LwMQ raw transport buffer. The raw
    buffer is the entire wire payload: it has no LwMQ message encoding, so a
    receiver that expects protobuf bytes can be any program, with or without
    LwMQ.

    The sample encodes the Greeting message of greeting.proto with nanopb
    directly into the buffer that the transport lends, then sends the buffer.
    Run ProtobufRawReceiver first.

Prerequisites:

    Install the LwMQ SDK and WIL headers. The default transport is TCP
    loopback and needs no elevation. Start ProtobufRawReceiver with the same
    transport URI.

Author:

    Axel Rietschin (13-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-protobuf.h>

static
HRESULT
Run (
    _In_ PCWSTR Uri
    )

/*++

Routine Description:

    Opens a raw channel as a client and sends one protobuf-encoded greeting.

Arguments:

    Uri - Supplies the transport URI.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};
    PLMQ_TRANSPORTBUFFER Buffer{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Buffer != nullptr)
        {
            LOG_IF_FAILED(LmqRawChannelDisposeBuffer(Transport,
                                                     &Buffer,
                                                     FALSE));
        }

        if (Channel != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Channel,
                                          5'000));

            LOG_IF_FAILED(LmqDestroyChannel(&Channel));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                      &Channel));

    RETURN_IF_FAILED(LmqAddTransport(Channel,
                                     Uri,
                                     4096,
                                     4,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     &Transport));

    RETURN_IF_FAILED(LmqOpenChannel(Channel,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    //
    // The wait includes the time that the transport needs to connect to the
    // receiver.
    //

    printf("Waiting for ProtobufRawReceiver at %ls...\n",
           Uri);

    RETURN_IF_FAILED(LmqRawChannelGetBuffer(Transport,
                                            30'000,
                                            &Buffer));

    _Analysis_assume_(Buffer != nullptr);

    lwmq_samples_Greeting Greeting{};

    RETURN_IF_FAILED(GreetingInitialize("Hello Protobuf over LwMQ Raw Buffers",
                                        1,
                                        &Greeting));

    //
    // Encode into the buffer that the transport lends: no intermediate copy.
    // The buffer size is its capacity until the encoder reports the length of
    // the message. The receiver sees exactly that many bytes.
    //

    pb_ostream_t Output{ pb_ostream_from_buffer(Buffer->Buffer,
                                                Buffer->BufferSizeBytes) };

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER),
                     !pb_encode(&Output,
                                &lwmq_samples_Greeting_msg,
                                &Greeting),
                     "pb_encode failed: %hs",
                     PB_GET_ERROR(&Output));

    const SIZE_T EncodedBytes{ Output.bytes_written };

    Buffer->BufferSizeBytes = EncodedBytes;

    CHAR Time[32]{};

    RETURN_IF_FAILED(GreetingFormatTime(Greeting.timestamp_ms,
                                        &Time[0],
                                        ARRAYSIZE(Time)));

    printf("Sending text=\"%s\" sequence=%u timestamp=%s as %zu protobuf bytes:\n   ",
           &Greeting.text[0],
           Greeting.sequence,
           &Time[0],
           EncodedBytes);

    for (SIZE_T Index = 0; Index < EncodedBytes; Index++)
    {
        printf(" %02X",
               Buffer->Buffer[Index]);
    }

    printf("\n");

    RETURN_IF_FAILED(LmqRawChannelSendBuffer(Transport,
                                             &Buffer,
                                             FALSE));

    //
    // A successful send transferred the buffer to the transport. Closing the
    // channel with a timeout lets the transport deliver it first.
    //

    printf("Sent.\n");

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nProtobufRawSender 1.0 - Protocol Buffers over LwMQ Raw Buffers Demo.\n\n");

    if (Count > 2)
    {
        printf("Usage: ProtobufRawSender [transport URI]\n"
               "Start ProtobufRawReceiver first. Default: tcp://127.0.0.1:5558\n");

        return 1;
    }

    const HRESULT Result{ LOG_IF_FAILED(Run((Count == 2) ? Arguments[1] : L"tcp://127.0.0.1:5558")) };

    if (FAILED(Result))
    {
        printf("ProtobufRawSender failed (HRESULT 0x%08lx).\n",
               Result);

        return 1;
    }

    return 0;
}
