/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-samples-protobuf.h

Abstract:

    Shared definitions of the LwMQ protobuf samples: the nanopb runtime, the
    Greeting message that nanopb generated from greeting.proto, and helpers
    that fill in and print a greeting.

    nanopb is a Protocol Buffers runtime for C. It encodes into and decodes
    from memory that the caller supplies, does not allocate, and needs no STL.
    The files under nanopb\ are the nanopb 0.4.9.3 runtime and the output of
    its generator for greeting.proto (greeting.pb.h and greeting.pb.c).

    A protobuf message is not self-delimiting. The reader must know where it
    ends. An LwMQ message frame and an LwMQ raw transport buffer both carry
    that length.

Author:

    Axel Rietschin (13-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

// Scope diagnostics from the third-party headers to those headers.
#pragma warning(push)
#pragma warning(disable: 4127 4200 4201 4204 4267 4310)
#pragma warning(disable: 26400 26401 26403 26429 26432 26440 26446 26447)
#pragma warning(disable: 26455 26461 26472 26481 26482 26485 26490 26493)
#include <pb_encode.h>
#include <pb_decode.h>
#include <greeting.pb.h>
#pragma warning(pop)

extern "C"
NTSYSAPI
ULONGLONG
NTAPI
RtlGetSystemTimePrecise (
    VOID
    );

//
// Number of 100 ns intervals between 1601-01-01 (the Windows epoch) and
// 1970-01-01 (the Unix epoch), and the number of those intervals per
// millisecond.
//

constexpr ULONGLONG GREETING_UNIX_EPOCH{ 116444736000000000ULL };
constexpr ULONGLONG GREETING_TICKS_PER_MS{ 10000ULL };

inline
HRESULT
GreetingInitialize (
    _In_ PCSTR Text,
    _In_ UINT32 Sequence,
    _Out_ lwmq_samples_Greeting* Greeting
    )

/*++

Routine Description:

    Fills in a greeting: the text, the sequence number, and the current time
    as milliseconds since 1970-01-01 00:00:00 UTC.

Arguments:

    Text     - Supplies the text. It must fit the text field of the schema,
               63 characters and a terminating zero.

    Sequence - Supplies the sequence number.

    Greeting - Receives the greeting.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    ULONGLONG Elapsed{};

    *Greeting = lwmq_samples_Greeting_init_zero;

    RETURN_IF_FAILED(StringCchCopyA(&Greeting->text[0],
                                    ARRAYSIZE(Greeting->text),
                                    Text));

    RETURN_IF_FAILED(ULongLongSub(RtlGetSystemTimePrecise(),
                                  GREETING_UNIX_EPOCH,
                                  &Elapsed));

    Greeting->sequence = Sequence;
    Greeting->timestamp_ms = Elapsed / GREETING_TICKS_PER_MS;

    return S_OK;
}

inline
HRESULT
GreetingFormatTime (
    _In_ UINT64 TimestampMs,
    _Out_writes_z_(Capacity) PSTR Text,
    _In_ SIZE_T Capacity
    )

/*++

Routine Description:

    Formats a timestamp of the schema as an ISO 8601 date and time in UTC.

Arguments:

    TimestampMs - Supplies the milliseconds since 1970-01-01 00:00:00 UTC.

    Text        - Receives the zero-terminated text.

    Capacity    - Supplies the size of the text buffer in characters.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    ULONGLONG Ticks{};
    ULARGE_INTEGER Value{};
    FILETIME FileTime{};
    SYSTEMTIME Time{};

    *Text = '\0';

    RETURN_IF_FAILED(ULongLongMult(TimestampMs,
                                   GREETING_TICKS_PER_MS,
                                   &Ticks));

    RETURN_IF_FAILED(ULongLongAdd(Ticks,
                                  GREETING_UNIX_EPOCH,
                                  &Ticks));

    Value.QuadPart = Ticks;

    FileTime.dwLowDateTime = Value.LowPart;
    FileTime.dwHighDateTime = Value.HighPart;

    RETURN_IF_WIN32_BOOL_FALSE(FileTimeToSystemTime(&FileTime,
                                                    &Time));

    RETURN_IF_FAILED(StringCchPrintfA(Text,
                                      Capacity,
                                      "%04hu-%02hu-%02huT%02hu:%02hu:%02hu.%03huZ",
                                      Time.wYear,
                                      Time.wMonth,
                                      Time.wDay,
                                      Time.wHour,
                                      Time.wMinute,
                                      Time.wSecond,
                                      Time.wMilliseconds));

    return S_OK;
}
