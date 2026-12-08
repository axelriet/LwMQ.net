// SPDX-License-Identifier: MIT
using System.Net;
using System.Net.Sockets;
using System.Reflection;
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using System.Security.Cryptography;
using System.Text.Json;
using LwMQ;
using LwMQ.Interop;

internal static unsafe partial class Program
{
    private static readonly TimeSpan Wait = TimeSpan.FromSeconds(5);
    private static int callbackMisses;
    private static int callbackEvictions;
    private static int callbackErrors;
    private static LMQ_KEY expectedCallbackKey;

    private static void Assert(bool condition, string message = "Assertion failed.")
    {
        if (!condition)
            throw new InvalidOperationException(message);
    }
    private static void Equal(ReadOnlySpan<byte> actual, ReadOnlySpan<byte> expected) => Assert(actual.SequenceEqual(expected), "Byte sequences differ.");
    private static void Throws<T>(Action action) where T : Exception
    {
        try
        {
            action();
        }
        catch (T) { return; }
        throw new InvalidOperationException("Expected " + typeof(T).Name);
    }
    private static string Tcp()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        return "tcp://127.0.0.1:" + ((IPEndPoint)listener.LocalEndpoint).Port;
    }
    private static void Values()
    {
        Assert(new Status(1).ThrowIfFailed().HResult == 1);
        Throws<LwMQException>(() => new Status(unchecked((int)0x80070102)).ThrowIfFailed());
        Assert(new LwMQException(unchecked((int)0x80070102)).IsTimeout);
        Key key = Key.FromBytes(Enumerable.Range(0, 16).Select(i => (byte)i).ToArray());
        Equal(key.ToBytes(), Enumerable.Range(0, 16).Select(i => (byte)i).ToArray());
        Throws<ArgumentException>(() => Key.FromBytes([1, 2]));
        Assert(NativeHelpers.LmqInputSizeToBase64BufferSize(3) == 4);
        Assert(NativeHelpers.LmqBase64BufferSizeToMaxOutputSize(4) == 3);
        Throws<OverflowException>(() => NativeHelpers.LmqInputSizeToBase64BufferSize(nuint.MaxValue));
        LMQ_WIREHEADER wire = default;
        wire.DataFrame.Type = 2;
        wire.DataFrame.HasTimeStamp = 1;
        wire.DataFrame.DataSizeByteCount = 3;
        Assert(wire.DataFrame.Type == 2 && wire.DataFrame.HasTimeStamp == 1 && wire.DataFrame.DataSizeByteCount == 3);
    }
    private static void Surface()
    {
        using JsonDocument model = JsonDocument.Parse(File.ReadAllText(Path.Combine(AppContext.BaseDirectory, "api-surface.json")));
        JsonElement root = model.RootElement;
        Assembly assembly = typeof(NativeMethods).Assembly;
        foreach (JsonProperty item in root.GetProperty("structures").EnumerateObject())
        {
            if (item.Name.StartsWith("_OPAQUE_", StringComparison.Ordinal) || (item.Value.GetProperty("size").GetInt32() == 0 && item.Value.GetProperty("fields").GetArrayLength() == 0))
                continue;
            string name = item.Name.TrimStart('_');
            foreach (JsonProperty alias in root.GetProperty("aliases").EnumerateObject())
            {
                if (alias.Value.GetString() == item.Name && !alias.Name.StartsWith('_') && !alias.Name.StartsWith('P'))
                {
                    name = alias.Name;
                    break;
                }
            }
            Type type = assembly.GetType("LwMQ.Interop." + name, true)!;
            Assert(Marshal.SizeOf(type) == item.Value.GetProperty("size").GetInt32(), "Size: " + name);
            foreach (JsonProperty offset in item.Value.GetProperty("offsets").EnumerateObject())
            {
                bool zeroArray = item.Value.GetProperty("fields").EnumerateArray().Any(field => field[0].GetString() == offset.Name && System.Text.RegularExpressions.Regex.IsMatch(field[1].GetString()!, @";\s*0(?:usize)?\]$"));
                if (zeroArray)
                {
                    Assert(type.GetField(offset.Name) is null, "Zero-length array representation");
                    continue;
                }
                Assert(Marshal.OffsetOf(type, offset.Name) == offset.Value.GetInt32(), "Offset: " + name + "." + offset.Name);
            }
        }
        int count = 0;
        foreach (JsonElement function in root.GetProperty("functions").EnumerateArray())
        {
            string name = function.GetProperty("name").GetString()!;
            Assert(typeof(NativeMethods).GetMethod(name) is not null, "Declaration: " + name);
            string dll = Path.Combine(Environment.GetEnvironmentVariable("LWMQ_DLL_DIR")!, function.GetProperty("dll").GetString()! + ".dll");
            nint module = NativeLibrary.Load(dll, assembly, DllImportSearchPath.UseDllDirectoryForDependencies | DllImportSearchPath.SafeDirectories);
            // Retain native component modules for the process lifetime, as P/Invoke does.
            Assert(NativeLibrary.GetExport(module, name) != 0, "Export: " + name);
            count++;
        }
        Assert(count == 163);
        foreach (JsonElement constant in root.GetProperty("constants").EnumerateArray())
        {
            FieldInfo field = typeof(NativeConstants).GetField(constant.GetProperty("name").GetString()!)!;
            Assert(Convert.ToDecimal(field.GetRawConstantValue(), System.Globalization.CultureInfo.InvariantCulture) == constant.GetProperty("value").GetDecimal(), "Constant: " + field.Name);
        }
    }
    private static void IpcDirect()
    {
        string descriptor = "ipc+direct://cs-test-" + Guid.NewGuid().ToString("N");
        using var runtime = new MessagingRuntime();
        using var reader = new Channel(runtime, ChannelType.IpcDirectOneToOne);
        using var writer = new Channel(runtime, ChannelType.IpcDirectOneToOne);
        reader.AddIpcDirectTransport(descriptor, 8, Direction.Receive);
        writer.AddIpcDirectTransport(descriptor, 8, Direction.Send);
        IpcDirectSender sender = writer.AddIpcDirectSender();
        reader.Open(Role.Server);
        writer.Open(Role.Client, receive: false);
        sender.Write([], Wait, timestamp: 42);
        Frame frame = reader.ReadIpcDirect(Wait);
        Assert(frame.Data.Length == 0 && frame.Timestamp == 42);
        sender.Write("next"u8, Wait, timestamp: 43);
        Frame next = reader.Receive(Wait).Frames.Single();
        Equal(next.Data, "next"u8);
        Assert(next.Timestamp == 43 && frame.Data.Length == 0);
        Throws<LwMQException>(() => reader.ReadIpcDirect(TimeSpan.Zero));

        sender.Write("view"u8, Wait, timestamp: 44);
        reader.VisitIpcDirect((payload, timestamp) =>
        {
            Equal(payload, "view"u8);
            Assert(timestamp == 44);
            Throws<InvalidOperationException>(() => reader.Receive(TimeSpan.Zero));
            Throws<InvalidOperationException>(() => reader.ReadIpcDirect(TimeSpan.Zero));
            Throws<InvalidOperationException>(() => reader.Flush(TimeSpan.Zero));
        }, Wait);

        sender.Write([], Wait, timestamp: 45);
        Throws<ArithmeticException>(() => reader.VisitIpcDirect((payload, timestamp) =>
        {
            Assert(payload.IsEmpty && timestamp == 45);
            throw new ArithmeticException("Visitor failed.");
        }, Wait));

        sender.Write("owned"u8, Wait, timestamp: 46);
        Frame owned = reader.ReadIpcDirect(Wait);
        Equal(owned.Data, "owned"u8);
        Assert(owned.Timestamp == 46);
    }
    private static void Hashes()
    {
        byte[] data = "123456789"u8.ToArray();
        Assert(Hashing.Crc32(data) == 0xcbf43926);
        Assert(Hashing.Crc16(data) != Hashing.Crc16("other"u8));
        Assert(Hashing.Crc64(data) != Hashing.Crc64("other"u8));
        Assert(Hashing.Hash64(data) != Hashing.Hash64("other"u8));
        Assert(Hashing.Hash128(data).Length == 16);
        foreach (byte[] value in new[] { Array.Empty<byte>(), "1"u8.ToArray(), "12"u8.ToArray(), data, Enumerable.Range(0, 256).Select(i => (byte)i).ToArray() })
            Equal(Hashing.Base64Decode(Hashing.Base64Encode(value)), value);
        Assert(Hashing.HexEncode([0, 0xfa]).Equals("00FA", StringComparison.OrdinalIgnoreCase));
        Assert(Hashing.KeyFromText("key") == Hashing.KeyFromText("key"));
        Assert(Hashing.KeyFromData(data) == Hashing.KeyFromData(data));
        Assert(Hashing.RandomEntropy().Length == 16);
    }
    private static void Authentication()
    {
        Key key = Hashing.RandomKey();
        using var protectedKey = new ProtectedKey(key);
        Assert(protectedKey.Unprotect() == key);
        using var a = new HmacContext(key);
        using var b = new HmacContext(protectedKey);
        byte[] tag = a.Compute("authenticated"u8);
        Equal(tag, b.Compute("authenticated"u8));
        b.Verify("authenticated"u8, tag);
        Throws<LwMQException>(() => b.Verify("tampered"u8, tag));
        protectedKey.Dispose();
        Throws<ObjectDisposedException>(() => protectedKey.Unprotect());
        a.Dispose();
        Throws<ObjectDisposedException>(() => a.Compute("closed"u8));
    }
    private static void Caches()
    {
        foreach (ushort segments in new ushort[] { 0, 4 })
        {
            using var cache = new Cache(new CacheOptions { Entries = 128, Encrypted = true, Metrics = true }, segments);
            Key key = Hashing.RandomKey(), entropy = Key.FromBytes(Hashing.RandomEntropy());
            cache.Insert(key, "cache value"u8, entropy);
            Equal(cache.Get(key, entropy), "cache value"u8);
            Assert(cache.ValueSize(key) == 11);
            if (segments == 0)
                cache.Metrics();
            else
                cache.SegmentedMetrics();
            cache.Remove(key);
            Throws<LwMQException>(() => cache.Get(key));
            cache.Clear();
            cache.Dispose();
            Throws<ObjectDisposedException>(() => cache.Get(key));
        }
    }
    private static void ConcurrentCache()
    {
        using var cache = new Cache(new CacheOptions { Entries = 128 });
        Parallel.For(0, 64, index => { Key key = Hashing.RandomKey(); byte[] value = BitConverter.GetBytes(index); cache.Insert(key, value); Equal(cache.Get(key), value); });
    }
    private static void CompressionTests()
    {
        byte[] data = Enumerable.Repeat((byte)0x37, 8192).ToArray();
        foreach (Compression algorithm in new[] { Compression.Lz4, Compression.Deflate })
        {
            using var blob = new CompressedData(data, algorithm);
            Equal(blob.Decompress(), data);
            Assert(blob.OriginalSize == data.Length && blob.ToBytes().Length == blob.Size);
            using var workspace = new CompressionWorkspace(algorithm);
            byte[] encoded = workspace.Compress(data, data.Length * 2 + 4096);
            Equal(CompressionWorkspace.Decompress(encoded, algorithm, data.Length), data);
        }
    }
    private static void StoreTests()
    {
        string folder = Path.Combine(Path.GetTempPath(), "lwmq-csharp-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        try
        {
            string path = Path.Combine(folder, "unicode-\u03bb.kv");
            Key key = Hashing.RandomKey();
            using (var store = new Store(path))
            {
                store.Insert(key, "persistent"u8, Compression.Lz4);
                Equal(store.Get(key), "persistent"u8);
            }
            using (var store = new Store(path, readOnly: true))
            {
                Assert(store.ValueSize(key) == 10);
                Equal(store.Get(key), "persistent"u8);
            }
        }
        finally { Directory.Delete(folder, true); }
    }
    private static void FileTests()
    {
        string folder = Path.Combine(Path.GetTempPath(), "lwmq-csharp-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        try
        {
            string path = Path.Combine(folder, "unicode-\u03bb.bin");
            File.WriteAllBytes(path, "file contents"u8.ToArray());
            byte[] expected = SHA256.HashData("file contents"u8);
            Assert(Files.Size(path) == 13);
            Equal(Files.HashFile(path).Digest, expected);
            using var provider = new CryptoProvider();
            Equal(provider.HashFile(path).Digest, expected);
            Equal(Files.HashFile(path, provider).Digest, expected);
            Equal(provider.HashFile(path).Digest, expected);
            Assert(CryptAcquireContextW(out nuint borrowed, 0, 0, 24, 0xf0000000) != 0);
            try
            {
                Equal(Files.HashFile(path, borrowed).Digest, expected);
                Equal(Files.HashFile(path, borrowed).Digest, expected);
            }
            finally { Assert(CryptReleaseContext(borrowed, 0) != 0); }
            Assert(Files.Cleanup(folder, "*.bin").FilesRemoved == 1);
            Assert(!File.Exists(path));
        }
        finally { Directory.Delete(folder, true); }
    }
    [LibraryImport("advapi32.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial int CryptAcquireContextW(out nuint provider, nint container, nint providerName, uint type, uint flags);
    [LibraryImport("advapi32.dll")]
    [DefaultDllImportSearchPaths(DllImportSearchPath.System32)]
    private static partial int CryptReleaseContext(nuint provider, uint flags);
    private static void MixedProtocolRelay()
    {
        string folder = Path.Combine(Path.GetTempPath(), "lwmq-relay-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        try
        {
            using var runtime = new MessagingRuntime();
            using var relay = new Channel(runtime, ChannelType.ManyToMany);
            var peers = new List<Channel>();
            var senders = new List<Sender>();
            try
            {
                string[] uris = [Tcp(), "npipe://csharp-" + Guid.NewGuid().ToString("N"), "unix://" + Path.Combine(folder, "peer.sock")];
                foreach (string uri in uris)
                {
                    relay.AddTransport(uri);
                    var peer = new Channel(runtime);
                    peers.Add(peer);
                    peer.AddTransport(uri);
                    senders.Add(peer.AddSender());
                }
                Sender local = relay.AddSender();
                relay.Open(Role.Server, receive: false);
                foreach (Channel peer in peers)
                    peer.Open(Role.Client);
                using (var message = new Message(runtime))
                {
                    message.Append("from ingress"u8);
                    senders[0].Post(message);
                }
                Equal(peers[1].Receive(Wait).Frames[0].Data, "from ingress"u8);
                Equal(peers[2].Receive(Wait).Frames[0].Data, "from ingress"u8);
                try
                {
                    peers[0].Receive(TimeSpan.Zero);
                    throw new InvalidOperationException("Ingress was reflected.");
                }
                catch (LwMQException error) { Assert(error.IsTimeout); }
                using (var message = new Message(runtime))
                {
                    message.Append("local broadcast"u8);
                    local.Post(message);
                }
                foreach (Channel peer in peers)
                    Equal(peer.Receive(Wait).Frames[0].Data, "local broadcast"u8);
            }
            finally { foreach (Channel peer in peers.AsEnumerable().Reverse()) peer.Dispose(); }
        }
        finally { Directory.Delete(folder, true); }
    }
    private static void TimingTests()
    {
        ulong then = Timing.TickCountNs(), now = Timing.TickCountNs();
        Assert(now >= then);
        Timing.ElapsedNs(then, now);
        Timing.ElapsedNsSince(then);
        Assert(Timing.ElapsedFileTime(10_000_000, 30_000_000) == 20_000_000);
    }
    private static void RoundTrip(string uri, TransportOptions options)
    {
        using var runtime = new MessagingRuntime();
        using var a = new Channel(runtime);
        using var b = new Channel(runtime);
        a.AddTransport(uri, options);
        b.AddTransport(uri, options);
        Sender queue = b.AddSender(), reply = a.AddSender();
        using var message = new Message(runtime);
        message.Append("header"u8, 42);
        message.Append(new byte[2048]);
        Throws<InvalidOperationException>(() => queue.Post(message));
        Assert(message.Frames.Count == 2);
        a.Open(Role.Server);
        b.Open(Role.Client);
        queue.Post(message);
        Throws<ObjectDisposedException>(() => message.Append("transferred"u8));
        b.Flush(Wait);
        ReceivedMessage received = a.Receive(Wait);
        Assert(received.Frames.Count == 2 && received.Frames[0].Timestamp == 42);
        Equal(received.Frames[0].Data, "header"u8);
        using Message response = received.ToMessage(runtime);
        reply.Post(response);
        Equal(b.Receive(Wait).Frames[0].Data, "header"u8);
        try
        {
            a.Receive(TimeSpan.Zero);
            throw new InvalidOperationException("Expected timeout.");
        }
        catch (LwMQException error) { Assert(error.IsTimeout); }
        Assert(b.FailureStatus().SendFailure == 0);
        b.Statistics();
    }
    private static void RuntimeLifetime()
    {
        var runtime = new MessagingRuntime();
        using var message = new Message(runtime);
        using var channel = new Channel(runtime);
        runtime.Dispose();
        message.Append("retained"u8);
        Throws<ObjectDisposedException>(() => { using var rejected = new Message(runtime); });
    }
    private static void RawBuffers()
    {
        using var runtime = new MessagingRuntime();
        using var a = new Channel(runtime, ChannelType.RawOneToOne);
        using var b = new Channel(runtime, ChannelType.RawOneToOne);
        string uri = Tcp();
        var options = new TransportOptions { BufferSize = 4096, SendBuffers = 2, ReceiveBuffers = 2 };
        Transport server = a.AddTransport(uri, options), client = b.AddTransport(uri, options);
        a.Open(Role.Server, receive: false);
        b.Open(Role.Client, receive: false);
        for (int i = 0; i < 8; i++)
            client.GetBuffer(Wait).Dispose();
        using (RawBuffer output = client.GetBuffer(Wait))
        {
            Throws<InvalidOperationException>(() => b.Dispose());
            output.Write("ping"u8);
            Throws<ArgumentOutOfRangeException>(() => output.Send(5));
            output.Send();
        }
        using (RawBuffer received = server.ReceiveBuffer(Wait))
        using (RawBuffer output = server.GetBuffer(Wait))
        {
            Equal(received.Read(), "ping"u8);
            output.Write("pong"u8);
            output.Send(erase: true);
        }
        using RawBuffer reply = client.ReceiveBuffer(Wait);
        Equal(reply.Read(), "pong"u8);
    }
    private static void Multiproducer()
    {
        using var runtime = new MessagingRuntime();
        using var a = new Channel(runtime);
        using var b = new Channel(runtime);
        string uri = "inproc://csharp-" + Guid.NewGuid().ToString("N");
        a.AddTransport(uri, TransportOptions.InProcess(Direction.Receive));
        b.AddTransport(uri, TransportOptions.InProcess(Direction.Send));
        Sender sender = b.AddSender();
        a.Open(Role.Server);
        b.Open(Role.Client, receive: false);
        Task producer = Task.Run(() => Parallel.For(0, 128, index => { using var message = new Message(runtime); message.Append(BitConverter.GetBytes(index)); sender.Post(message); }));
        var seen = new HashSet<int>();
        for (int i = 0; i < 128; i++)
            seen.Add(BitConverter.ToInt32(a.Receive(Wait).Frames[0].Data));
        Assert(producer.Wait(Wait));
        producer.GetAwaiter().GetResult();
        Assert(seen.Count == 128);
    }
    [UnmanagedCallersOnly(CallConvs = new[] { typeof(CallConvStdcall) })]
    private static int CacheCallback(nint cache, nint cookie, LMQ_KEY key, nuint size, nint context, nint miss, int eviction, int* error, ushort* flags, float* ttl)
    {
        // No managed exception may cross an unmanaged callback boundary.
        try
        {
            Equal(new ReadOnlySpan<byte>(&key, 16), new ReadOnlySpan<byte>(Unsafe.AsPointer(ref expectedCallbackKey), 16));
            if (eviction != 0)
            {
                callbackEvictions++;
                return 0;
            }
            callbackMisses++;
            ReadOnlySpan<byte> value = "fill"u8;
            fixed (byte* p = value)
                return NativeMethods.LmqAddCacheEntryFromCallback(cache, cookie, (nint)p, 4, null, 0, 0);
        }
        catch { callbackErrors++; return unchecked((int)0x8000ffff); }
    }
    private static void CallbackAbi()
    {
        // Heap storage is aligned explicitly; managed structs only guarantee layout.
        byte[] backing = new byte[48];
        fixed (byte* start = backing)
        {
            LMQ_KEY* key = (LMQ_KEY*)(((nuint)start + 15) & ~(nuint)15);
            CheckNative(NativeMethods.LmqMakeRfc4122Key(key));
            expectedCallbackKey = *key;
            LMQ_CACHEPARAMETERS parameters = new()
            {
                ParametersSize = (uint)sizeof(LMQ_CACHEPARAMETERS),
                CacheType = 2,
                CacheFlags = 0x300,
                MaxCacheEntries = 8,
                ExpectedAvgCompressedSizeFactor = 1,
                Callback = &CacheCallback
            };
            nint cache;
            CheckNative(NativeMethods.LmqCreateCache(&parameters, &cache));
            try
            {
                byte* output = stackalloc byte[4];
                nuint size = 4;
                CheckNative(NativeMethods.LmqRetrieveCacheEntry(cache, key, (nint)output, &size, null, 0));
                Equal(new ReadOnlySpan<byte>(output, 4), "fill"u8);
            }
            finally { CheckNative(NativeMethods.LmqDestroyCache(&cache)); }
        }
        Assert(callbackMisses == 1 && callbackEvictions == 1 && callbackErrors == 0);
    }
    private static void CheckNative(int result) => new Status(result).ThrowIfFailed();
    private static int Main()
    {
        Console.WriteLine("\nLwMQ C# projection tests\n");
        if (string.IsNullOrEmpty(Environment.GetEnvironmentVariable("LWMQ_DLL_DIR")))
        {
            Console.Error.WriteLine("Set LWMQ_DLL_DIR to the separately licensed native runtime DLL directory.");
            return 2;
        }
        (string Name, Action Run)[] tests = [("values", Values), ("all layouts/constants/exports", Surface), ("hashes/encodings", Hashes), ("authentication", Authentication), ("caches", Caches), ("concurrent cache", ConcurrentCache), ("compression", CompressionTests), ("persistent store", StoreTests), ("files/provider/cleanup", FileTests), ("timing", TimingTests), ("inproc messages", () => RoundTrip("inproc://csharp-" + Guid.NewGuid().ToString("N"), TransportOptions.InProcess())), ("TCP messages", () => RoundTrip(Tcp(), new())), ("runtime lifetime", RuntimeLifetime), ("raw buffers", RawBuffers), ("multiproducer", Multiproducer), ("IPC Direct", IpcDirect), ("by-value callback ABI", CallbackAbi), ("mixed-protocol n:m", MixedProtocolRelay), ("locator routes", LocatorRoutes)];
        int failed = 0;
        foreach (var test in tests)
        {
            try
            {
                test.Run();
                Console.WriteLine("PASS " + test.Name);
            }
            catch (Exception error) { failed++; Console.Error.WriteLine("FAIL " + test.Name + ": " + error); }
        }
        Console.WriteLine($"\n{tests.Length - failed} passed; {failed} failed.");
        return failed == 0 ? 0 : 1;
    }
}
