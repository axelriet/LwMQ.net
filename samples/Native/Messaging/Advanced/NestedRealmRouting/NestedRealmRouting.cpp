/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    NestedRealmRouting.cpp

Abstract:

    Send routed raw buffers from a container inside one VM to a service in a
    container inside another VM. The two VMs exchange the buffers through an
    LmqSwitch instance on their Hyper-V host.

        Container A      VM A        Host          VM B       Container B
        client ------> router ---> LmqSwitch ---> router ----> service
              named pipe   HvSocket       HvSocket     named pipe

    Each container and each VM runs its own locator. The host locator relays
    the directory between the two VMs. The route has four nodes: container A,
    VM A, VM B, and container B. Each node except the last one registers the
    directed link to the next node. The switch forwards the complete buffers
    between the two VM routers and is not a node of the route.

    The three roles of this program are:

        service   Registers the service and receives the routed buffers.
        router    Registers one directed link and forwards each buffer whose
                  route selects that link.
        client    Registers its link to the first router, resolves the route,
                  and sends the buffers.

Prerequisites:

    Install the LwMQ SDK and WIL headers. See Run-Loopback.ps1 in this folder
    for a complete run on one Windows instance, and the "Nested Realms and a
    Host Switch" section of docs/guide/locator-switch-scenarios.rst for the
    commands of a deployment with two VMs and two containers.

    Registering a link needs the account of the locator, LocalSystem, or an
    enabled administrator token. Run each role with the account of its local
    locator, or use Run as administrator.

Author:

    Axel Rietschin (15-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-messaging.h>
#include <api-lwmq-samples-locator.h>

#pragma warning(disable: 26446 26482) // Bounded indexes into fixed arrays.

constexpr GUID ServiceId{ 0x4e8d21b6, 0x57c0, 0x4a3f, { 0x9d, 0x14, 0x6b, 0x2a, 0x83, 0x0f, 0x5c, 0xe9 } };
constexpr ULONG WaitMs{ 60'000 };
constexpr ULONG MaximumBufferBytes{ 65536 };
constexpr ULONG TextCch{ 96 };

struct OPTIONS
{
    PCWSTR Locator;
    PCWSTR Ingress;
    PCWSTR Egress;
    BOOL NamespaceSet;
    BOOL IngressConnects;
    BOOL EgressListens;
    GUID Namespace;
    GUID Next;
    UINT64 Count;
    UINT64 BufferBytes;
};

//
// One raw channel with one transport. Every hop uses the same buffer size.
//

struct ENDPOINT
{
    LMQ_CHANNEL Channel;
    LMQ_TRANSPORT Transport;
};

static BYTE Copy[MaximumBufferBytes]{};

static
HRESULT
OpenEndpoint (
    _In_ PCWSTR Uri,
    _In_ BOOL Send,
    _In_ BOOL Listen,
    _In_ SIZE_T BufferBytes,
    _Out_ ENDPOINT* Endpoint
    )

/*++

Routine Description:

    Opens a raw endpoint for the selected direction and connection role.

Arguments:

    Uri         - Supplies the transport URI.

    Send        - Specifies whether to run the sending side.

    Listen      - Specifies whether the endpoint listens for a peer.

    BufferBytes - Supplies the requested transport buffer capacity in bytes.

    Endpoint    - Receives the endpoint state containing the channel and
                  transport.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Endpoint = {};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                                      &Endpoint->Channel));

    RETURN_IF_FAILED(LmqAddTransport(Endpoint->Channel,
                                     Uri,
                                     BufferBytes,
                                     Send != FALSE ? 8 : 0,
                                     Send != FALSE ? 0 : 8,
                                     Send != FALSE ? LMQ_TRANSPORTCREATIONFLAGS_SEND : LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     &Endpoint->Transport));

    RETURN_IF_FAILED(LmqOpenChannel(Endpoint->Channel,
                                    Listen != FALSE ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    wprintf(L"%s %s (%s)\n",
            Send != FALSE ? L"Egress: " : L"Ingress:",
            Uri,
            Listen != FALSE ? L"listens" : L"connects");

    return S_OK;
}

static
VOID
CloseEndpoint (
    _Inout_ ENDPOINT* Endpoint,
    _In_ UINT32 TimeoutMs
    )

/*++

Routine Description:

    Closes and destroys the channel underlying a raw endpoint.

Arguments:

    Endpoint  - Supplies and receives the endpoint state containing the
                channel and transport.

    TimeoutMs - Supplies the timeout in milliseconds.

--*/

{
    if (Endpoint->Channel != nullptr)
    {
        LOG_IF_FAILED(LmqCloseChannel(Endpoint->Channel,
                                      TimeoutMs));

        LOG_IF_FAILED(LmqDestroyChannel(&Endpoint->Channel));
    }
}

static
HRESULT
ConnectLocator (
    _In_ const OPTIONS& Options,
    _Out_ LMQ_LOCATOR* Locator,
    _Inout_ PLMQ_LOCATOR_NODE_INFO Node
    )

/*++

Routine Description:

    Connects to the selected namespace and retrieves the local node record.

Arguments:

    Options - Supplies the options for the sample.

    Locator - Receives the locator connection.

    Node    - Supplies a record with its Size field initialized and receives
              the locator node information.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqLocatorConnectNamespace(Options.Locator,
                                                Options.NamespaceSet != FALSE ? &Options.Namespace : nullptr,
                                                5000,
                                                nullptr,
                                                Locator));

    RETURN_IF_FAILED(LmqLocatorGetNodeInfo(*Locator,
                                           Node,
                                           nullptr));

    WCHAR Text[SAMPLE_GUID_CCH]{};

    RETURN_IF_FAILED(SampleFormatGuid(Node->NodeId,
                                      &Text[0]));

    wprintf(L"Local locator node: %s\n",
            &Text[0]);

    return S_OK;
}

static
HRESULT
RegisterEgressLink (
    _In_ LMQ_LOCATOR Locator,
    _In_ const OPTIONS& Options,
    _Out_ GUID* LinkId
    )

/*++

Routine Description:

    Registers the egress link used to resolve the sample route.

    Advertises the directed link from this node to the next node of the
    path. The link GUID identifies the egress of this process in every
    route.

Arguments:

    Locator - Supplies the locator connection.

    Options - Supplies the options for the sample.

    LinkId  - Receives the identifier of the registered egress link.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR_LINK_INFO Link{};
    GUID Registration{};
    ULONG Payload{};

    RETURN_IF_FAILED(CoCreateGuid(&Link.LinkId));

    RETURN_IF_FAILED(ULongLongToULong(Options.BufferBytes,
                                      &Payload));

    Link.DestinationNodeId = Options.Next;
    Link.Generation = 1;
    Link.Cost = 1;
    Link.Flags = LMQ_LOCATOR_LINK_SEND | LMQ_LOCATOR_LINK_RELIABLE;
    Link.MaximumPayloadBytes = Payload;

    RETURN_IF_FAILED_MSG(LmqLocatorRegisterLink(Locator,
                                                &Link,
                                                &Registration),
                         "Cannot register the directed link. Link registration needs the account of the locator, LocalSystem, or an administrator. Use Run as administrator.");

    *LinkId = Link.LinkId;

    return S_OK;
}

static
HRESULT
ReceiveCopy (
    _In_ const ENDPOINT& Ingress,
    _Out_ ULONG* Size
    )

/*++

Routine Description:

    Copies a received raw buffer into sample storage before releasing it.

    Receives one buffer and copies it. The copy is valid when the disposal
    returns S_OK; S_FALSE reports a buffer of a lost IPC connection.

Arguments:

    Ingress - Supplies the raw ingress endpoint.

    Size    - Receives the size of the copied transport buffer in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Size = 0;

    PLMQ_TRANSPORTBUFFER Received{};

    RETURN_IF_FAILED(LmqRawChannelReceiveBuffer(Ingress.Transport,
                                                WaitMs,
                                                &Received));

    RETURN_HR_IF_NULL(E_UNEXPECTED,
                      Received);

    const SIZE_T Bytes{ Received->BufferSizeBytes };

    if (Bytes <= sizeof(Copy))
    {
        RtlCopyMemory(&Copy[0],
                      Received->Buffer,
                      Bytes);
    }

    const HRESULT Disposed{ LmqRawChannelDisposeBuffer(Ingress.Transport,
                                                       &Received,
                                                       FALSE) };

    RETURN_IF_FAILED(Disposed);

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 (Disposed != S_OK) || (Bytes > sizeof(Copy)));

    RETURN_IF_FAILED(SizeTToULong(Bytes,
                                  Size));

    return S_OK;
}

static
HRESULT
RunService (
    _In_ const OPTIONS& Options
    )

/*++

Routine Description:

    Publishes the service, receives a routed request, and sends the reply.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Locator{};
    LMQ_LOCATOR_NODE_INFO Node{ sizeof(LMQ_LOCATOR_NODE_INFO) };
    ENDPOINT Ingress{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Locator));

        CloseEndpoint(&Ingress,
                      0);
    })};

    RETURN_IF_FAILED(ConnectLocator(Options,
                                    &Locator,
                                    &Node));

    RETURN_IF_FAILED(OpenEndpoint(Options.Ingress,
                                  FALSE,
                                  Options.IngressConnects == FALSE,
                                  Options.BufferBytes,
                                  &Ingress));

    //
    // Register after the endpoint is open. The payload limit is the complete
    // buffer: the route envelope and the application data.
    //

    LMQ_LOCATOR_SERVICE_INFO Service{};
    GUID Registration{};

    Service.ServiceId = ServiceId;
    Service.State = LMQ_LOCATOR_STATE_READY;

    RETURN_IF_FAILED(ULongLongToULong(Options.BufferBytes,
                                      &Service.MaximumPayloadBytes));

    RETURN_IF_FAILED(CoCreateGuid(&Service.InstanceId));

    RETURN_IF_FAILED(StringCchCopyW(&Service.Endpoint[0],
                                    ARRAYSIZE(Service.Endpoint),
                                    Options.Ingress));

    RETURN_IF_FAILED(LmqLocatorRegisterService(Locator,
                                               &Service,
                                               &Registration));

    printf("Service registered. Waiting for routed buffers.\n");

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        ULONG Size{};
        ULONG Offset{};
        LMQ_ROUTE Route{};
        LMQ_ROUTE_INFO Info{};
        LMQ_ROUTE_HOP Hop{};
        GUID Next{};
        WCHAR Text[TextCch]{};

        RETURN_IF_FAILED(ReceiveCopy(Ingress,
                                     &Size));

        RETURN_IF_FAILED(LmqRouteParseEnvelope(&Copy[0],
                                               Size,
                                               &Route,
                                               nullptr,
                                               nullptr,
                                               nullptr,
                                               &Offset));

        const auto RouteCleanup{ wil::scope_exit([&]()
        {
            LOG_IF_FAILED(LmqRouteClose(&Route));
        })};

        RETURN_IF_FAILED(LmqRouteGetInfo(Route,
                                         &Info));

        //
        // S_FALSE identifies the destination node of the forward path.
        //

        const HRESULT Position{ LmqRouteGetNextHop(Route,
                                                   &Node.NodeId,
                                                   FALSE,
                                                   &Hop,
                                                   &Next) };

        RETURN_IF_FAILED(Position);

        RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     (Position != S_FALSE) || (Offset > Size) || (Size - Offset != sizeof(Text)));

        RtlCopyMemory(&Text[0],
                      &Copy[Offset],
                      sizeof(Text));

        Text[TextCch - 1] = L'\0';

        wprintf(L"Service received over %lu hops: %s\n",
                Info.ForwardHopCount - 1,
                &Text[0]);
    }

    return S_OK;
}

static
HRESULT
RunRouter (
    _In_ const OPTIONS& Options
    )

/*++

Routine Description:

    Registers the egress link and forwards the request and reply through the
    raw endpoints.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Locator{};
    LMQ_LOCATOR_NODE_INFO Node{ sizeof(LMQ_LOCATOR_NODE_INFO) };
    ENDPOINT Ingress{};
    ENDPOINT Egress{};
    GUID LinkId{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorClose(&Locator));

        CloseEndpoint(&Egress,
                      5000);

        CloseEndpoint(&Ingress,
                      0);
    })};

    RETURN_IF_FAILED(ConnectLocator(Options,
                                    &Locator,
                                    &Node));

    RETURN_IF_FAILED(OpenEndpoint(Options.Ingress,
                                  FALSE,
                                  Options.IngressConnects == FALSE,
                                  Options.BufferBytes,
                                  &Ingress));

    RETURN_IF_FAILED(OpenEndpoint(Options.Egress,
                                  TRUE,
                                  Options.EgressListens,
                                  Options.BufferBytes,
                                  &Egress));

    RETURN_IF_FAILED(RegisterEgressLink(Locator,
                                        Options,
                                        &LinkId));

    printf("Link registered. Forwarding routed buffers.\n");

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        ULONG Size{};
        ULONG Offset{};
        LMQ_ROUTE Route{};
        LMQ_ROUTE_HOP Hop{};
        GUID Next{};
        PLMQ_TRANSPORTBUFFER Outgoing{};

        RETURN_IF_FAILED(ReceiveCopy(Ingress,
                                     &Size));

        RETURN_IF_FAILED(LmqRouteParseEnvelope(&Copy[0],
                                               Size,
                                               &Route,
                                               nullptr,
                                               nullptr,
                                               nullptr,
                                               &Offset));

        const auto RouteCleanup{ wil::scope_exit([&]()
        {
            LOG_IF_FAILED(LmqRouteClose(&Route));
        })};

        //
        // The hop of this node names its incarnation, epoch, egress link, and
        // link generation. Forward only a buffer whose route selects the link
        // that this process registered, in its present configuration.
        //

        const HRESULT Position{ LmqRouteGetNextHop(Route,
                                                   &Node.NodeId,
                                                   FALSE,
                                                   &Hop,
                                                   &Next) };

        RETURN_IF_FAILED(Position);

        RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                         (Position != S_OK) || !IsEqualGUID(Hop.OutgoingLinkId,
                                                            LinkId) ||
                         (Hop.LinkGeneration != 1) || (Hop.NodeEpoch != Node.Epoch) || !IsEqualGUID(Hop.IncarnationId,
                                                                                                    Node.IncarnationId) ||
                         !IsEqualGUID(Next,
                                      Options.Next),
                         "The route of a received buffer does not select the link of this router.");

        RETURN_IF_FAILED(LmqRawChannelGetBuffer(Egress.Transport,
                                                WaitMs,
                                                &Outgoing));

        RETURN_HR_IF_NULL(E_UNEXPECTED,
                          Outgoing);

        //
        // The complete buffer goes to the egress with its envelope unchanged.
        //

        RtlCopyMemory(Outgoing->Buffer,
                      &Copy[0],
                      Size);

        Outgoing->BufferSizeBytes = Size;

        const HRESULT Sent{ LmqRawChannelSendBuffer(Egress.Transport,
                                                    &Outgoing,
                                                    FALSE) };

        if (FAILED(Sent))
        {
            LOG_IF_FAILED(LmqRawChannelDisposeBuffer(Egress.Transport,
                                                     &Outgoing,
                                                     FALSE));

            RETURN_IF_FAILED(Sent);
        }

        printf("Router forwarded buffer %llu (%lu bytes).\n",
               Index + 1,
               Size);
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

    Resolves the service route, sends the request, and verifies the reply.

Arguments:

    Options - Supplies the options for the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Locator{};
    LMQ_LOCATOR_NODE_INFO Node{ sizeof(LMQ_LOCATOR_NODE_INFO) };
    ENDPOINT Egress{};
    LMQ_ROUTE Route{};
    GUID LinkId{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqRouteClose(&Route));
        LOG_IF_FAILED(LmqLocatorClose(&Locator));

        CloseEndpoint(&Egress,
                      5000);
    })};

    RETURN_IF_FAILED(ConnectLocator(Options,
                                    &Locator,
                                    &Node));

    RETURN_IF_FAILED(OpenEndpoint(Options.Egress,
                                  TRUE,
                                  Options.EgressListens,
                                  Options.BufferBytes,
                                  &Egress));

    RETURN_IF_FAILED(RegisterEgressLink(Locator,
                                        Options,
                                        &LinkId));

    //
    // The route becomes available when the service record and every link of
    // the path reach the local directory through the locator mesh.
    //

    LMQ_LOCATOR_ROUTE_OPTIONS RouteOptions{};
    HRESULT Resolved{ E_PENDING };
    const UINT64 Started{ GetTickCount64() };

    RouteOptions.Size = sizeof(RouteOptions);
    RouteOptions.RequiredState = LMQ_LOCATOR_STATE_READY;
    RouteOptions.Flags = LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE;

    RETURN_IF_FAILED(ULongLongToULong(Options.BufferBytes,
                                      &RouteOptions.MinimumPayloadBytes));

    printf("Resolving the route to the service.\n");

    do
    {
        Resolved = LmqLocatorResolveRoute(Locator,
                                          &ServiceId,
                                          nullptr,
                                          &RouteOptions,
                                          &Route);

        if (SUCCEEDED(Resolved))
        {
            break;
        }

        Sleep(250);
    }
    while (GetTickCount64() - Started < WaitMs);

    RETURN_IF_FAILED_MSG(Resolved,
                         "No route to the service. Check the locator mesh links, the routers, and the service.");

    LMQ_ROUTE_INFO Info{};

    RETURN_IF_FAILED(LmqRouteGetInfo(Route,
                                     &Info));

    for (ULONG Index = 0; Index < Info.ForwardHopCount; Index++)
    {
        LMQ_ROUTE_HOP Hop{};
        WCHAR NodeText[SAMPLE_GUID_CCH]{};
        WCHAR LinkText[SAMPLE_GUID_CCH]{};

        RETURN_IF_FAILED(LmqRouteGetHop(Route,
                                        FALSE,
                                        Index,
                                        &Hop));

        RETURN_IF_FAILED(SampleFormatGuid(Hop.NodeId,
                                          &NodeText[0]));

        RETURN_IF_FAILED(SampleFormatGuid(Hop.OutgoingLinkId,
                                          &LinkText[0]));

        if (Index + 1 == Info.ForwardHopCount)
        {
            wprintf(L"  Node %lu: %s  (destination)\n",
                    Index + 1,
                    &NodeText[0]);
        }
        else
        {
            wprintf(L"  Node %lu: %s  Link: %s\n",
                    Index + 1,
                    &NodeText[0],
                    &LinkText[0]);
        }
    }

    for (UINT64 Index = 0; Index < Options.Count; Index++)
    {
        PLMQ_TRANSPORTBUFFER Outgoing{};
        ULONG Envelope{};
        WCHAR Text[TextCch]{};

        RETURN_IF_FAILED(StringCchPrintfW(&Text[0],
                                          ARRAYSIZE(Text),
                                          L"Work item %llu from client process %lu",
                                          Index + 1,
                                          GetCurrentProcessId()));

        RETURN_IF_FAILED(LmqRawChannelGetBuffer(Egress.Transport,
                                                WaitMs,
                                                &Outgoing));

        RETURN_HR_IF_NULL(E_UNEXPECTED,
                          Outgoing);

        const auto BufferCleanup{ wil::scope_exit([&]()
        {
            if (Outgoing != nullptr)
            {
                LOG_IF_FAILED(LmqRawChannelDisposeBuffer(Egress.Transport,
                                                         &Outgoing,
                                                         FALSE));
            }
        })};
        ULONG Capacity{};

        RETURN_IF_FAILED(ULongLongToULong(Options.BufferBytes,
                                          &Capacity));

        //
        // The envelope carries the complete route. The application data
        // follows it in the same buffer.
        //

        RETURN_IF_FAILED(LmqRouteWriteEnvelope(Route,
                                               FALSE,
                                               nullptr,
                                               nullptr,
                                               Outgoing->Buffer,
                                               Capacity,
                                               &Envelope));

        RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER),
                     (Envelope > Capacity) || (Capacity - Envelope < sizeof(Text)));

        RtlCopyMemory(Outgoing->Buffer + Envelope,
                      &Text[0],
                      sizeof(Text));

        Outgoing->BufferSizeBytes = Envelope + sizeof(Text);

        RETURN_IF_FAILED(LmqRawChannelSendBuffer(Egress.Transport,
                                                 &Outgoing,
                                                 FALSE));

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
    printf("\nNestedRealmRouting 1.0 - LwMQ Routed Buffers Across Containers, VMs, and a Host Switch.\n\n");

    OPTIONS Options{};
    BOOL Usage{ Count < 2 };
    BOOL Listen{};
    BOOL Connect{};

    Options.Count = 5;
    Options.BufferBytes = 4096;

    for (int Index = 2; (Index < Count) && (Usage == FALSE); Index++)
    {
        const PCWSTR Option{ Arguments[Index] };

        //
        // -listen and -connect select the connection role of the next endpoint.
        //

        if (SampleOption(Option,
                         L"-listen"))
        {
            Listen = TRUE;

            continue;
        }

        if (SampleOption(Option,
                         L"-connect"))
        {
            Connect = TRUE;

            continue;
        }

        if (Index + 1 == Count)
        {
            Usage = TRUE;

            break;
        }

        const PCWSTR Value{ Arguments[++Index] };

        if (SampleOption(Option,
                         L"-locator"))
        {
            Options.Locator = Value;
        }
        else if (SampleOption(Option,
                              L"-namespace"))
        {
            Usage = FAILED(SampleParseGuid(Value,
                                           &Options.Namespace));

            Options.NamespaceSet = TRUE;
        }
        else if (SampleOption(Option,
                              L"-next"))
        {
            Usage = FAILED(SampleParseGuid(Value,
                                           &Options.Next));
        }
        else if (SampleOption(Option,
                              L"-ingress"))
        {
            Options.Ingress = Value;
            Options.IngressConnects = Connect;
        }
        else if (SampleOption(Option,
                              L"-egress"))
        {
            Options.Egress = Value;
            Options.EgressListens = Listen;
        }
        else if (SampleOption(Option,
                              L"-count"))
        {
            Usage = FAILED(SampleParsePositiveInteger(Value,
                                                      &Options.Count));
        }
        else if (SampleOption(Option,
                              L"-buffer-size"))
        {
            Usage = FAILED(SampleParsePositiveInteger(Value,
                                                      &Options.BufferBytes)) || (Options.BufferBytes > MaximumBufferBytes) ||
                    (Options.BufferBytes < 1024);
        }
        else
        {
            Usage = TRUE;
        }

        Listen = FALSE;
        Connect = FALSE;
    }

    const BOOL Service{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                         L"service") };

    const BOOL Router{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                        L"router") };

    const BOOL Client{ (Usage == FALSE) && SampleOption(Arguments[1],
                                                        L"client") };

    const BOOL NeedsIngress{ (Service != FALSE) || (Router != FALSE) };
    const BOOL NeedsEgress{ (Router != FALSE) || (Client != FALSE) };

    if (((Service == FALSE) && (Router == FALSE) && (Client == FALSE)) ||
        ((NeedsIngress != FALSE) && (Options.Ingress == nullptr)) ||
        ((NeedsEgress != FALSE) && ((Options.Egress == nullptr) || IsEqualGUID(Options.Next,
                                                                               GUID_NULL))))
    {
        printf("Usage: NestedRealmRouting service -ingress URI [options]\n"
               "       NestedRealmRouting router  -ingress URI -egress URI -next NODE-GUID [options]\n"
               "       NestedRealmRouting client  -egress URI -next NODE-GUID [options]\n\n"
               "-ingress URI      Receive endpoint. It listens; put -connect before it to connect.\n"
               "-egress URI       Send endpoint. It connects; put -listen before it to listen.\n"
               "-next NODE-GUID   Node GUID of the locator at the far end of the egress link.\n"
               "-locator NAME     Local locator endpoint. The default is LwMQ.Locator.\n"
               "-namespace GUID   Locator namespace. The default is the first one of the locator.\n"
               "-count N          Buffers to send, forward, or receive. The default is 5.\n"
               "-buffer-size N    Buffer bytes, 1024 through 65536, equal on every hop and on\n"
               "                  the switch. The default is 4096.\n\n"
               "Start the locators, the switch, the service, and the routers before the client.\n"
               "Run-Loopback.ps1 runs the complete path on one Windows instance.\n");

        return 1;
    }

    HRESULT Result{ LOG_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION)) };

    if (SUCCEEDED(Result))
    {
        Result = LOG_IF_FAILED(Service != FALSE ? RunService(Options) : Router != FALSE ? RunRouter(Options) : RunClient(Options));

        LOG_IF_FAILED(LmqTerminate());
    }

    if (FAILED(Result))
    {
        printf("The routing demo failed (HRESULT 0x%08lx). Check the local locator, the endpoint URIs, and the start order.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
