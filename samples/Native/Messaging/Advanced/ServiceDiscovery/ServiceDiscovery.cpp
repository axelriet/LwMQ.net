/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    ServiceDiscovery.cpp

Abstract:

    Publish a local endpoint, discover it, and exchange a routed message.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start lwmq-locator.exe in a console,
    or start a locator service configured through SCM. An optional argument
    selects a local locator endpoint name.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-messaging.h>

#pragma comment(lib, "ole32.lib")

static
HRESULT
Run (
    _In_opt_ PCWSTR LocatorEndpoint
    )

/*++

Routine Description:

    Registers a service, resolves a route to it, and demonstrates a routed
    exchange.

Arguments:

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Sender{};
    LMQ_CHANNEL Receiver{};
    LMQ_LOCATOR Locator{};
    LMQ_LOCATOR_QUERY Query{};
    LMQ_ROUTE Route{};
    LMQ_ROUTE ReceivedRoute{};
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
        LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
        LOG_IF_FAILED(LmqLocatorClose(&Locator));

        if (Sender != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Sender,
                                          5000));

            LOG_IF_FAILED(LmqDestroyChannel(&Sender));
        }

        if (Receiver != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Receiver,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Receiver));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    RETURN_IF_FAILED(LmqLocatorConnect(LocatorEndpoint,
                                       5000,
                                       &Locator));

    GUID Instance{};
    WCHAR Endpoint[128]{};

    RETURN_IF_FAILED(CoCreateGuid(&Instance));

    RETURN_IF_FAILED(StringCchPrintfW(&Endpoint[0],
                                      ARRAYSIZE(Endpoint),
                                      L"npipe://ServiceDiscovery-%08lx%04x%04x-%lu",
                                      Instance.Data1,
                                      Instance.Data2,
                                      Instance.Data3,
                                      GetCurrentProcessId()));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Receiver));

    RETURN_IF_FAILED(LmqAddTransport(Receiver,
                                     &Endpoint[0],
                                     65536,
                                     0,
                                     16,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    RETURN_IF_FAILED(LmqOpenChannel(Receiver,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    //
    // Registration follows endpoint creation. This connection owns the record.
    // Closing it withdraws the record from the locator mesh.
    //

    const GUID ServiceId{ 0x20264470, 0x96d8, 0x4cb2, { 0x9a, 0xbe, 0x51, 0x89, 0xd6, 0x20, 0x73, 0x11 } };
    LMQ_LOCATOR_SERVICE_INFO Service{};
    GUID Registration{};

    Service.ServiceId = ServiceId;
    Service.InstanceId = Instance;
    Service.State = LMQ_LOCATOR_STATE_READY;
    Service.MaximumPayloadBytes = 65536;

    RETURN_IF_FAILED(StringCchCopyW(&Service.Endpoint[0],
                                    ARRAYSIZE(Service.Endpoint),
                                    &Endpoint[0]));

    RETURN_IF_FAILED(LmqLocatorRegisterService(Locator,
                                               &Service,
                                               &Registration));

    RETURN_IF_FAILED(LmqLocatorQueryServices(Locator,
                                             &ServiceId,
                                             LMQ_LOCATOR_STATE_READY,
                                             &Query));

    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                             &Count));

    BOOL Found{};

    for (ULONG Index = 0; Index < Count; Index++)
    {
        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Service));

        if (IsEqualGUID(Service.InstanceId,
                        Instance))
        {
            Found = TRUE;

            break;
        }
    }

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                 Found == FALSE);

    wprintf(L"Discovered endpoint: %s\n",
            &Service.Endpoint[0]);

    RETURN_IF_FAILED(LmqLocatorResolveRoute(Locator,
                                            &ServiceId,
                                            &Instance,
                                            nullptr,
                                            &Route));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Sender));

    RETURN_IF_FAILED(LmqAddTransport(Sender,
                                     &Service.Endpoint[0],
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

    const CHAR Payload[]{ "Work item for the discovered service." };

    RETURN_IF_FAILED(LmqAppendFrame(Message,
                                    &Payload[0],
                                    sizeof(Payload),
                                    0));

    RETURN_IF_FAILED(LmqPostMessage(Queue,
                                    &Message,
                                    0));

    USHORT Frames{};

    RETURN_IF_FAILED(LmqReceiveMessage(Receiver,
                                       5000,
                                       &Frames,
                                       nullptr,
                                       &Received));

    RETURN_IF_FAILED(LmqGetMessageRoute(Received,
                                        &ReceivedRoute,
                                        nullptr,
                                        nullptr,
                                        nullptr));

    LMQ_LOCATOR_NODE_INFO Node{ sizeof(LMQ_LOCATOR_NODE_INFO) };
    LMQ_ROUTE_HOP Hop{};
    GUID NextNode{};

    RETURN_IF_FAILED(LmqLocatorGetNodeInfo(Locator,
                                           &Node,
                                           nullptr));

    const HRESULT Position{ LmqRouteGetNextHop(ReceivedRoute,
                                               &Node.NodeId,
                                               FALSE,
                                               &Hop,
                                               &NextNode) };

    RETURN_IF_FAILED(Position);

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                 (Position != S_FALSE) || (Frames != 2));

    printf("Received %hu frames at the destination: a route envelope and an application frame.\n",
           Frames);

    //
    // A multi-hop router uses Hop.OutgoingLinkId to select its configured
    // egress and checks the recorded node and link generations before sending.
    // This local route has one terminal node.
    //

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nServiceDiscovery 1.0 - LwMQ Locator and Routed Message Demo.\n\n");

    if (Count > 2)
    {
        printf("Usage: ServiceDiscovery [LOCAL-LOCATOR-ENDPOINT]\n");

        return 1;
    }

    const HRESULT Result{ LOG_IF_FAILED(Run(Count == 2 ? Arguments[1] : nullptr)) };

    if (FAILED(Result))
    {
        printf("Service discovery failed (HRESULT 0x%08lx). Start lwmq-locator.exe or your configured locator service.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
