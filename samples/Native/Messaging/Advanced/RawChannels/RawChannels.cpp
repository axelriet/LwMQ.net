/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    RawChannels.cpp

Abstract:

    Simplistic peer-to-peer chat to test LwMQ's
    basic functionality with with raw channel
    buffer. The latency is printed.

    This sample demonstrate how to use LwMQ's
    raw channels and raw transport buffers.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (26-Mar-2026)

Environment:

    User Mode.

--*/

#define USE_PRECISE_BUT_SLOWER_TIMESTAMPS

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-messaging.h>

#pragma warning(disable: 26481) // Don't use pointer arithmetic.

HRESULT
SendOneBuffer (
    _In_ LMQ_TRANSPORT Transport,
    _In_ PCWSTR MessagePayload,
    _In_ SIZE_T MessagePayloadSizeBytes
    );

HRESULT
ReceiveOneBuffer (
    _In_ LMQ_TRANSPORT Transport,
    _In_ BOOL PrintData
    ) noexcept;

NTSTATUS
NTAPI
SenderThread (
    _In_ PVOID Param
    ) noexcept;

int
main (
    int,
    const CHAR* Argv[]
    )
{
    printf("\nRawChannels IPC 1.0 - LwMQ Raw Transport Buffer Demo.\n"
           "Start two instances of RawChannels and start typing or pasting text.\n");

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS

    g_TimingAdjustmentNs = ComputeTimingOverhead();

    printf("Using precise timestamps with a time adjustment of %.0fns.\n\n",
           g_TimingAdjustmentNs);

#endif

    CHECK(CanCreateGlobalNames(Argv[0]));

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    //
    // Set up a bidirectional raw channel.
    //

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          L"ipc://RawChannels-v1",
                          64 * 1024,
                          4,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          &Transport));

    //
    // Since we don't want any config or hint try opening
    // the IPC channel as a server. If that fails, open as
    // a client. This is not a good general strategy as the
    // server open can fail for many reasons.
    //

    if (FAILED(LOG_IF_FAILED(LmqOpenChannel(Channel,
                                            LMQ_CHANNELROLE_SERVER,
                                            LMQ_RECEIVEQUEUETYPE_NA,
                                            LMQ_QUEUECAPACITY_NA))))
    {
        CHECK(LmqOpenChannel(Channel,
                             LMQ_CHANNELROLE_CLIENT,
                             LMQ_RECEIVEQUEUETYPE_NA,
                             LMQ_QUEUECAPACITY_NA));
    }

    //
    // So far, so good. Technically we can send and
    // receive now, so let's send something and wait
    // for an answer as a first step.
    //

    CHECK(SendOneBuffer(Transport,
                        L"Hello",
                        sizeof(L"Hello")));

    CHECK(ReceiveOneBuffer(Transport,
                           FALSE));

    //
    // The channel looks like it's open for
    // business! We can pass our send queue to
    // a separate thread that handles input, and
    // we simply loop here and print anything we
    // receive.
    //

    HANDLE SenderHandle{};
    const HRESULT Started{ SampleCreateThread(SenderThread,
                                              Transport,
                                              &SenderHandle) };

    if (FAILED(Started))
    {
        LOG_IF_FAILED(Started);
        printf("Cannot start the input thread.\n");

        return 1;
    }

    CHECK(SampleClose(SenderHandle));

    while (TRUE)
    {
        CHECK(ReceiveOneBuffer(Transport,
                               TRUE));
    }

    //
    // In a real program we'd invent a special
    // message, say "EXIT" that would govern the
    // process to exit the loop, signal the sender
    // thread to exit, and close the channel.
    //

    return 0;
}

HRESULT
SendOneBuffer (
    _In_ LMQ_TRANSPORT Transport,
    _In_ PCWSTR MessagePayload,
    _In_ SIZE_T MessagePayloadSizeBytes
    )

/*++

Routine Description:

    Copies a payload into a raw transport buffer and sends it.

Arguments:

    Transport               - Supplies the transport handle.

    MessagePayload          - Supplies the UTF-16 text to copy to the raw
                              buffer.

    MessagePayloadSizeBytes - Supplies the payload size in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    PLMQ_TRANSPORTBUFFER TransportBuffer{};

    CHECK_RETURN(LmqRawChannelGetBuffer(Transport,
                                        INFINITE,
                                        &TransportBuffer));

    _Analysis_assume_(TransportBuffer != nullptr);

    const auto DisposeAndReturn = [&](HRESULT Status) noexcept -> HRESULT
    {
        CHECK_RETURN(LmqRawChannelDisposeBuffer(Transport,
                                                &TransportBuffer,
                                                FALSE));

        RETURN_IF_FAILED(Status);

        return Status;
    };

    //
    // Reserve the timestamp and the terminating WCHAR within the buffer.
    // The caller's byte count includes the terminator.
    //

    if ((TransportBuffer->BufferSizeBytes < (sizeof(ULONGLONG) + sizeof(WCHAR))) ||
        (MessagePayloadSizeBytes < sizeof(WCHAR)) ||
        ((MessagePayloadSizeBytes % sizeof(WCHAR)) != 0) ||
        ((MessagePayloadSizeBytes / sizeof(WCHAR)) > STRSAFE_MAX_CCH) ||
        (MessagePayloadSizeBytes > (TransportBuffer->BufferSizeBytes - sizeof(ULONGLONG))))
    {
        RETURN_HR(DisposeAndReturn(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)));
    }

    SIZE_T Length{};

    HRESULT hr{ StringCchLengthW(MessagePayload,
                                 MessagePayloadSizeBytes / sizeof(WCHAR),
                                 &Length) };

    if (FAILED(hr))
    {
        RETURN_HR(DisposeAndReturn(hr));
    }

    hr = StringCchCopyW(reinterpret_cast<WCHAR*>(&TransportBuffer->Buffer[8]),
                        (TransportBuffer->BufferSizeBytes - 8) / sizeof(WCHAR),
                        MessagePayload);

    if (FAILED(hr))
    {
        RETURN_HR(DisposeAndReturn(hr));
    }

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS
    *reinterpret_cast<ULONGLONG*>(&TransportBuffer->Buffer[0]) = RtlGetSystemTimePrecise();
#else
    *reinterpret_cast<ULONGLONG*>(&TransportBuffer->Buffer[0]) = SampleGetSystemTime();
#endif

    SIZE_T TextBytes{};
    SIZE_T TotalBytes{};

    CHECK_RETURN(SizeTAdd(Length,
                          1,
                          &TextBytes));

    CHECK_RETURN(SizeTMult(TextBytes,
                           sizeof(WCHAR),
                           &TextBytes));

    CHECK_RETURN(SizeTAdd(sizeof(ULONGLONG),
                          TextBytes,
                          &TotalBytes));

    TransportBuffer->BufferSizeBytes = TotalBytes;

    hr = LmqRawChannelSendBuffer(Transport,
                                 &TransportBuffer,
                                 FALSE);

    if (FAILED(hr))
    {
        RETURN_HR(DisposeAndReturn(hr));
    }

    return S_OK;
}

HRESULT
ReceiveOneBuffer (
    _In_ LMQ_TRANSPORT Transport,
    _In_ BOOL PrintData
    ) noexcept

/*++

Routine Description:

    Receives and releases a raw transport buffer, optionally printing its
    contents.

Arguments:

    Transport - Supplies the transport handle.

    PrintData - Specifies whether to print the received payload.

Return Value:

    HRESULT

    S_OK on success, S_FALSE if the buffer no longer belongs to the
    connection, or an HRESULT failure.

--*/

{
    PLMQ_TRANSPORTBUFFER TransportBuffer{};

    CHECK_RETURN(LmqRawChannelReceiveBuffer(Transport,
                                            INFINITE,
                                            &TransportBuffer));

    _Analysis_assume_(TransportBuffer != nullptr);

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS
    const ULONGLONG Now{ RtlGetSystemTimePrecise() };

#else
    const ULONGLONG Now{ SampleGetSystemTime() };

#endif

    static WCHAR Text[32 * 1024];
    ULONGLONG Sent{};
    HRESULT Status{ S_OK };

    if ((TransportBuffer->BufferSizeBytes < (sizeof(Sent) + sizeof(WCHAR))) ||
        (TransportBuffer->BufferSizeBytes > (64 * 1024)) ||
        (((TransportBuffer->BufferSizeBytes - sizeof(Sent)) % sizeof(WCHAR)) != 0))
    {
        Status = HRESULT_FROM_WIN32(ERROR_INVALID_DATA);
    }
    else
    {
        const PCWSTR Input{ reinterpret_cast<PCWSTR>(&TransportBuffer->Buffer[8]) };
        SIZE_T Length{};

        memcpy(&Sent,
               TransportBuffer->Buffer,
               sizeof(Sent));

        //
        // This StrSafe C helper returns an HRESULT and has no exception path.
        // Its declaration does not express noexcept.
        //

#pragma warning(suppress: 26447)

        Status = StringCchLengthW(Input,
                                  (TransportBuffer->BufferSizeBytes - sizeof(Sent)) / sizeof(WCHAR),
                                  &Length);

        if (SUCCEEDED(Status) && PrintData)
        {
            //
            // Keep display data until disposal confirms that this shared
            // buffer still belongs to the connection from which it was read.
            //

            //
            // The StrSafe copy helper also returns errors without throwing.
            //

#pragma warning(suppress: 26447)

            Status = StringCchCopyNW(&Text[0],
                                     ARRAYSIZE(Text),
                                     Input,
                                     Length);
        }
    }

    const HRESULT Disposed{ LmqRawChannelDisposeBuffer(Transport,
                                                       &TransportBuffer,
                                                       FALSE) };

    CHECK_RETURN(Disposed);

    if (Disposed == S_FALSE)
    {
        return S_FALSE;
    }

    CHECK_RETURN(Status);

    if (PrintData)
    {
        ULONGLONG ElapsedNs{};

        //
        // IntSafe reports overflow through HRESULT and does not throw.
        //

#pragma warning(suppress: 26447)
        CHECK_RETURN(ULongLongMult(Now - Sent,
                                   100,
                                   &ElapsedNs));

        wprintf(L"%8.1fus - %ls",
                (ElapsedNs - g_TimingAdjustmentNs) / 1000.0,
                &Text[0]);
    }

    return S_OK;
}

NTSTATUS
NTAPI
SenderThread (
    _In_ PVOID Param
    ) noexcept

/*++

Routine Description:

    Reads console input into raw transport buffers and sends them to the
    peer.

Arguments:

    Param - Supplies the transport handle used by the console sender.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    LMQ_TRANSPORT Transport{ static_cast<LMQ_TRANSPORT>(Param) };

    static_cast<void>(_setmode(_fileno(stdin),
                               _O_U16TEXT));

    //
    // Subtle cue saying we are connected.
    //

    printf("\n");

    while (TRUE)
    {
        //
        // There is a bit of code duplication in this sample to avoid
        // calling SendOneBuffer() which would require allocating
        // temporary space for the text string.
        //
        // Here we get a buffer and use it directly to store the
        // text so we don't need to worry about allocating 64KB.
        //
        // The general pattern is get buffer -> fill it -> send it
        // without intermediate copy. This is the way.
        //

        //
        // Get a buffer directly from the transport.
        //

        PLMQ_TRANSPORTBUFFER TransportBuffer{};

        CHECK(LmqRawChannelGetBuffer(Transport,
                                     INFINITE,
                                     &TransportBuffer));

        _Analysis_assume_(TransportBuffer != nullptr);

        //
        // Reserve 8 bytes at the front for the timestamp.
        //

        if (TransportBuffer->BufferSizeBytes < (sizeof(ULONGLONG) + sizeof(WCHAR)))
        {
            CHECK(LmqRawChannelDisposeBuffer(Transport,
                                             &TransportBuffer,
                                             FALSE));

            CHECK(E_UNEXPECTED);
        }

        const SIZE_T TextCapacity{ (TransportBuffer->BufferSizeBytes - sizeof(ULONGLONG)) / sizeof(WCHAR) };
        INT InputCapacity{};

        //
        // IntSafe reports overflow through HRESULT and does not throw.
        //

#pragma warning(suppress: 26447)
        CHECK(SizeTToInt(TextCapacity,
                         &InputCapacity));

        if (fgetws(reinterpret_cast<WCHAR*>(&TransportBuffer->Buffer[8]),
                   InputCapacity,
                   stdin) != nullptr)
        {
            //
            // Plant the 8-bytes timestamp at the start of the buffer.
            //

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS
            *reinterpret_cast<ULONGLONG*>(&TransportBuffer->Buffer[0]) = RtlGetSystemTimePrecise();
#else
            *reinterpret_cast<ULONGLONG*>(&TransportBuffer->Buffer[0]) = SampleGetSystemTime();
#endif

            SIZE_T TextBytes{};
            SIZE_T TotalBytes{};

            CHECK(SampleStringBytes(reinterpret_cast<PCWSTR>(&TransportBuffer->Buffer[8]),
                                    TextCapacity,
                                    true,
                                    &TextBytes));
#pragma warning(suppress: 26447)
            CHECK(SizeTAdd(sizeof(ULONGLONG),
                           TextBytes,
                           &TotalBytes));

            TransportBuffer->BufferSizeBytes = TotalBytes;

            CHECK(LmqRawChannelSendBuffer(Transport,
                                          &TransportBuffer,
                                          FALSE));
        }
        else
        {
            CHECK(LmqRawChannelDisposeBuffer(Transport,
                                             &TransportBuffer,
                                             FALSE));

            printf("Input closed. This instance can still receive messages.\n");

            return 0;
        }
    }
}
