/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    RouteEnvelopes.cpp

Abstract:

    Route records, monikers, and routing envelopes without a locator host.

Prerequisites:

    Install the LwMQ SDK and WIL headers. No locator host is required. The
    sample builds a route record with the published wire layout. A running
    lwmq-locator.exe returns live routes from LmqLocatorResolveRoute; see the
    ServiceDiscovery sample. The -moniker option inspects a moniker that
    another program produced.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-locator.h>

constexpr
GUID
SampleId (
    _In_ ULONG Value
    ) noexcept

/*++

Routine Description:

    Builds a synthetic GUID for a sample route identity.

    A locator assigns real GUIDs, epochs, and link generations. The forward
    path is A -> B -> C. The reply path is C -> A.

Arguments:

    Value - Supplies the value to place in the GUID's Data1 field.

Return Value:

    GUID

    A GUID with the supplied value in Data1.

--*/

{
    return GUID{ Value, 0, 0, { 0, 0, 0, 0, 0, 0, 0, 0 } };
}

constexpr GUID NoId{};
constexpr GUID MeshId{ SampleId(0x00000001) };
constexpr GUID ServiceId{ SampleId(0x00000002) };
constexpr GUID InstanceId{ SampleId(0x00000003) };
constexpr GUID ReplyServiceId{ SampleId(0x00000004) };
constexpr GUID ReplyInstanceId{ SampleId(0x00000005) };
constexpr GUID RequestMessageId{ SampleId(0x00000100) };
constexpr GUID NodeA{ SampleId(0x0000000A) };
constexpr GUID NodeB{ SampleId(0x0000000B) };
constexpr GUID NodeC{ SampleId(0x0000000C) };
constexpr GUID NodeD{ SampleId(0x0000000D) };
constexpr GUID IncarnationA{ SampleId(0x000000A1) };
constexpr GUID IncarnationB{ SampleId(0x000000B1) };
constexpr GUID IncarnationC{ SampleId(0x000000C1) };
constexpr GUID LinkAB{ SampleId(0x000000AB) };
constexpr GUID LinkBC{ SampleId(0x000000BC) };
constexpr GUID LinkCA{ SampleId(0x000000CA) };

constexpr ULONG ForwardHops{ 3 };
constexpr ULONG ReplyHops{ 2 };
constexpr ULONG RouteBytes{ sizeof(LMQ_ROUTE_WIRE) + (ForwardHops + ReplyHops) * sizeof(LMQ_ROUTE_HOP) };
constexpr ULONG EnvelopeBytes{ sizeof(LMQ_ROUTING_ENVELOPE) + RouteBytes };
constexpr WCHAR MonikerPrefix[]{ L"lmqroute:1:" };
constexpr SIZE_T MonikerPrefixCch{ ARRAYSIZE(MonikerPrefix) - 1 };

//
// One received request: the routing envelope, the complete route, and the
// raw application payload at the envelope size. The structures match the
// wire layout in api-lwmq-routing.h without padding.
//

struct SAMPLE_ROUTE_RECORD
{
    LMQ_ROUTE_WIRE Header;
    LMQ_ROUTE_HOP Hops[ForwardHops + ReplyHops];
};

struct SAMPLE_REQUEST
{
    LMQ_ROUTING_ENVELOPE Envelope;
    SAMPLE_ROUTE_RECORD Route;
    CHAR Payload[40];
};

constexpr ULONG RequestBytes{ sizeof(SAMPLE_REQUEST) };

static_assert(sizeof(SAMPLE_ROUTE_RECORD) == RouteBytes);
static_assert(RequestBytes == EnvelopeBytes + sizeof(SAMPLE_REQUEST::Payload));

HRESULT
BuildRequest (
    _Out_ SAMPLE_REQUEST* Request
    )

/*++

Routine Description:

    Builds the synthetic request envelope and its payload.

Arguments:

    Request - Receives the sample request envelope and payload.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Request = {};

    LMQ_ROUTE_INFO& Info{ Request->Route.Header.Info };

    Request->Route.Header.Magic = LMQ_ROUTE_WIRE_MAGIC;
    Request->Route.Header.Version = LMQ_ROUTE_WIRE_VERSION;
    Request->Route.Header.Size = RouteBytes;
    Info.MeshId = MeshId;
    Info.ServiceId = ServiceId;
    Info.InstanceId = InstanceId;
    Info.SourceNodeId = NodeA;
    Info.DestinationNodeId = NodeC;
    Info.ReplyServiceId = ReplyServiceId;
    Info.ReplyInstanceId = ReplyInstanceId;
    Info.Flags = LMQ_LOCATOR_ROUTE_REQUIRE_REPLY;
    Info.MaximumPayloadBytes = 65536;
    Info.ReplyMaximumPayloadBytes = 16384;
    Info.ForwardHopCount = ForwardHops;
    Info.ReplyHopCount = ReplyHops;

    //
    // Hop fields: node, incarnation, outgoing link, node epoch, link
    // generation, link flags, and link payload limit. The forward records
    // come first. A terminal record has zero link fields.
    //

    Request->Route.Hops[0] = { NodeA, IncarnationA, LinkAB, 1, 7, LMQ_LOCATOR_LINK_SEND | LMQ_LOCATOR_LINK_RELIABLE, 65536 };
    Request->Route.Hops[1] = { NodeB, IncarnationB, LinkBC, 2, 3, LMQ_LOCATOR_LINK_SEND, 131072 };
    Request->Route.Hops[2] = { NodeC, IncarnationC, NoId, 3, 0, 0, 0 };
    Request->Route.Hops[3] = { NodeC, IncarnationC, LinkCA, 3, 2, LMQ_LOCATOR_LINK_SEND | LMQ_LOCATOR_LINK_RELIABLE, 16384 };
    Request->Route.Hops[4] = { NodeA, IncarnationA, NoId, 1, 0, 0, 0 };

    //
    // The envelope precedes the route. Zero flags select the forward path.
    // A zero correlation GUID starts an exchange.
    //

    Request->Envelope.Magic = LMQ_ROUTING_ENVELOPE_MAGIC;
    Request->Envelope.Version = LMQ_ROUTING_ENVELOPE_VERSION;
    Request->Envelope.Size = EnvelopeBytes;
    Request->Envelope.HopIndex = LMQ_ROUTING_ENVELOPE_FIRST_HOP;
    Request->Envelope.MessageId = RequestMessageId;

    RETURN_IF_FAILED(StringCchCopyA(&Request->Payload[0],
                                    ARRAYSIZE(Request->Payload),
                                    "Request for the destination service."));

    return S_OK;
}

HRESULT
FormatId (
    _In_ const GUID& Id,
    _Out_writes_z_(Capacity) PSTR Text,
    _In_ SIZE_T Capacity
    )

/*++

Routine Description:

    Formats a GUID in the abbreviated form used by the route demonstration.

Arguments:

    Id       - Supplies the GUID.

    Text     - Receives the abbreviated GUID text.

    Capacity - Supplies the capacity of the output buffer in CHARs.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(StringCchPrintfA(Text,
                                      Capacity,
                                      "%08lX-%04hX-%04hX-%02hhX%02hhX-%02hhX%02hhX%02hhX%02hhX%02hhX%02hhX",
                                      Id.Data1,
                                      Id.Data2,
                                      Id.Data3,
                                      Id.Data4[0],
                                      Id.Data4[1],
                                      Id.Data4[2],
                                      Id.Data4[3],
                                      Id.Data4[4],
                                      Id.Data4[5],
                                      Id.Data4[6],
                                      Id.Data4[7]));

    return S_OK;
}

HRESULT
PrintEnvelope (
    _In_ PCSTR Name,
    _In_ BOOL ReplyPath,
    _In_ const GUID& MessageId,
    _In_ const GUID& CorrelationId,
    _In_reads_bytes_(BufferSize) PCVOID Buffer,
    _In_ ULONG BufferSize,
    _In_ ULONG PayloadOffset
    )

/*++

Routine Description:

    Prints the routed envelope identifiers and payload.

Arguments:

    Name          - Supplies the display label for the envelope.

    ReplyPath     - Specifies whether to use the reply path.

    MessageId     - Supplies the message identifier.

    CorrelationId - Supplies the identifier used to correlate the request
                    and reply.

    Buffer        - Supplies the transport buffer.

    BufferSize    - Supplies the transport buffer size in bytes.

    PayloadOffset - Supplies the offset of the payload in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    CHAR Message[40]{};
    CHAR Correlation[40]{};
    ULONG PayloadBytes{};
    INT PayloadLength{};

    RETURN_IF_FAILED(FormatId(MessageId,
                              &Message[0],
                              ARRAYSIZE(Message)));

    RETURN_IF_FAILED(FormatId(CorrelationId,
                              &Correlation[0],
                              ARRAYSIZE(Correlation)));

    RETURN_IF_FAILED(ULongSub(BufferSize,
                              PayloadOffset,
                              &PayloadBytes));

    RETURN_IF_FAILED(ULongToInt(PayloadBytes,
                                &PayloadLength));

    printf("Parsed the %s envelope:\n"
           "  Direction:      %s path\n"
           "  Message ID:     %s\n"
           "  Correlation ID: %s\n"
           "  Payload:        %lu bytes at offset %lu: \"%.*s\"\n\n",
           Name,
           ReplyPath != FALSE ? "reply" : "forward",
           &Message[0],
           &Correlation[0],
           PayloadBytes,
           PayloadOffset,
           PayloadLength,
           static_cast<PCSTR>(Buffer) + PayloadOffset);

    return S_OK;
}

HRESULT
PrintRoute (
    _In_ LMQ_ROUTE Route,
    _Out_ PLMQ_ROUTE_INFO Info
    )

/*++

Routine Description:

    Prints route metadata and the route's hops.

Arguments:

    Route - Supplies the route handle.

    Info  - Receives the route metadata returned for further inspection.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    CHAR First[40]{};
    CHAR Second[40]{};
    CHAR Third[40]{};

    RETURN_IF_FAILED(LmqRouteGetInfo(Route,
                                     Info));

    RETURN_IF_FAILED(FormatId(Info->MeshId,
                              &First[0],
                              ARRAYSIZE(First)));

    printf("Route information:\n  Mesh:        %s\n",
           &First[0]);

    RETURN_IF_FAILED(FormatId(Info->ServiceId,
                              &First[0],
                              ARRAYSIZE(First)));

    RETURN_IF_FAILED(FormatId(Info->InstanceId,
                              &Second[0],
                              ARRAYSIZE(Second)));

    printf("  Service:     %s, instance %s\n",
           &First[0],
           &Second[0]);

    RETURN_IF_FAILED(FormatId(Info->SourceNodeId,
                              &First[0],
                              ARRAYSIZE(First)));

    RETURN_IF_FAILED(FormatId(Info->DestinationNodeId,
                              &Second[0],
                              ARRAYSIZE(Second)));

    printf("  Source:      %s\n"
           "  Destination: %s\n"
           "  Flags:       0x%08lx%s%s\n"
           "  Forward:     %lu hops, payload limit %lu bytes\n",
           &First[0],
           &Second[0],
           Info->Flags,
           (Info->Flags & LMQ_LOCATOR_ROUTE_REQUIRE_REPLY) != 0 ? " REQUIRE_REPLY" : "",
           (Info->Flags & LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE) != 0 ? " REQUIRE_RELIABLE" : "",
           Info->ForwardHopCount,
           Info->MaximumPayloadBytes);

    if (Info->ReplyHopCount != 0)
    {
        RETURN_IF_FAILED(FormatId(Info->ReplyServiceId,
                                  &First[0],
                                  ARRAYSIZE(First)));

        RETURN_IF_FAILED(FormatId(Info->ReplyInstanceId,
                                  &Second[0],
                                  ARRAYSIZE(Second)));

        printf("  Reply:       %lu hops, payload limit %lu bytes, service %s, instance %s\n",
               Info->ReplyHopCount,
               Info->ReplyMaximumPayloadBytes,
               &First[0],
               &Second[0]);
    }
    else
    {
        printf("  Reply:       none\n");
    }

    //
    // Records are copied by zero-based index from the forward or reply path.
    //

    for (ULONG Direction = 0; Direction < 2; Direction++)
    {
        const BOOL ReplyPath{ Direction != 0 };
        const ULONG Count{ ReplyPath != FALSE ? Info->ReplyHopCount : Info->ForwardHopCount };

        if (Count == 0)
        {
            continue;
        }

        printf("%s path, %lu hops:\n",
               ReplyPath != FALSE ? "Reply" : "Forward",
               Count);

        for (ULONG Index = 0; Index < Count; Index++)
        {
            LMQ_ROUTE_HOP Hop{};

            RETURN_IF_FAILED(LmqRouteGetHop(Route,
                                            ReplyPath,
                                            Index,
                                            &Hop));

            RETURN_IF_FAILED(FormatId(Hop.NodeId,
                                      &First[0],
                                      ARRAYSIZE(First)));

            RETURN_IF_FAILED(FormatId(Hop.IncarnationId,
                                      &Second[0],
                                      ARRAYSIZE(Second)));

            printf("  Hop %lu: node %s, incarnation %s, epoch %llu",
                   Index,
                   &First[0],
                   &Second[0],
                   Hop.NodeEpoch);

            if (Index + 1 == Count)
            {
                printf(" (terminal node)\n");

                continue;
            }

            RETURN_IF_FAILED(FormatId(Hop.OutgoingLinkId,
                                      &Third[0],
                                      ARRAYSIZE(Third)));

            printf("\n         link %s, generation %llu, flags 0x%08lx%s%s%s%s, payload limit %lu bytes\n",
                   &Third[0],
                   Hop.LinkGeneration,
                   Hop.LinkFlags,
                   (Hop.LinkFlags & LMQ_LOCATOR_LINK_SEND) != 0 ? " SEND" : "",
                   (Hop.LinkFlags & LMQ_LOCATOR_LINK_RECEIVE) != 0 ? " RECEIVE" : "",
                   (Hop.LinkFlags & LMQ_LOCATOR_LINK_RELIABLE) != 0 ? " RELIABLE" : "",
                   (Hop.LinkFlags & LMQ_LOCATOR_LINK_AUTHENTICATED) != 0 ? " AUTHENTICATED" : "",
                   Hop.MaximumPayloadBytes);
        }
    }

    return S_OK;
}

HRESULT
WalkPath (
    _In_ LMQ_ROUTE Route,
    _In_ BOOL ReplyPath
    )

/*++

Routine Description:

    Walks and prints the forward or reply path in order.

Arguments:

    Route     - Supplies the route handle.

    ReplyPath - Specifies whether to use the reply path.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_ROUTE_HOP Hop{};
    GUID Node{};
    GUID Next{};
    CHAR NodeText[40]{};
    CHAR LinkText[40]{};
    CHAR NextText[40]{};

    //
    // The path starts at its first record. A router finds its own record and
    // the next node, then checks the recorded incarnation, epoch, link, and
    // generation against its configuration. S_FALSE marks the destination.
    //

    RETURN_IF_FAILED(LmqRouteGetHop(Route,
                                    ReplyPath,
                                    0,
                                    &Hop));

    Node = Hop.NodeId;

    for (ULONG Step = 0; Step < LMQ_LOCATOR_MAX_ROUTE_HOPS; Step++)
    {
        const HRESULT Position{ LmqRouteGetNextHop(Route,
                                                   &Node,
                                                   ReplyPath,
                                                   &Hop,
                                                   &Next) };

        RETURN_IF_FAILED(Position);

        RETURN_IF_FAILED(FormatId(Node,
                                  &NodeText[0],
                                  ARRAYSIZE(NodeText)));

        if (Position == S_FALSE)
        {
            printf("  Node %s is the destination (S_FALSE): deliver the payload to the service instance.\n",
                   &NodeText[0]);

            return S_OK;
        }

        RETURN_IF_FAILED(FormatId(Hop.OutgoingLinkId,
                                  &LinkText[0],
                                  ARRAYSIZE(LinkText)));

        RETURN_IF_FAILED(FormatId(Next,
                                  &NextText[0],
                                  ARRAYSIZE(NextText)));

        printf("  Node %s sends on link %s, generation %llu, to node %s.\n",
               &NodeText[0],
               &LinkText[0],
               Hop.LinkGeneration,
               &NextText[0]);

        Node = Next;
    }

    RETURN_HR_MSG(E_UNEXPECTED,
                  "The path did not end at a terminal node.");
}

HRESULT
Run (
    VOID
)

/*++

Routine Description:

    Builds a synthetic routed request and inspects its forward and reply
    paths.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SAMPLE_REQUEST Request{};
    LMQ_ROUTE Route{};
    LMQ_ROUTE Restored{};
    LMQ_ROUTE Rejected{};
    LMQ_ROUTE ReplyRoute{};
    PVOID Moniker{};
    PVOID Forward{};
    PVOID Reply{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqRouteClose(&ReplyRoute));
        LOG_IF_FAILED(LmqRouteClose(&Rejected));
        LOG_IF_FAILED(LmqRouteClose(&Restored));
        LOG_IF_FAILED(LmqRouteClose(&Route));
        LOG_IF_FAILED(SampleFree(&Reply));
        LOG_IF_FAILED(SampleFree(&Forward));
        LOG_IF_FAILED(SampleFree(&Moniker));
    })};

    RETURN_IF_FAILED(BuildRequest(&Request));

    printf("Route record: %lu bytes, %lu forward hops, %lu reply hops.\n"
           "Request buffer: %lu bytes, envelope %lu bytes, payload %lu bytes.\n\n",
           RouteBytes,
           ForwardHops,
           ReplyHops,
           RequestBytes,
           EnvelopeBytes,
           RequestBytes - EnvelopeBytes);

    //
    // A receiver parses the envelope at the start of a raw buffer. The route
    // handle owns a validated copy. The buffer stays with the caller.
    //

    BOOL ReplyPath{};
    GUID MessageId{};
    GUID CorrelationId{};
    ULONG PayloadOffset{};

    RETURN_IF_FAILED(LmqRouteParseEnvelope(&Request,
                                           RequestBytes,
                                           &Route,
                                           &ReplyPath,
                                           &MessageId,
                                           &CorrelationId,
                                           &PayloadOffset));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (ReplyPath != FALSE) ||
                     (PayloadOffset != EnvelopeBytes) ||
                     !IsEqualGUID(MessageId,
                                  RequestMessageId) ||
                     !IsEqualGUID(CorrelationId,
                                  NoId),
                     "The parsed request envelope does not match the written one.");

    RETURN_IF_FAILED(PrintEnvelope("request",
                                   ReplyPath,
                                   MessageId,
                                   CorrelationId,
                                   &Request,
                                   RequestBytes,
                                   PayloadOffset));

    LMQ_ROUTE_INFO Info{};

    RETURN_IF_FAILED(PrintRoute(Route,
                                &Info));

    printf("\nForward path walk:\n");

    RETURN_IF_FAILED(WalkPath(Route,
                              FALSE));

    //
    // A node that is not on the path gets ERROR_NOT_FOUND.
    //

    LMQ_ROUTE_HOP Hop{};
    GUID Next{};
    CHAR Id[40]{};
    const HRESULT Missing{ LmqRouteGetNextHop(Route,
                                              &NodeD,
                                              FALSE,
                                              &Hop,
                                              &Next) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Missing != HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                     "A node outside the path was found.");

    RETURN_IF_FAILED(FormatId(NodeD,
                              &Id[0],
                              ARRAYSIZE(Id)));

    printf("  Node %s is not on the path: HRESULT 0x%08lx (ERROR_NOT_FOUND).\n\n",
           &Id[0],
           Missing);

    //
    // A null buffer with zero capacity returns the required size, including
    // the terminator. The moniker carries the complete route as text.
    //

    SIZE_T RequiredCch{};
    SIZE_T MonikerBytes{};

    RETURN_IF_FAILED(LmqRouteFormatMoniker(Route,
                                           nullptr,
                                           0,
                                           &RequiredCch));

    RETURN_IF_FAILED(SizeTMult(RequiredCch,
                               sizeof(WCHAR),
                               &MonikerBytes));

    RETURN_IF_FAILED(SampleAllocate(MonikerBytes,
                                    &Moniker));

    const PWSTR Text{ static_cast<PWSTR>(Moniker) };

    RETURN_IF_FAILED(LmqRouteFormatMoniker(Route,
                                           Text,
                                           RequiredCch,
                                           &RequiredCch));

    printf("Moniker, %zu characters:\n%ls\n\n",
           RequiredCch - 1,
           Text);

    //
    // Parsing restores an owned route. The restored route writes the same
    // forward envelope bytes as the received request.
    //

    ULONG RequiredBytes{};

    RETURN_IF_FAILED(LmqRouteParseMoniker(Text,
                                          &Restored));

    RETURN_IF_FAILED(LmqRouteWriteEnvelope(Restored,
                                           FALSE,
                                           &RequestMessageId,
                                           nullptr,
                                           nullptr,
                                           0,
                                           &RequiredBytes));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     RequiredBytes != EnvelopeBytes,
                     "The restored route has a different envelope size.");

    RETURN_IF_FAILED(SampleAllocate(RequiredBytes,
                                    &Forward));

    RETURN_IF_FAILED(LmqRouteWriteEnvelope(Restored,
                                           FALSE,
                                           &RequestMessageId,
                                           nullptr,
                                           Forward,
                                           RequiredBytes,
                                           &RequiredBytes));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     memcmp(Forward,
                            &Request,
                            RequiredBytes) != 0,
                     "The restored route wrote different envelope bytes.");

    printf("Parsed the moniker: the restored route writes the same %lu-byte envelope.\n",
           RequiredBytes);

    //
    // Parsers validate the decoded route layout. The route text starts after
    // the prefix. Its first character maps to the first route byte, which
    // starts the magic value. A changed magic value is rejected.
    //

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     MonikerBytes <= sizeof(MonikerPrefix),
                     "The moniker has no route text.");

    Text[MonikerPrefixCch] = Text[MonikerPrefixCch] == L'T' ? L'U' : L'T';

    const HRESULT Invalid{ LmqRouteParseMoniker(Text,
                                                &Rejected) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     SUCCEEDED(Invalid),
                     "A changed moniker was accepted.");

    printf("A moniker with a changed magic value is rejected: HRESULT 0x%08lx.\n\n",
           Invalid);

    //
    // The reply selects the independent reply path. A null message GUID gets
    // a fresh value. The request message GUID becomes the correlation GUID.
    // Application bytes follow the envelope.
    //

    constexpr CHAR ReplyText[]{ "Reply from the destination service." };
    constexpr ULONG ReplyTextBytes{ sizeof(ReplyText) };
    ULONG ReplyBytes{};

    RETURN_IF_FAILED(LmqRouteWriteEnvelope(Route,
                                           TRUE,
                                           nullptr,
                                           &RequestMessageId,
                                           nullptr,
                                           0,
                                           &RequiredBytes));

    RETURN_IF_FAILED(ULongAdd(RequiredBytes,
                              ReplyTextBytes,
                              &ReplyBytes));

    RETURN_IF_FAILED(SampleAllocate(ReplyBytes,
                                    &Reply));

    RETURN_IF_FAILED(LmqRouteWriteEnvelope(Route,
                                           TRUE,
                                           nullptr,
                                           &RequestMessageId,
                                           Reply,
                                           ReplyBytes,
                                           &RequiredBytes));

    RETURN_IF_FAILED(StringCchCopyA(static_cast<PSTR>(Reply) + RequiredBytes,
                                    ReplyTextBytes,
                                    &ReplyText[0]));

    GUID ReplyMessageId{};

    RETURN_IF_FAILED(LmqRouteParseEnvelope(Reply,
                                           ReplyBytes,
                                           &ReplyRoute,
                                           &ReplyPath,
                                           &ReplyMessageId,
                                           &CorrelationId,
                                           &PayloadOffset));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (ReplyPath == FALSE) ||
                     (PayloadOffset != RequiredBytes) ||
                     IsEqualGUID(ReplyMessageId,
                                 NoId) ||
                     IsEqualGUID(ReplyMessageId,
                                 RequestMessageId) ||
                     !IsEqualGUID(CorrelationId,
                                  RequestMessageId),
                     "The parsed reply envelope does not match the written one.");

    RETURN_IF_FAILED(PrintEnvelope("reply",
                                   ReplyPath,
                                   ReplyMessageId,
                                   CorrelationId,
                                   Reply,
                                   ReplyBytes,
                                   PayloadOffset));

    printf("Reply path walk:\n");

    RETURN_IF_FAILED(WalkPath(ReplyRoute,
                              TRUE));

    printf("\nRoute moniker and envelope demonstration completed.\n");

    return S_OK;
}

HRESULT
Inspect (
    _In_ PCWSTR Moniker
    )

/*++

Routine Description:

    Parses a route moniker and prints the route it describes.

Arguments:

    Moniker - Supplies the textual route moniker.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_ROUTE Route{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(LmqRouteClose(&Route));
    })};

    const HRESULT Parsed{ LmqRouteParseMoniker(Moniker,
                                               &Route) };

    if (FAILED(Parsed))
    {
        printf("The text is not a valid lmqroute:1: moniker, or its route failed validation.\n");
        RETURN_HR(Parsed);
    }

    LMQ_ROUTE_INFO Info{};

    RETURN_IF_FAILED(PrintRoute(Route,
                                &Info));

    printf("\nForward path walk:\n");

    RETURN_IF_FAILED(WalkPath(Route,
                              FALSE));

    if (Info.ReplyHopCount != 0)
    {
        printf("\nReply path walk:\n");

        RETURN_IF_FAILED(WalkPath(Route,
                                  TRUE));
    }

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
    printf("Usage: RouteEnvelopes [-moniker TEXT] [-help | -?]\n\n"
           "  -moniker TEXT  Parse the lmqroute:1: moniker TEXT and print its route.\n"
           "  -help, -?      Print this text.\n\n"
           "Without options, the sample builds a route record with the published wire\n"
           "layout, parses it from a routing envelope, walks both paths, round-trips the\n"
           "moniker, and writes a reply envelope. No locator host is required.\n");
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nRouteEnvelopes 1.0 - LwMQ Route Moniker and Envelope Demo.\n\n");

    PCWSTR Moniker{};

    for (int Index = 1; Index < Count; Index++)
    {
        if ((CompareStringOrdinal(Arguments[Index],
                                  -1,
                                  L"-moniker",
                                  -1,
                                  FALSE) == CSTR_EQUAL) &&
            (Index + 1 < Count) &&
            (Moniker == nullptr))
        {
            Index++;
            Moniker = Arguments[Index];
        }
        else
        {
            PrintUsage();

            return ((CompareStringOrdinal(Arguments[Index],
                                          -1,
                                          L"-help",
                                          -1,
                                          FALSE) == CSTR_EQUAL) ||
                    (CompareStringOrdinal(Arguments[Index],
                                          -1,
                                          L"-?",
                                          -1,
                                          FALSE) == CSTR_EQUAL)) ? 0 : 1;
        }
    }

    const HRESULT Result{ LOG_IF_FAILED(Moniker != nullptr ? Inspect(Moniker) : Run()) };

    if (FAILED(Result))
    {
        printf("RouteEnvelopes failed (HRESULT 0x%08lx).\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
