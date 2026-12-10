/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    Discovery.cpp

Abstract:

    Demonstrates locator query snapshots, wire types and routing envelopes.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-locator.hpp>
#include <api-lwmq-messaging-wireformat.hpp>
#include <api-lwmq-routing.hpp>

#include "Samples.hpp"

#include <array>
#include <stdio.h>

VOID
LmqpSampleRoutes (
    VOID
    )
{
    using namespace lwmq;

    static_assert(wire::Type(0x06) == wire::SegmentType::DataFrame);
    constexpr GUID Node{ 1, 0, 0, { 0 } };
    constexpr GUID Incarnation{ 2, 0, 0, { 0 } };

    struct RouteRecord
    {
        routing::Wire Header;
        std::array<routing::Hop, 1> Hops;
    };

    struct Request
    {
        routing::Envelope Envelope;
        RouteRecord Route;
    };

    static_assert(sizeof(RouteRecord) == sizeof(routing::Wire) + sizeof(routing::Hop));
    static_assert(sizeof(Request) == sizeof(routing::Envelope) + sizeof(RouteRecord));
    Request Value{};
    Value.Envelope.Magic = routing::EnvelopeMagic;
    Value.Envelope.Version = routing::EnvelopeVersion;
    Value.Envelope.Size = sizeof(Value);
    Value.Envelope.MessageId = { 3, 0, 0, { 0 } };
    Value.Route.Header.Magic = routing::WireMagic;
    Value.Route.Header.Version = routing::WireVersion;
    Value.Route.Header.Size = sizeof(RouteRecord);
    Value.Route.Header.Info.MeshId = { 4, 0, 0, { 0 } };
    Value.Route.Header.Info.ServiceId = { 5, 0, 0, { 0 } };
    Value.Route.Header.Info.InstanceId = { 6, 0, 0, { 0 } };
    Value.Route.Header.Info.SourceNodeId = Node;
    Value.Route.Header.Info.DestinationNodeId = Node;
    Value.Route.Header.Info.MaximumPayloadBytes = 4096;
    Value.Route.Header.Info.ForwardHopCount = 1;
    Value.Route.Hops.front() = { Node, Incarnation, {}, 1, 0, 0, 0 };

    locator::Route Route;
    ULONG Offset{};

    locator::RouteParseEnvelope(&Value,
                                Value.Envelope.Size,
                                Route.Put(),
                                nullptr,
                                nullptr,
                                nullptr,
                                &Offset);

    const auto Info{ locator::GetRouteInfo(Route) };
    Check(Offset == sizeof(Value) && Info.ForwardHopCount == 1 ? S_OK : E_FAIL);

    printf("Message wire header and routing envelope passed.\n");
}

VOID
LmqpSampleLocator (
    PCWSTR Endpoint
    )
{
    const auto Connection{ lwmq::locator::Connect(Endpoint) };
    const auto Query{ lwmq::locator::QueryServices(Connection) };
    ULONG Count{};
    lwmq::locator::LocatorGetQueryCount(Query.Get(), &Count);

    printf("Locator snapshot: %lu services.\n", Count);
}
