/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    RawPingPong.cpp

Abstract:

    A finite raw buffer request/reply exchange with explicit roles and lengths.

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

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nRawPingPong 1.0 - LwMQ Raw Buffer Exchange Demo.\n\n");

    if ((Argc < 2) ||
        (Argc > 3) ||
        ((CompareStringOrdinal(Argv[1],
                               -1,
                               L"server",
                               -1,
                               FALSE) != CSTR_EQUAL) &&
         (CompareStringOrdinal(Argv[1],
                               -1,
                               L"client",
                               -1,
                               FALSE) != CSTR_EQUAL)))
    {
        printf("Usage: RawPingPong <server|client> [transport URI]\n");
        printf("Start the server, then the client. Default: ipc://RawPingPong-v1\n");

        SamplePrintTransportSchemes(TRUE,
                                    TRUE);

        return 1;
    }

    const bool Server{ CompareStringOrdinal(Argv[1],
                                            -1,
                                            L"server",
                                            -1,
                                            FALSE) == CSTR_EQUAL };

    const PCWSTR Uri{ (Argc == 3) ? Argv[2] : L"ipc://RawPingPong-v1" };

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          Uri,
                          256,
                          4,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          &Transport));

    CHECK(LmqOpenChannel(Channel,
                         Server ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    //
    // The receive buffer belongs to the transport. Use a separate send buffer
    // for the reply, then dispose of the receive buffer before the next turn.
    //

    for (UINT32 Sequence = 0; Sequence < 100; Sequence++)
    {
        PLMQ_TRANSPORTBUFFER Received{};
        PLMQ_TRANSPORTBUFFER Outgoing{};

        if (Server)
        {
            CHECK(LmqRawChannelReceiveBuffer(Transport,
                                             30'000,
                                             &Received));

            _Analysis_assume_(Received != nullptr);
        }

        CHECK(LmqRawChannelGetBuffer(Transport,
                                     30'000,
                                     &Outgoing));

        _Analysis_assume_(Outgoing != nullptr);

        if (Outgoing->BufferSizeBytes < sizeof(Sequence))
        {
            PRINT_HR(E_UNEXPECTED);

            return 1;
        }

        if (Server)
        {
            if ((Received->BufferSizeBytes != sizeof(Sequence)) ||
                (memcmp(Received->Buffer,
                        &Sequence,
                        sizeof(Sequence)) != 0))
            {
                PRINT_HR(E_UNEXPECTED);

                return 1;
            }
        }

        memcpy(Outgoing->Buffer,
               &Sequence,
               sizeof(Sequence));

        Outgoing->BufferSizeBytes = sizeof(Sequence);

        CHECK(LmqRawChannelSendBuffer(Transport,
                                      &Outgoing,
                                      FALSE));

        if (!Server)
        {
            CHECK(LmqRawChannelReceiveBuffer(Transport,
                                             30'000,
                                             &Received));

            _Analysis_assume_(Received != nullptr);

            if ((Received->BufferSizeBytes != sizeof(Sequence)) ||
                (memcmp(Received->Buffer,
                        &Sequence,
                        sizeof(Sequence)) != 0))
            {
                PRINT_HR(E_UNEXPECTED);

                return 1;
            }
        }

        CHECK(LmqRawChannelDisposeBuffer(Transport,
                                         &Received,
                                         FALSE));
    }

    printf("100 request/reply buffer exchanges completed.\n");

    CHECK(LmqCloseChannel(Channel,
                          5'000));

    CHECK(LmqDestroyChannel(&Channel));
    CHECK(LmqTerminate());

    return 0;
}
