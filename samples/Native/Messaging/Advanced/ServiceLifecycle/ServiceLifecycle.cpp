/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    ServiceLifecycle.cpp

Abstract:

    Follow a service record through its life in the locator directory, and
    watch the directory change.

    A publisher connection registers an instance, marks it DRAINING, withdraws
    it, registers it again, and closes its connection. A second connection
    watches the directory generation and reads the service again after each
    change. The record carries a locator endpoint string only; the sample opens
    no channel.

    The -watch option runs only the watcher. Start it in one terminal and run
    the sample, or any other publisher of the same service, in another.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start lwmq-locator.exe in a console,
    or start a locator service configured through SCM. An account without
    locator administration rights can register instances only when the locator
    runs with -open-publishing or has a publisher policy that names the
    account.

Author:

    Axel Rietschin (07-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-locator.h>

constexpr GUID ServiceId{ 0x3b9d5e41, 0x0f27, 0x4c68, { 0x8a, 0x13, 0xd4, 0x57, 0x9e, 0x20, 0xb6, 0x7c } };

constexpr UINT32 CallTimeoutMs{ 5000 };
constexpr UINT32 ChangeTimeoutMs{ 5000 };
constexpr UINT32 PollIntervalMs{ 1000 };

static volatile LONG StopRequested{};

static
BOOL
WINAPI
ConsoleHandler (
    _In_ DWORD Event
    )

/*++

Routine Description:

    Records a shutdown request from the console.

Arguments:

    Event - Unused.

Return Value:

    BOOL

    TRUE to indicate that the handler accepted the notification.

--*/

{
    UNREFERENCED_PARAMETER(Event);

    InterlockedExchange(&StopRequested,
                        1);

    return TRUE;
}

static
HRESULT
PrintRecord (
    _In_ const LMQ_LOCATOR_SERVICE_INFO& Service
    )

/*++

Routine Description:

    Formats one service instance and its lifecycle state.

Arguments:

    Service - Supplies the service record or identity.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Instance[SAMPLE_GUID_CCH]{};

    RETURN_IF_FAILED(SampleFormatGuid(Service.InstanceId,
                                      &Instance[0]));

    printf("  instance %ls  %-8ls  revision %llu  %ls\n",
           &Instance[0],
           SampleStateName(Service.State),
           Service.Revision,
           &Service.Endpoint[0]);

    return S_OK;
}

static
HRESULT
PrintInstances (
    _In_ LMQ_LOCATOR Locator
    )

/*++

Routine Description:

    Queries a service snapshot and prints its instance records.

    A query returns a snapshot. Its entries stay valid until the query is
    closed, whatever happens to the directory afterwards.

Arguments:

    Locator - Supplies the locator connection.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR_QUERY Query{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
    })};

    //
    // Zero selects every state. A mask of LMQ_LOCATOR_STATE_* values selects
    // the records in one of those states.
    //

    RETURN_IF_FAILED(LmqLocatorQueryServices(Locator,
                                             &ServiceId,
                                             0,
                                             &Query));

    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                             &Count));

    if (Count == 0)
    {
        printf("  no instances\n");
    }

    for (ULONG Index = 0; Index < Count; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};

        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Service));

        RETURN_IF_FAILED(PrintRecord(Service));
    }

    return S_OK;
}

static
HRESULT
FindInstance (
    _In_ LMQ_LOCATOR Locator,
    _In_ const GUID& InstanceId,
    _Out_ PLMQ_LOCATOR_SERVICE_INFO Service,
    _Out_ BOOL* Found
    )

/*++

Routine Description:

    Searches a service snapshot for a particular instance.

Arguments:

    Locator    - Supplies the locator connection.

    InstanceId - Supplies the service instance identifier.

    Service    - Receives the service record or identity.

    Found      - Receives a flag indicating whether a matching instance was
                 found.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Service = {};
    *Found = FALSE;

    LMQ_LOCATOR_QUERY Query{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
    })};

    RETURN_IF_FAILED(LmqLocatorQueryServices(Locator,
                                             &ServiceId,
                                             0,
                                             &Query));

    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                             &Count));

    for (ULONG Index = 0; Index < Count; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Record{};

        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Record));

        if (IsEqualGUID(Record.InstanceId,
                        InstanceId))
        {
            *Service = Record;
            *Found = TRUE;

            break;
        }
    }

    return S_OK;
}

static
HRESULT
AwaitInstance (
    _In_ LMQ_LOCATOR Watcher,
    _In_ const GUID& InstanceId,
    _In_ ULONG ExpectedState
    )

/*++

Routine Description:

    Waits for the specified instance state or for the instance to disappear.

    Waits until the watcher sees the instance in the expected state. Zero
    expects the instance to be absent.  A change of the generation says that
    the directory changed, not what changed, and other publishers can change
    it too. Read the generation first, then read the directory, and test the
    condition. A change that lands after the read of the generation makes
    the next wait return at once, so no change is missed. The watcher
    connection serves only this wait: a waiting call occupies its
    connection.

Arguments:

    Watcher       - Supplies the locator connection reserved for waiting for
                    changes.

    InstanceId    - Supplies the service instance identifier.

    ExpectedState - Supplies the target state, with zero indicating that the
                    instance should be absent.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    UINT64 Generation{};

    RETURN_IF_FAILED(LmqLocatorGetGeneration(Watcher,
                                             &Generation));

    for (;;)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};
        BOOL Found{};

        RETURN_IF_FAILED(FindInstance(Watcher,
                                      InstanceId,
                                      &Service,
                                      &Found));

        BOOL Matches{ ExpectedState == 0 };

        if (Found != FALSE)
        {
            Matches = (Service.State == ExpectedState);
        }

        if (Matches != FALSE)
        {
            printf("  watcher saw:\n");

            if (Found != FALSE)
            {
                RETURN_IF_FAILED(PrintRecord(Service));
            }
            else
            {
                printf("  instance withdrawn\n");
            }

            return S_OK;
        }

        RETURN_IF_FAILED(LmqLocatorWaitForChange(Watcher,
                                                 Generation,
                                                 ChangeTimeoutMs,
                                                 &Generation));
    }
}

static
HRESULT
Resolve (
    _In_ LMQ_LOCATOR Locator,
    _In_ const GUID& InstanceId
    )

/*++

Routine Description:

    Attempts to resolve a route to the instance and reports its
    availability.

    A route to an instance exists while the instance is READY. A default
    route selects READY instances only.

Arguments:

    Locator    - Supplies the locator connection.

    InstanceId - Supplies the service instance identifier.

Return Value:

    HRESULT

    An HRESULT indicating the result of the operation.

--*/

{
    LMQ_ROUTE Route{};

    const HRESULT Result{ LmqLocatorResolveRoute(Locator,
                                                 &ServiceId,
                                                 &InstanceId,
                                                 nullptr,
                                                 &Route) };

    LOG_IF_FAILED(LmqRouteClose(&Route));

    if (Result == HRESULT_FROM_WIN32(ERROR_NETWORK_UNREACHABLE))
    {
        printf("  no route: ERROR_NETWORK_UNREACHABLE (0x%08lx).\n",
               Result);
    }
    else if (FAILED(Result))
    {
        printf("  no route: 0x%08lx.\n",
               Result);
    }
    else
    {
        printf("  route resolved.\n");
    }

    return Result;
}

static
HRESULT
Demonstrate (
    _In_opt_ PCWSTR LocatorEndpoint
    )

/*++

Routine Description:

    Publishes a service and demonstrates its lifecycle transitions.

Arguments:

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Publisher{};
    LMQ_LOCATOR Watcher{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Watcher));
        LOG_IF_FAILED(LmqLocatorClose(&Publisher));
    })};

    RETURN_IF_FAILED(LmqLocatorConnect(LocatorEndpoint,
                                       CallTimeoutMs,
                                       &Publisher));

    RETURN_IF_FAILED(LmqLocatorConnect(LocatorEndpoint,
                                       CallTimeoutMs,
                                       &Watcher));

    GUID Instance{};
    LMQ_LOCATOR_SERVICE_INFO Service{};
    GUID Registration{};

    RETURN_IF_FAILED(CoCreateGuid(&Instance));

    Service.ServiceId = ServiceId;
    Service.InstanceId = Instance;
    Service.State = LMQ_LOCATOR_STATE_READY;
    Service.MaximumPayloadBytes = 65536;

    RETURN_IF_FAILED(StringCchPrintfW(&Service.Endpoint[0],
                                      ARRAYSIZE(Service.Endpoint),
                                      L"npipe://ServiceLifecycle-%lu",
                                      GetCurrentProcessId()));

    //
    // The connection that registers an instance owns the registration. The
    // locator assigns the registration GUID, which names the registration in
    // later updates and in its withdrawal.
    //

    printf("1. Register the instance as READY.\n");

    RETURN_IF_FAILED(LmqLocatorRegisterService(Publisher,
                                               &Service,
                                               &Registration));

    RETURN_IF_FAILED(AwaitInstance(Watcher,
                                   Instance,
                                   LMQ_LOCATOR_STATE_READY));

    RETURN_IF_FAILED(Resolve(Publisher,
                             Instance));

    //
    // An update replaces the record of the registration. The service and
    // instance GUIDs stay the same, and the locator raises the revision. A
    // DRAINING instance stays in the directory for the clients that still use
    // it. Route resolution no longer selects it for new work.
    //

    printf("\n2. Mark the instance DRAINING.\n");

    Service.State = LMQ_LOCATOR_STATE_DRAINING;

    RETURN_IF_FAILED(LmqLocatorUpdateService(Publisher,
                                             &Registration,
                                             &Service));

    RETURN_IF_FAILED(AwaitInstance(Watcher,
                                   Instance,
                                   LMQ_LOCATOR_STATE_DRAINING));

    RETURN_HR_IF(E_UNEXPECTED,
                 Resolve(Publisher,
                         Instance) != HRESULT_FROM_WIN32(ERROR_NETWORK_UNREACHABLE));

    printf("\n3. Withdraw the registration.\n");

    RETURN_IF_FAILED(LmqLocatorUnregisterService(Publisher,
                                                 &Registration));

    RETURN_IF_FAILED(AwaitInstance(Watcher,
                                   Instance,
                                   0));

    //
    // Closing the connection withdraws every registration that it owns. The
    // locator does the same when the process ends, so a crashed publisher does
    // not leave a record behind.
    //

    printf("\n4. Register again, then close the publisher connection.\n");

    Service.State = LMQ_LOCATOR_STATE_READY;

    RETURN_IF_FAILED(LmqLocatorRegisterService(Publisher,
                                               &Service,
                                               &Registration));

    RETURN_IF_FAILED(AwaitInstance(Watcher,
                                   Instance,
                                   LMQ_LOCATOR_STATE_READY));

    RETURN_IF_FAILED(LmqLocatorClose(&Publisher));

    RETURN_IF_FAILED(AwaitInstance(Watcher,
                                   Instance,
                                   0));

    return S_OK;
}

static
HRESULT
Watch (
    _In_opt_ PCWSTR LocatorEndpoint
    )

/*++

Routine Description:

    Prints service snapshots as the directory generation changes until
    Ctrl+C.

    Prints the instances of the service at start, and again after each
    change of the directory, until Ctrl+C. The generation counts changes,
    and the snapshot shows the directory at the time of the read. Changes
    that follow each other quickly can appear as one step: the printed
    generations can skip numbers, and a short state can go unseen.

Arguments:

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Watcher{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Watcher));
    })};

    RETURN_IF_WIN32_BOOL_FALSE(SetConsoleCtrlHandler(ConsoleHandler,
                                                     TRUE));

    RETURN_IF_FAILED(LmqLocatorConnect(LocatorEndpoint,
                                       CallTimeoutMs,
                                       &Watcher));

    WCHAR Text[SAMPLE_GUID_CCH]{};

    RETURN_IF_FAILED(SampleFormatGuid(ServiceId,
                                      &Text[0]));

    printf("Watching service %ls. Press Ctrl+C to stop.\n",
           &Text[0]);

    UINT64 Generation{};

    RETURN_IF_FAILED(LmqLocatorGetGeneration(Watcher,
                                             &Generation));

    while (ReadAcquire(&StopRequested) == 0)
    {
        printf("\nDirectory generation %llu:\n",
               Generation);

        RETURN_IF_FAILED(PrintInstances(Watcher));

        fflush(stdout);

        //
        // Wake once a second to look for Ctrl+C. A timeout leaves the
        // generation as it was.
        //

        HRESULT Waited{};
        UINT64 Next{};

        do
        {
            Waited = LmqLocatorWaitForChange(Watcher,
                                             Generation,
                                             PollIntervalMs,
                                             &Next);
        }
        while ((Waited == HRESULT_FROM_WIN32(WAIT_TIMEOUT)) && (ReadAcquire(&StopRequested) == 0));

        if (Waited != HRESULT_FROM_WIN32(WAIT_TIMEOUT))
        {
            RETURN_IF_FAILED(Waited);

            Generation = Next;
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
    printf("\nServiceLifecycle 1.0 - LwMQ Locator Service Lifecycle and Change Watching Demo.\n\n");

    PCWSTR LocatorEndpoint{};
    BOOL WatchOnly{};
    BOOL Usage{};

    for (int Index = 1; (Index < Count) && (Usage == FALSE); Index++)
    {
        if (SampleOption(Arguments[Index],
                         L"-watch"))
        {
            WatchOnly = TRUE;
        }
        else if (SampleOption(Arguments[Index],
                              L"-locator") && (Index + 1 < Count))
        {
            LocatorEndpoint = Arguments[++Index];
        }
        else
        {
            Usage = TRUE;
        }
    }

    if (Usage != FALSE)
    {
        printf("Usage: ServiceLifecycle [-watch] [-locator LOCAL-ENDPOINT]\n"
               "Without -watch, the sample registers, updates, and withdraws an instance and\n"
               "reports what a second connection sees. With -watch, it prints the instances of\n"
               "the sample service after each directory change. Run it in a second terminal\n"
               "next to a run of the sample. Start the locator first.\n");

        return 1;
    }

    HRESULT Result{};

    if (WatchOnly != FALSE)
    {
        Result = LOG_IF_FAILED(Watch(LocatorEndpoint));
    }
    else
    {
        Result = LOG_IF_FAILED(Demonstrate(LocatorEndpoint));
    }

    if (FAILED(Result))
    {
        printf("The service lifecycle demo failed (HRESULT 0x%08lx). Start lwmq-locator.exe or your configured locator service.\n"
               "Registering an instance needs locator administration rights, a publisher policy that\n"
               "names the account, or a locator that runs with -open-publishing.\n",
               Result);
    }

    if (FAILED(Result))
    {
        return 1;
    }

    return 0;
}
