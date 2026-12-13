/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    ProtobufRawReceiver.cpp

Abstract:

    Receives a Protocol Buffers message from an LwMQ raw transport buffer and
    decodes the Greeting message of greeting.proto with nanopb. The raw buffer
    holds only the protobuf bytes, so the sender can be any program that sends
    one protobuf message per buffer over the same transport.

    Start this sample first, then ProtobufRawSender.

Prerequisites:

    Install the LwMQ SDK and WIL headers. The default transport is TCP
    loopback and needs no elevation. The selected TCP port must be free.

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
DecodeGreeting (
    _In_reads_bytes_(Size) const BYTE* Buffer,
    _In_ SIZE_T Size,
    _Out_ lwmq_samples_Greeting* Greeting
    )

/*++

Routine Description:

    Decodes a greeting into storage that the caller keeps. nanopb copies
    the fields out of the buffer, so the greeting stays valid after the
    buffer is disposed.

Arguments:

    Buffer   - Supplies the received protobuf bytes.

    Size     - Supplies the number of received bytes.

    Greeting - Receives the greeting.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    pb_istream_t Input{ pb_istream_from_buffer(Buffer,
                                               Size) };

    *Greeting = lwmq_samples_Greeting_init_zero;

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     !pb_decode(&Input,
                                &lwmq_samples_Greeting_msg,
                                Greeting),
                     "pb_decode failed: %hs",
                     PB_GET_ERROR(&Input));

    return S_OK;
}

static
HRESULT
Run (
    _In_ PCWSTR Uri
    )

/*++

Routine Description:

    Opens a raw channel as a server, receives one protobuf-encoded greeting,
    and prints it.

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

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Channel != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Channel,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Channel));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                      &Channel));

    RETURN_IF_FAILED(LmqAddTransport(Channel,
                                     Uri,
                                     4096,
                                     0,
                                     4,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     &Transport));

    RETURN_IF_FAILED(LmqOpenChannel(Channel,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    printf("Waiting for ProtobufRawSender at %ls...\n",
           Uri);

    PLMQ_TRANSPORTBUFFER Buffer{};

    RETURN_IF_FAILED(LmqRawChannelReceiveBuffer(Transport,
                                                60'000,
                                                &Buffer));

    _Analysis_assume_(Buffer != nullptr);

    //
    // The protobuf message is exactly BufferSizeBytes long. Decode it before
    // the buffer is disposed.
    //

    lwmq_samples_Greeting Greeting{};
    const SIZE_T ReceivedBytes{ Buffer->BufferSizeBytes };

    const HRESULT Decoded{ DecodeGreeting(Buffer->Buffer,
                                          ReceivedBytes,
                                          &Greeting) };

    //
    // S_FALSE means that the connection was lost before the disposal and
    // that the data of the buffer is invalid.
    //

    const HRESULT Disposed{ LmqRawChannelDisposeBuffer(Transport,
                                                       &Buffer,
                                                       FALSE) };

    RETURN_IF_FAILED(Disposed);

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED),
                     Disposed == S_FALSE,
                     "The connection was lost before the buffer was disposed.");

    RETURN_IF_FAILED(Decoded);

    CHAR Time[32]{};

    RETURN_IF_FAILED(GreetingFormatTime(Greeting.timestamp_ms,
                                        &Time[0],
                                        ARRAYSIZE(Time)));

    printf("Received %zu protobuf bytes.\n"
           "Decoded: text=\"%s\" sequence=%u timestamp=%s\n",
           ReceivedBytes,
           &Greeting.text[0],
           Greeting.sequence,
           &Time[0]);

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nProtobufRawReceiver 1.0 - Protocol Buffers over LwMQ Raw Buffers Demo.\n\n");

    if (Count > 2)
    {
        printf("Usage: ProtobufRawReceiver [transport URI]\n"
               "Start this sample first, then ProtobufRawSender. Default: tcp://127.0.0.1:5558\n");

        return 1;
    }

    const HRESULT Result{ LOG_IF_FAILED(Run((Count == 2) ? Arguments[1] : L"tcp://127.0.0.1:5558")) };

    if (FAILED(Result))
    {
        printf("ProtobufRawReceiver failed (HRESULT 0x%08lx).\n",
               Result);

        if (Result == HRESULT_FROM_WIN32(WSAEADDRINUSE))
        {
            printf("The TCP port is in use. Select a free port in the transport URI.\n");
        }
        else if (Result == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
        {
            printf("No buffer arrived within 60 seconds.\n");
        }

        return 1;
    }

    return 0;
}
