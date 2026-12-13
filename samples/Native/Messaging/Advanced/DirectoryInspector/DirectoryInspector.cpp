/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    DirectoryInspector.cpp

Abstract:

    Print what a locator namespace knows: the local node, every service
    instance in every state, and the nodes that host those instances with
    their load and the age of their last heartbeat.

    The sample only reads. Run it next to publishers such as BalancedWorkers
    or ServiceLifecycle to see their records.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Start lwmq-locator.exe in a console,
    or start a locator service configured through SCM.

Author:

    Axel Rietschin (07-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>
#include <api-lwmq-samples-locator.h>

constexpr UINT32 CallTimeoutMs{ 5000 };

static
VOID
PrintLoad (
    _In_ ULONG Load
    )

/*++

Routine Description:

    Prints a published load as a percentage or reports its absence.

Arguments:

    Load - Supplies the load in hundredths of a percent, from 0 to
           LMQ_LOCATOR_MAX_LOAD.

--*/

{
    if (Load == 0)
    {
        printf("no load published");
    }
    else
    {
        printf("load %lu.%02lu%%",
               Load / 100,
               Load % 100);
    }
}

static
HRESULT
PrintNode (
    _In_ const LMQ_LOCATOR_NODE_INFO& Node,
    _In_ BOOL IsLocal
    )

/*++

Routine Description:

    Formats a locator node record for display.

Arguments:

    Node    - Supplies the locator node record.

    IsLocal - Specifies whether the record describes the local locator node.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR NodeText[SAMPLE_GUID_CCH]{};

    RETURN_IF_FAILED(SampleFormatGuid(Node.NodeId,
                                      &NodeText[0]));

    PCWSTR Suffix{ L"" };

    if (IsLocal != FALSE)
    {
        Suffix = L"  (this locator)";
    }

    printf("  node %ls%ls\n",
           &NodeText[0],
           Suffix);

    printf("    ");

    PrintLoad(Node.Load);

    printf(", %lu services, %lu links, last heard %llu ms ago\n",
           Node.ServiceCount,
           Node.LinkCount,
           Node.LastHeardAgeMs);

    return S_OK;
}

static
HRESULT
PrintService (
    _In_ const LMQ_LOCATOR_SERVICE_INFO& Service,
    _In_ BOOL ShowServiceId
    )

/*++

Routine Description:

    Formats a locator service instance record for display.

Arguments:

    Service       - Supplies the service record or identity.

    ShowServiceId - Specifies whether to print the service identifier.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Text[SAMPLE_GUID_CCH]{};

    if (ShowServiceId != FALSE)
    {
        RETURN_IF_FAILED(SampleFormatGuid(Service.ServiceId,
                                          &Text[0]));

        printf("  service  %ls\n",
               &Text[0]);
    }

    RETURN_IF_FAILED(SampleFormatGuid(Service.InstanceId,
                                      &Text[0]));

    //
    // The locator sets the trusted flag for a publisher that has locator
    // administration rights or that a publisher policy names. Route selection
    // prefers the trusted instances of a service.
    //

    PCWSTR Trusted{ L"" };

    if ((Service.PublisherFlags & LMQ_LOCATOR_PUBLISHER_TRUSTED) != 0)
    {
        Trusted = L"  trusted";
    }

    printf("  instance %ls  %ls%ls\n",
           &Text[0],
           SampleStateName(Service.State),
           Trusted);

    RETURN_IF_FAILED(SampleFormatGuid(Service.HostingNodeId,
                                      &Text[0]));

    printf("    hosted on %ls, revision %llu, payload limit %lu bytes\n",
           &Text[0],
           Service.Revision,
           Service.MaximumPayloadBytes);

    printf("    endpoint  %ls\n",
           &Service.Endpoint[0]);

    return S_OK;
}

static
HRESULT
PrintHostingNodes (
    _In_ LMQ_LOCATOR Locator,
    _In_ LMQ_LOCATOR_QUERY Query,
    _In_ ULONG Count,
    _In_ const GUID& LocalNodeId
    )

/*++

Routine Description:

    Prints the nodes hosting the instances in a service query.

    QueryNode returns the last heartbeat of a node, about a second old. An
    application that balances work over nodes reads it about once a second,
    not for each unit of work.

Arguments:

    Locator     - Supplies the locator connection.

    Query       - Supplies the service query snapshot.

    Count       - Supplies the number of service records in the query.

    LocalNodeId - Supplies the identifier of the local locator node.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    for (ULONG Index = 0; Index < Count; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};

        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Service));

        //
        // Several instances can share a node. Print each node once.
        //

        BOOL Printed{};

        for (ULONG Earlier = 0; (Earlier < Index) && (Printed == FALSE); Earlier++)
        {
            LMQ_LOCATOR_SERVICE_INFO Other{};

            RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                       Earlier,
                                                       &Other));

            Printed = IsEqualGUID(Other.HostingNodeId,
                                  Service.HostingNodeId);
        }

        if (Printed != FALSE)
        {
            continue;
        }

        LMQ_LOCATOR_NODE_INFO Node{ sizeof(LMQ_LOCATOR_NODE_INFO) };

        const HRESULT Result{ LmqLocatorQueryNode(Locator,
                                                  &Service.HostingNodeId,
                                                  &Node) };

        if (Result == HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            WCHAR Text[SAMPLE_GUID_CCH]{};

            RETURN_IF_FAILED(SampleFormatGuid(Service.HostingNodeId,
                                              &Text[0]));

            printf("  node %ls\n    the directory has no active record of this node\n",
                   &Text[0]);

            continue;
        }

        RETURN_IF_FAILED(Result);

        RETURN_IF_FAILED(PrintNode(Node,
                                   IsEqualGUID(Node.NodeId,
                                               LocalNodeId)));
    }

    return S_OK;
}

static
HRESULT
Inspect (
    _In_opt_ PCWSTR LocatorEndpoint,
    _In_opt_ PCGUID NamespaceId,
    _In_opt_ PCGUID FilterServiceId
    )

/*++

Routine Description:

    Connects to the locator and prints the visible nodes and services.

Arguments:

    LocatorEndpoint - Supplies the optional locator endpoint descriptor.

    NamespaceId     - Supplies the optional namespace identifier.

    FilterServiceId - Supplies the optional service ID to filter the query.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_LOCATOR Locator{};
    LMQ_LOCATOR_QUERY Query{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqLocatorCloseQuery(&Query));
        LOG_IF_FAILED(LmqLocatorClose(&Locator));
    })};

    //
    // A connection serves one namespace. A null namespace selects the first
    // namespace of the locator.
    //

    RETURN_IF_FAILED(LmqLocatorConnectNamespace(LocatorEndpoint,
                                                NamespaceId,
                                                CallTimeoutMs,
                                                nullptr,
                                                &Locator));

    LMQ_LOCATOR_NODE_INFO Local{ sizeof(LMQ_LOCATOR_NODE_INFO) };
    GUID Namespace{};
    WCHAR Text[SAMPLE_GUID_CCH]{};

    RETURN_IF_FAILED(LmqLocatorGetNodeInfo(Locator,
                                           &Local,
                                           &Namespace));

    RETURN_IF_FAILED(SampleFormatGuid(Namespace,
                                      &Text[0]));

    printf("Namespace %ls\n\n"
           "Local node\n",
           &Text[0]);

    RETURN_IF_FAILED(PrintNode(Local,
                               TRUE));

    //
    // Zero selects every state: READY, DRAINING, and STOPPED instances.
    //

    RETURN_IF_FAILED(LmqLocatorQueryServices(Locator,
                                             FilterServiceId,
                                             0,
                                             &Query));

    ULONG Count{};

    RETURN_IF_FAILED(LmqLocatorGetQueryCount(Query,
                                             &Count));

    printf("\nService instances: %lu\n",
           Count);

    for (ULONG Index = 0; Index < Count; Index++)
    {
        LMQ_LOCATOR_SERVICE_INFO Service{};

        RETURN_IF_FAILED(LmqLocatorGetQueryService(Query,
                                                   Index,
                                                   &Service));

        RETURN_IF_FAILED(PrintService(Service,
                                      FilterServiceId == nullptr));
    }

    if (Count != 0)
    {
        printf("\nHosting nodes\n");

        RETURN_IF_FAILED(PrintHostingNodes(Locator,
                                           Query,
                                           Count,
                                           Local.NodeId));
    }

    return S_OK;
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nDirectoryInspector 1.0 - LwMQ Locator Directory Inspector.\n\n");

    PCWSTR LocatorEndpoint{};
    GUID NamespaceId{};
    GUID ServiceFilter{};
    BOOL HaveNamespace{};
    BOOL HaveService{};
    BOOL Usage{};

    for (int Index = 1; (Index < Count) && (Usage == FALSE); Index++)
    {
        if ((Index + 1) == Count)
        {
            Usage = TRUE;
        }
        else if (SampleOption(Arguments[Index],
                              L"-locator"))
        {
            LocatorEndpoint = Arguments[++Index];
        }
        else if (SampleOption(Arguments[Index],
                              L"-namespace"))
        {
            Usage = FAILED(SampleParseGuid(Arguments[++Index],
                                           &NamespaceId));

            HaveNamespace = TRUE;
        }
        else if (SampleOption(Arguments[Index],
                              L"-service"))
        {
            Usage = FAILED(SampleParseGuid(Arguments[++Index],
                                           &ServiceFilter));

            HaveService = TRUE;
        }
        else
        {
            Usage = TRUE;
        }
    }

    if (Usage != FALSE)
    {
        printf("Usage: DirectoryInspector [-locator LOCAL-ENDPOINT] [-namespace GUID] [-service GUID]\n"
               "Prints the local node, the service instances of a namespace, and their hosting\n"
               "nodes. Without -namespace, the sample reads the first namespace of the locator.\n"
               "Without -service, it lists every service. Start the locator first.\n");

        return 1;
    }

    PCGUID Namespace{};
    PCGUID Service{};

    if (HaveNamespace != FALSE)
    {
        Namespace = &NamespaceId;
    }

    if (HaveService != FALSE)
    {
        Service = &ServiceFilter;
    }

    const HRESULT Result{ LOG_IF_FAILED(Inspect(LocatorEndpoint,
                                                Namespace,
                                                Service)) };

    if (FAILED(Result))
    {
        printf("The directory inspection failed (HRESULT 0x%08lx). Start lwmq-locator.exe, and check the namespace the locator serves.\n",
               Result);
    }

    if (FAILED(Result))
    {
        return 1;
    }

    return 0;
}
