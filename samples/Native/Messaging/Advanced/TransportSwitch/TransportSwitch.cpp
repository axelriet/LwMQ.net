/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    TransportSwitch.cpp

Abstract:

    Opaque buffer forwarding across transport boundaries.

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
int
RunEndpoint (
    _In_ bool Receiver,
    _In_ PCWSTR Uri
    ) noexcept

/*++

Routine Description:

    Runs a finite sender or receiver to exercise forwarding through the
    switch.

    These finite peers exercise the relay. They exchange buffers through a
    RAW_ONE_TO_ONE endpoint; the channel below performs all forwarding.

Arguments:

    Receiver - Specifies whether to run the receiving endpoint.

    Uri      - Supplies the transport URI.

Return Value:

    int

    Zero on success or one if the role or payload check fails.

--*/

{
    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          Uri,
                          256,
                          Receiver ? 0 : 4,
                          Receiver ? 4 : 0,
                          Receiver ? LMQ_TRANSPORTCREATIONFLAGS_RECEIVE : LMQ_TRANSPORTCREATIONFLAGS_SEND,
                          &Transport));

    CHECK(LmqOpenChannel(Channel,
                         Receiver ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    UINT32 Sequence{};

    while (Sequence < 100)
    {
        PLMQ_TRANSPORTBUFFER Buffer{};

        if (Receiver)
        {
            CHECK(LmqRawChannelReceiveBuffer(Transport,
                                             30'000,
                                             &Buffer));

            _Analysis_assume_(Buffer != nullptr);

            const bool Valid{ (Buffer->BufferSizeBytes == sizeof(Sequence)) &&
                              (memcmp(Buffer->Buffer,
                                      &Sequence,
                                      sizeof(Sequence)) == 0) };

            const HRESULT DisposeResult{ LmqRawChannelDisposeBuffer(Transport,
                                                                    &Buffer,
                                                                    FALSE) };

            CHECK(DisposeResult);

            if (DisposeResult == S_FALSE)
            {
                continue;
            }

            if (!Valid)
            {
                printf("A received buffer has an unexpected size or sequence number.\n");

                return 1;
            }
        }
        else
        {
            CHECK(LmqRawChannelGetBuffer(Transport,
                                         30'000,
                                         &Buffer));

            _Analysis_assume_(Buffer != nullptr);

            if (Buffer->BufferSizeBytes < sizeof(Sequence))
            {
                CHECK(LmqRawChannelDisposeBuffer(Transport,
                                                 &Buffer,
                                                 FALSE));

                PRINT_HR(E_UNEXPECTED);

                return 1;
            }

            memcpy(Buffer->Buffer,
                   &Sequence,
                   sizeof(Sequence));

            Buffer->BufferSizeBytes = sizeof(Sequence);

            CHECK(LmqRawChannelSendBuffer(Transport,
                                          &Buffer,
                                          FALSE));
        }

        Sequence++;
    }

    if (Receiver)
    {
        printf("100 buffers received and verified.\n");
    }
    else
    {
        //
        // There is no reply path. A flush is not a peer acknowledgment: keep
        // the sender open until the user confirms that all receivers finished.
        //

        printf("100 buffers sent. Press Enter after all receivers finish.\n");

        static_cast<void>(getchar());
    }

    CHECK(LmqCloseChannel(Channel,
                          0));

    CHECK(LmqDestroyChannel(&Channel));
    CHECK(LmqTerminate());

    return 0;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nTransportSwitch 1.0 - LwMQ Buffer Relay Demo.\n\n");

    if ((Argc > 1) &&
        ((CompareStringOrdinal(Argv[1],
                               -1,
                               L"-send",
                               -1,
                               FALSE) == CSTR_EQUAL) ||
         (CompareStringOrdinal(Argv[1],
                               -1,
                               L"-receive",
                               -1,
                               FALSE) == CSTR_EQUAL)))
    {
        if (Argc != 3)
        {
            printf("Usage: TransportSwitch <-send|-receive> <URI>\n");

            SamplePrintTransportSchemes(TRUE,
                                        FALSE);

            return 1;
        }

        return RunEndpoint(CompareStringOrdinal(Argv[1],
                                                -1,
                                                L"-receive",
                                                -1,
                                                FALSE) == CSTR_EQUAL,
                           Argv[2]);
    }

    int FirstArgument{ 1 };
    bool OneToMany{};
    bool Raw{};
    PCWSTR PostText{};

    while (FirstArgument < Argc)
    {
        if (CompareStringOrdinal(Argv[FirstArgument],
                                 -1,
                                 L"-one-to-many",
                                 -1,
                                 FALSE) == CSTR_EQUAL)
        {
            OneToMany = true;
        }
        else if (CompareStringOrdinal(Argv[FirstArgument],
                                      -1,
                                      L"-raw",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Raw = true;
        }
        else if ((CompareStringOrdinal(Argv[FirstArgument],
                                       -1,
                                       L"-post",
                                       -1,
                                       FALSE) == CSTR_EQUAL) &&
                 (PostText == nullptr) &&
                 ((FirstArgument + 1) < Argc))
        {
            PostText = Argv[++FirstArgument];
        }
        else
        {
            break;
        }

        FirstArgument++;
    }

    const int FirstPort{ FirstArgument + 1 };

    if ((Argc < (FirstPort + 6)) || ((Argc - FirstPort) % 3 != 0))
    {
        printf("Usage: TransportSwitch [-one-to-many] [-raw] [-post TEXT] <buffer bytes> <listen|connect> <rx|tx|both> <URI> ...\n");
        printf("       TransportSwitch <-send|-receive> <URI>\n");
        printf("One-to-many mode needs exactly one receive-capable port and at least one send-capable port.\n");
        printf("The receiving port may use rx or both; every other port must use tx.\n");
        printf("Default: MANY_TO_MANY. -raw selects RAW_MANY_TO_MANY; -one-to-many selects either ONE_TO_MANY variant.\n");
        printf("-post broadcasts one local message; use only with the default MANY_TO_MANY type.\n");
        printf("Use SwitchMessages -receive <URI> to receive that message.\n");
        printf("Example: TransportSwitch 256 listen both tcp://127.0.0.1:5555 connect both npipe://SwitchPeer\n");

        SamplePrintTransportSchemes(TRUE,
                                    FALSE);

        return 1;
    }

    if ((PostText != nullptr) && (Raw || OneToMany))
    {
        printf("Local message posting needs the default MANY_TO_MANY type.\n");

        return 1;
    }

    SIZE_T PostBytes{};

    if (PostText != nullptr)
    {
        //
        // 126 characters plus the terminator: 254 bytes leave room for the
        // two-byte single-frame header in a 256-byte transport buffer.
        //

        const HRESULT TextResult{ SampleStringBytes(PostText,
                                                    127,
                                                    true,
                                                    &PostBytes) };

        if (FAILED(TextResult))
        {
            LOG_IF_FAILED(TextResult);

            printf("The local message must be at most 126 characters.\n");

            return 1;
        }
    }

    UINT64 ParsedSize{};
    const HRESULT Parsed{ SampleParsePositiveInteger(Argv[FirstArgument],
                                                     &ParsedSize) };

    if (FAILED(Parsed) || (ParsedSize == UINT64_MAX))
    {
        LOG_IF_FAILED(Parsed);

        printf("Buffer size must be a positive number of bytes.\n");

        return 1;
    }

    SIZE_T BufferSize{};

    CHECK(ULongLongToSizeT(ParsedSize,
                           &BufferSize));

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};

    const LMQ_CHANNELTYPE Type{ OneToMany ? (Raw ? LMQ_CHANNELTYPE_RAW_ONE_TO_MANY : LMQ_CHANNELTYPE_ONE_TO_MANY) :
                                           (Raw ? LMQ_CHANNELTYPE_RAW_MANY_TO_MANY : LMQ_CHANNELTYPE_MANY_TO_MANY) };

    CHECK(LmqCreateChannel(Type,
                           &Channel));

    for (int Index = FirstPort; Index < Argc; Index += 3)
    {
        const bool Listen{ CompareStringOrdinal(Argv[Index],
                                                -1,
                                                L"listen",
                                                -1,
                                                FALSE) == CSTR_EQUAL };

        const bool Connect{ CompareStringOrdinal(Argv[Index],
                                                 -1,
                                                 L"connect",
                                                 -1,
                                                 FALSE) == CSTR_EQUAL };

        UINT32 Flags{};

        if (CompareStringOrdinal(Argv[Index + 1],
                                 -1,
                                 L"rx",
                                 -1,
                                 FALSE) == CSTR_EQUAL)
        {
            Flags = LMQ_TRANSPORTCREATIONFLAGS_RECEIVE;
        }
        else if (CompareStringOrdinal(Argv[Index + 1],
                                      -1,
                                      L"tx",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Flags = LMQ_TRANSPORTCREATIONFLAGS_SEND;
        }
        else if (CompareStringOrdinal(Argv[Index + 1],
                                      -1,
                                      L"both",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Flags = LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE;
        }

        if ((!Listen && !Connect) || (Flags == 0))
        {
            printf("Each port needs a listen or connect role and rx, tx, or both directions.\n");

            return 1;
        }

        LMQ_TRANSPORT Transport{};

        CHECK(LmqAddTransport(Channel,
                              Argv[Index + 2],
                              BufferSize,
                              (Flags & LMQ_TRANSPORTCREATIONFLAGS_SEND) ? 4 : 0,
                              (Flags & LMQ_TRANSPORTCREATIONFLAGS_RECEIVE) ? 4 : 0,
                              Flags,
                              &Transport));

        CHECK(LmqSetTransportRole(Transport,
                                  Listen ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT));

        printf("%ls %ls %ls\n",
               Argv[Index],
               Argv[Index + 1],
               Argv[Index + 2]);
    }

    LMQ_SENDQUEUE Queue{};

    if (PostText != nullptr)
    {
        CHECK(LmqAddSendQueue(Channel,
                              LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                              LMQ_SENDQUEUEPRIORITY_NORMAL,
                              LMQ_QUEUECAPACITY_UNBOUNDED,
                              &Queue));
    }

    CHECK(LmqOpenChannel(Channel,
                         LMQ_CHANNELROLE_SERVER,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    if (PostText != nullptr)
    {
        LMQ_MESSAGE Message{};

        CHECK(LmqCreateMessage(1,
                               &Message));

        CHECK(LmqAppendFrame(Message,
                             PostText,
                             PostBytes,
                             0));

        CHECK(LmqPostMessage(Queue,
                             &Message,
                             0));

        printf("Local message posted to all writable ports. Wait for the receivers before stopping.\n");
    }

    //
    // All four forwarding types relay opaque buffers without decoding their
    // messages. MANY_TO_MANY can also accept local messages through an optional
    // send queue. The other three forwarding types have no application queues.
    // Transit traffic does not need an application receive loop. A many-to-many
    // channel copies each ingress to all other writable ports. A one-to-many
    // channel copies its sole receiving port to the other writable ports.
    // A slow or absent destination applies backpressure. A flush
    // is not a peer acknowledgment; wait for finite peers to finish before
    // stopping the relay.
    //

    printf("Forwarding buffers. Press Enter to stop.\n");

    static_cast<void>(getchar());

    CHECK(LmqCloseChannel(Channel,
                          0));

    CHECK(LmqDestroyChannel(&Channel));
    CHECK(LmqTerminate());

    printf("Switch stopped.\n");

    return 0;
}
