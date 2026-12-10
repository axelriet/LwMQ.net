/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-segmented-cache.hpp

Abstract:

    Segmented cache operations and ownership.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-segmented-cache.h>
#include <api-lwmq-common.hpp>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::segmented_cache
{
inline constexpr detail::StatusCall<&::LmqCreateSegmentedCache> CreateSegmentedCache{};
inline constexpr detail::StatusCall<&::LmqClearSegmentedCache> ClearSegmentedCache{};
inline constexpr detail::StatusCall<&::LmqDestroySegmentedCache> DestroySegmentedCache{};
inline constexpr detail::StatusCall<&::LmqGetSegmentedCacheMetrics> GetSegmentedCacheMetrics{};
inline constexpr detail::StatusCall<&::LmqAddSegmentedCacheEntry> AddSegmentedCacheEntry{};
inline constexpr detail::StatusCall<&::LmqAddSegmentedCacheEntryFromCallback> AddSegmentedCacheEntryFromCallback{};
inline constexpr detail::StatusCall<&::LmqRemoveSegmentedCacheEntry> RemoveSegmentedCacheEntry{};
inline constexpr detail::StatusCall<&::LmqLookupSegmentedCacheEntry> LookupSegmentedCacheEntry{};
inline constexpr detail::StatusCall<&::LmqRetrieveSegmentedCacheEntry> RetrieveSegmentedCacheEntry{};
inline constexpr detail::StatusCall<&::LmqRetrieveSegmentedCacheEntryFromCallback> RetrieveSegmentedCacheEntryFromCallback{};
inline constexpr detail::StatusCall<&::LmqAdvSegmentedCacheMemAlloc> AdvSegmentedCacheMemAlloc{};
inline constexpr detail::StatusCall<&::LmqAdvSegmentedCacheMemFree> AdvSegmentedCacheMemFree{};
inline constexpr detail::StatusCall<&::LmqAdvSegmentedCacheAddExtent> AdvSegmentedCacheAddExtent{};

using Cache = UniqueHandle<LMQ_SEGMENTEDCACHE, &::LmqDestroySegmentedCache>;

[[nodiscard]] inline
Cache
Create (
    WORD Segments,
    PCLMQ_CACHEPARAMETERS Parameters = nullptr,
    LMQ_SEGMENTEDCACHE_KEYTYPE KeyType = LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
    BYTE KeyWordOffset = 0
    )
{
    Cache Result;

    CreateSegmentedCache(Parameters,
                         KeyType,
                         KeyWordOffset,
                         Segments,
                         Result.Put());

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
    return AddSegmentedCacheEntry(Owner.Get(),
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

    const HRESULT Result{ RetrieveSegmentedCacheEntry(Owner.Get(),
                                                       &Key,
                                                       Buffer.data(),
                                                       &Size,
                                                       Entropy,
                                                       MissContext) };

    return { Result, Size };
}
}

#pragma warning(pop)
