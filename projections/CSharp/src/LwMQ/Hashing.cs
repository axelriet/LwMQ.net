// SPDX-License-Identifier: MIT
using LwMQ.Interop;

namespace LwMQ;

/// <summary>Native checksums, encodings, and keys.</summary>
public static unsafe class Hashing
{
    /// <summary>Compute the native CRC-16 checksum of nonempty data.</summary>
    public static ushort Crc16(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        ushort result;
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToCrc16((nint)p, (nuint)data.Length, &result));
        return result;
    }
    /// <summary>Compute the native CRC-32 checksum of nonempty data.</summary>
    public static uint Crc32(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        uint result;
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToCrc32((nint)p, (nuint)data.Length, &result));
        return result;
    }
    /// <summary>Compute the native CRC-64 checksum of nonempty data.</summary>
    public static ulong Crc64(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        ulong result;
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToCrc64((nint)p, (nuint)data.Length, &result));
        return result;
    }
    /// <summary>Compute a native 64-bit noncryptographic hash.</summary>
    public static ulong Hash64(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        ulong result;
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToHash64((nint)p, (nuint)data.Length, &result));
        return result;
    }
    /// <summary>Compute a native 128-bit noncryptographic hash.</summary>
    public static byte[] Hash128(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        using var result = new AlignedBuffer(16);
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToHash((nint)p, (nuint)data.Length, (LMQ_HASH*)result.Pointer));
        return result.Bytes.ToArray();
    }
    /// <summary>Create a random RFC 4122 key.</summary>
    public static Key RandomKey()
    {
        using var result = new AlignedBuffer(16);
        Check.Hr(NativeMethods.LmqMakeRfc4122Key((LMQ_KEY*)result.Pointer));
        return Key.FromBytes(result.Bytes);
    }
    /// <summary>Create 16 bytes of native entropy.</summary>
    public static byte[] RandomEntropy()
    {
        using var result = new AlignedBuffer(16);
        Check.Hr(NativeMethods.LmqMakeEntropy((LMQ_ENTROPY*)result.Pointer));
        return result.Bytes.ToArray();
    }
    /// <summary>Derive a key from nonempty binary data.</summary>
    public static Key KeyFromData(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        using var result = new AlignedBuffer(16);
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqBytesToKey((nint)p, (nuint)data.Length, (LMQ_KEY*)result.Pointer));
        return Key.FromBytes(result.Bytes);
    }
    /// <summary>Derive a key from nonempty UTF-16 text using the native W API.</summary>
    public static Key KeyFromText(string text)
    {
        Check.Text(text);
        ArgumentException.ThrowIfNullOrEmpty(text);
        using var result = new AlignedBuffer(16);
        fixed (char* p = text)
            Check.Hr(NativeMethods.LmqStringToKeyW((ushort*)p, checked((nuint)text.Length + 1), (LMQ_KEY*)result.Pointer));
        return Key.FromBytes(result.Bytes);
    }
    /// <summary>Encode bytes with the native hexadecimal encoder.</summary>
    public static string HexEncode(ReadOnlySpan<byte> data)
    {
        if (data.IsEmpty)
            return string.Empty;
        var result = new byte[checked(data.Length * 2 + 1)];
        fixed (byte* p = data, output = result)
            NativeMethods.LmqBytesToHexStringA((nint)p, (nuint)data.Length, (sbyte*)output);
        return System.Text.Encoding.ASCII.GetString(result, 0, result.Length - 1);
    }
    /// <summary>Encode bytes using the native Base64 API.</summary>
    public static string Base64Encode(ReadOnlySpan<byte> data)
    {
        if (data.IsEmpty)
            return string.Empty;
        var result = new byte[checked(((data.Length + 2) / 3) * 4 + 1)];
        nuint size = (nuint)result.Length;
        fixed (byte* p = data, output = result)
            Check.Hr(NativeMethods.LmqBytesToBase64((nint)p, (nuint)data.Length, (nint)output, &size));
        return System.Text.Encoding.ASCII.GetString(result, 0, Check.Length(size));
    }
    /// <summary>Decode Base64 using the native API.</summary>
    public static byte[] Base64Decode(string text)
    {
        ArgumentNullException.ThrowIfNull(text);
        if (text.Length == 0)
            return [];
        foreach (char c in text)
        {
            if (c > 127)
                throw new ArgumentException("Base64 input must be ASCII.", nameof(text));
        }
        byte[] input = System.Text.Encoding.ASCII.GetBytes(text);
        var result = new byte[checked((input.Length / 4 + 1) * 3)];
        nuint size = (nuint)result.Length;
        fixed (byte* p = input, output = result)
            Check.Hr(NativeMethods.LmqBase64ToBytes((nint)p, (nuint)input.Length, (nint)output, &size));
        Array.Resize(ref result, Check.Length(size));
        return result;
    }
}

/// <summary>A reusable native authentication context. This is LwMQ authentication, not standard HMAC.</summary>
public sealed unsafe class HmacContext : IDisposable
{
    private readonly object gate = new();
    private readonly AlignedBuffer context = new(160);
    private bool closed;
    /// <summary>Initialize from an unprotected key copied into aligned native storage.</summary>
    public HmacContext(Key key)
    {
        using var native = new AlignedBuffer(key);
        try
        {
            Check.Hr(NativeMethods.LmqInitHMACEx((LMQ_KEY*)native.Pointer, 0, (LMQ_HMAC_CONTEXT*)context.Pointer));
        }
        catch { context.Dispose(); throw; }
    }
    /// <summary>Initialize from a process-protected key without exposing its plaintext.</summary>
    public HmacContext(ProtectedKey key)
    {
        ArgumentNullException.ThrowIfNull(key);
        try
        {
            key.Initialize(context);
        }
        catch { context.Dispose(); throw; }
    }
    /// <summary>Compute the native 16-byte authentication tag of nonempty data.</summary>
    public byte[] Compute(ReadOnlySpan<byte> data)
    {
        Check.Nonempty(data);
        lock (gate)
        {
            ObjectDisposedException.ThrowIf(closed, this);
            using var tag = new AlignedBuffer(16);
            fixed (byte* p = data)
                Check.Hr(NativeMethods.LmqComputeHMACEx((nint)p, (nuint)data.Length, (LMQ_HMAC_CONTEXT*)context.Pointer, (LMQ_HMAC*)tag.Pointer));
            return tag.Bytes.ToArray();
        }
    }
    /// <summary>Verify a tag, raising an exception if the native API rejects it.</summary>
    public void Verify(ReadOnlySpan<byte> data, ReadOnlySpan<byte> tag)
    {
        Check.Nonempty(data);
        using var expected = new AlignedBuffer(Key.FromBytes(tag));
        lock (gate)
        {
            ObjectDisposedException.ThrowIf(closed, this);
            fixed (byte* p = data)
                Check.Hr(NativeMethods.LmqVerifyHMACEx((nint)p, (nuint)data.Length, (LMQ_HMAC_CONTEXT*)context.Pointer, (LMQ_HMAC*)expected.Pointer));
        }
    }
    /// <summary>Destroy the native context and erase its aligned storage.</summary>
    public void Dispose()
    {
        lock (gate)
        {
            if (closed)
                return;
            Check.Hr(NativeMethods.LmqDestroyHMACEx((LMQ_HMAC_CONTEXT*)context.Pointer));
            context.Dispose();
            closed = true;
        }
    }
}

/// <summary>Process-protected native key storage, erased when disposed.</summary>
public sealed unsafe class ProtectedKey : IDisposable
{
    private readonly AlignedBuffer key;
    private readonly object gate = new();
    private bool closed;
    /// <summary>Copy and protect a key with the native process-bound protection API.</summary>
    public ProtectedKey(Key key)
    {
        this.key = new AlignedBuffer(key);
        try
        {
            Check.Hr(NativeMethods.LmqProtectKey((LMQ_KEY*)this.key.Pointer));
        }
        catch { this.key.Dispose(); throw; }
    }
    /// <summary>Return an unprotected copy. Managed copies cannot be reliably erased.</summary>
    public Key Unprotect()
    {
        lock (gate)
        {
            ObjectDisposedException.ThrowIf(closed, this);
            using var value = new AlignedBuffer(16);
            Check.Hr(NativeMethods.LmqUnprotectKey((LMQ_KEY*)key.Pointer, (LMQ_KEY*)value.Pointer));
            return Key.FromBytes(value.Bytes);
        }
    }
    internal void Initialize(AlignedBuffer context)
    {
        lock (gate)
        {
            ObjectDisposedException.ThrowIf(closed, this);
            Check.Hr(NativeMethods.LmqInitHMACEx((LMQ_KEY*)key.Pointer, 1, (LMQ_HMAC_CONTEXT*)context.Pointer));
        }
    }
    /// <summary>Erase protected storage.</summary>
    public void Dispose()
    {
        lock (gate)
        {
            if (closed)
                return;
            Check.Hr(NativeMethods.LmqEraseKey((LMQ_KEY*)key.Pointer));
            key.Dispose();
            closed = true;
        }
    }
}
