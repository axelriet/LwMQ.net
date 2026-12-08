/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    MiniChatHMAC.cpp

Abstract:

    Simplistic peer-to-peer chat to demonstrate LwMQ's
    messaging functionality with message authentication
    codes prepended in a dedicated message frame.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (8-Apr-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-hash.h>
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

//
// Not the best example. Password storage and retrieval
// is out of scope for this sample, but in any case never
// store the password in the code!
//

static const CHAR g_SecretPassword[] = { "Password" };

//
// The HMAC key is encrypted at rest in this process.
//

static LMQ_KEY g_HmacKey;

int
main (
    int,
    const CHAR* Argv[]
    )
{
    printf("\nMiniChatHMAC IPC 1.0 - LwMQ Basic Messaging Demo with HMAC.\n"
           "Start two instances of MiniChatHMAC and start typing or pasting text.\n\n");

    CHECK(CanCreateGlobalNames(Argv[0]));

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    //
    // Derive a key from the password and protect it.
    //

    static_assert(sizeof(g_SecretPassword) > 1);

    CHECK(LmqStringToKeyA(&g_SecretPassword[0],
                          sizeof(g_SecretPassword),
                          &g_HmacKey));

    CHECK(LmqProtectKey(&g_HmacKey));

    //
    // Set up a bidirectional channel
    // with a transport and a send queue.
    //

    LMQ_CHANNEL Channel;

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          L"ipc://MiniChatHMAC-v1",
                          64 * 1024,
                          4,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          nullptr));

    LMQ_SENDQUEUE SendQueue;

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

    Computes the payload HMAC and posts it with the timestamped chat data.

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
    LMQ_HMAC Hmac{};
    LMQ_MESSAGE Message{};

    //
    // Compute the message authentication code.
    //

    CHECK_RETURN(LmqComputeHMAC(reinterpret_cast<const BYTE*>(MessagePayload),
                                MessagePayloadSizeBytes,
                                &g_HmacKey,
                                TRUE,
                                &Hmac));

    //
    // Create a message, hinting about 2 frames.
    //

    CHECK_RETURN(LmqCreateMessage(2,
                                  &Message));

    //
    // By convention for this app, put the HMAC in frame 0.
    //

    hr = LmqAppendFrame(Message,
                        reinterpret_cast<const BYTE*>(&Hmac),
                        sizeof(Hmac),
                        LMQ_TIMESTAMP_NONE);

    //
    // By convention for this app, put the payload in frame 1.
    //

    if (SUCCEEDED(hr))
    {
        hr = LmqAppendFrame(Message,
                            reinterpret_cast<const BYTE*>(MessagePayload),
                            MessagePayloadSizeBytes,
                            Timestamp);
    }

    //
    // Post the message.
    //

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
ReceiveOneMessage (
    _In_ LMQ_CHANNEL Channel,
    _In_ SIZE_T ExpectedPayloadSizeBytes,
    _In_ BOOL PrintData
    ) noexcept

/*++

Routine Description:

    Receives a chat message and verifies its payload HMAC.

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
    PCLMQ_HMAC Hmac{};
    const BYTE* Data{};
    USHORT FrameCount{};
    LMQ_MESSAGE Message{};
    SIZE_T DataSizeBytes{};

    CHECK_RETURN(LmqReceiveMessage(Channel,
                                   INFINITE,
                                   &FrameCount,
                                   nullptr,
                                   &Message));

    if (FrameCount != 2)
    {
        printf("The message has an unexpected number of frames: %d, should be 2 for this app.\n",
               FrameCount);

        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        RETURN_HR(E_FAIL);
    }

    //
    // By convention for this app, the HMAC is in frame 0.
    //

    const HRESULT FetchedHmac{ LmqGetFrameData(Message,
                                               0,
                                               PPCVOID(&Hmac),
                                               &DataSizeBytes,
                                               nullptr,
                                               nullptr) };

    if (FAILED(FetchedHmac))
    {
        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        CHECK_RETURN(FetchedHmac);
    }

    if (DataSizeBytes != sizeof(LMQ_HMAC))
    {
        printf("Frame 0 has an unexpected size, should be %zu for this app.\n",
               sizeof(LMQ_HMAC));

        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        RETURN_HR(E_FAIL);
    }

    //
    // By convention for this app, the payload is in frame 1.
    //

    const HRESULT FetchedData{ LmqGetFrameData(Message,
                                               1,
                                               PPCVOID(&Data),
                                               &DataSizeBytes,
                                               nullptr,
                                               nullptr) };

    if (FAILED(FetchedData))
    {
        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        CHECK_RETURN(FetchedData);
    }

    if (ExpectedPayloadSizeBytes && (DataSizeBytes != ExpectedPayloadSizeBytes))
    {
        printf("The message has an unexpected payload size: %zu, expected %zu\n",
               DataSizeBytes,
               ExpectedPayloadSizeBytes);

        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        RETURN_HR(E_FAIL);
    }

    //
    // Verify the message integrity and authenticity. A message that
    // fails the check still belongs to this function: dispose of it.
    //

    const HRESULT Verified{ LmqVerifyHMAC(Data,
                                          DataSizeBytes,
                                          &g_HmacKey,
                                          TRUE,
                                          Hmac) };

    if (FAILED(Verified))
    {
        //
        // WIL logging does not throw; C++ exceptions are disabled.
        //

#pragma warning(suppress: 26447)
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        CHECK_RETURN(Verified);
    }

    //
    // The message is authentic, sir! I concur, sir!
    //

    if (PrintData)
    {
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

        wprintf(L"%.*ls",
                Cch,
                reinterpret_cast<PCWSTR>(Data));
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

    Reads console lines and posts authenticated chat messages.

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

            CHECK(PostOneMessage(SendQueue,
                                 &Buffer[0],
                                 TextBytes,
                                 LMQ_TIMESTAMP_NONE));
        }
        else
        {
            printf("Input closed. This instance can still receive messages.\n");

            return 0;
        }
    }
}
