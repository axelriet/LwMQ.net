/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    NamespaceGateway.cpp

Abstract:

    A gateway that takes part in two locator namespaces. Clients find the
    gateway in the front namespace. The gateway finds a backend service in
    the back namespace and forwards each work item to it. The client and the
    backend each use one namespace and have no directory entry of the other.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start one locator that serves both
    namespaces, then the three roles in this order, each in its own console:

        lwmq-locator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d
                       -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21

        NamespaceGateway backend
        NamespaceGateway gateway
        NamespaceGateway client

Author:

    Axel Rietschin (15-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-locator.h>

constexpr GUID GatewayServiceId{ 0x1f0b7d34, 0x6a52, 0x4c8e, { 0xb1, 0x27, 0x5d, 0x90, 0x3e, 0x4a, 0x6c, 0x71 } };
constexpr GUID BackendServiceId{ 0x9a41c6e8, 0x03d7, 0x4b5f, { 0x8c, 0x62, 0x7e, 0x15, 0xa9, 0x2b, 0x40, 0xd3 } };
constexpr ULONG WaitMs{ 30'000 };
constexpr ULONG TextCch{ 128 };

struct OPTIONS
{
    PCWSTR Locator;
    GUID Front;
    GUID Back;
    UINT64 Count;
};

static
HRESULT
Publish (
    _In_ LMQ_LOCATOR Locator,
    _In_ const GUID& Service,
    _In_ PCWSTR Name,
    _Out_ LMQ_CHANNEL* Receiver
    )

/*++

Routine Description:

    Opens a receiving channel and publishes its descriptor in the active
    namespace.

    A receive endpoint and its registration in the namespace of one
    connection.

Arguments:

    Locator  - Supplies the locator connection.

    Service  - Supplies the service identifier to advertise.

    Name     - Supplies the name used by the sample.

    Receiver - Receives the receiving channel handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Receiver = nullptr;

    WCHAR Endpoint[128]{};
    LMQ_LOCATOR_SERVICE_INFO Record{};
    GUID Registration{};

    RETURN_IF_FAILED(StringCchPrintfW(&Endpoint[0],
                                      ARRAYSIZE(Endpoint),
                                      L"npipe://NamespaceGateway-%s-%lu",
                                      Name,
                                      GetCurrentProcessId()));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      Receiver));

    RETURN_IF_FAILED(LmqAddTransport(*Receiver,
                                     &Endpoint[0],
                                     65536,
                                     0,
                                     16,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqOpenChannel(*Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    Record.ServiceId = Service;
    Record.State = LMQ_LOCATOR_STATE_READY;
    Record.MaximumPayloadBytes = 65536;

    RETURN_IF_FAILED(CoCreateGuid(&Record.InstanceId));

    RETURN_IF_FAILED(StringCchCopyW(&Record.Endpoint[0],
                                    ARRAYSIZE(Record.Endpoint),
                                    &Endpoint[0]));

    RETURN_IF_FAILED(LmqLocatorRegisterService(Locator,
                                               &Record,
                                               &Registration));

    wprintf(L"Published %s\n",
            &Endpoint[0]);

    return S_OK;
}

static
HRESULT
Connect (
    _In_ LMQ_LOCATOR Locator,
    _In_ const GUID& Service,
    _Out_ GUID* Instance,
    _Out_ LMQ_CHANNEL* Sender,
    _Out_ LMQ_SENDQUEUE* Queue
    )

/*++

Routine Description:

    Waits for a service instance and opens a sender to its published
    endpoint.

    Waits for a READY instance in the namespace of the connection, then
    opens a send channel to its endpoint.

Arguments:

    Locator  - Supplies the locator connection.

    Service  - Supplies the service identifier to resolve.

    Instance - Receives the service instance identifier.

    Sender   - Receives the sending channel handle.

    Queue    - Receives the send queue handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Instance = GUID_NULL;
    *Sender = nullptr;
    *Queue = nullptr;

    LMQ_LOCATOR_SERVICE_INFO Record{};
    const UINT64 Started{ GetTickCount64() };

    for (;;)
    {
        LMQ_LOCATOR_QUERY Query{};
        ULONG Count{};

        RETURN_IF_FAILED(LmqLocatorQueryServices(Locator,
                                                 &Service,
                                                 LMQ_LOCATOR_STATE_READY,
                                                 &Query));

        const auto Cleanup{ wil::scope_exit([&]()
        {
            LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
        })};

        RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                                 &Count));

        if (Count != 0)
        {
            RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                       0,
                                                       &Record));

            break;
        }

        RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                         GetTickCount64() - Started > WaitMs,
                         "The service has no READY instance in this namespace. Start the role that publishes it.");

        Sleep(100);
    }

    *Instance = Record.InstanceId;

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      Sender));

    RETURN_IF_FAILED(LmqAddTransport(*Sender,
                                     &Record.Endpoint[0],
                                     65536,
                                     16,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(*Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     Queue));

    RETURN_IF_FAILED(LmqOpenChannel(*Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    wprintf(L"Connected to %s\n",
            &Record.Endpoint[0]);

    return S_OK;
}

static
HRESULT
SendWork (
    _In_ LMQ_LOCATOR Locator,
    _In_ const GUID& Service,
    _In_ const GUID& Instance,
    _In_ LMQ_SENDQUEUE Queue,
    _In_reads_(TextCch) PCWSTR Text
    ) noexcept

/*++

Routine Description:

    Resolves a route and posts a routed message carrying the supplied text.

    Sends one text frame behind a route that the locator resolves in the
    namespace of the connection.

Arguments:

    Locator  - Supplies the locator connection.

    Service  - Supplies the identifier of the target service.

    Instance - Supplies the service instance identifier.

    Queue    - Supplies the send queue handle.

    Text     - Supplies the work text to send.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_ROUTE Route{};
    LMQ_MESSAGE Message{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        }

        LOG_IF_FAILED(LmqRouteClose(&Route));
    })};

    RETURN_IF_FAILED(LmqLocatorResolveRoute(Locator,
                                            &Service,
                                            &Instance,
                                            nullptr,
                                            &Route));

    RETURN_IF_FAILED(LmqCreateRoutedMessage(Route,
                                            FALSE,
                                            nullptr,
                                            1,
                                            &Message));

    RETURN_IF_FAILED(LmqAppendFrame(Message,
                                    Text,
                                    TextCch * sizeof(WCHAR),
                                    0));

    RETURN_IF_FAILED(LmqPostMessage(Queue,
                                    &Message,
                                    0));

    return S_OK;
}

static
HRESULT
ReceiveWork (
    _In_ LMQ_CHANNEL Receiver,
    _Out_writes_(TextCch) PWSTR Text,
    _Out_ GUID* Namespace
    )

/*++

Routine Description:

    Extracts the work text and route namespace from a received message.

    Receives one routed message and copies its text frame and namespace
    GUID.

Arguments:

    Receiver  - Supplies the receiving channel handle.

    Text      - Receives the work text extracted from the message.

    Namespace - Receives the namespace identifier found in the route.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    Text[0] = L'\0';
    *Namespace = GUID_NULL;

    LMQ_MESSAGE Message{};
    LMQ_ROUTE Route{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Message));
        }

        LOG_IF_FAILED(LmqRouteClose(&Route));
    })};
    USHORT Frames{};
    PCVOID Data{};
    UINT64 Size{};
    UINT64 Timestamp{};
    LMQ_ROUTE_INFO Info{};

    RETURN_IF_FAILED(LmqReceiveMessage(Receiver,
                                       WaitMs,
                                       &Frames,
                                       nullptr,
                                       &Message));

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 Frames != 2);

    RETURN_IF_FAILED(LmqGetMessageRoute(Message,
                                        &Route,
                                        nullptr,
                                        nullptr,
                                        nullptr));

    RETURN_IF_FAILED(LmqRouteGetInfo(Route,
                                     &Info));

    RETURN_IF_FAILED(LmqGetFrameData(Message,
                                     1,
                                     &Data,
                                     &Size,
                                     &Timestamp,
                                     nullptr));

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 (Data == nullptr) || (Size != TextCch * sizeof(WCHAR)));

    RETURN_IF_FAILED(StringCchCopyNW(Text,
                                     TextCch,
                                     static_cast<PCWSTR>(Data),
                                     TextCch - 1));

    *Namespace = Info.MeshId;

    return S_OK;
}

static
VOID
CloseChannel (
    _Inout_ LMQ_CHANNEL* Channel,
    _In_ UINT32 TimeoutMs
    )

/*++

Routine Description:

    Closes a channel with the supplied timeout and destroys it.

Arguments:

    Channel   - Supplies and receives the channel handle.

    TimeoutMs - Supplies the timeout in milliseconds.

--*/

{
    if (*Channel != nullptr)
    {
        LOG_IF_FAILED(LmqCloseChannel(*Channel,
                                      TimeoutMs));

        LOG_IF_FAILED(LmqDestroyChannel(Channel));
    }
}

static
HRESULT
RunBackend (
    _In_ const OPTIONS& Options
    )

/*++

Routine Description:

    Publishes the backend service and handles work forwarded by the gateway.

    The backend takes part in the back namespace only.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Back{};
    LMQ_CHANNEL Receiver{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Back));

        CloseChannel(&Receiver,
                     0);
    })};

    RETURN_IF_FAILED(LmqLocatorConnectNamespace(Options.Locator,
                                                &Options.Back,
                                                5000,
                                                nullptr,
                                                &Back));

    RETURN_IF_FAILED(Publish(Back,
                             BackendServiceId,
                             L"Backend",
                             &Receiver));

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        WCHAR Text[TextCch]{};
        GUID Namespace{};

        RETURN_IF_FAILED(ReceiveWork(Receiver,
                                     &Text[0],
                                     &Namespace));

        RETURN_HR_IF(E_UNEXPECTED,
                     !IsEqualGUID(Namespace,
                                  Options.Back));

        wprintf(L"Backend processed: %s\n",
                &Text[0]);
    }

    return S_OK;
}

static
HRESULT
RunGateway (
    _In_ const OPTIONS& Options
    )

/*++

Routine Description:

    Connects to both namespaces and relays work from the client to the
    backend.

    The gateway holds one connection for each namespace. It publishes in the
    front namespace and looks up the backend in the back namespace.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Front{};
    LMQ_LOCATOR Back{};
    LMQ_CHANNEL Receiver{};
    LMQ_CHANNEL Sender{};
    LMQ_SENDQUEUE Queue{};
    GUID Backend{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Front));
        LOG_IF_FAILED(LmqLocatorClose(&Back));

        CloseChannel(&Sender,
                     5000);

        CloseChannel(&Receiver,
                     0);
    })};

    RETURN_IF_FAILED(LmqLocatorConnectNamespace(Options.Locator,
                                                &Options.Front,
                                                5000,
                                                nullptr,
                                                &Front));

    RETURN_IF_FAILED(LmqLocatorConnectNamespace(Options.Locator,
                                                &Options.Back,
                                                5000,
                                                nullptr,
                                                &Back));

    RETURN_IF_FAILED(Connect(Back,
                             BackendServiceId,
                             &Backend,
                             &Sender,
                             &Queue));

    //
    // The backend service is absent from the front namespace.
    //

    LMQ_LOCATOR_QUERY Query{};
    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorQueryServices(Front,
                                             &BackendServiceId,
                                             0,
                                             &Query));

    const HRESULT Counted{ LmqLocatorGetQueryCount(Query,
                                                   &Count) };

    LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));

    RETURN_IF_FAILED(Counted);

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Count != 0,
                     "Use distinct -front and -back namespaces.");

    printf("The front namespace has no record of the backend service.\n");

    RETURN_IF_FAILED(Publish(Front,
                             GatewayServiceId,
                             L"Gateway",
                             &Receiver));

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        WCHAR Text[TextCch]{};
        GUID Namespace{};

        RETURN_IF_FAILED(ReceiveWork(Receiver,
                                     &Text[0],
                                     &Namespace));

        RETURN_HR_IF(E_UNEXPECTED,
                     !IsEqualGUID(Namespace,
                                  Options.Front));

        //
        // The forwarded message has a new route from the back namespace.
        //

        RETURN_IF_FAILED(SendWork(Back,
                                  BackendServiceId,
                                  Backend,
                                  Queue,
                                  &Text[0]));

        wprintf(L"Gateway forwarded: %s\n",
                &Text[0]);
    }

    return S_OK;
}

static
HRESULT
RunClient (
    _In_ const OPTIONS& Options
    )

/*++

Routine Description:

    Looks up the gateway service and sends the sample work.

    The client takes part in the front namespace only.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Front{};
    LMQ_CHANNEL Sender{};
    LMQ_SENDQUEUE Queue{};
    GUID Gateway{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Front));

        CloseChannel(&Sender,
                     5000);
    })};

    RETURN_IF_FAILED(LmqLocatorConnectNamespace(Options.Locator,
                                                &Options.Front,
                                                5000,
                                                nullptr,
                                                &Front));

    RETURN_IF_FAILED(Connect(Front,
                             GatewayServiceId,
                             &Gateway,
                             &Sender,
                             &Queue));

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        WCHAR Text[TextCch]{};

        RETURN_IF_FAILED(StringCchPrintfW(&Text[0],
                                          ARRAYSIZE(Text),
                                          L"Work item %llu from client process %lu",
                                          Index + 1,
                                          GetCurrentProcessId()));

        RETURN_IF_FAILED(SendWork(Front,
                                  GatewayServiceId,
                                  Gateway,
                                  Queue,
                                  &Text[0]));

        wprintf(L"Client sent: %s\n",
                &Text[0]);
    }

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nNamespaceGateway 1.0 - LwMQ Two-Namespace Gateway Demo.\n\n");

    OPTIONS Options{};
    BOOL Usage{ Count < 2 };

    Options.Front = SAMPLE_NAMESPACE_FIRST;
    Options.Back = SAMPLE_NAMESPACE_SECOND;
    Options.Count = 5;

    for (int Index = 2; (Index < Count) && (Usage == FALSE); Index++)
    {
        if (Index + 1 == Count)
        {
            Usage = TRUE;
        }
        else if (SampleOption(Arguments[Index],
                              L"-locator"))
        {
            Options.Locator = Arguments[++Index];
        }
        else if (SampleOption(Arguments[Index],
                              L"-front"))
        {
            Usage = FAILED(SampleParseGuid(Arguments[++Index],
                                           &Options.Front));
        }
        else if (SampleOption(Arguments[Index],
                              L"-back"))
        {
            Usage = FAILED(SampleParseGuid(Arguments[++Index],
                                           &Options.Back));
        }
        else if (SampleOption(Arguments[Index],
                              L"-count"))
        {
            Usage = FAILED(SampleParsePositiveInteger(Arguments[++Index],
                                                      &Options.Count));
        }
        else
        {
            Usage = TRUE;
        }
    }

    const BOOL Backend{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                         L"backend") };

    const BOOL Gateway{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                         L"gateway") };

    const BOOL Client{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                        L"client") };

    if ((Backend == FALSE) && (Gateway == FALSE) && (Client == FALSE))
    {
        printf("Usage: NamespaceGateway <backend|gateway|client> [-locator LOCAL-ENDPOINT]\n"
               "                        [-front GUID] [-back GUID] [-count N]\n\n"
               "Start a locator that serves both namespaces, then the backend, the gateway,\n"
               "and the client. Each role handles -count work items; the default is 5.\n\n"
               "  lwmq-locator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d\n"
               "                 -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21\n");

        return 1;
    }

    HRESULT Result{ LOG_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION)) };

    if (SUCCEEDED(Result))
    {
        Result = LOG_IF_FAILED(Backend != FALSE ? RunBackend(Options) : Gateway != FALSE ? RunGateway(Options) : RunClient(Options));

        LOG_IF_FAILED(LmqTerminate());
    }

    if (FAILED(Result))
    {
        printf("The gateway demo failed (HRESULT 0x%08lx). Start lwmq-locator.exe with both -namespace options, then the backend, the gateway, and the client.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
