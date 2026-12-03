// SPDX-License-Identifier: MIT
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using LwMQ.Interop;

namespace LwMQ;

/// <summary>A native HRESULT, including non-error results such as S_FALSE.</summary>
public readonly record struct Status(int HResult)
{
    /// <summary>True for S_OK and other nonnegative native results.</summary>
    public bool Succeeded => HResult >= 0;
    /// <summary>True only for S_OK.</summary>
    public bool IsOk => HResult == 0;
    /// <summary>Raise an exception for a failed HRESULT; preserve success codes.</summary>
    public Status ThrowIfFailed()
    {
        if (!Succeeded)
            throw new LwMQException(HResult);
        return this;
    }
}

/// <summary>A failure reported by the native LwMQ API. HResult retains its value.</summary>
public sealed class LwMQException : Exception
{
    /// <summary>Create an exception for a native HRESULT.</summary>
    public LwMQException(int hresult) : base($"LwMQ failed: 0x{unchecked((uint)hresult):X8}.") => HResult = hresult;
    /// <summary>Create an exception with a caller-supplied message.</summary>
    public LwMQException(string? message) : base(message) { }
    /// <summary>Create an exception with a message and cause.</summary>
    public LwMQException(string? message, Exception? innerException) : base(message, innerException) { }
    /// <summary>Create an exception with the default message.</summary>
    public LwMQException()
    {
    }
    /// <summary>Whether the native error denotes a timeout.</summary>
    public bool IsTimeout => HResult == unchecked((int)0x80070102);
}

/// <summary>A 16-byte key in Windows GUID byte order.</summary>
public readonly record struct Key(Guid Value)
{
    /// <summary>Copy exactly 16 bytes into a key.</summary>
    public static Key FromBytes(ReadOnlySpan<byte> bytes)
    {
        if (bytes.Length != 16)
            throw new ArgumentException("A key needs exactly 16 bytes.", nameof(bytes));
        return new Key(new Guid(bytes));
    }
    /// <summary>Return an owned copy of the native key bytes.</summary>
    public byte[] ToBytes() => Value.ToByteArray();
    /// <summary>Return the GUID representation.</summary>
    public override string ToString() => Value.ToString("D");
}

internal static class Check
{
    internal static Status Hr(int result) => new Status(result).ThrowIfFailed();
    internal static uint Timeout(TimeSpan? timeout)
    {
        if (timeout is null)
            return uint.MaxValue;
        double ms = Math.Ceiling(timeout.Value.TotalMilliseconds);
        if (ms < 0 || ms >= uint.MaxValue)
            throw new ArgumentOutOfRangeException(nameof(timeout));
        return checked((uint)ms);
    }
    internal static void Text(string text)
    {
        ArgumentNullException.ThrowIfNull(text);
        if (text.Contains('\0', StringComparison.Ordinal))
            throw new ArgumentException("Embedded NUL is not allowed.", nameof(text));
    }
    internal static void Nonempty(ReadOnlySpan<byte> bytes)
    {
        if (bytes.IsEmpty)
            throw new ArgumentException("Input must not be empty.", nameof(bytes));
    }
    internal static int Length(nuint size) => checked((int)size);
}

internal delegate int ReleaseResource(ref nint value);

// The matching native allocator owns each handle. Explicit close reports failures;
// the SafeHandle path is a last resort and cannot throw from a finalizer.
internal sealed class Resource : SafeHandle
{
    internal object Gate { get; } = new();
    private readonly ReleaseResource release;
    private Lease? parent;
    internal Resource(nint value, ReleaseResource release, Lease? parent = null) : base(0, true)
    {
        this.release = release;
        this.parent = parent;
        SetHandle(value);
    }
    public override bool IsInvalid => handle == 0;
    internal nint Value
    {
        get
        {
            ObjectDisposedException.ThrowIf(IsClosed || IsInvalid, this);
            return handle;
        }
    }
    internal Status CloseChecked()
    {
        lock (Gate)
        {
            if (IsClosed || IsInvalid)
                return default;
            nint value = handle;
            Status result = Check.Hr(release(ref value));
            Transfer();
            return result;
        }
    }
    internal void Transfer()
    {
        SetHandleAsInvalid();
        parent?.Dispose();
        parent = null;
    }
    protected override bool ReleaseHandle()
    {
        nint value = handle;
        if (release(ref value) < 0)
            return false;
        parent?.Dispose();
        parent = null;
        return true;
    }
}

internal sealed class Lease : IDisposable
{
    private SafeHandle? owner;
    internal Lease(SafeHandle owner)
    {
        bool added = false;
        owner.DangerousAddRef(ref added);
        this.owner = owner;
    }
    public void Dispose() => Interlocked.Exchange(ref owner, null)?.DangerousRelease();
}

internal sealed unsafe partial class AlignedBuffer : SafeHandle
{
    private readonly int size;
    private readonly nint heap;
    internal AlignedBuffer(int size) : base(0, true)
    {
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(size);
        this.size = size;
        heap = GetProcessHeap();
        SetHandle(RtlAllocateHeap(heap, 8, checked((nuint)size)));
        if (IsInvalid)
            throw new System.ComponentModel.Win32Exception(8);
        // Windows x64 heap allocations are 16-byte aligned. Check this contract.
        if ((handle & 15) != 0)
        {
            Dispose();
            throw new InvalidOperationException("Native heap alignment is invalid.");
        }
    }
    internal AlignedBuffer(Key key) : this(16) => key.ToBytes().CopyTo(Bytes);
    public override bool IsInvalid => handle == 0;
    internal byte* Pointer => (byte*)handle;
    internal Span<byte> Bytes => new(Pointer, size);
    protected override bool ReleaseHandle()
    {
        CryptographicOperations.ZeroMemory(new Span<byte>((void*)handle, size));
        return RtlFreeHeap(heap, 0, handle) != 0;
    }
    [LibraryImport("kernel32.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial nint GetProcessHeap();
    [LibraryImport("ntdll.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial nint RtlAllocateHeap(nint heap, uint flags, nuint size);
    [LibraryImport("ntdll.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial byte RtlFreeHeap(nint heap, uint flags, nint memory);
}
