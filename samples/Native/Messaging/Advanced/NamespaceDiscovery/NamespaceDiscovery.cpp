/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    NamespaceDiscovery.cpp

Abstract:

    One process that takes part in several locator namespaces. It publishes
    the same service GUID in each namespace, finds a separate instance in
    each one, and exchanges a routed message inside each namespace.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start one locator that serves the
    namespaces of this sample:

        lwmq-locator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d
                       -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21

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

constexpr ULONG MaximumNamespaces{ 16 };
constexpr GUID ServiceId{ 0x7c3f6a52, 0x2b1d, 0x4e0a, { 0x93, 0x5e, 0x41, 0x7a, 0x0c, 0x6d, 0x2f, 0x18 } };

//
// The state of this process in one namespace. Each namespace has its own
// locator connection, service instance, and receive endpoint.
//

struct PARTICIPANT
{
    GUID NamespaceId;
    GUID InstanceId;
    LMQ_LOCATOR Locator;
    LMQ_CHANNEL Receiver;
    WCHAR Endpoint[128];
    WCHAR NamespaceText[SAMPLE_GUID_CCH];
};

static PARTICIPANT Participants[MaximumNamespaces]{};
static ULONG ParticipantCount{};

static
HRESULT
Join (
    _Inout_ PARTICIPANT* Participant,
    _In_ ULONG Index,
    _In_opt_ PCWSTR LocatorEndpoint
    )

/*++

Routine Description:

    Connects a participant to its namespace and publishes a receiving
    endpoint.

Arguments:

    Participant     - Supplies and receives the namespace participant state.

    Index           - Supplies the zero-based sample index.

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(SampleFormatGuid(Participant->NamespaceId,
                                      &Participant->NamespaceText[0]));

    //
    // The connection uses one namespace for all of its calls. A namespace that
    // the locator does not serve returns ERROR_NOT_FOUND.
    //

    RETURN_IF_FAILED_MSG(LmqLocatorConnectNamespace(LocatorEndpoint,
                                                    &Participant->NamespaceId,
                                                    5000,
                                                    nullptr,
                                                    &Participant->Locator),
                         "Cannot connect to namespace %ls. Start the locator with a -namespace option for it.",
                         &Participant->NamespaceText[0]);

    RETURN_IF_FAILED(CoCreateGuid(&Participant->InstanceId));

    RETURN_IF_FAILED(StringCchPrintfW(&Participant->Endpoint[0],
                                      ARRAYSIZE(Participant->Endpoint),
                                      L"npipe://NamespaceDiscovery-%lu-%lu",
                                      GetCurrentProcessId(),
                                      Index));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Participant->Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Participant->Receiver,
                                     &Participant->Endpoint[0],
                                     65536,
                                     0,
                                     16,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqOpenChannel(Participant->Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    //
    // The service GUID is the same in every namespace. The instance and its
    // endpoint belong to this namespace only.
    //

    LMQ_LOCATOR_SERVICE_INFO Service{};
    GUID Registration{};

    Service.ServiceId = ServiceId;
    Service.InstanceId = Participant->InstanceId;
    Service.State = LMQ_LOCATOR_STATE_READY;
    Service.MaximumPayloadBytes = 65536;

    RETURN_IF_FAILED(StringCchCopyW(&Service.Endpoint[0],
                                    ARRAYSIZE(Service.Endpoint),
                                    &Participant->Endpoint[0]));

    RETURN_IF_FAILED(LmqLocatorRegisterService(Participant->Locator,
                                               &Service,
                                               &Registration));

    wprintf(L"Joined namespace %s\n  Published %s\n",
            &Participant->NamespaceText[0],
            &Participant->Endpoint[0]);

    return S_OK;
}

static
VOID
Leave (
    _Inout_ PARTICIPANT* Participant
    )

/*++

Routine Description:

    Closes the locator connection and releases the participant's receiving
    channel.

Arguments:

    Participant - Supplies and receives the namespace participant state.

--*/

{
    //
    // Closing the connection withdraws the registration from its namespace.
    //

    LOG_IF_FAILED(LmqLocatorClose(&Participant->Locator));

    if (Participant->Receiver != nullptr)
    {
        LOG_IF_FAILED(LmqCloseChannel(Participant->Receiver,
                                      0));

        LOG_IF_FAILED(LmqDestroyChannel(&Participant->Receiver));
    }
}

static
HRESULT
Discover (
    _In_ const PARTICIPANT* Participant,
    _Out_ PLMQ_LOCATOR_SERVICE_INFO Found
    )

/*++

Routine Description:

    Queries services visible to the participant and retrieves a matching
    record.

    Finds the instance of this process in the namespace of the connection
    and verifies that the instances of the other namespaces are absent from
    it.

Arguments:

    Participant - Supplies the namespace participant state.

    Found       - Receives a flag indicating whether a matching instance was
                  found.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Found = {};

    LMQ_LOCATOR_QUERY Query{};

    RETURN_IF_FAILED(LmqLocatorQueryServices(Participant->Locator,
                                             &ServiceId,
                                             LMQ_LOCATOR_STATE_READY,
                                             &Query));

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
    })};
    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                             &Count));

    for (ULONG Index = 0; Index < Count; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};

        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Service));

        if (IsEqualGUID(Service.InstanceId,
                        Participant->InstanceId))
        {
            *Found = Service;
        }

        for (ULONG Other = 0; Other < ParticipantCount; Other++)
        {
            RETURN_HR_IF_MSG(E_UNEXPECTED,
                             (&Participants[Other] != Participant) && IsEqualGUID(Service.InstanceId,
                                                                                  Participants[Other].InstanceId),
                             "An instance of another namespace is in this directory.");
        }
    }

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                 IsEqualGUID(Found->InstanceId,
                             GUID_NULL));

    wprintf(L"Namespace %s\n  %lu instance(s) of the service; this process owns %s\n",
            &Participant->NamespaceText[0],
            Count,
            &Found->Endpoint[0]);

    return S_OK;
}

static
HRESULT
Exchange (
    _In_ const PARTICIPANT* Participant,
    _In_ PCLMQ_LOCATOR_SERVICE_INFO Service
    )

/*++

Routine Description:

    Resolves a route to the service and sends and verifies the sample
    message.

    Resolves a route in the namespace of the connection and sends one routed
    message to the discovered endpoint.

Arguments:

    Participant - Supplies the namespace participant state.

    Service     - Supplies the discovered service record.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_ROUTE Route{};
    LMQ_ROUTE ReceivedRoute{};
    LMQ_CHANNEL Sender{};
    LMQ_MESSAGE Message{};
    LMQ_MESSAGE Received{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Message != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        }

        if (Received != nullptr)
        {
            LOG_IF_FAILED(LmqDisposeReceivedMessage(&Received));
        }

        LOG_IF_FAILED(LmqRouteClose(&ReceivedRoute));
        LOG_IF_FAILED(LmqRouteClose(&Route));

        if (Sender != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Sender,
                                          5000));

            LOG_IF_FAILED(LmqDestroyChannel(&Sender));
        }
    })};

    RETURN_IF_FAILED(LmqLocatorResolveRoute(Participant->Locator,
                                            &ServiceId,
                                            &Participant->InstanceId,
                                            nullptr,
                                            &Route));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sender));

    RETURN_IF_FAILED(LmqAddTransport(Sender,
                                     &Service->Endpoint[0],
                                     65536,
                                     16,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    LMQ_SENDQUEUE Queue{};

    RETURN_IF_FAILED(LmqAddSendQueue(Sender,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &Queue));

    RETURN_IF_FAILED(LmqOpenChannel(Sender,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    RETURN_IF_FAILED(LmqCreateRoutedMessage(Route,
                                            FALSE,
                                            nullptr,
                                            1,
                                            &Message));

    RETURN_IF_FAILED(LmqAppendFrame(Message,
                                    &Participant->NamespaceId,
                                    sizeof(Participant->NamespaceId),
                                    0));

    RETURN_IF_FAILED(LmqPostMessage(Queue,
                                    &Message,
                                    0));

    USHORT Frames{};

    RETURN_IF_FAILED(LmqReceiveMessage(Participant->Receiver,
                                       5000,
                                       &Frames,
                                       nullptr,
                                       &Received));

    RETURN_IF_FAILED(LmqGetMessageRoute(Received,
                                        &ReceivedRoute,
                                        nullptr,
                                        nullptr,
                                        nullptr));

    //
    // The route records its namespace in LMQ_ROUTE_INFO.MeshId.
    //

    LMQ_ROUTE_INFO Info{};

    RETURN_IF_FAILED(LmqRouteGetInfo(ReceivedRoute,
                                     &Info));

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 (Frames != 2) || !IsEqualGUID(Info.MeshId,
                                               Participant->NamespaceId) || !IsEqualGUID(Info.InstanceId,
                                                                                         Participant->InstanceId));

    wprintf(L"  Received a routed message whose route belongs to this namespace.\n");

    return S_OK;
}

static
HRESULT
Run (
    _In_opt_ PCWSTR LocatorEndpoint
    )

/*++

Routine Description:

    Starts the participants and checks discovery and messaging across
    namespace boundaries.

Arguments:

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    const auto Cleanup{ wil::scope_exit([&]()
    {
        for (ULONG Index = 0; Index < ParticipantCount; Index++)
        {
            Leave(&Participants[Index]);
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    for (ULONG Index = 0; Index < ParticipantCount; Index++)
    {
        RETURN_IF_FAILED(Join(&Participants[Index],
                              Index,
                              LocatorEndpoint));
    }

    printf("\n");

    for (ULONG Index = 0; Index < ParticipantCount; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};

        RETURN_IF_FAILED(Discover(&Participants[Index],
                                  &Service));

        RETURN_IF_FAILED(Exchange(&Participants[Index],
                                  &Service));
    }

    //
    // A namespace GUID that the locator does not serve has no directory.
    //

    GUID Absent{};
    LMQ_LOCATOR Locator{};

    RETURN_IF_FAILED(CoCreateGuid(&Absent));

    const HRESULT Connected{ LmqLocatorConnectNamespace(LocatorEndpoint,
                                                        &Absent,
                                                        5000,
                                                        nullptr,
                                                        &Locator) };

    LOG_IF_FAILED(LmqLocatorClose(&Locator));

    RETURN_HR_IF(E_UNEXPECTED,
                 Connected != HRESULT_FROM_WIN32(ERROR_NOT_FOUND));

    printf("\nA namespace that the locator does not serve returns ERROR_NOT_FOUND.\n");

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nNamespaceDiscovery 1.0 - LwMQ Locator Namespaces Demo.\n\n");

    PCWSTR LocatorEndpoint{};
    BOOL Usage{};

    for (int Index = 1; (Index < Count) && (Usage == FALSE); Index++)
    {
        if (Index + 1 == Count)
        {
            Usage = TRUE;
        }
        else if (SampleOption(Arguments[Index],
                              L"-locator"))
        {
            LocatorEndpoint = Arguments[++Index];
        }
        else if (SampleOption(Arguments[Index],
                              L"-namespace") && (ParticipantCount < MaximumNamespaces))
        {
            Usage = FAILED(SampleParseGuid(Arguments[++Index],
                                           &Participants[ParticipantCount].NamespaceId));

            ParticipantCount++;
        }
        else
        {
            Usage = TRUE;
        }
    }

    if (Usage != FALSE)
    {
        printf("Usage: NamespaceDiscovery [-locator LOCAL-ENDPOINT] [-namespace GUID]...\n"
               "Repeat -namespace for each namespace to join, up to 16. Without the option,\n"
               "the sample joins its two default namespaces. Start the locator first:\n\n"
               "  lwmq-locator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d\n"
               "                 -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21\n");

        return 1;
    }

    if (ParticipantCount == 0)
    {
        Participants[0].NamespaceId = SAMPLE_NAMESPACE_FIRST;
        Participants[1].NamespaceId = SAMPLE_NAMESPACE_SECOND;
        ParticipantCount = 2;
    }

    const HRESULT Result{ LOG_IF_FAILED(Run(LocatorEndpoint)) };

    if (FAILED(Result))
    {
        printf("The namespace demo failed (HRESULT 0x%08lx). Start lwmq-locator.exe with a -namespace option for each namespace.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
