// SPDX-License-Identifier: MIT
using LwMQ.Interop;

namespace LwMQ;

/// <summary>Native storage and compression algorithm identifiers.</summary>
public enum Compression : uint
{
    /// <summary>Store without compression.</summary>
    None,
    /// <summary>LZ4.</summary>
    Lz4,
    /// <summary>Deflate.</summary>
    Deflate
}

/// <summary>A persistent native key-value store; operations on this wrapper are serialized.</summary>
public sealed unsafe class Store : IDisposable
{
    private readonly Resource handle;
    /// <summary>Open a Unicode path. The native runtime enforces size and access limits.</summary>
    public Store(string path, nuint maximumSize = 64 * 1024 * 1024, bool readOnly = false, bool sparseFile = false)
    {
        Check.Text(path);
        ArgumentOutOfRangeException.ThrowIfZero(maximumSize);
        nint value;
        fixed (char* p = path)
            Check.Hr(NativeMethods.LmqOpenKvStore((ushort*)p, sparseFile ? 2u : 0, maximumSize, readOnly ? 1 : 0, &value));
        handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqCloseKvStore(p); });
    }
    /// <summary>Add or replace a nonempty value.</summary>
    public Status Insert(Key key, ReadOnlySpan<byte> data, Compression compression = Compression.None)
    {
        Check.Nonempty(data);
        if (!Enum.IsDefined(compression))
            throw new ArgumentOutOfRangeException(nameof(compression));
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
            fixed (byte* p = data)
                return Check.Hr(NativeMethods.LmqAddKvStoreEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, (nuint)data.Length, (uint)compression));
    }
    private nuint Lookup(AlignedBuffer key)
    {
        nuint size;
        Check.Hr(NativeMethods.LmqLookupKvStoreEntry(handle.Value, (LMQ_KEY*)key.Pointer, &size));
        return size;
    }
    /// <summary>Query the stored value size.</summary>
    public nuint ValueSize(Key key)
    {
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
            return Lookup(k);
    }
    /// <summary>Return a copy of a stored value.</summary>
    public byte[] Get(Key key)
    {
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
        {
            nuint size = Lookup(k);
            var result = new byte[Math.Max(1, Check.Length(size))];
            fixed (byte* p = result)
                Check.Hr(NativeMethods.LmqRetrieveKvStoreEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, &size));
            if (size > (nuint)result.Length)
                throw new InvalidOperationException("Native store byte count exceeds capacity.");
            Array.Resize(ref result, Check.Length(size));
            return result;
        }
    }
    /// <summary>Delete a value.</summary>
    public Status Remove(Key key)
    {
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
            return Check.Hr(NativeMethods.LmqDeleteKvStoreEntry(handle.Value, (LMQ_KEY*)k.Pointer));
    }
    /// <summary>Close the store.</summary>
    public void Dispose() => handle.CloseChecked();
}

/// <summary>A native-created compressed blob, paired with its native free function.</summary>
public sealed unsafe class CompressedData : IDisposable
{
    private readonly Resource handle;
    /// <summary>Byte count of the complete native blob.</summary>
    public int Size
    {
        get;
    }
    /// <summary>Original uncompressed byte count.</summary>
    public int OriginalSize
    {
        get;
    }
    /// <summary>Compress nonempty bytes into a native-owned blob.</summary>
    public CompressedData(ReadOnlySpan<byte> data, Compression algorithm = Compression.Lz4)
    {
        Validate(data, algorithm);
        nint value;
        nuint size, original;
        fixed (byte* p = data)
            Check.Hr(NativeMethods.LmqCompressData((nint)p, (nuint)data.Length, (uint)algorithm, &value, &size));
        handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqFreeCompressedData(p); });
        try
        {
            Check.Hr(NativeMethods.LmqGetCompressedDataSize(handle.Value, &size, &original));
            Size = Check.Length(size);
            OriginalSize = Check.Length(original);
        }
        catch { handle.CloseChecked(); throw; }
    }
    internal static void Validate(ReadOnlySpan<byte> data, Compression algorithm)
    {
        Check.Nonempty(data);
        if ((nuint)data.Length > NativeConstants.LMQ_MAX_UNCOMPRESSED_DATA_SIZE)
            throw new ArgumentOutOfRangeException(nameof(data));
        if (algorithm is not (Compression.Lz4 or Compression.Deflate))
            throw new ArgumentOutOfRangeException(nameof(algorithm));
    }
    /// <summary>Copy the blob bytes. Arbitrary untrusted bytes are not accepted as unsized blobs.</summary>
    public byte[] ToBytes()
    {
        lock (handle.Gate)
            return new ReadOnlySpan<byte>((void*)handle.Value, Size).ToArray();
    }
    /// <summary>Return decompressed owned bytes.</summary>
    public byte[] Decompress()
    {
        var result = new byte[Math.Max(OriginalSize, 1)];
        nuint size = (nuint)OriginalSize;
        lock (handle.Gate)
            fixed (byte* p = result)
                Check.Hr(NativeMethods.LmqDecompressData(handle.Value, (nint)p, &size));
        if (size > (nuint)result.Length)
            throw new InvalidOperationException("Native decompression byte count exceeds capacity.");
        Array.Resize(ref result, Check.Length(size));
        return result;
    }
    /// <summary>Free the native blob.</summary>
    public void Dispose() => handle.CloseChecked();
}

/// <summary>A reusable serialized native compression workspace.</summary>
public sealed unsafe class CompressionWorkspace : IDisposable
{
    private readonly Resource handle;
    private readonly Compression algorithm;
    /// <summary>Allocate a workspace for the specified algorithm.</summary>
    public CompressionWorkspace(Compression algorithm)
    {
        if (algorithm is not (Compression.Lz4 or Compression.Deflate))
            throw new ArgumentOutOfRangeException(nameof(algorithm));
        this.algorithm = algorithm;
        nint value;
        Check.Hr(NativeMethods.LmqAllocateCompressionWorkspace((uint)algorithm, &value));
        handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqFreeCompressionWorkspace(p); });
    }
    /// <summary>Compress into a bounded output allocation. Insufficient capacity raises a native error.</summary>
    public byte[] Compress(ReadOnlySpan<byte> data, int capacity)
    {
        CompressedData.Validate(data, algorithm);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(capacity);
        var result = new byte[capacity];
        nuint size;
        lock (handle.Gate)
            fixed (byte* p = data, output = result)
                Check.Hr(NativeMethods.LmqCompressBuffer((nint)p, (nuint)data.Length, (nint)output, (nuint)capacity, (uint)algorithm, &size, handle.Value));
        if (size > (nuint)capacity)
            throw new InvalidOperationException("Native compression byte count exceeds capacity.");
        Array.Resize(ref result, Check.Length(size));
        return result;
    }
    /// <summary>Decompress a bounded raw compressed buffer into owned bytes.</summary>
    public static byte[] Decompress(ReadOnlySpan<byte> data, Compression algorithm, int capacity)
    {
        Check.Nonempty(data);
        ArgumentOutOfRangeException.ThrowIfNegativeOrZero(capacity);
        if (algorithm is not (Compression.Lz4 or Compression.Deflate))
            throw new ArgumentOutOfRangeException(nameof(algorithm));
        if ((nuint)capacity > NativeConstants.LMQ_MAX_UNCOMPRESSED_DATA_SIZE)
            throw new ArgumentOutOfRangeException(nameof(capacity));
        var result = new byte[capacity];
        nuint size;
        fixed (byte* p = data, output = result)
            Check.Hr(NativeMethods.LmqDecompressBuffer((nint)p, (nuint)data.Length, (nint)output, (nuint)capacity, (uint)algorithm, &size));
        if (size > (nuint)capacity)
            throw new InvalidOperationException("Native decompression byte count exceeds capacity.");
        Array.Resize(ref result, Check.Length(size));
        return result;
    }
    /// <summary>Free the native workspace.</summary>
    public void Dispose() => handle.CloseChecked();
}
