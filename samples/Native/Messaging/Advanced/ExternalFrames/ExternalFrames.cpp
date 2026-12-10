/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    ExternalFrames.cpp

Abstract:

    Zero-copy external frames with acquire and release callbacks over TCP.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

    The server listens on the TCP loopback address 127.0.0.1 only.
    This needs no elevation and no firewall rule.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

constexpr UINT64 DEFAULT_COUNT{ 16 };
constexpr UINT64 DEFAULT_SIZE{ 1024 * 1024 };
constexpr UINT64 DEFAULT_PORT{ 5590 };

//
// The encoding adds a few bytes per frame. The transport buffers reserve
// this much room beyond the external frame.
//

constexpr SIZE_T ENCODING_HEADROOM{ 4096 };

//
// The application buffer lent to the messages, and the callback counters.
// LmqAppendExternalFrame() calls the callback with ACQUIRE_DATA on the
// calling thread. The channel service thread calls it with RELEASE_DATA.
//

struct FRAME_CONTEXT
{
    PVOID Buffer;
    UINT64 BufferSize;
    HANDLE ReleasedEvent;
    BOOL RefuseAcquire;
    volatile LONG Acquired;
    volatile LONG Released;
    volatile LONG Refused;
    volatile LONG Unexpected;
};

struct SERVER_CONTEXT
{
    PCWSTR Uri;
    SIZE_T BufferSize;
    UINT64 Count;
    UINT64 DataSize;
    UINT64 PayloadBytes;
    HRESULT Result;
};

HRESULT
REENTRANT_CALLBACK
FrameCallback (
    _In_ LQM_MESSAGECALLBACKREASON Reason,
    _In_opt_ PCVOID Data,
    _In_ UINT64 DataSize,
    _In_opt_ PVOID Context
    ) noexcept

/*++

Routine Description:

    Records when an externally owned frame can be released and signals the
    event.

Arguments:

    Reason   - Supplies the reason for the callback or notification.

    Data     - Supplies the buffer associated with the callback.

    DataSize - Supplies the data size in bytes.

    Context  - Supplies the externally owned frame's tracking record.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    const auto Frame{ static_cast<FRAME_CONTEXT*>(Context) };

    RETURN_HR_IF_NULL(E_POINTER,
                      Frame);

    //
    // LwMQ passes the pointer, the size, and the context given to
    // LmqAppendExternalFrame().
    //

    if ((Data != Frame->Buffer) || (DataSize != Frame->BufferSize))
    {
        InterlockedIncrement(&Frame->Unexpected);

        RETURN_HR_MSG(E_UNEXPECTED,
                      "The callback received another buffer.");
    }

    switch (Reason)
    {
    case ACQUIRE_DATA:

        //
        // LmqAppendExternalFrame() calls ACQUIRE_DATA before it returns. A
        // failure here becomes the result of LmqAppendExternalFrame(): the
        // frame is not appended, and no RELEASE_DATA follows.
        //

        if (Frame->RefuseAcquire)
        {
            InterlockedIncrement(&Frame->Refused);

            RETURN_HR_MSG(HRESULT_FROM_WIN32(ERROR_BUSY),
                          "The application refused to lend the buffer.");
        }

        InterlockedIncrement(&Frame->Acquired);

        return S_OK;

    case RELEASE_DATA:

        //
        // LwMQ does not read the buffer anymore. The channel service thread
        // calls RELEASE_DATA once per acquired frame, after it encoded the
        // message into a transport buffer. LmqDestroyUnpostedMessage() also
        // releases the frames of a message that was never posted, and
        // LmqAppendExternalFrame() releases the frame at once when the append
        // fails after a successful ACQUIRE_DATA. The application can change,
        // reuse, or free the buffer from now on.
        //

        InterlockedIncrement(&Frame->Released);

        RETURN_IF_NTSTATUS_FAILED(NtSetEvent(Frame->ReleasedEvent,
                                             nullptr));

        return S_OK;

    default:

        //
        // The header defines ACQUIRE_DATA and RELEASE_DATA only.
        //

        InterlockedIncrement(&Frame->Unexpected);

        RETURN_HR_MSG(E_INVALIDARG,
                      "The callback received an unknown reason.");
    }
}

HRESULT
WaitForRelease (
    _In_ HANDLE ReleasedEvent
    ) noexcept

/*++

Routine Description:

    Waits for the frame release callback with a bounded timeout.

Arguments:

    ReleasedEvent - Supplies the event signaled by the frame callback.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // Fixed 30-second timeout in native 100-nanosecond units.
    //

    LARGE_INTEGER Timeout{ .QuadPart = -300'000'000 };
    const NTSTATUS Status{ NtWaitForSingleObject(ReleasedEvent,
                                                 FALSE,
                                                 &Timeout) };

    RETURN_IF_NTSTATUS_FAILED(Status);

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                     Status == static_cast<NTSTATUS>(STATUS_TIMEOUT),
                     "The channel did not report RELEASE_DATA within 30 seconds.");

    return S_OK;
}

HRESULT
VerifyMessage (
    _In_ LMQ_MESSAGE Message,
    _In_ USHORT FrameCount,
    _In_ UINT64 Sequence,
    _In_ UINT64 DataSize
    ) noexcept

/*++

Routine Description:

    Verifies frame contents and sequence against the sample pattern.

Arguments:

    Message    - Supplies the message handle.

    FrameCount - Supplies the number of message frames.

    Sequence   - Supplies the message sequence number.

    DataSize   - Supplies the data size in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     FrameCount != 2,
                     "Unexpected frame count.");

    PCVOID Data{};

    UINT64 Size{};
    UINT64 Received{};

    RETURN_IF_FAILED(LmqGetFrameData(Message,
                                     0,
                                     &Data,
                                     &Size,
                                     nullptr,
                                     nullptr));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Data == nullptr) || (Size != sizeof(Received)),
                     "Unexpected sequence frame.");

    RtlCopyMemory(&Received,
                  Data,
                  sizeof(Received));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Received != Sequence,
                     "Unexpected sequence number.");

    //
    // The received message owns its copy of the data. The pattern confirms
    // that the whole buffer arrived unchanged.
    //

    ULONG64 Timestamp{};

    RETURN_IF_FAILED(LmqGetFrameData(Message,
                                     1,
                                     &Data,
                                     &Size,
                                     &Timestamp,
                                     nullptr));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Data == nullptr) || (Size != DataSize) || (Timestamp == 0),
                     "Unexpected data frame.");

    const auto Bytes{ static_cast<const BYTE*>(Data) };

    for (UINT64 Index = 0; Index < Size; Index++)
    {
        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         Bytes[Index] != LOBYTE(Sequence + Index),
                         "The data frame is corrupted.");
    }

    return S_OK;
}

HRESULT
ReceiveMessages (
    _In_ LMQ_CHANNEL Channel,
    _Inout_ SERVER_CONTEXT* Context
    ) noexcept

/*++

Routine Description:

    Receives, validates, and disposes of the messages expected by the
    server.

Arguments:

    Channel - Supplies the channel handle.

    Context - Supplies and receives the server's expected frame count and
              receive state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (UINT64 Sequence = 0; Sequence < Context->Count; Sequence++)
    {
        LMQ_MESSAGE Message{};
        USHORT FrameCount{};
        UINT64 PayloadSize{};

        RETURN_IF_FAILED(LmqReceiveMessage(Channel,
                                           30'000,
                                           &FrameCount,
                                           &PayloadSize,
                                           &Message));

        const HRESULT Verified{ VerifyMessage(Message,
                                              FrameCount,
                                              Sequence,
                                              Context->DataSize) };

        const HRESULT Disposed{ LmqDisposeReceivedMessage(&Message) };

        if (FAILED(Verified))
        {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
            LOG_IF_FAILED(Disposed);
            RETURN_HR(Verified);
        }

        RETURN_IF_FAILED(Disposed);

#pragma warning(suppress: 26447) // The intsafe helpers do not throw; C++ exceptions are disabled.
        RETURN_IF_FAILED(ULongLongAdd(Context->PayloadBytes,
                                      PayloadSize,
                                      &Context->PayloadBytes));
    }

    return S_OK;
}

NTSTATUS
NTAPI
ServerThread (
    _In_ PVOID Parameter
    ) noexcept

/*++

Routine Description:

    Opens the receiving channel and runs the server side of the exchange.

Arguments:

    Parameter - Supplies the server context for the receive loop.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    const auto Context{ static_cast<SERVER_CONTEXT*>(Parameter) };
    LMQ_CHANNEL Channel{};

    //
    // The server receives only. It listens on the loopback address, and the
    // client connects to it from the main thread.
    //

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          Context->Uri,
                          Context->BufferSize,
                          0,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                          nullptr));

    CHECK(LmqOpenChannel(Channel,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    Context->Result = ReceiveMessages(Channel,
                                      Context);

#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
    LOG_IF_FAILED(Context->Result);

    CHECK(LmqCloseChannel(Channel,
                          0));

    CHECK(LmqDestroyChannel(&Channel));

    return 0;
}

VOID
PrintUsage (
    VOID
) noexcept

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: ExternalFrames [-count MESSAGES] [-size BYTES] [-port PORT]\n\n"
           "  -count MESSAGES  Messages to send. Default: %llu.\n"
           "  -size BYTES      Size of the application buffer lent to each message. Default: %llu.\n"
           "  -port PORT       TCP port of the loopback server. Default: %llu.\n"
           "  -help, -?        Print this text.\n\n"
           "The server and the client run in this process, on two threads, over\n"
           "tcp://127.0.0.1:PORT. The loopback address needs no elevation and no firewall rule.\n",
           DEFAULT_COUNT,
           DEFAULT_SIZE,
           DEFAULT_PORT);
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nExternalFrames 1.0 - LwMQ Zero-Copy External Frames Demo.\n\n");

    UINT64 Count{ DEFAULT_COUNT };
    UINT64 Size{ DEFAULT_SIZE };
    UINT64 Port{ DEFAULT_PORT };

    for (int Index = 1; Index < Argc; Index++)
    {
        if ((CompareStringOrdinal(Argv[Index],
                                  -1,
                                  L"-help",
                                  -1,
                                  FALSE) == CSTR_EQUAL) ||
            (CompareStringOrdinal(Argv[Index],
                                  -1,
                                  L"-?",
                                  -1,
                                  FALSE) == CSTR_EQUAL))
        {
            PrintUsage();

            return 0;
        }

        UINT64* Value{};

        if (CompareStringOrdinal(Argv[Index],
                                 -1,
                                 L"-count",
                                 -1,
                                 FALSE) == CSTR_EQUAL)
        {
            Value = &Count;
        }
        else if (CompareStringOrdinal(Argv[Index],
                                      -1,
                                      L"-size",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Value = &Size;
        }
        else if (CompareStringOrdinal(Argv[Index],
                                      -1,
                                      L"-port",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Value = &Port;
        }

        if ((Value == nullptr) || ((Index + 1) >= Argc))
        {
            printf("Unknown option or missing value: %ls\n\n",
                   Argv[Index]);

            PrintUsage();

            return 1;
        }

        Index++;

        const HRESULT Parsed{ SampleParsePositiveInteger(Argv[Index],
                                                         Value) };

        if (FAILED(Parsed))
        {
            LOG_IF_FAILED(Parsed);

            printf("The value of %ls must be a positive number.\n\n",
                   Argv[Index - 1]);

            PrintUsage();

            return 1;
        }
    }

    if (Port > 65535)
    {
        printf("The port must be at most 65535.\n");

        return 1;
    }

    //
    // The callback counters are LONG values.
    //

    LONG Expected{};
    const HRESULT Counted{ ULongLongToLong(Count,
                                           &Expected) };

    if (FAILED(Counted))
    {
        LOG_IF_FAILED(Counted);

        printf("The count must be at most %ld.\n",
               LONG_MAX);

        return 1;
    }

    WCHAR Uri[32]{};

    CHECK(StringCchPrintfW(&Uri[0],
                           ARRAYSIZE(Uri),
                           L"tcp://127.0.0.1:%llu",
                           Port));

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    //
    // LwMQ does not fragment messages. The whole encoded message, the
    // sequence frame and the external frame, must fit in one transport
    // buffer of both channels.
    //

    LMQ_TRANSPORTBUFFERLIMITS Limits{};
    SIZE_T DataBytes{};
    SIZE_T BufferSize{};

    CHECK(LmqQueryTransportBufferLimits(&Uri[0],
                                        &Limits,
                                        sizeof(Limits)));

    CHECK(ULongLongToSizeT(Size,
                           &DataBytes));

    CHECK(SizeTAdd(DataBytes,
                   ENCODING_HEADROOM,
                   &BufferSize));

    if (BufferSize > Limits.MaxBufferSizeBytes)
    {
        printf("A transport buffer of %zu bytes exceeds the TCP limit of %zu bytes. Use a smaller -size.\n",
               BufferSize,
               Limits.MaxBufferSizeBytes);

        return 1;
    }

    USHORT InlineSize{};
    CHAR SizeText[32]{};
    CHAR BufferText[32]{};

    CHECK(LmqQueryMaxInlineFrameSize(&InlineSize));

    CHECK(SampleFormatUnsigned(Size,
                               &SizeText[0],
                               ARRAYSIZE(SizeText)));

    CHECK(SampleFormatUnsigned(BufferSize,
                               &BufferText[0],
                               ARRAYSIZE(BufferText)));

    printf("Transport: %ls, %s-byte buffers, %llu messages of %s external bytes.\n",
           &Uri[0],
           &BufferText[0],
           Count,
           &SizeText[0]);

    printf("LmqAppendFrame() copies the data into the message: up to %hu bytes inline, larger data in a separate allocation.\n"
           "An external frame is not copied into the message: LwMQ reads the application buffer\n"
           "when it encodes the message into a transport buffer, and reports RELEASE_DATA when it is done.\n\n",
           InlineSize);

    //
    // The application allocates the buffer and keeps it. LwMQ borrows it
    // from ACQUIRE_DATA to RELEASE_DATA.
    //

    FRAME_CONTEXT Frame{};

    CHECK(SampleAllocate(DataBytes,
                         &Frame.Buffer));

    CHECK(SampleCreateEvent(&Frame.ReleasedEvent));

    Frame.BufferSize = Size;

    SERVER_CONTEXT Server{ &Uri[0], BufferSize, Count, Size, 0, E_PENDING };
    HANDLE Thread{};

    CHECK(SampleCreateThread(ServerThread,
                             &Server,
                             &Thread));

    //
    // The successful create returned the handle; the wait only borrows it.
    //

    _Analysis_assume_(Thread != nullptr);

    LMQ_CHANNEL Client{};
    LMQ_SENDQUEUE Queue{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Client));

    CHECK(LmqAddTransport(Client,
                          &Uri[0],
                          BufferSize,
                          4,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_SEND,
                          nullptr));

    CHECK(LmqAddSendQueue(Client,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &Queue));

    CHECK(LmqOpenChannel(Client,
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    //
    // A refused acquisition. The callback fails ACQUIRE_DATA, so
    // LmqAppendExternalFrame() fails with the result of the callback. The
    // frame is not appended, no RELEASE_DATA follows, and the message stays
    // usable. The application destroys a message that it does not post.
    //

    LMQ_MESSAGE Message{};

    CHECK(LmqCreateMessage(2,
                           &Message));

    Frame.RefuseAcquire = TRUE;

    const HRESULT Refused{ LmqAppendExternalFrame(Message,
                                                  Frame.Buffer,
                                                  Size,
                                                  LMQ_TIMESTAMP_NONE,
                                                  FrameCallback,
                                                  &Frame) };

    Frame.RefuseAcquire = FALSE;

    USHORT FrameCount{};

    CHECK(LmqGetFrameCount(Message,
                           &FrameCount,
                           nullptr));

    CHECK(LmqDestroyUnpostedMessage(&Message));

    if ((Refused != HRESULT_FROM_WIN32(ERROR_BUSY)) || (FrameCount != 0))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("Refused ACQUIRE_DATA: LmqAppendExternalFrame() returned 0x%08lx, the message has %hu frames, no RELEASE_DATA.\n\n",
           Refused,
           FrameCount);

    //
    // Lend the same buffer to every message. The application writes the
    // buffer only while it owns it: before the post, and again after the
    // callback reported RELEASE_DATA. A larger application keeps a pool of
    // buffers in flight instead of waiting for each release.
    //

    const auto Bytes{ static_cast<PBYTE>(Frame.Buffer) };

    for (UINT64 Sequence = 0; Sequence < Count; Sequence++)
    {
        for (SIZE_T Index = 0; Index < DataBytes; Index++)
        {
            Bytes[Index] = LOBYTE(Sequence + Index);
        }

        CHECK_NT(NtClearEvent(Frame.ReleasedEvent));

        CHECK(LmqCreateMessage(2,
                               &Message));

        CHECK(LmqAppendFrame(Message,
                             &Sequence,
                             sizeof(Sequence),
                             LMQ_TIMESTAMP_NONE));

        CHECK(LmqAppendExternalFrame(Message,
                                     Frame.Buffer,
                                     Size,
                                     LMQ_TIMESTAMP_USE_SYSTEMTIME,
                                     FrameCallback,
                                     &Frame));

        CHECK(LmqPostMessage(Queue,
                             &Message,
                             0));

        //
        // The post transferred the message to LwMQ. The buffer must stay
        // valid and unchanged until RELEASE_DATA. The wait returns once the
        // channel service thread encoded the message into a transport
        // buffer and released the frame.
        //

        const HRESULT Released{ WaitForRelease(Frame.ReleasedEvent) };

        if (FAILED(Released))
        {
            printf("Message %llu: no RELEASE_DATA within 30 seconds. A message waits in the send queue until a peer connects.\n",
                   Sequence + 1);
        }

        CHECK(Released);

        printf("Message %llu: lent, encoded, and released.\n",
               Sequence + 1);
    }

    //
    // Every lent frame was released, so nothing in LwMQ refers to the buffer
    // anymore. The server thread ends after it verified the last message.
    //

    CHECK(SampleWait(Thread));
    CHECK(SampleClose(Thread));

    if (FAILED(Server.Result))
    {
        printf("The server did not receive and verify every message (HRESULT 0x%08lx).\n",
               Server.Result);
    }

    CHECK(Server.Result);

    CHECK(LmqCloseChannel(Client,
                          5'000));

    CHECK(LmqDestroyChannel(&Client));
    CHECK(SampleFree(&Frame.Buffer));
    CHECK(SampleClose(Frame.ReleasedEvent));

    CHAR PayloadText[32]{};

    CHECK(SampleFormatUnsigned(Server.PayloadBytes,
                               &PayloadText[0],
                               ARRAYSIZE(PayloadText)));

    printf("\nServer: received and verified %llu messages, %s payload bytes.\n",
           Count,
           &PayloadText[0]);

    printf("Callbacks: %ld ACQUIRE_DATA, %ld RELEASE_DATA, %ld refused ACQUIRE_DATA, %ld unexpected.\n",
           Frame.Acquired,
           Frame.Released,
           Frame.Refused,
           Frame.Unexpected);

    if ((Frame.Acquired != Expected) || (Frame.Released != Expected) || (Frame.Refused != 1) || (Frame.Unexpected != 0))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("The application owned the buffer the whole time. LwMQ borrowed it %ld times and released it %ld times.\n",
           Frame.Acquired,
           Frame.Released);

    CHECK(LmqTerminate());

    return 0;
}
