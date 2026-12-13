/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    api-lwmq-samples-common.h

Abstract:

    Common definitions for LwMQ's samples.

Author:

    Axel Rietschin (23-Mar-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <winsock2.h>
#include <ws2ipdef.h>
#include <windows.h>
#include <winternl.h>
#include <objbase.h>

#include <stdio.h>
#include <stdlib.h>
#include <fcntl.h>
#include <io.h>

#include <strsafe.h>
#include <pathcch.h>
#include <intsafe.h>

// Scope diagnostics from the WIL headers to those headers.
#pragma warning(push)
#pragma warning(disable: 26400 26401 26403 26409 26426 26429 26432 26436 26440 26446)
#pragma warning(disable: 26447 26455 26457 26460 26461 26462 26471 26493 26496 26472)
#pragma warning(disable: 26473 26474 26481 26482 26485 26490 26497 26492 26814 26826)
#pragma warning(disable: 28182)
#include <wil/result.h>
#include <wil/resource.h>
#pragma warning(pop)

#pragma comment(lib, "ntdll.lib")
#pragma comment(lib, "pathcch.lib")
#pragma comment(lib, "advapi32.lib")

#pragma warning(disable: 4714)  // __forceinline not inlined
#pragma warning(disable: 26490) // Native buffer and handle conversions.
#pragma warning(disable: 26493) // Don't use C-style casts.
#pragma warning(disable: 26481) // Native APIs use counted pointers.
#pragma warning(disable: 26461) // Argv can be marked as a pointer to const.
#pragma warning(disable: 26429) // Argv can be marked as not_null.

using SAMPLE_THREAD_START = NTSTATUS (NTAPI*)(PVOID Parameter);

extern "C"
{
    NTSYSAPI
    _Must_inspect_result_
    _Ret_maybenull_
    _Post_writable_byte_size_(Size)
    PVOID
    NTAPI
    RtlAllocateHeap (
        _In_ PVOID HeapHandle,
        _In_ ULONG Flags,
        _In_ SIZE_T Size
        );

    _Success_(return != 0)
    NTSYSAPI
    ULONG
    NTAPI
    RtlFreeHeap (
        _In_ PVOID HeapHandle,
        _In_ ULONG Flags,
        _Frees_ptr_opt_ PVOID BaseAddress
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtCreateThreadEx (
        _Outptr_ PHANDLE ThreadHandle,
        _In_ ACCESS_MASK DesiredAccess,
        _In_opt_ POBJECT_ATTRIBUTES ObjectAttributes,
        _In_ HANDLE ProcessHandle,
        _In_ SAMPLE_THREAD_START StartRoutine,
        _In_opt_ PVOID Argument,
        _In_ ULONG CreateFlags,
        _In_ SIZE_T ZeroBits,
        _In_ SIZE_T StackSize,
        _In_ SIZE_T MaximumStackSize,
        _In_opt_ PVOID AttributeList
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtCreateEvent (
        _Outptr_ PHANDLE EventHandle,
        _In_ ACCESS_MASK DesiredAccess,
        _In_opt_ POBJECT_ATTRIBUTES ObjectAttributes,
        _In_ ULONG EventType,
        _In_ BOOLEAN InitialState
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtSetEvent (
        _In_ HANDLE EventHandle,
        _Out_opt_ PLONG PreviousState
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtClearEvent (
        _In_ HANDLE EventHandle
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtWaitForMultipleObjects (
        _In_ ULONG Count,
        _In_reads_(Count) HANDLE* Handles,
        _In_ ULONG WaitType,
        _In_ BOOLEAN Alertable,
        _In_opt_ PLARGE_INTEGER Timeout
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtOpenProcessToken (
        _In_ HANDLE ProcessHandle,
        _In_ ACCESS_MASK DesiredAccess,
        _Out_ PHANDLE TokenHandle
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtPrivilegeCheck (
        _In_ HANDLE ClientToken,
        _Inout_ PPRIVILEGE_SET RequiredPrivileges,
        _Out_ PBOOLEAN Result
        );
}

//
// The SDK's C status-returning helpers have no C++ exception paths. Their
// declarations do not express noexcept. Keep this suppression in the support
// header; sample code retains its selected analysis rules.
//

#pragma warning(push)
#pragma warning(disable: 26447)

inline
HRESULT
SampleResult (
    _In_ HRESULT Result
    ) noexcept

/*++

Routine Description:

    Checks an HRESULT through WIL.

Arguments:

    Result - Supplies the status of the operation.

Return Value:

    HRESULT

    S_OK for a successful input HRESULT, or the original failure.

--*/

{
    RETURN_IF_FAILED(Result);

    return S_OK;
}

inline
HRESULT
SampleNtResult (
    _In_ NTSTATUS Result
    ) noexcept

/*++

Routine Description:

    Checks an NTSTATUS through WIL and converts any failure to an HRESULT.

Arguments:

    Result - Supplies the status of the operation.

Return Value:

    HRESULT

    S_OK for a successful NTSTATUS, or the failure converted to an HRESULT.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(Result);

    return S_OK;
}

inline
void
SamplePrintResult (
    _In_ HRESULT Result
    ) noexcept

/*++

Routine Description:

    Prints an operation failure and logs diagnostics for common permission
    errors.

Arguments:

    Result - Supplies the status of the operation.

--*/

{
    printf("Operation failed: 0x%08lx\n",
           Result);

    if (Result == HRESULT_FROM_WIN32(ERROR_ELEVATION_REQUIRED))
    {
        LOG_HR_MSG(Result,
                   "Windows requires an elevated process for this operation. Open the terminal with Run as administrator.");

        printf("Windows requires elevation for this operation. Open the terminal with Run as administrator.\n");
    }
    else if (Result == HRESULT_FROM_WIN32(WSAEACCES))
    {
        LOG_HR_MSG(Result,
                   "Socket access was denied. PGM sender binding can require elevation; other sockets can be denied by endpoint or system policy.");

        printf("Windows denied socket access. A PGM sender can need elevation to bind.\n"
               "For other sockets, check endpoint permissions, reserved ports, and system policy.\n");
    }
    else if ((Result == E_ACCESSDENIED) || (Result == HRESULT_FROM_WIN32(ERROR_PRIVILEGE_NOT_HELD)))
    {
        LOG_HR_MSG(Result,
                   "Access was denied or a required privilege is missing. Check the selected resource and its permissions.");

        printf("Check the selected resource and its permissions. IPC needs SeCreateGlobalPrivilege; LLDP and XDP use protected devices/sockets.\n"
               "A file, socket, registry, or certificate-key ACL can still deny an elevated account.\n");
    }
    else
    {
        LOG_HR_MSG(Result,
                   "The operation failed. See the status code and earlier resource diagnostics.");
    }
}

#define PRINT_HR(__hr__)     do { __pragma(warning(suppress:26814 26498)) const HRESULT __sampleError{ __hr__ }; SamplePrintResult(__sampleError); } __pragma(warning(suppress:4548)) while(0,0)
#define CHECK(__hr__)        do { const HRESULT __hrRet__{ __hr__ }; __pragma(warning(suppress:4127 26814 26498)) if (FAILED(__hrRet__)) [[unlikely]] { PRINT_HR(SampleResult(__hrRet__)); exit(-1); }} __pragma(warning(suppress:4548)) while(0,0)
#define CHECK_RETURN(__hr__) do { const HRESULT __hrRet__{ __pragma(warning(suppress:6001)) __hr__ }; __pragma(warning(suppress: 4127 26814 26498)) if (FAILED(__hrRet__)) [[unlikely]] { PRINT_HR(__hrRet__); RETURN_HR(__hrRet__); }} __pragma(warning(suppress:4548)) while(0,0)
#define CHECK_NT(__status__) CHECK(SampleNtResult(__status__))

inline
HANDLE
SampleCurrentProcess (
    VOID
) noexcept

/*++

Routine Description:

    Gets the process pseudo-handle used by the NT sample helpers.

Return Value:

    HANDLE

    The pseudo-handle for the current process.

--*/

{
    return reinterpret_cast<HANDLE>(static_cast<LONG_PTR>(-1));
}

inline
HRESULT
SampleAllocate (
    _In_ SIZE_T Bytes,
    _Outptr_result_bytebuffer_(Bytes) PVOID* Memory
    ) noexcept

/*++

Routine Description:

    Allocates zero-initialized memory from the process heap.

    Release the allocation with SampleFree.

Arguments:

    Bytes  - Supplies the number of bytes to allocate.

    Memory - Receives the process heap allocation.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Memory = RtlAllocateHeap(GetProcessHeap(),
                              HEAP_ZERO_MEMORY,
                              Bytes);

    RETURN_HR_IF_NULL(E_OUTOFMEMORY,
                      *Memory);

    return S_OK;
}

inline
HRESULT
SampleFree (
    _Inout_ PVOID* Memory
    ) noexcept

/*++

Routine Description:

    Frees a process heap allocation and clears the caller's pointer on
    success.

Arguments:

    Memory - Supplies the allocation and receives NULL after a successful
             free.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    if (*Memory != nullptr)
    {
        RETURN_HR_IF(E_UNEXPECTED,
                     RtlFreeHeap(GetProcessHeap(),
                                 0,
                                 *Memory) == 0);

        *Memory = nullptr;
    }

    return S_OK;
}

inline
HRESULT
SampleCreateThread (
    _In_ SAMPLE_THREAD_START Routine,
    _In_opt_ PVOID Context,
    _Outptr_ PHANDLE Thread
    ) noexcept

/*++

Routine Description:

    Starts a native thread in the current process.

    Close the returned thread handle with SampleClose.

Arguments:

    Routine - Supplies the thread's entry point.

    Context - Supplies the context supplied by the caller.

    Thread  - Receives the handle of the created thread.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(NtCreateThreadEx(Thread,
                                               THREAD_ALL_ACCESS,
                                               nullptr,
                                               SampleCurrentProcess(),
                                               Routine,
                                               Context,
                                               0,
                                               0,
                                               0,
                                               0,
                                               nullptr));

    return S_OK;
}

inline
HRESULT
SampleCreateEvent (
    _Outptr_ PHANDLE Event
    ) noexcept

/*++

Routine Description:

    Creates an initially nonsignaled synchronization event.

    Close the returned event handle with SampleClose.

Arguments:

    Event - Receives the handle of the newly created event.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(NtCreateEvent(Event,
                                            EVENT_ALL_ACCESS,
                                            nullptr,
                                            0,
                                            FALSE));

    return S_OK;
}

inline
HRESULT
SampleWait (
    _In_ HANDLE Object
    ) noexcept

/*++

Routine Description:

    Waits indefinitely for one object.

Arguments:

    Object - Supplies the native object handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(NtWaitForSingleObject(Object,
                                                    FALSE,
                                                    nullptr));

    return S_OK;
}

inline
HRESULT
SampleWaitAll (
    _In_reads_(Count) HANDLE* Objects,
    _In_ ULONG Count
    ) noexcept

/*++

Routine Description:

    Waits indefinitely for all the supplied objects.

Arguments:

    Objects - Supplies the array of native object handles.

    Count   - Supplies the number of entries to process.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(E_INVALIDARG,
                 (Count == 0) || (Count > MAXIMUM_WAIT_OBJECTS));

    RETURN_IF_NTSTATUS_FAILED(NtWaitForMultipleObjects(Count,
                                                       Objects,
                                                       0,
                                                       FALSE,
                                                       nullptr));

    return S_OK;
}

inline
HRESULT
SampleClose (
    _In_ HANDLE Object
    ) noexcept

/*++

Routine Description:

    Closes a native handle.

Arguments:

    Object - Supplies the handle to close.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_NTSTATUS_FAILED(NtClose(Object));

    return S_OK;
}

inline
HRESULT
SampleStringBytes (
    _In_ PCWSTR Text,
    _In_ SIZE_T Capacity,
    _In_ bool IncludeTerminator,
    _Out_ SIZE_T* Bytes
    ) noexcept

/*++

Routine Description:

    Computes the byte length of a bounded UTF-16 string.

Arguments:

    Text              - Supplies the UTF-16 string.

    Capacity          - Supplies the capacity of the input string in WCHARs.

    IncludeTerminator - Specifies whether to include the UTF-16 terminator.

    Bytes             - Receives the computed length in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SIZE_T Length{};

    RETURN_IF_FAILED(StringCchLengthW(Text,
                                      Capacity,
                                      &Length));

    if (IncludeTerminator)
    {
        RETURN_IF_FAILED(SizeTAdd(Length,
                                  1,
                                  &Length));
    }

    RETURN_IF_FAILED(SizeTMult(Length,
                               sizeof(WCHAR),
                               Bytes));

    return S_OK;
}

inline
HRESULT
SampleParsePositiveInteger (
    _In_ PCWSTR Text,
    _Out_ UINT64* Value
    ) noexcept

/*++

Routine Description:

    Parses a nonzero decimal integer without allowing overflow.

Arguments:

    Text  - Supplies the null-terminated decimal string.

    Value - Receives the parsed positive integer.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Value = 0;

    SIZE_T Length{};

    //
    // A Windows command line has at most 32,767 characters plus its terminator.
    //

    RETURN_IF_FAILED(StringCchLengthW(Text,
                                      32'768,
                                      &Length));

    RETURN_HR_IF(E_INVALIDARG,
                 Length == 0);

    for (SIZE_T Index = 0; Index < Length; Index++)
    {
        const WCHAR Digit{ Text[Index] };

        RETURN_HR_IF(E_INVALIDARG,
                     (Digit < L'0') || (Digit > L'9'));

        ULONGLONG Number{};

        RETURN_IF_FAILED(IntToULongLong(Digit - L'0',
                                        &Number));

        RETURN_IF_FAILED(ULongLongMult(*Value,
                                       10,
                                       Value));

        RETURN_IF_FAILED(ULongLongAdd(*Value,
                                      Number,
                                      Value));
    }

    RETURN_HR_IF(E_INVALIDARG,
                 *Value == 0);

    return S_OK;
}

inline
HRESULT
SampleFormatNumber (
    _In_ PCSTR Input,
    _In_ UINT Digits,
    _Out_writes_z_(Capacity) PSTR Output,
    _In_ SIZE_T Capacity
    ) noexcept

/*++

Routine Description:

    Formats a decimal string with US English separators.

Arguments:

    Input    - Supplies the input decimal string.

    Digits   - Supplies the requested number of fractional digits.

    Output   - Receives the output text buffer.

    Capacity - Supplies the capacity of the output buffer in CHARs.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    CHAR Decimal[]{ "." };
    CHAR Thousands[]{ "," };
    const NUMBERFMTA Format{ Digits, 1, 3, &Decimal[0], &Thousands[0], 1 };
    INT Characters{};

    RETURN_IF_FAILED(SizeTToInt(Capacity,
                                &Characters));

    RETURN_LAST_ERROR_IF(GetNumberFormatA(MAKELCID(MAKELANGID(LANG_ENGLISH,
                                                              SUBLANG_ENGLISH_US),
                                                   SORT_DEFAULT),
                                          0,
                                          Input,
                                          &Format,
                                          Output,
                                          Characters) == 0);

    return S_OK;
}

inline
HRESULT
SampleFormatUnsigned (
    _In_ ULONGLONG Value,
    _Out_writes_z_(Capacity) PSTR Output,
    _In_ SIZE_T Capacity
    ) noexcept

/*++

Routine Description:

    Formats an unsigned integer with thousands separators.

Arguments:

    Value    - Supplies the integer to format.

    Output   - Receives the output text buffer.

    Capacity - Supplies the capacity of the output buffer in CHARs.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    CHAR Input[32]{};

    RETURN_IF_FAILED(StringCchPrintfA(&Input[0],
                                      ARRAYSIZE(Input),
                                      "%llu",
                                      Value));

    RETURN_IF_FAILED(SampleFormatNumber(&Input[0],
                                        0,
                                        Output,
                                        Capacity));

    return S_OK;
}

inline
HRESULT
SampleFormatFloat (
    _In_ double Value,
    _In_ UINT Digits,
    _Out_writes_z_(Capacity) PSTR Output,
    _In_ SIZE_T Capacity
    ) noexcept

/*++

Routine Description:

    Formats a floating-point number with up to nine fractional digits.

Arguments:

    Value    - Supplies the floating-point value to format.

    Digits   - Supplies the requested number of fractional digits.

    Output   - Receives the output text buffer.

    Capacity - Supplies the capacity of the output buffer in CHARs.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(E_INVALIDARG,
                 Digits > 9);

    CHAR Input[128]{};

    INT Precision{};

    RETURN_IF_FAILED(UIntToInt(Digits,
                               &Precision));

    RETURN_IF_FAILED(StringCchPrintfA(&Input[0],
                                      ARRAYSIZE(Input),
                                      "%.*f",
                                      Precision,
                                      Value));

    RETURN_IF_FAILED(SampleFormatNumber(&Input[0],
                                        Digits,
                                        Output,
                                        Capacity));

    return S_OK;
}

#ifdef USE_PRECISE_BUT_SLOWER_TIMESTAMPS

#pragma comment(lib, "ntdll.lib")

extern "C"
NTSYSAPI
ULONGLONG
NTAPI
RtlGetSystemTimePrecise (
    VOID
);

__declspec(selectany) volatile ULONGLONG __Dummy__[10];

FORCEINLINE
double
ComputeTimingOverhead (
    VOID
) noexcept

/*++

Routine Description:

    Measures the average cost of a precise system time query.

Return Value:

    double

    The average query overhead in nanoseconds.

--*/

{
    //
    // Time the time function so we can subtract its
    // overhead from the observed latency so make more
    // accurate measurements.
    //

    Sleep(10);

    const ULONGLONG Start{ RtlGetSystemTimePrecise() };

    //
    // Call the function 1 million times and assign
    // the result to a variable, volatile to make sure
    // the compiler doesn't outsmart us.
    //

    for (int x = 0; x < 100'000; x++)
    {
        __Dummy__[0] = RtlGetSystemTimePrecise();
        __Dummy__[1] = RtlGetSystemTimePrecise();
        __Dummy__[2] = RtlGetSystemTimePrecise();
        __Dummy__[3] = RtlGetSystemTimePrecise();
        __Dummy__[4] = RtlGetSystemTimePrecise();
        __Dummy__[5] = RtlGetSystemTimePrecise();
        __Dummy__[6] = RtlGetSystemTimePrecise();
        __Dummy__[7] = RtlGetSystemTimePrecise();
        __Dummy__[8] = RtlGetSystemTimePrecise();
        __Dummy__[9] = RtlGetSystemTimePrecise();
    }

    //
    // The system time is in 100ns increments.
    //

    const ULONGLONG Elapsed100Ns{ (RtlGetSystemTimePrecise() - Start) };

    //
    // Compute the time it takes to call the time function
    // once. We did 1M calls, and the result is in 100ns
    // increments, so we multiply my 100 to get nanoseconds,
    // then divide by 1 million (so we divide by 10,000)
    //

    return Elapsed100Ns / 10'000.0;
}

#else

FORCEINLINE
ULONGLONG
SampleGetSystemTime (
    VOID
) noexcept

/*++

Routine Description:

    Reads the current system time as a 64-bit FILETIME value.

Return Value:

    ULONGLONG

    The system time in 100-nanosecond intervals since the FILETIME epoch.

--*/

{
    FILETIME Now{};

    GetSystemTimeAsFileTime(&Now);

    return (static_cast<ULONGLONG>(Now.dwHighDateTime) << 32) | Now.dwLowDateTime;
}

#endif

__declspec(selectany) double g_TimingAdjustmentNs{};

inline
HRESULT
CheckPrivilege (
    _In_ PCWSTR Privilege,
    _Out_ PBOOL Result
    ) noexcept

/*++

Routine Description:

    Checks whether the current process token has a privilege enabled.

Arguments:

    Privilege - Supplies the name of the privilege to check.

    Result    - Receives a flag indicating whether the privilege is enabled.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Result = FALSE;

    HANDLE Token{};

    RETURN_IF_NTSTATUS_FAILED(NtOpenProcessToken(SampleCurrentProcess(),
                                                 TOKEN_QUERY,
                                                 &Token));

    LUID PrivilegeId{};

    if (!LookupPrivilegeValueW(nullptr,
                               Privilege,
                               &PrivilegeId))
    {
        const DWORD Error{ GetLastError() };

        LOG_IF_NTSTATUS_FAILED(NtClose(Token));
        RETURN_WIN32(Error);
    }

    PRIVILEGE_SET Privileges{ 1, PRIVILEGE_SET_ALL_NECESSARY };
    BOOLEAN HasPrivilege{};

    Privileges.Privilege[0].Luid = PrivilegeId;
    Privileges.Privilege[0].Attributes = SE_PRIVILEGE_ENABLED;

    const NTSTATUS Checked{ NtPrivilegeCheck(Token,
                                             &Privileges,
                                             &HasPrivilege) };

    const NTSTATUS Closed{ NtClose(Token) };

    RETURN_IF_NTSTATUS_FAILED(Checked);
    RETURN_IF_NTSTATUS_FAILED(Closed);

    *Result = HasPrivilege != FALSE;

    return S_OK;
}

inline
HRESULT
CanCreateGlobalNames (
    _In_ PCSTR Argv0
    ) noexcept

/*++

Routine Description:

    Checks the privilege needed for global IPC sections and prints setup
    guidance on failure.

Arguments:

    Argv0 - Unused.

Return Value:

    HRESULT

    S_OK if the privilege is enabled, E_ACCESSDENIED if it is absent, or an
    HRESULT failure if the check fails.

--*/

{
    static_cast<void>(Argv0);

    BOOL HasPrivilege{};

    RETURN_IF_FAILED(CheckPrivilege(SE_CREATE_GLOBAL_NAME,
                                    &HasPrivilege));

    if (HasPrivilege == FALSE)
    {
        printf("IPC requires SeCreateGlobalPrivilege to use global shared-memory sections.\n"
               "This token does not have the privilege enabled. Access denied: 0x80070005.\n\n"
               "Open the terminal with Run as administrator, then run this sample again.\n"
               "An administrator account with a filtered UAC token is not sufficient.\n"
               "Alternatively, grant Create global objects to the application account\n"
               "through Local Security Policy, then sign out and sign in again.\n\n");

        RETURN_HR_MSG(E_ACCESSDENIED,
                      "IPC requires enabled SeCreateGlobalPrivilege for global shared-memory sections. "
                      "Run this sample from an elevated terminal, or grant Create global objects to "
                      "its account and use a new logon token.");
    }

    return S_OK;
}

inline
void
SamplePrintTransportSchemes (
    _In_ BOOL RawBuffers,
    _In_ BOOL Duplex
    ) noexcept

/*++

Routine Description:

    Prints the transport schemes and the limits of the descriptor-based
    samples.

Arguments:

    RawBuffers - Specifies whether the sample uses raw buffers.

    Duplex     - Specifies whether the sample needs bidirectional traffic.

--*/

{
    printf("\nAvailable LwMQ schemes:\n"
           "  ipc://, alpc://, inproc://, npipe://, unix://,\n"
           "  tcp://, tcp+rio://, tls://, tls+rio://, ws://, wss://,\n"
           "  udp://, udp+rio://, mudp://, mudp+rio://, pgm://, xdp://,\n"
           "  hvsocket://, bth://, rdma://, quic://, lldp://.\n"
           "WS and WSS are compatibility paths. Check each transport's requirements.\n"
           "TLS, TLS+RIO, WSS and QUIC listeners need certificate controls; these samples do not set them.\n"
           "IPC needs SeCreateGlobalPrivilege for global sections; use elevation or a granted privilege.\n"
           "LLDP and XDP normally need SYSTEM or elevation; explicit device/socket access can permit another account.\n"
           "PGM senders can need elevation to bind; receivers normally do not.\n"
           "Hyper-V VM name/index lookup needs HCS access; a known VM GUID avoids that lookup.\n"
           "Bluetooth needs radios that are paired in Windows before the connection.\n"
           "Other transports have no general elevation requirement; resource permissions still apply.\n");

    if (RawBuffers)
    {
        printf("inproc has no raw buffers and cannot be used here.\n");
    }
    else
    {
        printf("inproc needs endpoints in one process and zero transport buffers; this sample uses separate processes.\n");
    }

    if (Duplex)
    {
        printf("PGM, MUDP and MUDP+RIO are one-way transports; they cannot carry this request/reply exchange.\n");
    }
    else
    {
        printf("PGM, MUDP and MUDP+RIO need receive-only or send-only ports.\n");
    }
}

#pragma warning(pop)
