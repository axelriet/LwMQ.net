// SPDX-License-Identifier: MIT
using System.ComponentModel;
using System.Runtime.InteropServices;
using LwMQ.Interop;

namespace LwMQ;

/// <summary>CryptoAPI file hash algorithm identifiers.</summary>
public enum FileHashAlgorithm : uint
{
    /// <summary>SHA-1.</summary>
    Sha1 = 0x8004,
    /// <summary>SHA-256.</summary>
    Sha256 = 0x800c,
    /// <summary>SHA-384.</summary>
    Sha384 = 0x800d,
    /// <summary>SHA-512.</summary>
    Sha512 = 0x800e
}

/// <summary>File digest bytes and the size observed by the native operation.</summary>
public sealed record FileDigest(byte[] Digest, ulong Size);

/// <summary>An owned ephemeral CryptoAPI RSA/AES provider; creates no persistent key container.</summary>
public sealed partial class CryptoProvider : IDisposable
{
    private readonly Resource handle;
    /// <summary>Acquire a reusable process-local provider.</summary>
    public CryptoProvider()
    {
        if (CryptAcquireContextW(out nuint value, 0, 0, 24, 0xf0000000) == 0)
            throw new Win32Exception(Marshal.GetLastPInvokeError());
        handle = new Resource((nint)value, static (ref nint v) => CryptReleaseContext((nuint)v, 0) != 0 ? 0 : Marshal.GetHRForLastWin32Error());
    }
    /// <summary>Hash a file while retaining the provider for the whole native call.</summary>
    public FileDigest HashFile(string path, FileHashAlgorithm algorithm = FileHashAlgorithm.Sha256)
    {
        lock (handle.Gate)
            return Files.HashFile(path, (nuint)handle.Value, algorithm);
    }
    /// <summary>Release the provider.</summary>
    public void Dispose() => handle.CloseChecked();
    [LibraryImport("advapi32.dll", SetLastError = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial int CryptAcquireContextW(out nuint provider, nint container, nint providerName, uint providerType, uint flags);
    [LibraryImport("advapi32.dll", SetLastError = true)]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial int CryptReleaseContext(nuint provider, uint flags);
}

/// <summary>Native Unicode file utilities.</summary>
public static unsafe class Files
{
    /// <summary>Query file size in bytes.</summary>
    public static ulong Size(string path)
    {
        Check.Text(path);
        ulong size;
        fixed (char* p = path)
            Check.Hr(NativeMethods.LmqGetFileSizeBytes((ushort*)p, &size));
        return size;
    }
    /// <summary>Hash a file using a temporary provider.</summary>
    public static FileDigest HashFile(string path, FileHashAlgorithm algorithm = FileHashAlgorithm.Sha256)
    {
        using var provider = new CryptoProvider();
        return provider.HashFile(path, algorithm);
    }
    /// <summary>Hash with an existing owned provider, retaining it for the native call.</summary>
    public static FileDigest HashFile(string path, CryptoProvider provider, FileHashAlgorithm algorithm = FileHashAlgorithm.Sha256)
    {
        ArgumentNullException.ThrowIfNull(provider);
        return provider.HashFile(path, algorithm);
    }
    /// <summary>Borrow an existing compatible HCRYPTPROV; its owner must keep it live for this call.</summary>
    public static FileDigest HashFile(string path, nuint provider, FileHashAlgorithm algorithm = FileHashAlgorithm.Sha256)
    {
        Check.Text(path);
        ArgumentOutOfRangeException.ThrowIfZero(provider);
        if (!Enum.IsDefined(algorithm))
            throw new ArgumentOutOfRangeException(nameof(algorithm));
        var digest = new byte[64];
        uint length = (uint)digest.Length;
        ulong size;
        fixed (char* p = path)
        fixed (byte* output = digest)
            Check.Hr(NativeMethods.LmqHashFile((ushort*)p, provider, (uint)algorithm, output, &length, &size));
        if (length > digest.Length)
            throw new InvalidOperationException("Native hash byte count exceeds capacity.");
        Array.Resize(ref digest, checked((int)length));
        return new FileDigest(digest, size);
    }
    /// <summary>Delete matching files. Select the directory, patterns, and native deletion flags explicitly.</summary>
    public static LMQ_CLEANUPFILES_STATS Cleanup(string path, string? patterns = null, TimeSpan? minimumAge = null, uint flags = 0, TimeSpan? timeout = null)
    {
        Check.Text(path);
        if (patterns is not null)
            Check.Text(patterns);
        long ticks = (minimumAge ?? TimeSpan.Zero).Ticks;
        ArgumentOutOfRangeException.ThrowIfNegative(ticks);
        LMQ_CLEANUPFILES_STATS result = default;
        fixed (char* p = path, filter = patterns)
            Check.Hr(NativeMethods.LmqCleanupFiles((ushort*)p, (ushort*)filter, (ulong)ticks, flags, Check.Timeout(timeout), &result));
        return result;
    }
}

/// <summary>Native elapsed-time utilities.</summary>
public static unsafe class Timing
{
    /// <summary>Read a native nanosecond tick value for elapsed-time measurements.</summary>
    public static ulong TickCountNs() => NativeMethods.LmqGetTickCountNs();
    /// <summary>Measure nanoseconds between two native ticks.</summary>
    public static ulong ElapsedNs(ulong then, ulong now) => NativeMethods.LmqTimeElapsedNs(then, now);
    /// <summary>Measure nanoseconds since a native tick.</summary>
    public static ulong ElapsedNsSince(ulong then) => NativeMethods.LmqTimeElapsedNsSince(then);
    /// <summary>Measure elapsed FILETIME units (100 ns). Inputs are Windows FILETIME values.</summary>
    public static ulong ElapsedFileTime(ulong then, ulong now)
    {
        FILETIME a = new()
        {
            dwLowDateTime = (uint)(then & uint.MaxValue),
            dwHighDateTime = (uint)(then >> 32)
        };
        FILETIME b = new()
        {
            dwLowDateTime = (uint)(now & uint.MaxValue),
            dwHighDateTime = (uint)(now >> 32)
        };
        return NativeMethods.LmqTimeElapsed(&a, &b);
    }
}
