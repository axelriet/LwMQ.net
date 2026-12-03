/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    IpcDirect.cpp

Abstract:

    IPC Direct message exchange between two processes. The single-producer
    run uses a borrowed receive. The eight-producer run assigns a separate
    queue to each sending thread and uses retained receives.

Environment:

    User Mode.

--*/

#include <api-lwmq-messaging.h>

#include <api-lwmq-samples-common.h>

#pragma warning(push)
#pragma warning(disable: 26400 26401 26403 26409 26426 26429 26432 26436 26440 26446 26447 26455 26457 26460 26461 26462 26471 26472 26473 26474 26481 26482 26485 26490 26492 26493 26496 26497 26814 26826 28182)
#include <wil/resource.h>
#pragma warning(pop)

constexpr ULONG ProducerLimit = 8;
constexpr ULONG MessagesPerProducer = 128;
constexpr UINT32 TimeoutMs = 15'000;

struct SAMPLE_MESSAGE
{
    ULONG Producer;
    ULONG Sequence;
};

struct PRODUCER_CONTEXT
{
    HANDLE Start;
    LMQ_SENDQUEUE Queue;
    ULONG Producer;
    HRESULT Result;
};

struct RECEIVE_STATE
{
    ULONG Producers;
    ULONG Next[ProducerLimit];
    HRESULT Result;
};

static
HRESULT
LmqiSendMessages (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ ULONG Producer
    ) noexcept
{
    for (ULONG Sequence = 0; Sequence < MessagesPerProducer; ++Sequence)
    {
        const SAMPLE_MESSAGE Message{ Producer, Sequence };

        RETURN_IF_FAILED(LmqWriteIpcDirectMessage(Queue,
                                                  &Message,
                                                  sizeof(Message),
                                                  LMQ_TIMESTAMP_NONE,
                                                  TimeoutMs));
    }

    return S_OK;
}

static
NTSTATUS
NTAPI
LmqiProducerThread (
    _In_ PVOID Parameter
    ) noexcept
{
    const auto Context{ static_cast<PRODUCER_CONTEXT*>(Parameter) };
    Context->Result = SampleWait(Context->Start);

    if (SUCCEEDED(Context->Result))
    {
        Context->Result = LmqiSendMessages(Context->Queue,
                                           Context->Producer);
    }

    return 0;
}

static
HRESULT
LmqiSendFromThreads (
    _In_reads_(ProducerLimit) const LMQ_SENDQUEUE* Queues
    ) noexcept
{
    HANDLE Start{};
    HANDLE Threads[ProducerLimit]{};
    PRODUCER_CONTEXT Contexts[ProducerLimit]{};
    ULONG Started{};
    BOOL Released{};
    BOOL Joined{};

    RETURN_IF_FAILED(SampleCreateEvent(&Start));

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (!Released)
        {
            LOG_IF_NTSTATUS_FAILED(NtSetEvent(Start, nullptr));
        }

        for (HANDLE Thread : Threads)
        {
            if (Thread != nullptr)
            {
                if (!Joined)
                {
                    LOG_IF_FAILED(SampleWait(Thread));
                }

                LOG_IF_FAILED(SampleClose(Thread));
            }
        }

        LOG_IF_FAILED(SampleClose(Start));
    })};

    // Give each producer a queue before releasing all threads.
    for (auto& Context : Contexts)
    {
        Context = { Start, Queues[Started], Started, E_UNEXPECTED };

#pragma warning(suppress: 26446 26482) // One handle per context; Started is less than ProducerLimit.
        HANDLE* const Thread{ &Threads[Started] };

        RETURN_IF_FAILED(SampleCreateThread(LmqiProducerThread,
                                            &Context,
                                            Thread));

        ++Started;
    }

    RETURN_IF_NTSTATUS_FAILED(NtSetEvent(Start, nullptr));

    Released = TRUE;

    RETURN_IF_FAILED(SampleWaitAll(&Threads[0], Started));

    Joined = TRUE;

    for (const auto& Context : Contexts)
    {
        RETURN_IF_FAILED(Context.Result);
    }

    return S_OK;
}

static
HRESULT
LmqiCheckMessage (
    _Inout_ RECEIVE_STATE* State,
    _In_reads_bytes_(Size) PCVOID Data,
    _In_ UINT64 Size
    ) noexcept
{
    SAMPLE_MESSAGE Message{};

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 Size != sizeof(Message) || Data == nullptr);

    RtlCopyMemory(&Message,
                  Data,
                  sizeof(Message));

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     Message.Producer >= State->Producers || Message.Producer >= ProducerLimit,
                     "Unexpected producer ID.");

#pragma warning(suppress: 26446 26482) // Producer was checked against the array extent above.
    ULONG& Next{ State->Next[Message.Producer] };

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     Next >= MessagesPerProducer || Message.Sequence != Next,
                     "Missing, duplicate, or out-of-order message from producer %lu.",
                     Message.Producer);

    ++Next;

    return S_OK;
}

static
VOID
CALLBACK
LmqiCheckBorrowedMessage (
    _In_reads_bytes_(Size) PCVOID Data,
    _In_ UINT64 Size,
    _In_ ULONG64,
    _In_opt_ PVOID Context
    ) noexcept
{
    auto* const State{ static_cast<RECEIVE_STATE*>(Context) };
    if (State != nullptr)
    {
        State->Result = LmqiCheckMessage(State,
                                         Data,
                                         Size);
    }
}

static
HRESULT
LmqiReadRetainedMessage (
    _In_ LMQ_CHANNEL Channel,
    _Inout_ RECEIVE_STATE* State
    ) noexcept
{
    LMQ_MESSAGE Message{};
    PCVOID Data{};
    UINT64 Size{};

    RETURN_IF_FAILED(LmqReceiveMessage(Channel,
                                       TimeoutMs,
                                       nullptr,
                                       nullptr,
                                       &Message));

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));
        }
    })};

    RETURN_IF_FAILED(LmqGetFrameData(Message,
                                     0,
                                     &Data,
                                     &Size,
                                     nullptr,
                                     nullptr));

    RETURN_IF_FAILED(LmqiCheckMessage(State,
                                      Data,
                                      Size));

    RETURN_IF_FAILED(LmqDisposeReceivedMessage(&Message));

    return S_OK;
}

static
HRESULT
LmqiReceiveAndReply (
    _In_ LMQ_CHANNEL Channel,
    _In_ LMQ_SENDQUEUE ReplyQueue,
    _In_ ULONG Producers,
    _In_ ULONG Total
    ) noexcept
{
    RECEIVE_STATE State{};
    State.Producers = Producers;

    for (ULONG Received = 0; Received < Total; ++Received)
    {
        if (Producers == 1)
        {
            RETURN_IF_FAILED(LmqReadIpcDirectMessage(Channel,
                                                     LmqiCheckBorrowedMessage,
                                                     &State,
                                                     TimeoutMs));

            RETURN_IF_FAILED(State.Result);
        }
        else
        {
            RETURN_IF_FAILED(LmqiReadRetainedMessage(Channel, &State));
        }
    }

    //
    // Acknowledge application receipt after validation and disposal.
    //

    RETURN_IF_FAILED(LmqWriteIpcDirectMessage(ReplyQueue,
                                              &Total,
                                              sizeof(Total),
                                              LMQ_TIMESTAMP_NONE,
                                              TimeoutMs));

    return S_OK;
}

static
VOID
CALLBACK
LmqiReadReply (
    _In_reads_bytes_(Size) PCVOID Data,
    _In_ UINT64 Size,
    _In_ ULONG64,
    _In_opt_ PVOID Context
    ) noexcept
{
    if (Context != nullptr && Data != nullptr && Size == sizeof(ULONG))
    {
        RtlCopyMemory(Context,
                      Data,
                      sizeof(ULONG));
    }
}

static
HRESULT
LmqiRun (
    _In_ PCWSTR Name,
    _In_ BOOL Send,
    _In_ BOOL Many
    ) noexcept
{
    WCHAR Descriptor[sizeof(L"ipc+direct://") / sizeof(WCHAR) + 80]{};
    constexpr ULONG MultiProducerTotal = ProducerLimit * MessagesPerProducer;
    const ULONG Producers{ Many ? ProducerLimit : 1 };
    const ULONG Total{ Many ? MultiProducerTotal : MessagesPerProducer };
    LMQ_CHANNEL Channel{};
    LMQ_SENDQUEUE Queues[ProducerLimit]{};
    BOOL Open{};

#pragma warning(suppress: 26447) // The StrSafe C function reports errors in its HRESULT.
    RETURN_IF_FAILED(StringCchPrintfW(&Descriptor[0],
                                      _countof(Descriptor),
                                      L"ipc+direct://%ls",
                                      Name));

    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    const auto Terminate{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE,
                                      &Channel));

    const auto Close{ wil::scope_exit([&]()
    {
        if (Open)
        {
            LOG_IF_FAILED(LmqCloseChannel(Channel, 0));
        }

        LOG_IF_FAILED(LmqDestroyChannel(&Channel));
    })};

    RETURN_IF_FAILED(LmqAddTransport(Channel,
                                     &Descriptor[0],
                                     sizeof(SAMPLE_MESSAGE),
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE | LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER,
                                     nullptr));

    const ULONG QueueCount{ Send ? Producers : 1 };

    for (ULONG Index = 0; Index < QueueCount; ++Index)
    {
#pragma warning(suppress: 26446 26482) // QueueCount is either one or ProducerLimit.
        LMQ_SENDQUEUE* const Queue{ &Queues[Index] };

        RETURN_IF_FAILED(LmqAddSendQueue(Channel,
                                         LMQ_SENDQUEUETYPE_IPC_DIRECT,
                                         LMQ_SENDQUEUEPRIORITY_NORMAL,
                                         LMQ_QUEUECAPACITY_NA,
                                         Queue));
    }

    RETURN_IF_FAILED(LmqOpenChannel(Channel,
                                    Send ? LMQ_CHANNELROLE_CLIENT : LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_NA));

    Open = TRUE;

    if (Send)
    {
        RETURN_IF_FAILED(Producers == 1 ? LmqiSendMessages(Queues[0], 0) : LmqiSendFromThreads(&Queues[0]));

        ULONG Acknowledged{};

        RETURN_IF_FAILED(LmqReadIpcDirectMessage(Channel,
                                                 LmqiReadReply,
                                                 &Acknowledged,
                                                 TimeoutMs));

        RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                         Acknowledged != Total,
                         "The peer did not acknowledge the expected message count.");

        printf("Acknowledged %lu messages from %lu producer thread(s).\n",
               Acknowledged,
               Producers);
    }
    else
    {
        RETURN_IF_FAILED(LmqiReceiveAndReply(Channel, Queues[0], Producers, Total));

        printf("Validated %lu messages from %lu producer thread(s).\n",
               Total,
               Producers);
    }

    return S_OK;
}

int
wmain (
    _In_ int argc,
    _In_reads_(argc) PWSTR* argv
    )
{
    printf("\nIpcDirect 1.0 - LwMQ IPC Direct Messages.\n\n");

    if (argc == 3)
    {
        const BOOL SendOne{ CompareStringOrdinal(argv[1], -1, L"-send", -1, FALSE) == CSTR_EQUAL };
        const BOOL SendMany{ CompareStringOrdinal(argv[1], -1, L"-send-many", -1, FALSE) == CSTR_EQUAL };
        const BOOL ReceiveOne{ CompareStringOrdinal(argv[1], -1, L"-receive", -1, FALSE) == CSTR_EQUAL };
        const BOOL ReceiveMany{ CompareStringOrdinal(argv[1], -1, L"-receive-many", -1, FALSE) == CSTR_EQUAL };

        if (SendOne || SendMany || ReceiveOne || ReceiveMany)
        {
            const HRESULT Result{ LmqiRun(argv[2],
                                          SendOne || SendMany,
                                          SendMany || ReceiveMany) };

            if (FAILED(Result))
            {
                fprintf(stderr,
                        "IPC Direct exchange failed (HRESULT 0x%08lx). Check the peer, endpoint name, and mode.\n",
                        Result);

                return 1;
            }

            return 0;
        }
    }

    fprintf(stderr,
            "Usage: IpcDirect.exe -send|-receive|-send-many|-receive-many endpoint\n");

    return 2;
}
