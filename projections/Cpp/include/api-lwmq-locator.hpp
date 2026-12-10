/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-locator.hpp

Abstract:

    Service discovery, query snapshots, and route operations.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-locator.h>
#include <api-lwmq-common.hpp>
#include <api-lwmq-routing.hpp>

namespace lwmq::locator
{
inline constexpr detail::StatusCall<&::LmqLocatorConnect> LocatorConnect{};
inline constexpr detail::StatusCall<&::LmqLocatorConnectEx> LocatorConnectEx{};
inline constexpr detail::StatusCall<&::LmqLocatorConnectNamespace> LocatorConnectNamespace{};
inline constexpr detail::StatusCall<&::LmqLocatorClose> LocatorClose{};
inline constexpr detail::StatusCall<&::LmqLocatorGetNodeInfo> LocatorGetNodeInfo{};
inline constexpr detail::StatusCall<&::LmqLocatorRegisterService> LocatorRegisterService{};
inline constexpr detail::StatusCall<&::LmqLocatorUpdateService> LocatorUpdateService{};
inline constexpr detail::StatusCall<&::LmqLocatorUnregisterService> LocatorUnregisterService{};
inline constexpr detail::StatusCall<&::LmqLocatorQueryServices> LocatorQueryServices{};
inline constexpr detail::StatusCall<&::LmqLocatorGetQueryCount> LocatorGetQueryCount{};
inline constexpr detail::StatusCall<&::LmqLocatorGetQueryService> LocatorGetQueryService{};
inline constexpr detail::StatusCall<&::LmqLocatorCloseQuery> LocatorCloseQuery{};
inline constexpr detail::StatusCall<&::LmqLocatorResolveRoute> LocatorResolveRoute{};
inline constexpr detail::StatusCall<&::LmqRouteGetInfo> RouteGetInfo{};
inline constexpr detail::StatusCall<&::LmqRouteGetHop> RouteGetHop{};
inline constexpr detail::StatusCall<&::LmqRouteFormatMoniker> RouteFormatMoniker{};
inline constexpr detail::StatusCall<&::LmqRouteParseMoniker> RouteParseMoniker{};
inline constexpr detail::StatusCall<&::LmqRouteClose> RouteClose{};
inline constexpr detail::StatusCall<&::LmqRouteGetNextHop> RouteGetNextHop{};
inline constexpr detail::StatusCall<&::LmqRouteWriteEnvelope> RouteWriteEnvelope{};
inline constexpr detail::StatusCall<&::LmqRouteParseEnvelope> RouteParseEnvelope{};
inline constexpr detail::StatusCall<&::LmqCreateRoutedMessage> CreateRoutedMessage{};
inline constexpr detail::StatusCall<&::LmqGetMessageRoute> GetMessageRoute{};
inline constexpr detail::StatusCall<&::LmqLocatorRegisterLink> LocatorRegisterLink{};
inline constexpr detail::StatusCall<&::LmqLocatorUnregisterLink> LocatorUnregisterLink{};
inline constexpr detail::StatusCall<&::LmqLocatorWaitForChange> LocatorWaitForChange{};
inline constexpr detail::StatusCall<&::LmqLocatorGetGeneration> LocatorGetGeneration{};

using Connection = UniqueHandle<LMQ_LOCATOR, &::LmqLocatorClose>;
using ServiceQuery = UniqueHandle<LMQ_LOCATOR_QUERY, &::LmqLocatorCloseQuery>;
using Route = UniqueHandle<LMQ_ROUTE, &::LmqRouteClose>;

[[nodiscard]] inline
Connection
Connect (
    PCWSTR Endpoint = nullptr,
    UINT32 TimeoutMs = 5'000,
    PCGUID Namespace = nullptr,
    PSID ExpectedServer = nullptr
    )
{
    Connection Result;

    LocatorConnectNamespace(Endpoint,
                            Namespace,
                            TimeoutMs,
                            ExpectedServer,
                            Result.Put());

    return Result;
}

[[nodiscard]] inline
ServiceQuery
QueryServices (
    const Connection& Locator,
    PCGUID ServiceId = nullptr,
    ULONG RequiredState = 0
    )
{
    ServiceQuery Result;

    LocatorQueryServices(Locator.Get(),
                         ServiceId,
                         RequiredState,
                         Result.Put());

    return Result;
}

[[nodiscard]] inline
Route
Resolve (
    const Connection& Locator,
    const GUID& ServiceId,
    PCGUID InstanceId = nullptr,
    PCLMQ_LOCATOR_ROUTE_OPTIONS Options = nullptr
    )
{
    Route Result;

    LocatorResolveRoute(Locator.Get(),
                        &ServiceId,
                        InstanceId,
                        Options,
                        Result.Put());

    return Result;
}

[[nodiscard]] inline
Route
ParseMoniker (
    PCWSTR Moniker
    )
{
    Route Result;
    RouteParseMoniker(Moniker, Result.Put());

    return Result;
}

[[nodiscard]] inline
LMQ_ROUTE_INFO
GetRouteInfo (
    const Route& RouteHandle
    )
{
    LMQ_ROUTE_INFO Result{};
    RouteGetInfo(RouteHandle.Get(), &Result);

    return Result;
}
}
