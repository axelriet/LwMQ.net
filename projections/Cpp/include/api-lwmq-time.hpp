/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-time.hpp

Abstract:

    Native time and elapsed-interval operations.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-time.h>
#include <api-lwmq-common.hpp>
#include <chrono>

namespace lwmq::time
{
inline constexpr auto TimeElapsed{ &::LmqTimeElapsed };
inline constexpr auto TimeElapsedNs{ &::LmqTimeElapsedNs };
inline constexpr auto TimeElapsedNsSince{ &::LmqTimeElapsedNsSince };
inline constexpr auto GetTickCountNs{ &::LmqGetTickCountNs };

using Nanoseconds = std::chrono::duration<UINT64, std::nano>;

[[nodiscard]] inline
Nanoseconds
ElapsedSince (
    UINT64 Start
    ) noexcept
{
    return Nanoseconds{ TimeElapsedNsSince(Start) };
}
}
