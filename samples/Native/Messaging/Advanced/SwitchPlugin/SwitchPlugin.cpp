/*++

Copyright (c) Axel Rietschin Software Development, LLC. All rights reserved.

Module Name:

    SwitchPlugin.cpp

Abstract:

    Sample plug-in DLL for LmqSwitch.  Demonstrates the
    LmqSwitchPlugin* entry points declared in api-lwmq-switch-plugin.h.

    Tap callback: counts buffers and bytes before screening. Writes a summary
    to the debug output every 100 buffers and when the plug-in unloads.

    Screen callback: drops buffers larger than 1,024 bytes.

    See samples/README.md for the producer, destination, and tap listener.

    The project builds the DLL with the extension .lmq, which LmqSwitch
    requires. SwitchPlugin.rc gives the DLL the Comments string that
    LmqSwitch requires in the version resource of a plug-in. The DLL
    must be Authenticode-signed before LmqSwitch will load it.

Author:

    Axel Rietschin (03-Dec-2026)

Environment:

    User Mode.

--*/

#include <Windows.h>
#include <intsafe.h>
#include <strsafe.h>

// Scope diagnostics from the vendored WIL headers to those headers.
#pragma warning(push)
#pragma warning(disable: 26403 26426 26429 26432 26440 26446 26447 26455 26457 26461 26462 26471 26472 26473 26474 26481 26482 26485 26490 26492 26493 26496 26497 26814 26826 28182)
#include <wil/result.h>
#pragma warning(pop)

#include <api-lwmq-switch-plugin.h>

static constexpr SIZE_T MaximumAllowedBufferSizeBytes{ 1024 };

//
// Tap counters. Written on the forwarding thread; read on the
// uninitialize call after forwarding has stopped, so no fence is
// needed between the last tap call and the uninitialize read.
//

static volatile LONG64 g_BufferCount;
static volatile LONG64 g_ByteCount;

static
VOID
LmqiWriteSummary (
    VOID
    ) noexcept
{
    WCHAR Text[128]{};
    const LONG64 Bytes{ InterlockedAdd64(&g_ByteCount,
                                         0) };
    const LONG64 Buffers{ InterlockedAdd64(&g_BufferCount,
                                           0) };

    // StrSafe reports errors as HRESULTs.
#pragma warning(suppress: 26447)
    const HRESULT Result{ StringCchPrintfW(&Text[0],
                                           ARRAYSIZE(Text),
                                           L"[SwitchPlugin] %I64d buffers, %I64d bytes\n",
                                           Buffers,
                                           Bytes) };

    // WIL logs failures and returns the HRESULT.
#pragma warning(suppress: 26447)
    if (FAILED(LOG_IF_FAILED(Result)))
    {
        return;
    }

    OutputDebugStringW(&Text[0]);
}

extern "C" __declspec(dllexport)
HRESULT
CALLBACK
LmqSwitchPluginInitialize (
    _In_  ULONG  Version,
    _Out_ PVOID* Context
    ) LMQ_NOEXCEPT
{
    RETURN_HR_IF_NULL(E_POINTER, Context);
    RETURN_HR_IF(E_NOTIMPL, Version != LMQ_SWITCH_PLUGIN_VERSION);

    *Context = nullptr;

    return S_OK;
}

extern "C" __declspec(dllexport)
VOID
CALLBACK
LmqSwitchPluginUninitialize (
    _In_ PVOID Context
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);

    LmqiWriteSummary();
}

extern "C" __declspec(dllexport)
VOID
CALLBACK
LmqSwitchPluginPeerEvent (
    _In_ PVOID         Context,
    _In_ LMQ_PEEREVENT Event,
    _In_ LMQ_PEER      Peer,
    _In_ HRESULT       Reason,
    _In_reads_bytes_(AddressSizeBytes) PCVOID PeerAddress,
    _In_ ULONG         AddressSizeBytes
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(Peer);
    UNREFERENCED_PARAMETER(Reason);
    UNREFERENCED_PARAMETER(PeerAddress);
    UNREFERENCED_PARAMETER(AddressSizeBytes);

    if (Event == LMQ_PEEREVENT_ARRIVE)
    {
        OutputDebugStringW(L"[SwitchPlugin] peer arrived\n");
    }
    else
    {
        OutputDebugStringW(L"[SwitchPlugin] peer left\n");
    }
}

extern "C" __declspec(dllexport)
VOID
CALLBACK
LmqSwitchPluginTapBuffer (
    _In_ PVOID    Context,
    _In_ LMQ_PEER From,
    _In_reads_bytes_(BufferSizeBytes) PCVOID Buffer,
    _In_ SIZE_T   BufferSizeBytes
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(From);
    UNREFERENCED_PARAMETER(Buffer);

    LONG64 Bytes{};

    // IntSafe and WIL report errors as HRESULTs.
#pragma warning(suppress: 26447)
    if (FAILED(LOG_IF_FAILED(ULongPtrToLongLong(BufferSizeBytes,
                                               &Bytes))))
    {
        return;
    }

    const LONG64 Count{ InterlockedAdd64(&g_BufferCount,
                                         1) };

    InterlockedAdd64(&g_ByteCount,
                     Bytes);

    if (Count % 100 == 0)
    {
        LmqiWriteSummary();
    }
}

extern "C" __declspec(dllexport)
LMQ_SWITCH_SCREENACTION
CALLBACK
LmqSwitchPluginScreenBuffer (
    _In_ PVOID    Context,
    _In_ LMQ_PEER From,
    _In_reads_bytes_(BufferSizeBytes) PCVOID Buffer,
    _In_ SIZE_T   BufferSizeBytes,
    _Out_ UINT32* RuleId,
    _Out_ UINT32* PolicyVersion
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(From);
    UNREFERENCED_PARAMETER(Buffer);

    *RuleId = 1;
    *PolicyVersion = 1;

    return (BufferSizeBytes <= MaximumAllowedBufferSizeBytes)
        ? LMQ_SWITCH_SCREENACTION_ALLOW
        : LMQ_SWITCH_SCREENACTION_DROP;
}
