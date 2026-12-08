/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    SwitchMessages.cpp

Abstract:

    A finite message exchange through a buffer switch.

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

static
HRESULT
Send (
    LMQ_SENDQUEUE Queue,
    UINT32 Sequence
    ) noexcept

/*++

Routine Description:

    Posts a multipart message containing the sequence number and sample
    payload.

Arguments:

    Queue    - Supplies the send queue handle.

    Sequence - Supplies the message sequence number.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    CHECK_RETURN(LmqCreateMessage(2,
                                  &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &Sequence,
                               sizeof(Sequence),
                               Sequence) };

    if (SUCCEEDED(hr))
    {
        hr = LmqAppendStaticFrame(Message,
                                  "Switch message",
                                  sizeof("Switch message"),
                                  Sequence);
    }

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(Queue,
                            &Message,
                            0);
    }

    if (FAILED(hr))
    {
        //
        // A message that was not posted still belongs to the caller.
        //

#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    return S_OK;
}

static
HRESULT
Receive (
    LMQ_CHANNEL Channel,
    UINT32 Sequence
    ) noexcept

/*++

Routine Description:

    Verifies a received message against the expected sequence and payload.

Arguments:

    Channel  - Supplies the channel handle.

    Sequence - Supplies the message sequence number.

Return Value:

    HRESULT

    An HRESULT indicating the result of the operation.

--*/

{
    LMQ_MESSAGE Message{};
    USHORT Frames{};
    UINT64 Payload{};

    CHECK_RETURN(LmqReceiveMessage(Channel,
                                   30'000,
                                   &Frames,
                                   &Payload,
                                   &Message));

    HRESULT Result{ E_UNEXPECTED };

    if ((Frames == 2) && (Payload == sizeof(Sequence) + sizeof("Switch message")))
    {
        PCVOID Data{};
        UINT64 Size{};
        ULONG64 Timestamp{};

        Result = LmqGetFrameData(Message,
                                 0,
                                 &Data,
                                 &Size,
                                 &Timestamp,
                                 nullptr);

        if (SUCCEEDED(Result))
        {
            Result = ((Data != nullptr) &&
                      (Size == sizeof(Sequence)) &&
                      (Timestamp == Sequence) &&
                      (memcmp(Data,
                              &Sequence,
                              sizeof(Sequence)) == 0)) ? S_OK : E_UNEXPECTED;
        }

        if (SUCCEEDED(Result))
        {
            Result = LmqGetFrameData(Message,
                                     1,
                                     &Data,
                                     &Size,
                                     &Timestamp,
                                     nullptr);

            if (SUCCEEDED(Result))
            {
                Result = ((Data != nullptr) &&
                          (Size == sizeof("Switch message")) &&
                          (Timestamp == Sequence) &&
                          (memcmp(Data,
                                  "Switch message",
                                  sizeof("Switch message")) == 0)) ? S_OK : E_UNEXPECTED;
            }
        }
    }

    CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

    RETURN_IF_FAILED(Result);

    return Result;
}

static
HRESULT
ReceivePostedMessage (
    LMQ_CHANNEL Channel
    ) noexcept

/*++

Routine Description:

    Receives, prints, and disposes of a message posted by the switch.

Arguments:

    Channel - Supplies the channel handle.

Return Value:

    HRESULT

    An HRESULT indicating the result of the operation.

--*/

{
    LMQ_MESSAGE Message{};
    USHORT Frames{};
    UINT64 Payload{};

    CHECK_RETURN(LmqReceiveMessage(Channel,
                                   30'000,
                                   &Frames,
                                   &Payload,
                                   &Message));

    HRESULT Result{ E_UNEXPECTED };

    if ((Frames == 1) && (Payload >= sizeof(WCHAR)) && (Payload <= 256) && ((Payload % sizeof(WCHAR)) == 0))
    {
        PCVOID Data{};
        UINT64 Size{};

        Result = LmqGetFrameData(Message,
                                 0,
                                 &Data,
                                 &Size,
                                 nullptr,
                                 nullptr);

        if (SUCCEEDED(Result))
        {
            if ((Data != nullptr) && (Size == Payload))
            {
                const PCWSTR Text{ static_cast<PCWSTR>(Data) };

                if (Text[(Size / sizeof(WCHAR)) - 1] == L'\0')
                {
                    const int Cch{ __pragma(warning(suppress:26472)) static_cast<int>((Size / sizeof(WCHAR)) - 1) };

                    wprintf(L"Local switch message received: %.*ls\n",
                            Cch,
                            Text);
                }
                else
                {
                    Result = E_UNEXPECTED;
                }
            }
            else
            {
                Result = E_UNEXPECTED;
            }
        }
    }

    CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

    RETURN_IF_FAILED(Result);

    return Result;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nSwitchMessages 1.0 - LwMQ Message Relay Demo.\n\n");

    if ((Argc != 3) ||
        ((CompareStringOrdinal(Argv[1],
                               -1,
                               L"server",
                               -1,
                               FALSE) != CSTR_EQUAL) &&
         (CompareStringOrdinal(Argv[1],
                               -1,
                               L"client",
                               -1,
                               FALSE) != CSTR_EQUAL) &&
         (CompareStringOrdinal(Argv[1],
                               -1,
                               L"-receive",
                               -1,
                               FALSE) != CSTR_EQUAL)))
    {
        printf("Usage: SwitchMessages <server|client|-receive> <transport URI>\n");
        printf("-receive listens for one local message from TransportSwitch -post TEXT (up to 126 characters).\n");
        printf("Use 256-byte buffers on every port of TransportSwitch.\n");

        SamplePrintTransportSchemes(FALSE,
                                    FALSE);

        return 1;
    }

    const bool Posted{ CompareStringOrdinal(Argv[1],
                                            -1,
                                            L"-receive",
                                            -1,
                                            FALSE) == CSTR_EQUAL };

    const bool Server{ Posted || (CompareStringOrdinal(Argv[1],
                                                       -1,
                                                       L"server",
                                                       -1,
                                                       FALSE) == CSTR_EQUAL) };

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_SENDQUEUE Queue{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          Argv[2],
                          256,
                          Posted ? 0 : 4,
                          4,
                          Posted ? LMQ_TRANSPORTCREATIONFLAGS_RECEIVE : LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          nullptr));

    if (!Posted)
    {
        CHECK(LmqAddSendQueue(Channel,
                              LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                              LMQ_SENDQUEUEPRIORITY_NORMAL,
                              LMQ_QUEUECAPACITY_UNBOUNDED,
                              &Queue));
    }

    CHECK(LmqOpenChannel(Channel,
                         Server ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    if (Posted)
    {
        CHECK(ReceivePostedMessage(Channel));
    }
    else
    {
        for (UINT32 Sequence = 0; Sequence < 100; Sequence++)
        {
            if (Server)
            {
                CHECK(Receive(Channel,
                              Sequence));
            }

            CHECK(Send(Queue,
                       Sequence));

            if (!Server)
            {
                CHECK(Receive(Channel,
                              Sequence));
            }
        }
    }

    if (!Posted)
    {
        CHECK(LmqFlushChannel(Channel,
                              30'000));
    }

    //
    // Let the last reply reach its peer before this finite server exits. Flush
    // hands buffers to the transport; it is not a peer acknowledgment.
    //

    if (Server && !Posted)
    {
        Sleep(250);
    }

    if (!Posted)
    {
        printf("100 request/reply messages completed; frames and timestamps verified.\n");
    }

    CHECK(LmqCloseChannel(Channel,
                          5'000));

    CHECK(LmqDestroyChannel(&Channel));
    CHECK(LmqTerminate());

    return 0;
}
