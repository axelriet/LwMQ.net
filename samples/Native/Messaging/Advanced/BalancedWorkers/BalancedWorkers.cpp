/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    BalancedWorkers.cpp

Abstract:

    Workers that a balancing LmqSwitch feeds, and a producer. Each worker
    opens a raw receiving endpoint and registers it with the locator as a
    READY instance of one service. LmqSwitch -balance dials the instances
    and gives each buffer of the producer to one worker, the worker on the
    least loaded node first.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start lwmq-locator.exe in a console,
    or a locator service configured through SCM. Start the workers, then
    the switch, then the producer:

        BalancedWorkers worker tcp://127.0.0.1:7101
        BalancedWorkers worker tcp://127.0.0.1:7102
        LmqSwitch -balance {4C2F6A1D-8E3B-4F57-9A0C-2D1E7B6F5A93}
                  -in tcp://127.0.0.1:7100 -buffer-size 256
        BalancedWorkers produce tcp://127.0.0.1:7100 -count 20

Author:

    Axel Rietschin (01-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-locator.h>

//
// The service whose instances the switch dials, and the buffer size of
// every port: the switch needs the same size (-buffer-size 256).
//

constexpr GUID SAMPLE_BALANCE_SERVICE{ 0x4c2f6a1d, 0x8e3b, 0x4f57, { 0x9a, 0x0c, 0x2d, 0x1e, 0x7b, 0x6f, 0x5a, 0x93 } };
constexpr SIZE_T SAMPLE_BUFFER_SIZE{ 256 };
constexpr UINT32 SAMPLE_IDLE_MS{ 30'000 };

static
HRESULT
RunWorker (
    _In_ PCWSTR Uri,
    _In_opt_ PCWSTR LocatorEndpoint,
    _In_ ULONG Count
    )

/*++

Routine Description:

    Runs a worker that receives jobs from the producer and optionally
    publishes its presence.

Arguments:

    Uri             - Supplies the transport URI.

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

    Count           - Supplies the maximum number of items to receive.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_LOCATOR Locator{};
    LMQ_TRANSPORT Transport{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        //
        // Closing the locator connection withdraws the instance: the switch
        // disconnects it at its next refresh.
        //

        LOG_IF_FAILED(LmqLocatorClose(&Locator));

        if (Channel != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Channel,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Channel));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                      &Channel));

    RETURN_IF_FAILED(LmqAddTransport(Channel,
                                     Uri,
                                     SAMPLE_BUFFER_SIZE,
                                     0,
                                     8,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     &Transport));

    RETURN_IF_FAILED(LmqOpenChannel(Channel,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    //
    // Register the endpoint once it accepts connections. This connection
    // owns the record.
    //

    RETURN_IF_FAILED(LmqLocatorConnect(LocatorEndpoint,
                                       5000,
                                       &Locator));

    GUID Registration{};
    WCHAR Instance[SAMPLE_GUID_CCH]{};
    LMQ_LOCATOR_SERVICE_INFO Service{};

    Service.ServiceId = SAMPLE_BALANCE_SERVICE;
    Service.State = LMQ_LOCATOR_STATE_READY;
    Service.MaximumPayloadBytes = SAMPLE_BUFFER_SIZE;

    RETURN_IF_FAILED(CoCreateGuid(&Service.InstanceId));

    RETURN_IF_FAILED(StringCchCopyW(&Service.Endpoint[0],
                                    ARRAYSIZE(Service.Endpoint),
                                    Uri));

    RETURN_IF_FAILED(LmqLocatorRegisterService(Locator,
                                               &Service,
                                               &Registration));

    RETURN_IF_FAILED(SampleFormatGuid(Service.InstanceId,
                                      &Instance[0]));

    wprintf(L"Instance %s of the service listens on %s.\n",
            &Instance[0],
            Uri);

    printf("Waiting for work; the worker stops after %lu items or %lu seconds without work.\n",
           Count,
           SAMPLE_IDLE_MS / 1000);

    for (ULONG Taken = 0; Taken < Count; Taken++)
    {
        PLMQ_TRANSPORTBUFFER Buffer{};

        const HRESULT Received{ LmqRawChannelReceiveBuffer(Transport,
                                                           SAMPLE_IDLE_MS,
                                                           &Buffer) };

        if (Received == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
        {
            printf("No work for %lu seconds; %lu items taken.\n",
                   SAMPLE_IDLE_MS / 1000,
                   Taken);

            return S_OK;
        }

        RETURN_IF_FAILED(Received);

        _Analysis_assume_(Buffer != nullptr);

        //
        // The producer sends text without a terminator: copy it into a
        // terminated array before printing it.
        //

        CHAR Text[SAMPLE_BUFFER_SIZE + 1]{};
        const SIZE_T Bytes{ (Buffer->BufferSizeBytes < SAMPLE_BUFFER_SIZE) ? Buffer->BufferSizeBytes : SAMPLE_BUFFER_SIZE };

        RtlCopyMemory(&Text[0],
                      Buffer->Buffer,
                      Bytes);

        //
        // S_FALSE: an IPC buffer whose connection was lost while it was read.
        //

        const HRESULT Disposed{ LmqRawChannelDisposeBuffer(Transport,
                                                           &Buffer,
                                                           FALSE) };

        RETURN_IF_FAILED(Disposed);

        printf("Took %s.\n",
               &Text[0]);
    }

    printf("%lu items taken.\n",
           Count);

    return S_OK;
}

static
HRESULT
RunProducer (
    _In_ PCWSTR Uri,
    _In_ ULONG Count
    )

/*++

Routine Description:

    Sends the requested number of jobs for distribution across connected
    workers.

Arguments:

    Uri   - Supplies the transport URI.

    Count - Supplies the number of items to send.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Channel != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Channel,
                                          5000));

            LOG_IF_FAILED(LmqDestroyChannel(&Channel));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                      &Channel));

    RETURN_IF_FAILED(LmqAddTransport(Channel,
                                     Uri,
                                     SAMPLE_BUFFER_SIZE,
                                     8,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     &Transport));

    RETURN_IF_FAILED(LmqOpenChannel(Channel,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    for (ULONG Item = 1; Item <= Count; Item++)
    {
        PLMQ_TRANSPORTBUFFER Buffer{};

        RETURN_IF_FAILED(LmqRawChannelGetBuffer(Transport,
                                                30'000,
                                                &Buffer));

        _Analysis_assume_(Buffer != nullptr);

        SIZE_T Length{};
        CHAR Text[32]{};

        HRESULT Result{ StringCchPrintfA(&Text[0],
                                         ARRAYSIZE(Text),
                                         "work item %lu",
                                         Item) };

        if (SUCCEEDED(Result))
        {
            Result = StringCchLengthA(&Text[0],
                                      ARRAYSIZE(Text),
                                      &Length);
        }

        if (SUCCEEDED(Result) && (Length > Buffer->BufferSizeBytes))
        {
            Result = HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER);
        }

        if (SUCCEEDED(Result))
        {
            RtlCopyMemory(Buffer->Buffer,
                          &Text[0],
                          Length);

            Buffer->BufferSizeBytes = Length;

            Result = LmqRawChannelSendBuffer(Transport,
                                             &Buffer,
                                             FALSE);
        }

        if (FAILED(Result))
        {
            //
            // A buffer that was not sent still belongs to the caller.
            //

            if (Buffer != nullptr)
            {
                LOG_IF_FAILED(LmqRawChannelDisposeBuffer(Transport,
                                                         &Buffer,
                                                         FALSE));
            }

            RETURN_HR(Result);
        }
    }

    printf("%lu work items sent to the switch.\n",
           Count);

    //
    // The transport sends the buffers in the background; give the last ones
    // time to leave before the channel closes.
    //

    Sleep(250);

    return S_OK;
}

static
HRESULT
ParseOptions (
    _In_ int Count,
    _In_reads_(Count) PWSTR* Arguments,
    _In_ BOOL Worker,
    _Out_ ULONG* Items,
    _Out_ PCWSTR* Locator
    )

/*++

Routine Description:

    Parses the item count and the optional worker locator endpoint.

Arguments:

    Count     - Supplies the number of command-line arguments.

    Arguments - Supplies the command-line argument vector.

    Worker    - Specifies whether to parse the arguments for a worker.

    Items     - Receives the requested number of work items.

    Locator   - Receives the locator endpoint selected for the worker, if
                any.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Items = Worker ? 100 : 20;
    *Locator = nullptr;

    for (int Index = 3; Index < Count; Index += 2)
    {
        RETURN_HR_IF(E_INVALIDARG,
                     (Index + 1) >= Count);

        if (SampleOption(Arguments[Index],
                         L"-count"))
        {
            UINT64 Number{};

            RETURN_IF_FAILED(SampleParsePositiveInteger(Arguments[Index + 1],
                                                        &Number));

            RETURN_HR_IF(E_INVALIDARG,
                         Number > 1'000'000);

            RETURN_IF_FAILED(ULongLongToULong(Number,
                                              Items));
        }
        else
        {
            RETURN_HR_IF(E_INVALIDARG,
                         (!Worker) || (!SampleOption(Arguments[Index],
                                                     L"-locator")));

            *Locator = Arguments[Index + 1];
        }
    }

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nBalancedWorkers 1.0 - LwMQ Balancing Switch Demo.\n\n");

    ULONG Items{};
    BOOL Worker{};
    PCWSTR Locator{};
    BOOL Valid{ Count >= 3 };

    if (Valid)
    {
        Worker = SampleOption(Arguments[1],
                              L"worker");

        Valid = Worker || SampleOption(Arguments[1],
                                       L"produce");
    }

    if (Valid)
    {
        Valid = SUCCEEDED(ParseOptions(Count,
                                       Arguments,
                                       Worker,
                                       &Items,
                                       &Locator));
    }

    if (Valid == FALSE)
    {
        printf("Usage: BalancedWorkers worker URI [-count N] [-locator ENDPOINT]\n");
        printf("       BalancedWorkers produce URI [-count N]\n\n");
        printf("A worker listens on URI and registers it as an instance of service\n");
        printf("{4C2F6A1D-8E3B-4F57-9A0C-2D1E7B6F5A93}. The producer connects to the -in port\n");
        printf("of a balancing switch:\n\n");
        printf("  LmqSwitch -balance {4C2F6A1D-8E3B-4F57-9A0C-2D1E7B6F5A93} -in tcp://127.0.0.1:7100 -buffer-size 256\n\n");
        printf("-count defaults to 100 items for a worker and 20 for the producer.\n");

        return 1;
    }

    HRESULT Result{};

    if (Worker)
    {
        Result = LOG_IF_FAILED(RunWorker(Arguments[2],
                                         Locator,
                                         Items));
    }
    else
    {
        Result = LOG_IF_FAILED(RunProducer(Arguments[2],
                                           Items));
    }

    if (FAILED(Result) && Worker)
    {
        printf("BalancedWorkers failed (HRESULT 0x%08lx). Start lwmq-locator.exe or your configured locator service.\n",
               Result);
    }
    else if (FAILED(Result))
    {
        printf("BalancedWorkers failed (HRESULT 0x%08lx). Start the balancing switch first.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
