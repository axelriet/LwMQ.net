/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    BufferLimits.cpp

Abstract:

    Transport buffer limits, buffer sizing from the limits, and frame enumeration.

Prerequisites:

    Install the LwMQ SDK and WIL headers. The sample runs both endpoints in
    one process over TCP loopback and needs no elevation. The selected TCP
    port must be free. Use -help to print the options.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

struct SAMPLE_OPTIONS
{
    UINT64 FrameCount;
    UINT64 FrameSize;
    UINT64 Port;
};

static
HRESULT
FormatCount (
    _In_ LONG Count,
    _Out_writes_z_(Capacity) PSTR Output,
    _In_ SIZE_T Capacity
    )

/*++

Routine Description:

    Formats a transport buffer count for display.

Arguments:

    Count    - Supplies the transport buffer count.

    Output   - Receives the output text buffer.

    Capacity - Supplies the capacity of the output buffer in CHARs.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    ULONGLONG Value{};

    RETURN_IF_FAILED(LongToULongLong(Count,
                                     &Value));

    RETURN_IF_FAILED(SampleFormatUnsigned(Value,
                                          Output,
                                          Capacity));

    return S_OK;
}

static
HRESULT
PrintLimits (
    _In_ PCWSTR Descriptor
    )

/*++

Routine Description:

    Queries and prints a transport's buffer limits.

    The query does not create a transport. For most transports, only the
    scheme of the descriptor selects the limits.

Arguments:

    Descriptor - Supplies the transport descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_TRANSPORTBUFFERLIMITS Limits{};
    CHAR BufferSize[32]{};
    CHAR SendBuffers[32]{};
    CHAR ReceiveBuffers[32]{};

    RETURN_IF_FAILED(LmqQueryTransportBufferLimits(Descriptor,
                                                   &Limits,
                                                   sizeof(Limits)));

    RETURN_IF_FAILED(SampleFormatUnsigned(Limits.MaxBufferSizeBytes,
                                          &BufferSize[0],
                                          ARRAYSIZE(BufferSize)));

    RETURN_IF_FAILED(FormatCount(Limits.MaxPendingSendBuffers,
                                 &SendBuffers[0],
                                 ARRAYSIZE(SendBuffers)));

    RETURN_IF_FAILED(FormatCount(Limits.MaxPendingReceiveBuffers,
                                 &ReceiveBuffers[0],
                                 ARRAYSIZE(ReceiveBuffers)));

    printf("  %-26ls %18s %21s %24s\n",
           Descriptor,
           &BufferSize[0],
           &SendBuffers[0],
           &ReceiveBuffers[0]);

    return S_OK;
}

static
HRESULT
CheckFrames (
    _In_ LMQ_MESSAGE Message,
    _In_ USHORT ExpectedFrames,
    _In_ SIZE_T FrameSize,
    _Inout_updates_bytes_(FrameSize) PVOID Pattern
    ) noexcept

/*++

Routine Description:

    Verifies the count and contents of a message's frames in enumeration
    order.

    Enumerates the frames in order with an enumeration hint. The hint lets
    each LmqGetFrameData() call continue from the previous frame instead of
    starting from the first one. Initialize the hint once for each message.

Arguments:

    Message        - Supplies the message handle.

    ExpectedFrames - Supplies the expected frame count.

    FrameSize      - Supplies the size of each frame in bytes.

    Pattern        - Supplies and receives the scratch buffer used to verify
                     frame contents.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    USHORT Frames{};
    UINT64 PayloadBytes{};
    LMQ_MESSAGEFRAMEENUMHINT Hint{};

    RETURN_IF_FAILED(LmqGetFrameCount(Message,
                                      &Frames,
                                      &PayloadBytes));

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     Frames != ExpectedFrames,
                     "Expected %hu frames, found %hu.",
                     ExpectedFrames,
                     Frames);

    RETURN_IF_FAILED(LmqInitFrameEnumHint(&Hint));

    for (USHORT Frame = 0; Frame < Frames; Frame++)
    {
        PCVOID Data{};
        UINT64 Size{};

        RETURN_IF_FAILED(LmqGetFrameData(Message,
                                         Frame,
                                         &Data,
                                         &Size,
                                         nullptr,
                                         &Hint));

        _Analysis_assume_(Data != nullptr);

        //
        // Frame N holds FrameSize bytes of value N.
        //

        RtlFillMemory(Pattern,
                      FrameSize,
                      Frame);

        RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                         (Size != FrameSize) || (RtlCompareMemory(Data,
                                                                  Pattern,
                                                                  FrameSize) != FrameSize),
                         "Frame %hu has unexpected data.",
                         Frame);

        printf("  Frame %hu: %llu bytes.\n",
               Frame,
               Size);
    }

    printf("  %hu frames, %llu payload bytes (LmqGetFrameCount), contents verified.\n",
           Frames,
           PayloadBytes);

    return S_OK;
}

static
HRESULT
PostOversizedMessage (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ SIZE_T BufferSize
    ) noexcept

/*++

Routine Description:

    Verifies that posting a message larger than a transport buffer fails.

    A message that does not fit in one transport buffer is rejected when it
    is posted, and the caller keeps it. One frame of BufferSize bytes leaves
    no room for the message encoding.

Arguments:

    Queue      - Supplies the send queue handle.

    BufferSize - Supplies the transport buffer size in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};
    PVOID Data{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        }

        LOG_IF_FAILED(SampleFree(&Data));
    })};

    RETURN_IF_FAILED(SampleAllocate(BufferSize,
                                    &Data));

    RETURN_IF_FAILED(LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT,
                                      &Message));

    RETURN_IF_FAILED(LmqAppendStaticFrame(Message,
                                          Data,
                                          BufferSize,
                                          LMQ_TIMESTAMP_NONE));

    const HRESULT Posted{ LmqPostMessage(Queue,
                                         &Message,
                                         0) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Posted != HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE)) || (Message == nullptr),
                     "Expected ERROR_MESSAGE_EXCEEDS_MAX_SIZE with the message still owned by the caller, got 0x%08lx.",
                     Posted);

    printf("A one-frame message of %zu bytes does not fit with its encoding: LmqPostMessage returned\n"
           "ERROR_MESSAGE_EXCEEDS_MAX_SIZE and the caller still owns the message.\n\n",
           BufferSize);

    return S_OK;
}

static
HRESULT
Run (
    _In_ UINT64 FrameCount,
    _In_ UINT64 FrameSize,
    _In_ UINT64 Port
    )

/*++

Routine Description:

    Exchanges a multipart message and tests the transport's size limit.

Arguments:

    FrameCount - Supplies the number of message frames.

    FrameSize  - Supplies the size of each frame in bytes.

    Port       - Supplies the TCP port used by the test.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Sender{};
    LMQ_CHANNEL Receiver{};
    LMQ_MESSAGE Message{};
    LMQ_MESSAGE Received{};
    PVOID Pattern{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        }

        if (Received != nullptr)
        {
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Received));
        }

        if (Sender != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Sender,
                                          5000));

            LOG_IF_FAILED(LmqDestroyChannel(&Sender));
        }

        if (Receiver != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Receiver,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Receiver));
        }

        LOG_IF_FAILED(LmqTerminate());
        LOG_IF_FAILED(SampleFree(&Pattern));
    })};

    WCHAR Descriptor[64]{};

    RETURN_IF_FAILED(StringCchPrintfW(&Descriptor[0],
                                      ARRAYSIZE(Descriptor),
                                      L"tcp://127.0.0.1:%llu",
                                      Port));

    printf("Transport buffer limits (LmqQueryTransportBufferLimits):\n\n");

    printf("  %-26s %18s %21s %24s\n",
           "Descriptor",
           "MaxBufferSizeBytes",
           "MaxPendingSendBuffers",
           "MaxPendingReceiveBuffers");

    RETURN_IF_FAILED(PrintLimits(L"inproc://BufferLimits-v1"));
    RETURN_IF_FAILED(PrintLimits(&Descriptor[0]));
    RETURN_IF_FAILED(PrintLimits(L"npipe://BufferLimits-v1"));
    RETURN_IF_FAILED(PrintLimits(L"udp://127.0.0.1:5555"));

    printf("\nThe inproc transport has no transport buffers: pass zero for the size and both counts.\n");

    USHORT MaxInlineFrameSize{};

    RETURN_IF_FAILED(LmqQueryMaxInlineFrameSize(&MaxInlineFrameSize));

    printf("A message stores a frame of at most %hu bytes inline (LmqQueryMaxInlineFrameSize).\n"
           "A larger frame uses a separate allocation, within the message and transport limits.\n\n",
           MaxInlineFrameSize);

    //
    // Size the transport buffers of the TCP channel from its limits. LwMQ does
    // not fragment messages: the whole encoded message must fit in one buffer.
    // The largest message of this sample has FrameCount frames of FrameSize
    // bytes. The sample reserves 32 bytes per frame and 32 bytes per message
    // for the encoding, more than the wire headers, the frame sizes and the
    // timestamps of api-lwmq-messaging-wireformat.h need.
    //

    LMQ_TRANSPORTBUFFERLIMITS Limits{};
    SIZE_T Payload{};
    SIZE_T Overhead{};
    SIZE_T BufferSize{};

    RETURN_IF_FAILED(LmqQueryTransportBufferLimits(&Descriptor[0],
                                                   &Limits,
                                                   sizeof(Limits)));

    RETURN_IF_FAILED(SizeTMult(FrameCount,
                               FrameSize,
                               &Payload));

    RETURN_IF_FAILED(SizeTAdd(FrameCount,
                              1,
                              &Overhead));

    RETURN_IF_FAILED(SizeTMult(Overhead,
                               32,
                               &Overhead));

    RETURN_IF_FAILED(SizeTAdd(Payload,
                              Overhead,
                              &BufferSize));

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE),
                     BufferSize > Limits.MaxBufferSizeBytes,
                     "The message needs a buffer of %zu bytes. The transport allows at most %zu bytes.",
                     BufferSize,
                     Limits.MaxBufferSizeBytes);

    //
    // Four pending buffers of each kind are enough for this exchange. A
    // transport that only receives takes zero send buffers, and the reverse.
    //

    const LONG SendBuffers{ (Limits.MaxPendingSendBuffers < 4) ? Limits.MaxPendingSendBuffers : 4 };
    const LONG ReceiveBuffers{ (Limits.MaxPendingReceiveBuffers < 4) ? Limits.MaxPendingReceiveBuffers : 4 };

    printf("TCP buffers for %llu frames of %llu bytes: %zu bytes each, %ld send buffers, %ld receive buffers.\n\n",
           FrameCount,
           FrameSize,
           BufferSize,
           SendBuffers,
           ReceiveBuffers);

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Receiver,
                                     &Descriptor[0],
                                     BufferSize,
                                     0,
                                     ReceiveBuffers,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqOpenChannel(Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sender));

    RETURN_IF_FAILED(LmqAddTransport(Sender,
                                     &Descriptor[0],
                                     BufferSize,
                                     SendBuffers,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    LMQ_SENDQUEUE Queue{};

    RETURN_IF_FAILED(LmqAddSendQueue(Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Queue));

    RETURN_IF_FAILED(LmqOpenChannel(Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    RETURN_IF_FAILED(PostOversizedMessage(Queue,
                                          BufferSize));

    //
    // Build the message. Frame N holds FrameSize bytes of value N, which the
    // receiver verifies. LmqAppendFrame() copies the data, so one pattern
    // buffer serves every frame.
    //

    USHORT FrameCountHint{};

    RETURN_IF_FAILED(ULongLongToUShort(FrameCount,
                                       &FrameCountHint));

    RETURN_IF_FAILED(SampleAllocate(FrameSize,
                                    &Pattern));

    RETURN_IF_FAILED(LmqCreateMessage(FrameCountHint,
                                      &Message));

    for (USHORT Frame = 0; Frame < FrameCountHint; Frame++)
    {
        RtlFillMemory(Pattern,
                      FrameSize,
                      Frame);

        RETURN_IF_FAILED(LmqAppendFrame(Message,
                                        Pattern,
                                        FrameSize,
                                        LMQ_TIMESTAMP_NONE));
    }

    printf("Built a message with %hu frames:\n",
           FrameCountHint);

    RETURN_IF_FAILED(CheckFrames(Message,
                                 FrameCountHint,
                                 FrameSize,
                                 Pattern));

    RETURN_IF_FAILED(LmqPostMessage(Queue,
                                    &Message,
                                    0));

    USHORT ReceivedFrames{};

    RETURN_IF_FAILED(LmqReceiveMessage(Receiver,
                                       5000,
                                       &ReceivedFrames,
                                       nullptr,
                                       &Received));

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     ReceivedFrames != FrameCountHint,
                     "LmqReceiveMessage reported %hu frames, expected %hu.",
                     ReceivedFrames,
                     FrameCountHint);

    printf("\nReceived the message over TCP loopback. LmqReceiveMessage reported %hu frames:\n",
           ReceivedFrames);

    RETURN_IF_FAILED(CheckFrames(Received,
                                 FrameCountHint,
                                 FrameSize,
                                 Pattern));

    return S_OK;
}

static
void
PrintUsage (
    VOID
) noexcept

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: BufferLimits [-frames COUNT] [-bytes SIZE] [-port PORT] [-help]\n"
           "  -frames COUNT  Number of frames in the message, 1 to 256. Default: 4.\n"
           "  -bytes SIZE    Number of bytes in each frame, 1 to 65536. Default: 1000.\n"
           "  -port PORT     TCP port on 127.0.0.1 for the loopback exchange. Default: 5555.\n"
           "  -help, -?      Print this text.\n"
           "The sample runs both endpoints in one process. The port must be free.\n");
}

static
HRESULT
ParseValue (
    _In_ PCWSTR Text,
    _In_ UINT64 Maximum,
    _Out_ UINT64* Value
    ) noexcept

/*++

Routine Description:

    Parses a positive numeric option within its allowed range.

Arguments:

    Text    - Supplies the numeric option text.

    Maximum - Supplies the largest accepted value.

    Value   - Receives the parsed value.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(SampleParsePositiveInteger(Text,
                                                Value));

    RETURN_HR_IF_MSG(E_INVALIDARG,
                     *Value > Maximum,
                     "The value %llu is above the maximum of %llu.",
                     *Value,
                     Maximum);

    return S_OK;
}

static
HRESULT
ParseOptions (
    _In_ int Count,
    _In_reads_(Count) PWSTR* Arguments,
    _Out_ SAMPLE_OPTIONS* Options
    ) noexcept

/*++

Routine Description:

    Parses the frame count, frame size, and TCP port, or detects a request
    for help.

Arguments:

    Count     - Supplies the number of command-line arguments.

    Arguments - Supplies the command-line argument vector.

    Options   - Receives the options for the sample.

Return Value:

    HRESULT

    S_OK to run, S_FALSE for -help or -?, or an HRESULT failure for invalid
    input.

--*/

{
    Options->FrameCount = 4;
    Options->FrameSize = 1000;
    Options->Port = 5555;

    for (int Index = 1; Index < Count; Index += 2)
    {
        const PCWSTR Option{ *(Arguments + Index) };

        if ((CompareStringOrdinal(Option,
                                  -1,
                                  L"-help",
                                  -1,
                                  TRUE) == CSTR_EQUAL) ||
            (CompareStringOrdinal(Option,
                                  -1,
                                  L"-?",
                                  -1,
                                  TRUE) == CSTR_EQUAL))
        {
            return S_FALSE;
        }

        RETURN_HR_IF_MSG(E_INVALIDARG,
                         (Index + 1) >= Count,
                         "The option %ls needs a value.",
                         Option);

        const PCWSTR Value{ *(Arguments + Index + 1) };

        if (CompareStringOrdinal(Option,
                                 -1,
                                 L"-frames",
                                 -1,
                                 TRUE) == CSTR_EQUAL)
        {
            RETURN_IF_FAILED(ParseValue(Value,
                                        256,
                                        &Options->FrameCount));
        }
        else if (CompareStringOrdinal(Option,
                                      -1,
                                      L"-bytes",
                                      -1,
                                      TRUE) == CSTR_EQUAL)
        {
            RETURN_IF_FAILED(ParseValue(Value,
                                        65536,
                                        &Options->FrameSize));
        }
        else if (CompareStringOrdinal(Option,
                                      -1,
                                      L"-port",
                                      -1,
                                      TRUE) == CSTR_EQUAL)
        {
            RETURN_IF_FAILED(ParseValue(Value,
                                        65535,
                                        &Options->Port));
        }
        else
        {
            RETURN_HR_MSG(E_INVALIDARG,
                          "Unknown option: %ls.",
                          Option);
        }
    }

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nBufferLimits 1.0 - LwMQ Transport Buffer Limits Demo.\n\n");

    SAMPLE_OPTIONS Options{};

    const HRESULT Parsed{ LOG_IF_FAILED(ParseOptions(Count,
                                                     Arguments,
                                                     &Options)) };

    if (Parsed != S_OK)
    {
        PrintUsage();

        return FAILED(Parsed) ? 1 : 0;
    }

    const HRESULT Result{ LOG_IF_FAILED(Run(Options.FrameCount,
                                            Options.FrameSize,
                                            Options.Port)) };

    if (FAILED(Result))
    {
        printf("BufferLimits failed (HRESULT 0x%08lx).\n",
               Result);

        if (Result == HRESULT_FROM_WIN32(WSAEADDRINUSE))
        {
            printf("TCP port %llu is in use on 127.0.0.1. Select a free port with -port.\n",
                   Options.Port);
        }
        else if (Result == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
        {
            printf("No message arrived within 5 seconds.\n");
        }
    }

    return FAILED(Result) ? 1 : 0;
}
