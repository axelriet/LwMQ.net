/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-routing.hpp

Abstract:

    Published route records and routing envelope types.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-routing.h>
#include <api-lwmq-common.hpp>

namespace lwmq::routing
{

using Hop = LMQ_ROUTE_HOP;
using Info = LMQ_ROUTE_INFO;
using Wire = LMQ_ROUTE_WIRE;
using Envelope = LMQ_ROUTING_ENVELOPE;

inline constexpr ULONG WireMagic{ LMQ_ROUTE_WIRE_MAGIC };
inline constexpr ULONG WireVersion{ LMQ_ROUTE_WIRE_VERSION };
inline constexpr ULONG EnvelopeMagic{ LMQ_ROUTING_ENVELOPE_MAGIC };
inline constexpr ULONG EnvelopeVersion{ LMQ_ROUTING_ENVELOPE_VERSION };
inline constexpr ULONG ReplyFlag{ LMQ_ROUTING_ENVELOPE_REPLY };
}
