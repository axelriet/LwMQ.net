// SPDX-License-Identifier: MIT
using LwMQ.Interop;

namespace LwMQ;

/// <summary>Native cache compression flags.</summary>
public enum CacheCompression : uint
{
    /// <summary>Store without compression.</summary>
    None = 0,
    /// <summary>Deflate compression.</summary>
    Deflate = 0x20,
    /// <summary>LZ4 compression.</summary>
    Lz4 = 0x21,
    /// <summary>QAT Deflate; requires the native provider.</summary>
    QatDeflate = 0x22
}

/// <summary>Configuration for byte-copy caches; advanced callback policies are in Interop.</summary>
public sealed record CacheOptions
{
    /// <summary>Maximum entry count.</summary>
    public uint Entries { get; init; } = 1024;
    /// <summary>Native data budget in GB; zero selects the native default.</summary>
    public float MaximumDataGB
    {
        get; init;
    }
    /// <summary>Enable native entry encryption.</summary>
    public bool Encrypted
    {
        get; init;
    }
    /// <summary>Select native cache compression.</summary>
    public CacheCompression Compression
    {
        get; init;
    }
    /// <summary>Collect native cache metrics.</summary>
    public bool Metrics
    {
        get; init;
    }
    /// <summary>Enable native TTL eviction.</summary>
    public bool TtlEviction
    {
        get; init;
    }
    internal unsafe LMQ_CACHEPARAMETERS Native()
    {
        ArgumentOutOfRangeException.ThrowIfZero(Entries);
        if (!float.IsFinite(MaximumDataGB) || MaximumDataGB < 0)
            throw new ArgumentOutOfRangeException(nameof(MaximumDataGB));
        if (!Enum.IsDefined(Compression))
            throw new ArgumentOutOfRangeException(nameof(Compression));
        return new LMQ_CACHEPARAMETERS
        {
            ParametersSize = (uint)sizeof(LMQ_CACHEPARAMETERS),
            CacheType = 2,
            CacheFlags = (ushort)((uint)Compression | (Encrypted ? 0x10u : 0) | (Metrics ? 0x40u : 0) | (TtlEviction ? 0x80u : 0)),
            MaxCacheEntries = Entries,
            AdvMemoryDisposition = 0,
            MaxCacheDataSizeGB = MaximumDataGB,
            ExpectedAvgCompressedSizeFactor = 1
        };
    }
}

/// <summary>A native byte cache. Input and output bytes are copied.</summary>
public sealed unsafe class Cache : IDisposable
{
    private readonly Resource handle;
    private readonly bool segmented;
    /// <summary>Create a cache; segments=0 selects a single cache, otherwise RFC 4122 segmentation.</summary>
    public Cache(CacheOptions? options = null, ushort segments = 0)
    {
        if (segments > 1024)
            throw new ArgumentOutOfRangeException(nameof(segments));
        LMQ_CACHEPARAMETERS parameters = (options ?? new()).Native();
        nint value;
        segmented = segments != 0;
        if (segmented)
            Check.Hr(NativeMethods.LmqCreateSegmentedCache(&parameters, NativeConstants.LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122, 0, segments, &value));
        else
            Check.Hr(NativeMethods.LmqCreateCache(&parameters, &value));
        handle = new Resource(value, Release);
    }
    private int Release(ref nint value)
    {
        fixed (nint* p = &value)
            return segmented ? NativeMethods.LmqDestroySegmentedCache(p) : NativeMethods.LmqDestroyCache(p);
    }
    /// <summary>Add or replace copied data. TTL is relative; zero uses the native default.</summary>
    public Status Insert(Key key, ReadOnlySpan<byte> data, Key? entropy = null, float ttlSeconds = 0, bool sliding = false)
    {
        if (!float.IsFinite(ttlSeconds) || ttlSeconds < 0)
            throw new ArgumentOutOfRangeException(nameof(ttlSeconds));
        using var k = new AlignedBuffer(key);
        using var e = entropy is null ? null : new AlignedBuffer(entropy.Value);
        ushort flags = (ushort)((ttlSeconds != 0 ? 0x4000 : 0) | (sliding ? 0x8000 : 0));
        lock (handle.Gate)
            fixed (byte* p = data)
            {
                return Check.Hr(segmented
                    ? NativeMethods.LmqAddSegmentedCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, (nuint)data.Length, (LMQ_ENTROPY*)(e is null ? null : e.Pointer), flags, ttlSeconds)
                    : NativeMethods.LmqAddCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, (nuint)data.Length, (LMQ_ENTROPY*)(e is null ? null : e.Pointer), flags, ttlSeconds));
            }
    }
    private nuint Lookup(AlignedBuffer key)
    {
        nuint size;
        Check.Hr(segmented ? NativeMethods.LmqLookupSegmentedCacheEntry(handle.Value, (LMQ_KEY*)key.Pointer, &size) : NativeMethods.LmqLookupCacheEntry(handle.Value, (LMQ_KEY*)key.Pointer, &size));
        return size;
    }
    /// <summary>Query the byte count. A missing key raises the native error.</summary>
    public nuint ValueSize(Key key)
    {
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
            return Lookup(k);
    }
    /// <summary>Retrieve owned bytes. Native capacity errors remain visible.</summary>
    public byte[] Get(Key key, Key? entropy = null)
    {
        using var k = new AlignedBuffer(key);
        using var e = entropy is null ? null : new AlignedBuffer(entropy.Value);
        lock (handle.Gate)
        {
            nuint size = Lookup(k);
            var result = new byte[Math.Max(1, Check.Length(size))];
            fixed (byte* p = result)
                Check.Hr(segmented
                ? NativeMethods.LmqRetrieveSegmentedCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, &size, (LMQ_ENTROPY*)(e is null ? null : e.Pointer), 0)
                : NativeMethods.LmqRetrieveCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer, (nint)p, &size, (LMQ_ENTROPY*)(e is null ? null : e.Pointer), 0));
            if (size > (nuint)result.Length)
                throw new InvalidOperationException("Native cache byte count exceeds capacity.");
            Array.Resize(ref result, Check.Length(size));
            return result;
        }
    }
    /// <summary>Remove an entry, retaining native success status.</summary>
    public Status Remove(Key key)
    {
        using var k = new AlignedBuffer(key);
        lock (handle.Gate)
            return Check.Hr(segmented
            ? NativeMethods.LmqRemoveSegmentedCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer)
            : NativeMethods.LmqRemoveCacheEntry(handle.Value, (LMQ_KEY*)k.Pointer));
    }
    /// <summary>Clear entries and optionally remove extra extents.</summary>
    public Status Clear(bool removeExtents = false)
    {
        lock (handle.Gate)
            return Check.Hr(segmented ? NativeMethods.LmqClearSegmentedCache(handle.Value, removeExtents ? 1 : 0) : NativeMethods.LmqClearCache(handle.Value, removeExtents ? 1 : 0));
    }
    /// <summary>Add a native extent.</summary>
    public Status AddExtent(uint entries)
    {
        ArgumentOutOfRangeException.ThrowIfZero(entries);
        lock (handle.Gate)
            return Check.Hr(segmented ? NativeMethods.LmqAdvSegmentedCacheAddExtent(handle.Value, entries) : NativeMethods.LmqAdvAddCacheExtent(handle.Value, entries));
    }
    /// <summary>Retrieve metrics for a single cache.</summary>
    public LMQ_CACHEMETRICS Metrics()
    {
        if (segmented)
            throw new InvalidOperationException("Use SegmentedMetrics for a segmented cache.");
        LMQ_CACHEMETRICS result = new()
        {
            MetricsSize = (uint)sizeof(LMQ_CACHEMETRICS)
        };
        lock (handle.Gate)
            Check.Hr(NativeMethods.LmqGetCacheMetrics(handle.Value, &result));
        return result;
    }
    /// <summary>Retrieve aggregated metrics for a segmented cache.</summary>
    public LMQ_SEGMENTEDCACHEMETRICS SegmentedMetrics()
    {
        if (!segmented)
            throw new InvalidOperationException("Use Metrics for a single cache.");
        LMQ_SEGMENTEDCACHEMETRICS result = new()
        {
            MetricsSize = (uint)sizeof(LMQ_SEGMENTEDCACHEMETRICS)
        };
        lock (handle.Gate)
            Check.Hr(NativeMethods.LmqGetSegmentedCacheMetrics(handle.Value, &result));
        return result;
    }
    /// <summary>Destroy the cache with its matching native function.</summary>
    public void Dispose() => handle.CloseChecked();
}
