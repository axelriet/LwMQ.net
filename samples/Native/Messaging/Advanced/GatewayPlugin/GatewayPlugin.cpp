/*++

Copyright (c) Axel Rietschin Software Development, LLC. All rights reserved.

Module Name:

    GatewayPlugin.cpp

Abstract:

    Sample plug-in DLL for LmqGateway. Demonstrates the adapter layer
    interface that api-lwmq-gateway-plugin.h declares. The adapter has no
    external protocol. It writes one trace line for each call that the
    gateway makes, so that a test or an operator can observe what the
    gateway does.

    The profile text of the route (the -profile option of LmqGateway)
    holds options that are separated by semicolons:

        trace=PATH   Appends the trace lines to the file PATH. Without it
                     the adapter writes the lines to the debug output.
        echo         Passes every submitted message back to LwMQ through
                     Receive, before it completes the send.
        peer=TEXT    Sender identity of the echoed messages (ASCII, at
                     most 63 characters).
        outcome=NAME Outcome of a completed send: local (default),
                     protocol, application, reject, or unknown.
        retry=N      The first N attempts complete as retryable.
        busy=N       The first N calls of Submit fail with ERROR_RETRY.

    Trace lines: create, start, submit, complete, receive, state, stop,
    and destroy. A submit line has the operation identifier, the frame
    count, the payload bytes, and the topic as 32 hexadecimal digits.

    The project builds the DLL with the extension .lmq, which LmqGateway
    requires. GatewayPlugin.rc gives the DLL the Comments string that
    LmqGateway requires in the version resource of a plug-in. The DLL
    must be Authenticode-signed before LmqGateway will load it.

Author:

    Axel Rietschin (06-Dec-2026)

Environment:

    User Mode.

--*/

#include <Windows.h>
#include <intsafe.h>
#include <strsafe.h>

// Scope diagnostics from the third-party WIL headers to those headers.
#pragma warning(push)
#pragma warning(disable: 26403 26426 26429 26432 26440 26446 26447 26455 26457 26461 26462 26471 26472 26473 26474 26481 26482 26485 26490 26492 26493 26496 26497 26814 26826 28182)
#include <wil/result.h>
#pragma warning(pop)

// The header declares the export of this DLL with __declspec(dllexport).
#define LMQ_ALI_ADAPTER_EXPORTS

#include <api-lwmq-gateway-plugin.h>

//
// The adapter interface is a native ABI: opaque contexts, byte buffers
// and raw pointers cross it, and StrSafe, IntSafe and WIL report errors
// through HRESULT values. These Core Guidelines checks do not apply to
// that contract.
//

#pragma warning(push)
#pragma warning(disable: 26429 26446 26447 26472 26481 26482 26490 26826)

namespace
{
    constexpr SIZE_T MAXIMUM_PATH_CHARACTERS{ 520 };
    constexpr SIZE_T MAXIMUM_PEER_CHARACTERS{ 63 };

    struct MockAdapter
    {
        LMQ_ALI_HOST_API HostApi;
        LMQ_ALI_HOST_CONTEXT Host;
        WCHAR TracePath[MAXIMUM_PATH_CHARACTERS + 1];
        CHAR Peer[MAXIMUM_PEER_CHARACTERS + 1];
        bool Echo;
        UINT32 Outcome;
        volatile LONG RetriesLeft;
        volatile LONG BusyLeft;
        SRWLOCK TraceGate;
    };

    HRESULT
    LmqiTrace (
        _In_ MockAdapter* Adapter,
        _In_z_ PCSTR Line
        ) noexcept
    {
        if (Adapter->TracePath[0] == L'\0')
        {
            OutputDebugStringA(Line);

            return S_OK;
        }

        size_t Length{};
        DWORD Bytes{};

        RETURN_IF_FAILED(StringCchLengthA(Line,
                                          STRSAFE_MAX_CCH,
                                          &Length));

        RETURN_IF_FAILED(SIZETToDWord(Length,
                                      &Bytes));

        AcquireSRWLockExclusive(&Adapter->TraceGate);

        const HANDLE File{ CreateFileW(&Adapter->TracePath[0],
                                       FILE_APPEND_DATA,
                                       FILE_SHARE_READ | FILE_SHARE_WRITE,
                                       nullptr,
                                       OPEN_ALWAYS,
                                       FILE_ATTRIBUTE_NORMAL,
                                       nullptr) };

        HRESULT Result{ S_OK };

        if (File == INVALID_HANDLE_VALUE)
        {
            Result = HRESULT_FROM_WIN32(GetLastError());
        }
        else
        {
            DWORD Written{};

            if (!WriteFile(File,
                           Line,
                           Bytes,
                           &Written,
                           nullptr))
            {
                Result = HRESULT_FROM_WIN32(GetLastError());
            }

            CloseHandle(File);
        }

        ReleaseSRWLockExclusive(&Adapter->TraceGate);

        RETURN_IF_FAILED(Result);

        return S_OK;
    }

    VOID
    LmqiTraceFormat (
        _In_ MockAdapter* Adapter,
        _In_z_ _Printf_format_string_ PCSTR Format,
        ...
        ) noexcept
    {
        CHAR Line[256]{};
        va_list Arguments;

        va_start(Arguments,
                 Format);

        const HRESULT Formatted{ StringCchVPrintfA(&Line[0],
                                                   ARRAYSIZE(Line),
                                                   Format,
                                                   Arguments) };

        va_end(Arguments);

        if (SUCCEEDED(LOG_IF_FAILED(Formatted)))
        {
            LOG_IF_FAILED(LmqiTrace(Adapter,
                                    &Line[0]));
        }
    }

    bool
    LmqiMatchKey (
        _In_reads_(Length) PCWSTR Text,
        _In_ SIZE_T Length,
        _In_z_ PCWSTR Key,
        _Out_ PCWSTR* Value,
        _Out_ SIZE_T* ValueLength
        ) noexcept
    {
        size_t KeyLength{};

        *Value = nullptr;
        *ValueLength = 0;

        if (FAILED(LOG_IF_FAILED(StringCchLengthW(Key,
                                                  STRSAFE_MAX_CCH,
                                                  &KeyLength))))
        {
            return false;
        }

        if ((Length < KeyLength) ||
            (CompareStringOrdinal(Text,
                                  static_cast<int>(KeyLength),
                                  Key,
                                  static_cast<int>(KeyLength),
                                  FALSE) != CSTR_EQUAL))
        {
            return false;
        }

        if (Length == KeyLength)
        {
            *Value = Text + KeyLength;

            return true;
        }

        if (Text[KeyLength] != L'=')
        {
            return false;
        }

        *Value = Text + KeyLength + 1;
        *ValueLength = Length - KeyLength - 1;

        return true;
    }

    HRESULT
    LmqiParseNumber (
        _In_reads_(Length) PCWSTR Value,
        _In_ SIZE_T Length,
        _Out_ PLONG Number
        ) noexcept
    {
        LONG Result{};

        *Number = 0;

        RETURN_HR_IF(E_INVALIDARG,
                     (Length == 0) || (Length > 6));

        for (SIZE_T Index = 0; Index < Length; Index++)
        {
            RETURN_HR_IF(E_INVALIDARG,
                         (Value[Index] < L'0') || (Value[Index] > L'9'));

            Result = (Result * 10) + (Value[Index] - L'0');
        }

        *Number = Result;

        return S_OK;
    }

    HRESULT
    LmqiParseOutcome (
        _Inout_ MockAdapter* Adapter,
        _In_reads_(ValueLength) PCWSTR Value,
        _In_ SIZE_T ValueLength
        ) noexcept
    {
        struct Name
        {
            PCWSTR Text;
            UINT32 Outcome;
        };

        constexpr Name Names[]
        {
            { L"local", LMQ_ALI_SEND_LOCAL },
            { L"protocol", LMQ_ALI_SEND_PROTOCOL_ACK },
            { L"application", LMQ_ALI_SEND_APPLICATION_ACK },
            { L"reject", LMQ_ALI_SEND_REJECTED },
            { L"unknown", LMQ_ALI_SEND_UNKNOWN }
        };

        for (const Name& Candidate : Names)
        {
            size_t CandidateLength{};

            RETURN_IF_FAILED(StringCchLengthW(Candidate.Text,
                                              STRSAFE_MAX_CCH,
                                              &CandidateLength));

            if ((CandidateLength == ValueLength) &&
                (CompareStringOrdinal(Value,
                                      static_cast<int>(ValueLength),
                                      Candidate.Text,
                                      static_cast<int>(ValueLength),
                                      FALSE) == CSTR_EQUAL))
            {
                Adapter->Outcome = Candidate.Outcome;

                return S_OK;
            }
        }

        RETURN_HR(E_INVALIDARG);
    }

    HRESULT
    LmqiParseOption (
        _Inout_ MockAdapter* Adapter,
        _In_reads_(Length) PCWSTR Text,
        _In_ SIZE_T Length
        ) noexcept
    {
        PCWSTR Value{};
        SIZE_T ValueLength{};
        LONG Number{};

        if (Length == 0)
        {
            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"trace",
                         &Value,
                         &ValueLength))
        {
            RETURN_HR_IF(E_INVALIDARG,
                         (ValueLength == 0) || (ValueLength > MAXIMUM_PATH_CHARACTERS));

            RETURN_IF_FAILED(StringCchCopyNW(&Adapter->TracePath[0],
                                             ARRAYSIZE(Adapter->TracePath),
                                             Value,
                                             ValueLength));

            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"echo",
                         &Value,
                         &ValueLength))
        {
            Adapter->Echo = true;

            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"peer",
                         &Value,
                         &ValueLength))
        {
            RETURN_HR_IF(E_INVALIDARG,
                         (ValueLength == 0) || (ValueLength > MAXIMUM_PEER_CHARACTERS));

            for (SIZE_T Index = 0; Index < ValueLength; Index++)
            {
                RETURN_HR_IF(E_INVALIDARG,
                             Value[Index] > 0x7e);

                Adapter->Peer[Index] = static_cast<CHAR>(Value[Index]);
            }

            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"outcome",
                         &Value,
                         &ValueLength))
        {
            RETURN_IF_FAILED(LmqiParseOutcome(Adapter,
                                              Value,
                                              ValueLength));

            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"retry",
                         &Value,
                         &ValueLength))
        {
            RETURN_IF_FAILED(LmqiParseNumber(Value,
                                             ValueLength,
                                             &Number));

            Adapter->RetriesLeft = Number;

            return S_OK;
        }

        if (LmqiMatchKey(Text,
                         Length,
                         L"busy",
                         &Value,
                         &ValueLength))
        {
            RETURN_IF_FAILED(LmqiParseNumber(Value,
                                             ValueLength,
                                             &Number));

            Adapter->BusyLeft = Number;

            return S_OK;
        }

        RETURN_HR(E_INVALIDARG);
    }

    HRESULT
    LmqiParseProfile (
        _Inout_ MockAdapter* Adapter,
        _In_ const LMQ_ALI_BYTES& Profile
        ) noexcept
    {
        if ((Profile.Data == nullptr) || (Profile.SizeBytes == 0))
        {
            return S_OK;
        }

        const WCHAR* const Text{ static_cast<const WCHAR*>(Profile.Data) };
        const SIZE_T Characters{ static_cast<SIZE_T>(Profile.SizeBytes / sizeof(WCHAR)) };
        SIZE_T Start{};

        for (SIZE_T Index = 0; Index <= Characters; Index++)
        {
            if ((Index == Characters) || (Text[Index] == L';'))
            {
                RETURN_IF_FAILED(LmqiParseOption(Adapter,
                                                 Text + Start,
                                                 Index - Start));

                Start = Index + 1;
            }
        }

        return S_OK;
    }

    HRESULT
    APIENTRY
    LmqiCreate (
        _In_ const LMQ_ALI_HOST_API* HostApi,
        _In_ LMQ_ALI_HOST_CONTEXT Host,
        _In_ const LMQ_ALI_ROUTE_CONFIG* Config,
        _Out_ LMQ_ALI_ADAPTER_CONTEXT* Adapter
        ) LMQ_NOEXCEPT
    {
        *Adapter = nullptr;

        MockAdapter* const Created{ static_cast<MockAdapter*>(HeapAlloc(GetProcessHeap(),
                                                                         HEAP_ZERO_MEMORY,
                                                                         sizeof(MockAdapter))) };

        RETURN_HR_IF(E_OUTOFMEMORY,
                     Created == nullptr);

        InitializeSRWLock(&Created->TraceGate);

        Created->HostApi = *HostApi;
        Created->Host = Host;
        Created->Outcome = LMQ_ALI_SEND_LOCAL;

        const HRESULT Result{ LmqiParseProfile(Created,
                                               Config->ProfileConfig) };

        if (FAILED(LOG_IF_FAILED(Result)))
        {
            HeapFree(GetProcessHeap(),
                     0,
                     Created);

            return Result;
        }

        LmqiTraceFormat(Created,
                        "create route=%llu directions=%u frames=%u pending=%u\n",
                        Config->RouteId,
                        Config->Directions,
                        Config->MaxFrameCount,
                        Config->MaxPendingSends);

        *Adapter = reinterpret_cast<LMQ_ALI_ADAPTER_CONTEXT>(Created);

        return S_OK;
    }

    HRESULT
    APIENTRY
    LmqiStart (
        _In_ LMQ_ALI_ADAPTER_CONTEXT Adapter
        ) LMQ_NOEXCEPT
    {
        MockAdapter* const Mock{ reinterpret_cast<MockAdapter*>(Adapter) };

        LmqiTraceFormat(Mock,
                        "start\n");

        Mock->HostApi.ReportState(Mock->Host,
                                  LMQ_ALI_STATE_READY,
                                  S_OK);

        LmqiTraceFormat(Mock,
                        "state ready\n");

        return S_OK;
    }

    VOID
    LmqiEcho (
        _In_ MockAdapter* Mock,
        _In_ const LMQ_ALI_FRAME_LIST* Message,
        _In_ const LMQ_ALI_SEND_INFO* Info
        ) noexcept
    {
        LMQ_ALI_FRAME_LIST Copy{ *Message };
        LMQ_ALI_RECEIVE_INFO Receive{};
        UINT32 Admission{};
        size_t PeerLength{};

        Copy.Retain = nullptr;
        Copy.Release = nullptr;

        if (FAILED(LOG_IF_FAILED(StringCchLengthA(&Mock->Peer[0],
                                                  ARRAYSIZE(Mock->Peer),
                                                  &PeerLength))))
        {
            return;
        }

        Receive.SizeBytes = sizeof(Receive);
        Receive.PeerIdentity.Data = &Mock->Peer[0];
        Receive.PeerIdentity.SizeBytes = PeerLength;
        Receive.Topic = Info->Topic;

        const HRESULT Echoed{ Mock->HostApi.Receive(Mock->Host,
                                                    &Copy,
                                                    &Receive,
                                                    &Admission) };

        LmqiTraceFormat(Mock,
                        "receive status=0x%08lx admission=%u\n",
                        static_cast<ULONG>(Echoed),
                        Admission);
    }

    HRESULT
    APIENTRY
    LmqiSubmit (
        _In_ LMQ_ALI_ADAPTER_CONTEXT Adapter,
        _In_ UINT64 OperationId,
        _In_ const LMQ_ALI_FRAME_LIST* Message,
        _In_ const LMQ_ALI_SEND_INFO* Info
        ) LMQ_NOEXCEPT
    {
        MockAdapter* const Mock{ reinterpret_cast<MockAdapter*>(Adapter) };

        if (InterlockedCompareExchange(&Mock->BusyLeft,
                                       0,
                                       0) > 0)
        {
            InterlockedDecrement(&Mock->BusyLeft);

            LmqiTraceFormat(Mock,
                            "submit op=%llu busy\n",
                            OperationId);

            Mock->HostApi.NotifySendReady(Mock->Host);

            return HRESULT_FROM_WIN32(ERROR_RETRY);
        }

        UINT64 Bytes{};

        for (UINT32 Index = 0; Index < Message->FrameCount; Index++)
        {
            Bytes += Message->Frames[Index].Bytes.SizeBytes;
        }

        const BYTE* const Topic{ reinterpret_cast<const BYTE*>(&Info->Topic) };

        LmqiTraceFormat(Mock,
                        "submit op=%llu frames=%u bytes=%llu topic=%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x%02x\n",
                        OperationId,
                        Message->FrameCount,
                        Bytes,
                        Topic[0], Topic[1], Topic[2], Topic[3], Topic[4], Topic[5], Topic[6], Topic[7],
                        Topic[8], Topic[9], Topic[10], Topic[11], Topic[12], Topic[13], Topic[14], Topic[15]);

        if (Mock->Echo)
        {
            LmqiEcho(Mock,
                     Message,
                     Info);
        }

        UINT32 Outcome{ Mock->Outcome };

        if (InterlockedCompareExchange(&Mock->RetriesLeft,
                                       0,
                                       0) > 0)
        {
            InterlockedDecrement(&Mock->RetriesLeft);

            Outcome = LMQ_ALI_SEND_RETRYABLE;
        }

        LmqiTraceFormat(Mock,
                        "complete op=%llu outcome=%u\n",
                        OperationId,
                        Outcome);

        Mock->HostApi.CompleteSend(Mock->Host,
                                   OperationId,
                                   Outcome,
                                   (Outcome == LMQ_ALI_SEND_REJECTED) ? E_FAIL : S_OK);

        return S_OK;
    }

    VOID
    APIENTRY
    LmqiStop (
        _In_ LMQ_ALI_ADAPTER_CONTEXT Adapter
        ) LMQ_NOEXCEPT
    {
        LmqiTraceFormat(reinterpret_cast<MockAdapter*>(Adapter),
                        "stop\n");
    }

    VOID
    APIENTRY
    LmqiDestroy (
        _In_ LMQ_ALI_ADAPTER_CONTEXT Adapter
        ) LMQ_NOEXCEPT
    {
        MockAdapter* const Mock{ reinterpret_cast<MockAdapter*>(Adapter) };

        LmqiTraceFormat(Mock,
                        "destroy\n");

        HeapFree(GetProcessHeap(),
                 0,
                 Mock);
    }
}

extern "C" __declspec(dllexport)
HRESULT
APIENTRY
LmqGatewayGetAdapterApi (
    _In_ UINT32 RequestedVersion,
    _In_ UINT32 ApiSizeBytes,
    _Out_writes_bytes_(ApiSizeBytes) LMQ_ALI_ADAPTER_API* Api
    ) LMQ_NOEXCEPT
{
    RETURN_HR_IF(E_NOINTERFACE,
                 RequestedVersion != LMQ_ALI_VERSION_1);

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER),
                 ApiSizeBytes < sizeof(LMQ_ALI_ADAPTER_API));

    Api->SizeBytes = sizeof(LMQ_ALI_ADAPTER_API);
    Api->Version = RequestedVersion;
    Api->Capabilities = LMQ_ALI_CAP_SEND | LMQ_ALI_CAP_RECEIVE;
    Api->Reserved = 0;
    Api->Create = LmqiCreate;
    Api->Start = LmqiStart;
    Api->Submit = LmqiSubmit;
    Api->Stop = LmqiStop;
    Api->Destroy = LmqiDestroy;

    return S_OK;
}

#pragma warning(pop)
