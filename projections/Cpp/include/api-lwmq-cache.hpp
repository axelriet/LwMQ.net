/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-cache.hpp

Abstract:

    In-memory cache operations and ownership.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-cache.h>
#include <api-lwmq-common.hpp>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::cache
{
inline constexpr detail::StatusCall<&::LmqCreateCache> CreateCache{};
inline constexpr detail::StatusCall<&::LmqClearCache> ClearCache{};
inline constexpr detail::StatusCall<&::LmqDestroyCache> DestroyCache{};
inline constexpr detail::StatusCall<&::LmqGetCacheMetrics> GetCacheMetrics{};
inline constexpr detail::StatusCall<&::LmqAddCacheEntry> AddCacheEntry{};
inline constexpr detail::StatusCall<&::LmqAddCacheEntryFromCallback> AddCacheEntryFromCallback{};
inline constexpr detail::StatusCall<&::LmqRemoveCacheEntry> RemoveCacheEntry{};
inline constexpr detail::StatusCall<&::LmqLookupCacheEntry> LookupCacheEntry{};
inline constexpr detail::StatusCall<&::LmqRetrieveCacheEntry> RetrieveCacheEntry{};
inline constexpr detail::StatusCall<&::LmqRetrieveCacheEntryFromCallback> RetrieveCacheEntryFromCallback{};
inline constexpr detail::StatusCall<&::LmqAdvCacheMemAlloc> AdvCacheMemAlloc{};
inline constexpr detail::StatusCall<&::LmqAdvCacheMemFree> AdvCacheMemFree{};
inline constexpr detail::StatusCall<&::LmqAdvAddCacheExtent> AdvAddCacheExtent{};

using Cache = UniqueHandle<LMQ_CACHE, &::LmqDestroyCache>;

[[nodiscard]] inline
Cache
Create (
    PCLMQ_CACHEPARAMETERS Parameters = nullptr
    )
{
    Cache Result;
    CreateCache(Parameters, Result.Put());

    return Result;
}

inline
HRESULT
Insert (
    const Cache& Owner,
    const LMQ_KEY& Key,
    std::span<const std::byte> Data,
    PCLMQ_ENTROPY Entropy = nullptr,
    WORD Flags = 0,
    FLOAT TtlSeconds = 0
    )
{
    return AddCacheEntry(Owner.Get(),
                         &Key,
                         Data.data(),
                         Data.size(),
                         Entropy,
                         Flags,
                         TtlSeconds);
}

[[nodiscard]] inline
ReadResult
Read (
    const Cache& Owner,
    const LMQ_KEY& Key,
    std::span<std::byte> Buffer,
    PCLMQ_ENTROPY Entropy = nullptr,
    PVOID MissContext = nullptr
    )
{
    SIZE_T Size{ Buffer.size() };
    const HRESULT Result{ RetrieveCacheEntry(Owner.Get(),
                                              &Key,
                                              Buffer.data(),
                                              &Size,
                                              Entropy,
                                              MissContext) };

    return { Result, Size };
}
}

#pragma warning(pop)
