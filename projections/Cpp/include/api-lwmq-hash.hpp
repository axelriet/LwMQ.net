/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-hash.hpp

Abstract:

    Hashes, keys, authentication, and encoding.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-hash.h>
#include <api-lwmq-common.hpp>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::hash
{
inline constexpr detail::StatusCall<&::LmqBytesToCrc16> BytesToCrc16{};
inline constexpr detail::StatusCall<&::LmqBytesToCrc32> BytesToCrc32{};
inline constexpr detail::StatusCall<&::LmqBytesToCrc64> BytesToCrc64{};
inline constexpr detail::StatusCall<&::LmqBytesToHash64> BytesToHash64{};
inline constexpr detail::StatusCall<&::LmqBytesToHash> BytesToHash{};
inline constexpr auto AreEqualHashes{ &::LmqAreEqualHashes };
inline constexpr detail::StatusCall<&::LmqComputeHMAC> ComputeHMAC{};
inline constexpr detail::StatusCall<&::LmqVerifyHMAC> VerifyHMAC{};
inline constexpr detail::StatusCall<&::LmqInitHMACEx> InitHMACEx{};
inline constexpr detail::StatusCall<&::LmqComputeHMACEx> ComputeHMACEx{};
inline constexpr detail::StatusCall<&::LmqVerifyHMACEx> VerifyHMACEx{};
inline constexpr detail::StatusCall<&::LmqDestroyHMACEx> DestroyHMACEx{};
inline constexpr auto AreEqualHMACs{ &::LmqAreEqualHMACs };
inline constexpr detail::StatusCall<&::LmqStringToKeyA> StringToKeyA{};
inline constexpr detail::StatusCall<&::LmqStringToKeyW> StringToKeyW{};
inline constexpr detail::StatusCall<&::LmqBytesToKey> BytesToKey{};
inline constexpr detail::StatusCall<&::LmqMakeRfc4122Key> MakeRfc4122Key{};
inline constexpr detail::StatusCall<&::LmqMakeEntropy> MakeEntropy{};
inline constexpr detail::StatusCall<&::LmqProtectKey> ProtectKey{};
inline constexpr detail::StatusCall<&::LmqUnprotectKey> UnprotectKey{};
inline constexpr detail::StatusCall<&::LmqEraseKey> EraseKey{};
inline constexpr auto GuidToStringA{ &::LmqGuidToStringA };
inline constexpr auto GuidToStringW{ &::LmqGuidToStringW };
inline constexpr auto GuidToBracedStringA{ &::LmqGuidToBracedStringA };
inline constexpr auto GuidToBracedStringW{ &::LmqGuidToBracedStringW };
inline constexpr auto AreEqualStringGuidsA{ &::LmqAreEqualStringGuidsA };
inline constexpr auto AreEqualStringGuidsW{ &::LmqAreEqualStringGuidsW };
inline constexpr auto BytesToHexStringA{ &::LmqBytesToHexStringA };
inline constexpr auto BytesToHexStringW{ &::LmqBytesToHexStringW };
inline constexpr detail::StatusCall<&::LmqBytesToBase64> BytesToBase64{};
inline constexpr detail::StatusCall<&::LmqBase64ToBytes> Base64ToBytes{};

[[nodiscard]] inline
UINT32
Crc32 (
    std::span<const std::byte> Data
    )
{
    UINT32 Result{};
    BytesToCrc32(Data.data(), Data.size(), &Result);

    return Result;
}

[[nodiscard]] inline
LMQ_HASH
Digest (
    std::span<const std::byte> Data
    )
{
    LMQ_HASH Result{};
    BytesToHash(Data.data(), Data.size(), &Result);

    return Result;
}

[[nodiscard]] inline
LMQ_KEY
RandomKey (
    VOID
    )
{
    LMQ_KEY Result{};
    MakeRfc4122Key(&Result);

    return Result;
}

class HmacContext
{
public:
    explicit
    HmacContext (
        const LMQ_KEY& Key,
        BOOL Protected = FALSE
        )
    {
        InitHMACEx(&Key, Protected, &Context);
    }

    HmacContext (const HmacContext&) = delete;
    HmacContext& operator= (const HmacContext&) = delete;
    HmacContext (HmacContext&&) = delete;
    HmacContext& operator= (HmacContext&&) = delete;

    ~HmacContext ()
    {
        detail::LmqiReportCleanup(::LmqDestroyHMACEx(&Context));
    }

    [[nodiscard]] LMQ_HMAC
    Compute (
        std::span<const std::byte> Data
        ) const
    {
        LMQ_HMAC Result{};

        ComputeHMACEx(Data.data(),
                      Data.size(),
                      &Context,
                      &Result);

        return Result;
    }

    HRESULT
    Verify (
        std::span<const std::byte> Data,
        const LMQ_HMAC& Expected
        ) const
    {
        return VerifyHMACEx(Data.data(), Data.size(), &Context, &Expected);
    }

private:
    LMQ_HMAC_CONTEXT Context{};
};
}

#pragma warning(pop)
