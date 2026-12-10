/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    Data.cpp

Abstract:

    Demonstrates the cache, hashing, compression, storage, file and time APIs.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-cache.hpp>
#include <api-lwmq-files.hpp>
#include <api-lwmq-hash.hpp>
#include <api-lwmq-segmented-cache.hpp>
#include <api-lwmq-storage.hpp>
#include <api-lwmq-time.hpp>

#include "Samples.hpp"

#include <algorithm>
#include <array>
#include <stdio.h>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

VOID
LmqpSampleData (
    VOID
    )
{
    const UINT64 Start{ lwmq::time::GetTickCountNs() };
    constexpr std::array<CHAR, 9> Data{ '1', '2', '3', '4', '5', '6', '7', '8', '9' };
    const auto Payload{ std::as_bytes(std::span{ Data }) };
    const auto Key{ lwmq::hash::RandomKey() };
    const lwmq::hash::HmacContext Hmac{ Key };
    const auto Authentication{ Hmac.Compute(Payload) };

    Hmac.Verify(Payload, Authentication);
    lwmq::Check(lwmq::hash::Crc32(Payload) == 0xCBF43926 ? S_OK : E_FAIL);

    const auto Cache{ lwmq::cache::Create() };
    const auto Segmented{ lwmq::segmented_cache::Create(4) };
    std::array<std::byte, Data.size()> Buffer{};
    lwmq::cache::Insert(Cache, Key, Payload);

    const auto Cached{ lwmq::cache::Read(Cache, Key, Buffer) };
    lwmq::Check(Cached.Status == S_OK && Cached.Size == Buffer.size() &&
                std::ranges::equal(Buffer, Payload) ? S_OK : E_FAIL);

    Buffer.fill(std::byte{});
    lwmq::segmented_cache::Insert(Segmented, Key, Payload);
    const auto SegmentedValue{ lwmq::segmented_cache::Read(Segmented, Key, Buffer) };
    lwmq::Check(SegmentedValue.Status == S_OK && SegmentedValue.Size == Buffer.size() &&
                std::ranges::equal(Buffer, Payload) ? S_OK : E_FAIL);

    Buffer.fill(std::byte{});
    const auto Compressed{ lwmq::storage::Compress(Payload, LMQ_COMPRESSION_LZ4) };
    const auto Expanded{ lwmq::storage::Decompress(Compressed, Buffer) };
    lwmq::Check(Expanded.Status == S_OK && Expanded.Size == Buffer.size() &&
                std::ranges::equal(Buffer, Payload) ? S_OK : E_FAIL);

    printf("Cache, segmented cache, hash, authentication and compression passed (%llu ns).\n",
           lwmq::time::ElapsedSince(Start).count());
}

VOID
LmqpSampleStore (
    PCWSTR Path
    )
{
    const auto Key{ lwmq::hash::RandomKey() };
    std::array<CHAR, 5> Value{ 'L', 'w', 'M', 'Q', '!' };
    const auto Data{ std::as_writable_bytes(std::span{ Value }) };
    auto Store{ lwmq::storage::Open(Path, LMQ_KVSTORE_NORMAL, LMQ_KVSTORE_1MB_MAX_SIZE) };
    lwmq::storage::Insert(Store, Key, Data, LMQ_COMPRESSION_LZ4);
    Store.Close();

    const auto Reader{ lwmq::storage::Open(Path, LMQ_KVSTORE_NORMAL, LMQ_KVSTORE_1MB_MAX_SIZE, TRUE) };
    std::array<std::byte, Value.size()> Buffer{};
    const auto Read{ lwmq::storage::Read(Reader, Key, Buffer) };
    lwmq::Check(Read.Status == S_OK && Read.Size == Buffer.size() &&
                std::ranges::equal(Buffer, Data) ? S_OK : E_FAIL);

    printf("Key-value store reopen passed.\n");
}

VOID
LmqpSampleFile (
    PCWSTR Path
    )
{
    printf("File size: %llu bytes.\n", lwmq::files::Size(Path));
}

#pragma warning(pop)
