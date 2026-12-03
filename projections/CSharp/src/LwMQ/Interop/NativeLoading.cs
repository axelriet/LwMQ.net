// SPDX-License-Identifier: MIT
using System.Reflection;
using System.Runtime.InteropServices;

[assembly: DefaultDllImportSearchPaths(DllImportSearchPath.SafeDirectories)]

namespace LwMQ.Interop;

/// <summary>Unsafe imports for messaging, cache, storage/compression, hashing, files, and time.</summary>
public static unsafe partial class NativeMethods
{
    static NativeMethods()
    {
        if (!OperatingSystem.IsWindows() || RuntimeInformation.ProcessArchitecture != Architecture.X64)
        {
            throw new PlatformNotSupportedException("LwMQ requires Windows x64 and matching native runtime DLLs.");
        }
        NativeLibrary.SetDllImportResolver(typeof(NativeMethods).Assembly, Resolve);
    }

    private static readonly object LoadGate = new();
    private static readonly Dictionary<string, nint> Modules = new(StringComparer.Ordinal);
    private static readonly string? NativeDirectory = Environment.GetEnvironmentVariable("LWMQ_DLL_DIR");

    private static nint Resolve(string name, Assembly assembly, DllImportSearchPath? searchPath)
    {
        string? directory = NativeDirectory;
        if (directory is null || !name.StartsWith("api-lwmq-", StringComparison.Ordinal))
        {
            return 0;
        }
        if (!Path.IsPathFullyQualified(directory))
        {
            throw new DllNotFoundException("LWMQ_DLL_DIR must name a trusted absolute directory containing the LwMQ runtime DLLs.");
        }
        string path = Path.Combine(directory, name + ".dll");
        lock (LoadGate)
        {
            if (!Modules.TryGetValue(path, out nint module))
            {
                module = NativeLibrary.Load(path, assembly, DllImportSearchPath.UseDllDirectoryForDependencies | DllImportSearchPath.SafeDirectories);
                Modules.Add(path, module);
            }
            return module;
        }
    }
}
