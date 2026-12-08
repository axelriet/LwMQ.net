/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    BoundedReceiveQueues.cpp

Abstract:

    Discard-oldest and discard-newest receive queues, and the capacity rules
    of LmqOpenChannel().

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    See docs/guide/samples.rst for environment variables and build steps.
    This in-process example needs no elevation or network configuration.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

//
// The receive queue capacity is a LONG. The burst limit keeps the unbounded run short.
//

constexpr UINT64 MAXIMUM_CAPACITY{ LONG_MAX };
constexpr UINT64 MAXIMUM_BURST{ 1'000'000 };

struct SAMPLE_ENDPOINTS
{
    LMQ_CHANNEL Sender;
    LMQ_CHANNEL Receiver;
    LMQ_SENDQUEUE Queue;
};

HRESULT
CreateEndpoints (
    _Out_ SAMPLE_ENDPOINTS* Endpoints
    ) noexcept

/*++

Routine Description:

    Creates the sender, receiver, and send queue for a receive policy test.

Arguments:

    Endpoints - Receives the sample's sender and receiver state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Endpoints = {};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Endpoints->Sender));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Endpoints->Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Endpoints->Sender,
                                     L"inproc://BoundedReceiveQueues-v1",
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddTransport(Endpoints->Receiver,
                                     L"inproc://BoundedReceiveQueues-v1",
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(Endpoints->Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Endpoints->Queue));

    return S_OK;
}

HRESULT
CloseEndpoints (
    _Inout_ SAMPLE_ENDPOINTS* Endpoints
    ) noexcept

/*++

Routine Description:

    Closes and destroys the test channels.

Arguments:

    Endpoints - Supplies and receives the sample's sender and receiver
                state.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqCloseChannel(Endpoints->Sender,
                                     5'000));

    RETURN_IF_FAILED(LmqCloseChannel(Endpoints->Receiver,
                                     0));

    RETURN_IF_FAILED(LmqDestroyChannel(&Endpoints->Sender));
    RETURN_IF_FAILED(LmqDestroyChannel(&Endpoints->Receiver));

    *Endpoints = {};

    return S_OK;
}

HRESULT
PostSequence (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT32 Sequence
    ) noexcept

/*++

Routine Description:

    Posts a single sequence number in a message.

Arguments:

    Queue    - Supplies the send queue handle.

    Sequence - Supplies the message sequence number.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(LmqCreateMessage(1,
                                      &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &Sequence,
                               sizeof(Sequence),
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        //
        // The unbounded send queue always has room: a zero timeout never waits.
        //

        hr = LmqPostMessage(Queue,
                            &Message,
                            0);
    }

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    return S_OK;
}

HRESULT
ReceiveSequence (
    _In_ LMQ_CHANNEL Receiver,
    _Out_ UINT32* Sequence
    ) noexcept

/*++

Routine Description:

    Copies the sequence number out of a received message and disposes of it.

Arguments:

    Receiver - Supplies the receiving channel handle.

    Sequence - Receives the message sequence number.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Sequence = 0;

    LMQ_MESSAGE Message{};
    USHORT Frames{};

    RETURN_IF_FAILED(LmqReceiveMessage(Receiver,
                                       5'000,
                                       &Frames,
                                       nullptr,
                                       &Message));

    PCVOID Data{};

    UINT64 Size{};
    HRESULT hr{ LmqGetFrameData(Message,
                                0,
                                &Data,
                                &Size,
                                nullptr,
                                nullptr) };

    if (SUCCEEDED(hr))
    {
        if ((Frames != 1) || (Data == nullptr) || (Size != sizeof(*Sequence)))
        {
            hr = E_UNEXPECTED;
        }
        else
        {
            RtlCopyMemory(Sequence,
                          Data,
                          sizeof(*Sequence));
        }
    }

    const HRESULT DisposeResult{ LmqDisposeReceivedMessage(&Message) };

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(DisposeResult);
        RETURN_HR(hr);
    }

    RETURN_IF_FAILED(DisposeResult);

    return S_OK;
}

HRESULT
ExpectEmpty (
    _In_ LMQ_CHANNEL Receiver
    ) noexcept

/*++

Routine Description:

    Checks that the receive queue has no pending message.

Arguments:

    Receiver - Supplies the receiving channel handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_MESSAGE Message{};
    const HRESULT hr{ LmqReceiveMessage(Receiver,
                                        0,
                                        nullptr,
                                        nullptr,
                                        &Message) };

    if (SUCCEEDED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));

        RETURN_HR_MSG(E_UNEXPECTED,
                      "The receive queue kept an extra message.");
    }

    RETURN_HR_IF(hr,
                 hr != HRESULT_FROM_WIN32(WAIT_TIMEOUT));

    return S_OK;
}

HRESULT
RunPolicy (
    _In_ PCSTR Name,
    _In_ LMQ_RECEIVEQUEUETYPE Type,
    _In_ LONG Capacity,
    _In_ UINT32 Burst
    ) noexcept

/*++

Routine Description:

    Sends a burst and verifies the sequences retained by the receive queue
    policy.

Arguments:

    Name     - Supplies the name used by the sample.

    Type     - Supplies the receive queue policy to verify.

    Capacity - Supplies the receive queue capacity in messages.

    Burst    - Supplies the number of messages posted in the test burst.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SAMPLE_ENDPOINTS Endpoints{};

    RETURN_IF_FAILED(CreateEndpoints(&Endpoints));

    RETURN_IF_FAILED(LmqOpenChannel(Endpoints.Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    Type,
                                    Capacity));

    RETURN_IF_FAILED(LmqOpenChannel(Endpoints.Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    //
    // The producer posts the whole burst while the consumer is busy elsewhere.
    // A bounded receive queue applies its policy to each arrival and never
    // blocks the producer. The flush returns when the inproc transport has
    // handed every message to the receive queue.
    //

    for (UINT32 Sequence = 1; Sequence <= Burst; Sequence++)
    {
        RETURN_IF_FAILED(PostSequence(Endpoints.Queue,
                                      Sequence));
    }

    RETURN_IF_FAILED(LmqFlushChannel(Endpoints.Sender,
                                     5'000));

    //
    // Discard oldest keeps the newest Capacity messages. Discard newest keeps
    // the first Capacity messages. An unbounded queue keeps all of them.
    //

    UINT32 Kept{ Burst };
    UINT32 First{ 1 };

    if (Type != LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED)
    {
        UINT32 Limit{};

#pragma warning(suppress: 26447) // The intsafe helpers do not throw; C++ exceptions are disabled.
        RETURN_IF_FAILED(LongToUInt(Capacity,
                                    &Limit));

        Kept = (Burst < Limit) ? Burst : Limit;
    }

    if (Type == LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST)
    {
        First = Burst - Kept + 1;
    }

    //
    // The consumer takes the survivors in arrival order, then confirms that
    // the queue is empty.
    //

    for (UINT32 Index = 0; Index < Kept; Index++)
    {
        UINT32 Sequence{};

        RETURN_IF_FAILED(ReceiveSequence(Endpoints.Receiver,
                                         &Sequence));

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         Sequence != (First + Index),
                         "The receive queue kept an unexpected message.");
    }

    RETURN_IF_FAILED(ExpectEmpty(Endpoints.Receiver));
    RETURN_IF_FAILED(CloseEndpoints(&Endpoints));

    printf("%-15s kept %u to %u (%u of %u). Verified.\n",
           Name,
           First,
           First + Kept - 1,
           Kept,
           Burst);

    return S_OK;
}

HRESULT
CheckCapacityRules (
    _In_ LONG Capacity
    ) noexcept

/*++

Routine Description:

    Checks which channel and queue combinations accept a bounded capacity.

Arguments:

    Capacity - Supplies the bounded receive queue capacity in messages.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SAMPLE_ENDPOINTS Endpoints{};

    RETURN_IF_FAILED(CreateEndpoints(&Endpoints));

    //
    // A discarding receive queue needs a capacity greater than zero: the type
    // selects what the full queue discards, the capacity selects when.
    //

    HRESULT hr{ LmqOpenChannel(Endpoints.Receiver,
                               LMQ_CHANNELROLE_SERVER,
                               LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST,
                               0) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     hr != E_INVALIDARG,
                     "Expected E_INVALIDARG for a discarding receive queue with capacity 0.");

    printf("Discard oldest with capacity 0: 0x%08lx (E_INVALIDARG). Verified.\n",
           hr);

    //
    // An unbounded receive queue takes LMQ_QUEUECAPACITY_NA. The capacity of
    // an unbounded queue is not a limit, and any other value is rejected.
    //

    hr = LmqOpenChannel(Endpoints.Receiver,
                        LMQ_CHANNELROLE_SERVER,
                        LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED,
                        Capacity);

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     hr != E_INVALIDARG,
                     "Expected E_INVALIDARG for an unbounded receive queue with a capacity.");

    printf("Unbounded with capacity %ld: 0x%08lx (E_INVALIDARG). Verified.\n",
           Capacity,
           hr);

    //
    // A rejected open changes nothing: the channel opens with valid arguments.
    //

    RETURN_IF_FAILED(LmqOpenChannel(Endpoints.Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_NA));

    RETURN_IF_FAILED(LmqOpenChannel(Endpoints.Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    RETURN_IF_FAILED(CloseEndpoints(&Endpoints));

    return S_OK;
}

HRESULT
ParseOption (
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

VOID
PrintUsage (
    VOID
) noexcept

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: BoundedReceiveQueues [-capacity N] [-burst N]\n"
           "  -capacity N  The number of messages a bounded receive queue holds (default 4, at most %llu).\n"
           "  -burst N     The number of messages the producer posts in one burst (default 12, at most %llu).\n"
           "  -help, -?    Print this text.\n",
           MAXIMUM_CAPACITY,
           MAXIMUM_BURST);
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nBoundedReceiveQueues 1.0 - LwMQ Bounded Receive Queue Demo.\n\n");

    LONG Capacity{ 4 };
    UINT32 Burst{ 12 };

    for (int Index = 1; Index < Argc; Index++)
    {
        const bool IsCapacity{ CompareStringOrdinal(Argv[Index],
                                                    -1,
                                                    L"-capacity",
                                                    -1,
                                                    FALSE) == CSTR_EQUAL };

        const bool IsBurst{ CompareStringOrdinal(Argv[Index],
                                                 -1,
                                                 L"-burst",
                                                 -1,
                                                 FALSE) == CSTR_EQUAL };

        if ((IsCapacity || IsBurst) && ((Index + 1) < Argc))
        {
            const UINT64 Maximum{ IsCapacity ? MAXIMUM_CAPACITY : MAXIMUM_BURST };
            UINT64 Value{};
            HRESULT Parsed{ ParseOption(Argv[++Index],
                                        Maximum,
                                        &Value) };

            if (SUCCEEDED(Parsed))
            {
                Parsed = IsCapacity ? ULongLongToLong(Value,
                                                      &Capacity) : ULongLongToUInt(Value,
                                                                                   &Burst);
            }

            if (FAILED(Parsed))
            {
                LOG_IF_FAILED(Parsed);

                printf("The value of %ls must be a positive number up to %llu.\n",
                       Argv[Index - 1],
                       Maximum);

                return 1;
            }
        }
        else
        {
            const bool IsHelp{ (CompareStringOrdinal(Argv[Index],
                                                     -1,
                                                     L"-help",
                                                     -1,
                                                     FALSE) == CSTR_EQUAL) ||
                               (CompareStringOrdinal(Argv[Index],
                                                     -1,
                                                     L"-?",
                                                     -1,
                                                     FALSE) == CSTR_EQUAL) };

            if (!IsHelp)
            {
                printf("Unknown option or missing value: %ls\n\n",
                       Argv[Index]);
            }

            PrintUsage();

            return IsHelp ? 0 : 1;
        }
    }

    printf("Capacity %ld, burst of %u messages. The consumer receives after the burst.\n\n",
           Capacity,
           Burst);

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    CHECK(RunPolicy("Discard oldest",
                    LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST,
                    Capacity,
                    Burst));

    CHECK(RunPolicy("Discard newest",
                    LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_NEWEST,
                    Capacity,
                    Burst));

    CHECK(RunPolicy("Unbounded",
                    LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED,
                    LMQ_QUEUECAPACITY_NA,
                    Burst));

    CHECK(CheckCapacityRules(Capacity));
    CHECK(LmqTerminate());

    printf("\nBoth discard policies and the capacity rules verified. QueuePolicies covers the send queues.\n");

    return 0;
}
