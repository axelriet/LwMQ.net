/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    MiniChatEx.cpp

Abstract:

    Simplistic peer-to-peer chat to demonstrate LwMQ's
    basic functionality with latency printing.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (23-Mar-2026)

Environment:

    User Mode.

--*/

#define USE_PRECISE_BUT_SLOWER_TIMESTAMPS

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-messaging.h>

HRESULT
PostOneMessage (
    _In_ LMQ_SENDQUEUE SendQueue,
    _In_ PCWSTR MessagePayload,
    _In_ SIZE_T MessagePayloadSizeBytes,
    _In_ ULONG64 Timestamp
    ) noexcept;

HRESULT
ReceiveOneMessage (
    _In_ LMQ_CHANNEL Channel,
    _In_ SIZE_T ExpectedPayloadSizeBytes,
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
    printf("\nMiniChatEx IPC 1.0 - LwMQ Basic Messaging Demo with Timing.\n"
           "Start two instances of MiniChatEx and start typing or pasting text.\n");

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS

    g_TimingAdjustmentNs = ComputeTimingOverhead();

    printf("Using precise timestamps with a time adjustment of %.0fns.\n\n",
           g_TimingAdjustmentNs);

#endif

    CHECK(CanCreateGlobalNames(Argv[0]));

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    //
    // Set up a bidirectional channel
    // with a transport and a send queue.
    //

    LMQ_CHANNEL Channel{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          L"ipc://MiniChatEx-v1",
                          64 * 1024,
                          4,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          nullptr));

    LMQ_SENDQUEUE SendQueue{};

    CHECK(LmqAddSendQueue(Channel,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &SendQueue));

    //
    // Since we don't want any config or hint try opening
    // the IPC channel as a server. If that fails, open as
    // a client. This is not a good general strategy as the
    // server open can fail for many reasons.
    //

    if (FAILED(LOG_IF_FAILED(LmqOpenChannel(Channel,
                                            LMQ_CHANNELROLE_SERVER,
                                            LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                            LMQ_QUEUECAPACITY_UNBOUNDED))))
    {
        CHECK(LmqOpenChannel(Channel,
                             LMQ_CHANNELROLE_CLIENT,
                             LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                             LMQ_QUEUECAPACITY_UNBOUNDED));
    }

    //
    // So far, so good. Technically we can send and
    // receive now, so let's send something and wait
    // for an answer as a first step.
    //

    CHECK(PostOneMessage(SendQueue,
                         L"Hello",
                         10,
                         LMQ_TIMESTAMP_NONE));

    CHECK(ReceiveOneMessage(Channel,
                            10,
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
                                              SendQueue,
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
        CHECK(ReceiveOneMessage(Channel,
                                0,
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
PostOneMessage (
    _In_ LMQ_SENDQUEUE SendQueue,
    _In_ PCWSTR MessagePayload,
    _In_ SIZE_T MessagePayloadSizeBytes,
    _In_ ULONG64 Timestamp
    ) noexcept

/*++

Routine Description:

    Posts a timestamped chat payload on the send queue.

Arguments:

    SendQueue               - Supplies the queue used to post the message.

    MessagePayload          - Supplies the UTF-16 message text.

    MessagePayloadSizeBytes - Supplies the payload size in bytes.

    Timestamp               - Supplies the timestamp carried by the frame or
                              segment.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    HRESULT hr{};
    LMQ_MESSAGE Message{};

    CHECK_RETURN(LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT,
                                  &Message));

    hr = LmqAppendFrame(Message,
                        reinterpret_cast<const BYTE*>(MessagePayload),
                        MessagePayloadSizeBytes,
                        Timestamp);

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(SendQueue,
                            &Message,
                            0);
    }

    if (FAILED(hr))
    {
        //
        // Messages that were never posted must be
        // destroyed.
        //

        CHECK_RETURN(LmqDestroyUnpostedMessage(&Message));

        CHECK_RETURN(hr);
    }

    return S_OK;
}

HRESULT
ReceiveOneMessage(_In_ LMQ_CHANNEL Channel,
                  _In_ SIZE_T ExpectedPayloadSizeBytes,
                  _In_ BOOL PrintData
) noexcept

/*++

Routine Description:

    Receives a chat message and measures elapsed time using the frame
    timestamp.

Arguments:

    Channel                  - Supplies the channel handle.

    ExpectedPayloadSizeBytes - Supplies the expected payload size in bytes.

    PrintData                - Specifies whether to print the received
                               payload.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    USHORT FrameCount{};
    LMQ_MESSAGE Message{};
    UINT64 PayloadSizeBytes{};

    CHECK_RETURN(LmqReceiveMessage(Channel,
                                   INFINITE,
                                   &FrameCount,
                                   &PayloadSizeBytes,
                                   &Message));

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS
    const ULONGLONG Now{ RtlGetSystemTimePrecise() };

#else
    const ULONGLONG Now{ SampleGetSystemTime() };

#endif

    if (PrintData)
    {
        PCWSTR Data{};
        ULONGLONG Sent{};
        SIZE_T DataSizeBytes{};

        const HRESULT Fetched{ LmqGetFrameData(Message,
                                               0,
                                               PPCVOID(&Data),
                                               &DataSizeBytes,
                                               &Sent,
                                               nullptr) };

        if (FAILED(Fetched))
        {
            //
            // WIL logging does not throw; C++ exceptions are disabled.
            //

#pragma warning(suppress: 26447)
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

            CHECK_RETURN(Fetched);
        }

        ULONGLONG ElapsedNs{};

        if (Sent != 0)
        {
            //
            // IntSafe returns a status and does not throw.
            //

#pragma warning(suppress: 26447)
            const HRESULT Scaled{ ULongLongMult(Now - Sent,
                                                100,
                                                &ElapsedNs) };

            if (FAILED(Scaled))
            {
                //
                // WIL logging does not throw; C++ exceptions are disabled.
                //

#pragma warning(suppress: 26447)
                LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

                CHECK_RETURN(Scaled);
            }
        }

        INT Cch{};

        //
        // IntSafe returns a status and does not throw.
        //

#pragma warning(suppress: 26447)
        const HRESULT Converted{ SizeTToInt(DataSizeBytes / sizeof(WCHAR),
                                            &Cch) };

        if (FAILED(Converted))
        {
            //
            // WIL logging does not throw; C++ exceptions are disabled.
            //

#pragma warning(suppress: 26447)
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

            CHECK_RETURN(Converted);
        }

        wprintf(L"%8.1fus - %.*ls",
                (ElapsedNs - g_TimingAdjustmentNs) / 1000.0,
                Cch,
                Data);
    }
    else
    {
        if (FrameCount != 1)
        {
            printf("The message has an unexpected number of frames: %d, should be 1 for this app.\n",
                   FrameCount);

            //
            // WIL logging does not throw; C++ exceptions are disabled.
            //

#pragma warning(suppress: 26447)
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

            RETURN_HR(E_FAIL);
        }

        if (ExpectedPayloadSizeBytes && (PayloadSizeBytes != ExpectedPayloadSizeBytes))
        {
            printf("The message has an unexpected payload size: %zu, expected %zu\n",
                   PayloadSizeBytes,
                   ExpectedPayloadSizeBytes);

            //
            // WIL logging does not throw; C++ exceptions are disabled.
            //

#pragma warning(suppress: 26447)
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

            RETURN_HR(E_FAIL);
        }
    }

    CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

    return S_OK;
}

NTSTATUS
NTAPI
SenderThread (
    _In_ PVOID Param
    ) noexcept

/*++

Routine Description:

    Reads chat lines from the console and posts them to the peer.

Arguments:

    Param - Supplies the sender thread context.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    LMQ_SENDQUEUE SendQueue{ static_cast<LMQ_SENDQUEUE>(Param) };

    static_cast<void>(_setmode(_fileno(stdin),
                               _O_U16TEXT));

    //
    // Subtle cue saying we are connected.
    //

    printf("\n");

    while (TRUE)
    {
        //
        // One line must fit the 64 KiB transport buffer with its encoding overhead.
        //

        static WCHAR Buffer[31 * 1024];

        if (fgetws(&Buffer[0],
                   _countof(Buffer),
                   stdin) != nullptr)
        {
            SIZE_T TextBytes{};

            CHECK(SampleStringBytes(&Buffer[0],
                                    ARRAYSIZE(Buffer),
                                    false,
                                    &TextBytes));

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS
            CHECK(PostOneMessage(SendQueue,
                                 &Buffer[0],
                                 TextBytes,
                                 LMQ_TIMESTAMP_USE_SYSTEMTIME_PRECISE));
#else
            CHECK(PostOneMessage(SendQueue,
                                 &Buffer[0],
                                 TextBytes,
                                 LMQ_TIMESTAMP_USE_SYSTEMTIME));
#endif
        }
        else
        {
            printf("Input closed. This instance can still receive messages.\n");

            return 0;
        }
    }
}
