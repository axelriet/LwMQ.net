/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    MultipartMessages.cpp

Abstract:

    An in-process message with copied and static frames, and a message reference.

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

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-common.h>

int
main (
    VOID
)
{
    printf("\nMultipartMessages 1.0 - LwMQ Message Frames Demo.\n\n");

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Sender{};
    LMQ_CHANNEL Receiver{};
    LMQ_SENDQUEUE Queue{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Sender));

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                           &Receiver));

    CHECK(LmqAddTransport(Sender,
                          L"inproc://MultipartMessages-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_SEND,
                          nullptr));

    CHECK(LmqAddTransport(Receiver,
                          L"inproc://MultipartMessages-v1",
                          0,
                          0,
                          0,
                          LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                          nullptr));

    CHECK(LmqAddSendQueue(Sender,
                          LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                          LMQ_SENDQUEUEPRIORITY_NORMAL,
                          LMQ_QUEUECAPACITY_UNBOUNDED,
                          &Queue));

    CHECK(LmqOpenChannel(Receiver,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                         LMQ_QUEUECAPACITY_UNBOUNDED));

    CHECK(LmqOpenChannel(Sender,
                         LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    LMQ_MESSAGE Message{};
    LMQ_MESSAGE Reference{};
    constexpr UINT64 Sequence{ 42 };
    static const CHAR Text[] = "A frame can refer to static data.";

    CHECK(LmqCreateMessage(2,
                           &Message));

    CHECK(LmqAppendFrame(Message,
                         &Sequence,
                         sizeof(Sequence),
                         0));

    //
    // Static data must stay valid and unchanged until all references are gone.
    // The copied frame has no such requirement.
    //

    CHECK(LmqAppendStaticFrame(Message,
                               &Text[0],
                               sizeof(Text),
                               0));

    CHECK(LmqCreateMessageRef(Message,
                              &Reference));

    CHECK(LmqPostMessage(Queue,
                         &Message,
                         0));

    CHECK(LmqPostMessage(Queue,
                         &Reference,
                         0));

    for (int Index = 0; Index < 2; Index++)
    {
        LMQ_MESSAGE Received{};
        USHORT FrameCount{};
        UINT64 PayloadSize{};

        CHECK(LmqReceiveMessage(Receiver,
                                5'000,
                                &FrameCount,
                                &PayloadSize,
                                &Received));

        printf("Message %d: %hu frames, %llu payload bytes.\n",
               Index + 1,
               FrameCount,
               PayloadSize);

        for (USHORT Frame = 0; Frame < FrameCount; Frame++)
        {
            UINT64 Size{};

            CHECK(LmqGetFrameData(Received,
                                  Frame,
                                  nullptr,
                                  &Size,
                                  nullptr,
                                  nullptr));

            printf("  Frame %hu: %llu bytes.\n",
                   Frame,
                   Size);
        }

        CHECK(LmqDisposeReceivedMessage(&Received));
    }

    CHECK(LmqCloseChannel(Sender,
                          5'000));

    CHECK(LmqCloseChannel(Receiver,
                          0));

    CHECK(LmqDestroyChannel(&Sender));
    CHECK(LmqDestroyChannel(&Receiver));
    CHECK(LmqTerminate());

    return 0;
}
