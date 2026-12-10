/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-files.hpp

Abstract:

    File cleanup, size queries, and hashing.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-files.h>
#include <api-lwmq-common.hpp>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::files
{
inline constexpr detail::StatusCall<&::LmqCleanupFiles> CleanupFiles{};
inline constexpr detail::StatusCall<&::LmqGetFileSizeBytes> GetFileSizeBytes{};
inline constexpr detail::StatusCall<&::LmqHashFile> HashFile{};

[[nodiscard]] inline
ULONGLONG
Size (
    PCWSTR Path
    )
{
    ULONGLONG Result{};
    GetFileSizeBytes(Path, &Result);

    return Result;
}

inline
HRESULT
Hash (
    PCWSTR Path,
    HCRYPTPROV Provider,
    ALG_ID Algorithm,
    std::span<BYTE> Output,
    UINT32& Written,
    PULONGLONG FileSize = nullptr
    )
{
    Written = detail::LmqiSizeToUlong(Output.size());

    return HashFile(Path,
                    Provider,
                    Algorithm,
                    Output.data(),
                    &Written,
                    FileSize);
}
}

#pragma warning(pop)
