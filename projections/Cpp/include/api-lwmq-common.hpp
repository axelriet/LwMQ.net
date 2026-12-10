/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-common.hpp

Abstract:

    HRESULT handling and C++ ownership utilities.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-common.h>

#include <bit>
#include <cstddef>
#include <exception>
#include <span>
#include <type_traits>
#include <utility>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq
{

class Error final : public std::exception
{
public:
    explicit
    Error (
        HRESULT Result
        ) noexcept
        : Result{ Result }
    {
    }

    [[nodiscard]] HRESULT
    Status (
        VOID
        ) const noexcept
    {
        return Result;
    }

    [[nodiscard]] const char*
    what (
        VOID
        ) const noexcept override
    {
        return "LwMQ operation failed";
    }

private:
    HRESULT Result;
};

inline
HRESULT
Check (
    HRESULT Result
    )
{
    if (FAILED(Result))
    {
        throw Error{ Result };
    }

    return Result;
}

struct ReadResult
{
    HRESULT Status;
    SIZE_T Size;
};

namespace detail
{

//
// A checked call retains the native parameter and success-status contract.
//

template<auto Routine>
struct StatusCall
{
    template<typename... Args>
        requires std::is_invocable_r_v<HRESULT, decltype(Routine), Args...>
    HRESULT
    operator() (
        Args&&... Arguments
        ) const
    {
        return Check(Routine(std::forward<Args>(Arguments)...));
    }
};

inline
VOID
LmqiReportCleanup (
    HRESULT Result
    ) noexcept
{
    if (FAILED(Result))
    {
        WCHAR Text[80]{};

#pragma warning(suppress: 26447) // StrSafe reports failure through HRESULT.
        const HRESULT Formatted{ StringCchPrintfW(&Text[0],
                                                  _countof(Text),
                                                  L"LwMQ cleanup failed (HRESULT 0x%08lX).\n",
                                                  std::bit_cast<ULONG>(Result)) };
        if (SUCCEEDED(Formatted))
        {
            OutputDebugStringW(&Text[0]);
        }
    }
}

inline
ULONG
LmqiSizeToUlong (
    SIZE_T Size
    )
{
    ULONG Result{};
    Check(SizeTToULong(Size, &Result));

    return Result;
}

inline
std::span<const std::byte>
LmqiBytes (
    PCVOID Data,
    UINT64 Size
    )
{
    if (Size == 0)
    {
        return {};
    }

    Check(Data != nullptr && Size <= PTRDIFF_MAX ? S_OK : E_UNEXPECTED);

    SIZE_T Length{};
    Check(UInt64ToSizeT(Size, &Length));

    return { static_cast<const std::byte*>(Data), Length };
}

}

//
// Owns one resource returned by the corresponding native creation function.
//

template<typename Handle, auto Destroy>
class UniqueHandle
{
public:
    UniqueHandle () noexcept = default;
    UniqueHandle (const UniqueHandle&) = delete;
    UniqueHandle& operator= (const UniqueHandle&) = delete;

    UniqueHandle (
        UniqueHandle&& Other
        ) noexcept
        : Value{ Other.Release() }
    {
    }

    UniqueHandle&
    operator= (
        UniqueHandle&& Other
        )
    {
        if (this != &Other)
        {
            Close();
            Value = Other.Release();
        }

        return *this;
    }

    ~UniqueHandle ()
    {
        if (Value != nullptr)
        {
            detail::LmqiReportCleanup(Destroy(&Value));
        }
    }

    [[nodiscard]] Handle
    Get (
        VOID
        ) const noexcept
    {
        return Value;
    }

    [[nodiscard]] Handle
    Release (
        VOID
        ) noexcept
    {
        return std::exchange(Value, nullptr);
    }

    explicit
    operator bool (
        VOID
        ) const noexcept
    {
        return Value != nullptr;
    }

    HRESULT
    Close (
        VOID
        )
    {
        return Value != nullptr ? Check(Destroy(&Value)) : S_OK;
    }

    //
    // Prepare a native output parameter. A successful creation supplies a new
    // ownership reference. Use Get for operations that retain this reference.
    //

    [[nodiscard]] Handle*
    Put (
        VOID
        )
    {
        Close();

        return &Value;
    }

private:
    Handle Value{};
};

}

#pragma warning(pop)
