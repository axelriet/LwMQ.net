/*++

Copyright (c) Axel Rietschin Software Development, LLC. All rights reserved.

Module Name:

    SwitchPlugin.cpp

Abstract:

    Sample plug-in DLL for LmqSwitch.  Demonstrates the
    LmqSwitchPlugin* entry points declared in api-lwmq-switch-plugin.h.

    Tap: counts forwarded buffers and total bytes.  Writes a summary to
    the debug output every 100 buffers and when the plug-in unloads.

    Screen: allows every buffer (passthrough screener).

    Usage:

        LmqSwitch -plugin C:\path\to\SwitchPlugin.dll -in ... -out ...

    The DLL must be Authenticode-signed before LmqSwitch will load it.

Author:

    Axel Rietschin (03-Dec-2026)

Environment:

    User Mode.

--*/

#include <Windows.h>
#include <wil/result.h>
#include <strsafe.h>
#include <api-lwmq-switch-plugin.h>

//
// Tap counters.  Written on the forwarding thread; read on the
// uninitialize call after forwarding has stopped, so no fence is
// needed between the last tap call and the uninitialize read.
//

static volatile LONG64 g_BufferCount;
static volatile LONG64 g_ByteCount;

static
VOID
LmqiWriteSummary (
    VOID
    )
{
    WCHAR Text[128];
    LONG64 Bytes{ InterlockedAdd64(&g_ByteCount,
                                   0) };
    LONG64 Buffers{ InterlockedAdd64(&g_BufferCount,
                                     0) };

    HRESULT Result = StringCchPrintfW(Text,
                                      ARRAYSIZE(Text),
                                      L"[SwitchPlugin] %I64d buffers, %I64d bytes\n",
                                      Buffers,
                                      Bytes);

    if (FAILED(Result))
    {
        return;
    }

    OutputDebugStringW(Text);
}

HRESULT
CALLBACK
LmqSwitchPluginInitialize (
    _In_  ULONG  Version,
    _Out_ PVOID* Context
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Version);

    *Context = nullptr;

    return S_OK;
}

VOID
CALLBACK
LmqSwitchPluginUninitialize (
    _In_ PVOID Context
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);

    LmqiWriteSummary();
}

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

    LONG64 Count{ InterlockedAdd64(&g_BufferCount,
                                   1) };

    InterlockedAdd64(&g_ByteCount,
                     static_cast<LONG64>(BufferSizeBytes));

    if (Count % 100 == 0)
    {
        LmqiWriteSummary();
    }
}

LMQ_SWITCH_SCREENACTION
CALLBACK
LmqSwitchPluginScreenBuffer (
    _In_ PVOID    Context,
    _In_ LMQ_PEER From,
    _In_reads_bytes_(BufferSizeBytes) PCVOID Buffer,
    _In_ SIZE_T   BufferSizeBytes
    ) LMQ_NOEXCEPT
{
    UNREFERENCED_PARAMETER(Context);
    UNREFERENCED_PARAMETER(From);
    UNREFERENCED_PARAMETER(Buffer);
    UNREFERENCED_PARAMETER(BufferSizeBytes);

    return LMQ_SWITCH_SCREENACTION_ALLOW;
}
