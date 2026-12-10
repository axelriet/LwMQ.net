/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-storage.hpp

Abstract:

    Persistent key-value stores and compression.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-storage.h>
#include <api-lwmq-common.hpp>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::storage
{
inline constexpr detail::StatusCall<&::LmqOpenKvStore> OpenKvStore{};
inline constexpr detail::StatusCall<&::LmqAddKvStoreEntry> AddKvStoreEntry{};
inline constexpr detail::StatusCall<&::LmqLookupKvStoreEntry> LookupKvStoreEntry{};
inline constexpr detail::StatusCall<&::LmqRetrieveKvStoreEntry> RetrieveKvStoreEntry{};
inline constexpr detail::StatusCall<&::LmqDeleteKvStoreEntry> DeleteKvStoreEntry{};
inline constexpr detail::StatusCall<&::LmqCloseKvStore> CloseKvStore{};
inline constexpr detail::StatusCall<&::LmqAllocateCompressionWorkspace> AllocateCompressionWorkspace{};
inline constexpr detail::StatusCall<&::LmqFreeCompressionWorkspace> FreeCompressionWorkspace{};
inline constexpr detail::StatusCall<&::LmqCompressBuffer> CompressBuffer{};
inline constexpr detail::StatusCall<&::LmqDecompressBuffer> DecompressBuffer{};
inline constexpr detail::StatusCall<&::LmqCompressData> CompressData{};
inline constexpr detail::StatusCall<&::LmqDecompressData> DecompressData{};
inline constexpr detail::StatusCall<&::LmqGetCompressedDataSize> GetCompressedDataSize{};
inline constexpr detail::StatusCall<&::LmqFreeCompressedData> FreeCompressedData{};

inline constexpr auto PointerToCompressedData{ &::LmqPointerToCompressedData };

using Store = UniqueHandle<LMQ_KVSTORE, &::LmqCloseKvStore>;
using Workspace = UniqueHandle<LMQ_COMPRESSIONWORKSPACE, &::LmqFreeCompressionWorkspace>;
using CompressedData = UniqueHandle<LMQ_COMPRESSEDDATA, &::LmqFreeCompressedData>;

[[nodiscard]] inline
Store
Open (
    PCWSTR Path,
    UINT32 Flags,
    SIZE_T MaximumSize,
    BOOL ReadOnly = FALSE
    )
{
    Store Result;

    OpenKvStore(Path,
                Flags,
                MaximumSize,
                ReadOnly,
                Result.Put());

    return Result;
}

inline
HRESULT
Insert (
    const Store& Owner,
    const LMQ_KEY& Key,
    std::span<std::byte> Data,
    LMQ_COMPRESSIONTYPE Compression = LMQ_COMPRESSION_NONE
    )
{
    return AddKvStoreEntry(Owner.Get(), &Key, Data.data(), Data.size(), Compression);
}

[[nodiscard]] inline
ReadResult
Read (
    const Store& Owner,
    const LMQ_KEY& Key,
    std::span<std::byte> Buffer
    )
{
    SIZE_T Size{ Buffer.size() };
    const HRESULT Result{ RetrieveKvStoreEntry(Owner.Get(), &Key, Buffer.data(), &Size) };

    return { Result, Size };
}

[[nodiscard]] inline
Workspace
CreateWorkspace (
    LMQ_COMPRESSIONTYPE Compression
    )
{
    Workspace Result;
    AllocateCompressionWorkspace(Compression, Result.Put());

    return Result;
}

[[nodiscard]] inline
CompressedData
Compress (
    std::span<const std::byte> Source,
    LMQ_COMPRESSIONTYPE Compression
    )
{
    CompressedData Result;

    CompressData(Source.data(),
                 Source.size(),
                 Compression,
                 Result.Put(),
                 nullptr);

    return Result;
}

[[nodiscard]] inline
ReadResult
Decompress (
    const CompressedData& Source,
    std::span<std::byte> Destination
    )
{
    SIZE_T Size{ Destination.size() };
    const HRESULT Result{ DecompressData(Source.Get(), Destination.data(), &Size) };

    return { Result, Size };
}
}

#pragma warning(pop)
