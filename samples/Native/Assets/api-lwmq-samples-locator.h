/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-samples-locator.h

Abstract:

    Option and GUID text helpers for the LwMQ locator samples.

Author:

    Axel Rietschin (15-Nov-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-samples-common.h>
#include <rpc.h>

#pragma comment(lib, "ole32.lib")
#pragma comment(lib, "rpcrt4.lib")

constexpr ULONG SAMPLE_GUID_CCH{ 39 };

//
// The namespaces of the locator samples. Start one locator that serves both:
//
//   lwmq-locator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d
//                  -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21
//

constexpr GUID SAMPLE_NAMESPACE_FIRST{ 0x0a793b6e, 0x1480, 0x42fd, { 0xa2, 0x8b, 0xd9, 0xdd, 0x3d, 0xb4, 0x6e, 0x6d } };
constexpr GUID SAMPLE_NAMESPACE_SECOND{ 0x5d0c2f5e, 0x93a4, 0x4c0b, { 0x8a, 0x55, 0x0c, 0x6f, 0x1f, 0x3f, 0x7a, 0x21 } };

inline
BOOL
SampleOption (
    _In_ PCWSTR Argument,
    _In_ PCWSTR Name
    ) noexcept

/*++

Routine Description:

    Compares a command-line argument to an option name without regard to
    case.

Arguments:

    Argument - Supplies the command-line argument to examine.

    Name     - Supplies the option name to match.

Return Value:

    BOOL

    TRUE if the option matches, or FALSE otherwise.

--*/

{
    return CompareStringOrdinal(Argument,
                                -1,
                                Name,
                                -1,
                                TRUE) == CSTR_EQUAL;
}

inline
HRESULT
SampleParseGuid (
    _In_ PCWSTR Text,
    _Out_ GUID* Id
    )

/*++

Routine Description:

    Parses a nonzero GUID, accepting text with or without braces.

Arguments:

    Text - Supplies the text representation of the GUID.

    Id   - Receives the parsed nonzero GUID.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Id = GUID_NULL;

    SIZE_T Length{};

    RETURN_IF_FAILED(StringCchLengthW(Text,
                                      SAMPLE_GUID_CCH,
                                      &Length));

    WCHAR Normal[37]{};

    if ((Length == 38) && (Text[0] == L'{') && (Text[37] == L'}'))
    {
        RETURN_IF_FAILED(StringCchCopyNW(&Normal[0],
                                         ARRAYSIZE(Normal),
                                         Text + 1,
                                         36));
    }
    else
    {
        RETURN_HR_IF(E_INVALIDARG,
                     Length != 36);

        RETURN_IF_FAILED(StringCchCopyW(&Normal[0],
                                        ARRAYSIZE(Normal),
                                        Text));
    }

    RETURN_IF_WIN32_ERROR(UuidFromStringW(reinterpret_cast<RPC_WSTR>(&Normal[0]),
                                          Id));

    RETURN_HR_IF(E_INVALIDARG,
                 IsEqualGUID(*Id,
                             GUID_NULL));

    return S_OK;
}

inline
HRESULT
SampleFormatGuid (
    _In_ const GUID& Id,
    _Out_writes_(SAMPLE_GUID_CCH) PWSTR Text
    ) noexcept

/*++

Routine Description:

    Formats a GUID as a braced string.

Arguments:

    Id   - Supplies the GUID.

    Text - Receives the null-terminated, braced GUID string.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    Text[0] = L'\0';

    RETURN_HR_IF(E_UNEXPECTED,
                 StringFromGUID2(Id,
                                 Text,
                                 SAMPLE_GUID_CCH) == 0);

    return S_OK;
}

inline
PCWSTR
SampleStateName (
    _In_ ULONG State
    ) noexcept

/*++

Routine Description:

    Returns the display name of a locator service state.

Arguments:

    State - Supplies the locator service state.

Return Value:

    PCWSTR

    The display name of the service state.

--*/

{
    switch (State)
    {
        case LMQ_LOCATOR_STATE_READY:

            return L"READY";

        case LMQ_LOCATOR_STATE_DRAINING:

            return L"DRAINING";

        case LMQ_LOCATOR_STATE_STOPPED:

            return L"STOPPED";

        default:

            return L"UNKNOWN";
    }
}
