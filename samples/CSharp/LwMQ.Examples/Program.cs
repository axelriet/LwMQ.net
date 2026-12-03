// SPDX-License-Identifier: MIT
using System.Net;
using System.Net.Sockets;
using System.Text;
using LwMQ;

internal static class Program
{
    private static readonly TimeSpan Wait = TimeSpan.FromSeconds(10);
    private const string Schemes = "inproc, ipc, alpc, npipe, unix, tcp, tcp+rio, tls, tls+rio, ws, wss, udp, udp+rio, mudp, mudp+rio, pgm, xdp, hvsocket, rdma, quic, lldp";
    private static string Tcp()
    {
        using var listener = new TcpListener(IPAddress.Loopback, 0);
        listener.Start();
        return "tcp://127.0.0.1:" + ((IPEndPoint)listener.LocalEndpoint).Port;
    }
    private static void Messages()
    {
        using var runtime = new MessagingRuntime();
        using var a = new Channel(runtime);
        using var b = new Channel(runtime);
        string uri = "inproc://csharp-example-" + Environment.ProcessId;
        a.AddTransport(uri, TransportOptions.InProcess(Direction.Receive));
        b.AddTransport(uri, TransportOptions.InProcess(Direction.Send));
        Sender sender = b.AddSender();
        a.Open(Role.Server);
        b.Open(Role.Client, receive: false);
        using var message = new Message(runtime);
        message.Append("image-viewer"u8, 42);
        message.Append("show image 42"u8);
        sender.Post(message);
        b.Flush(Wait);
        foreach (Frame frame in a.Receive(Wait).Frames)
            Console.WriteLine(Encoding.UTF8.GetString(frame.Data) + " " + frame.Timestamp);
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
        client.GetBuffer(Wait).Dispose(); // Return an unused buffer through the matching API.
        using RawBuffer output = client.GetBuffer(Wait);
        output.Write("raw frame"u8);
        output.Send();
        using RawBuffer received = server.ReceiveBuffer(Wait);
        Console.WriteLine(Encoding.UTF8.GetString(received.Read()));
    }
    private static void Caching()
    {
        Key key = Hashing.RandomKey();
        foreach (ushort segments in new ushort[] { 0, 4 })
        {
            using var cache = new Cache(new CacheOptions { Entries = 128, Metrics = true }, segments);
            cache.Insert(key, "cached pixels"u8);
            Console.WriteLine(Encoding.UTF8.GetString(cache.Get(key)));
            cache.Remove(key);
        }
    }
    private static void Hashes()
    {
        Key key = Hashing.RandomKey();
        Console.WriteLine("Key: " + key);
        Console.WriteLine("Hash: " + Hashing.HexEncode(Hashing.Hash128("image-viewer command"u8)));
        using var protectedKey = new ProtectedKey(key);
        using var context = new HmacContext(protectedKey);
        byte[] tag = context.Compute("authenticated command"u8);
        context.Verify("authenticated command"u8, tag);
        Console.WriteLine("Authentication verified.");
    }
    private static void Compress()
    {
        byte[] data = Encoding.UTF8.GetBytes(string.Concat(Enumerable.Repeat("image metadata ", 1024)));
        using var blob = new CompressedData(data);
        if (!blob.Decompress().AsSpan().SequenceEqual(data))
            throw new InvalidOperationException("Decompression differs.");
        Console.WriteLine($"Blob bytes: {blob.Size}; original bytes: {blob.OriginalSize}");
        using var workspace = new CompressionWorkspace(Compression.Deflate);
        byte[] encoded = workspace.Compress(data, data.Length * 2 + 4096);
        if (!CompressionWorkspace.Decompress(encoded, Compression.Deflate, data.Length).AsSpan().SequenceEqual(data))
            throw new InvalidOperationException("Workspace decompression differs.");
    }
    private static void WithFolder(Action<string> action)
    {
        string folder = Path.Combine(Path.GetTempPath(), "lwmq-example-" + Guid.NewGuid().ToString("N"));
        Directory.CreateDirectory(folder);
        try
        {
            action(folder);
        }
        finally { Directory.Delete(folder, true); }
    }
    private static void Storage() => WithFolder(folder =>
    {
        string path = Path.Combine(folder, "state.kv");
        Key key = Hashing.RandomKey();
        using (var store = new Store(path))
            store.Insert(key, "viewer state"u8, Compression.Lz4);
        using var reader = new Store(path, readOnly: true);
        Console.WriteLine(Encoding.UTF8.GetString(reader.Get(key)));
    });
    private static void FileHash() => WithFolder(folder =>
    {
        string path = Path.Combine(folder, "frame.bin");
        File.WriteAllBytes(path, "example frame"u8.ToArray());
        using var provider = new CryptoProvider();
        FileDigest digest = provider.HashFile(path);
        Console.WriteLine($"File bytes: {digest.Size}; SHA-256: {Convert.ToHexString(digest.Digest)}");
        // Files.HashFile(path, existingHcryptprov) borrows a compatible caller-owned provider.
        provider.HashFile(path); // The owned provider can be reused for more files.
    });
    private static void Peer(string role, string uri, string mode)
    {
        if (role is not ("server" or "client") || mode is not ("messages" or "raw"))
            throw new ArgumentException("Use server|client and messages|raw.");
        bool server = role == "server", raw = mode == "raw";
        using var runtime = new MessagingRuntime();
        using var channel = new Channel(runtime, raw ? ChannelType.RawOneToOne : ChannelType.OneToOne);
        TransportOptions options = uri.StartsWith("inproc:", StringComparison.Ordinal) ? TransportOptions.InProcess() : new()
        {
            BufferSize = 4096,
            SendBuffers = 8,
            ReceiveBuffers = 8
        };
        Transport transport = channel.AddTransport(uri, options);
        Sender? queue = raw ? null : channel.AddSender();
        channel.Open(server ? Role.Server : Role.Client, receive: !raw);
        Console.WriteLine("READY");
        for (int index = 0; index < 16; index++)
        {
            byte[] payload = new byte[1028];
            System.Buffers.Binary.BinaryPrimitives.WriteInt32LittleEndian(payload, index);
            for (int i = 4; i < payload.Length; i++)
                payload[i] = unchecked((byte)(i - 4));
            if (!server)
            {
                if (raw)
                {
                    using RawBuffer output = transport.GetBuffer(Wait);
                    output.Write(payload);
                    output.Send();
                }
                else
                {
                    using var message = new Message(runtime);
                    message.Append(payload, 42);
                    message.Append("frame two"u8);
                    queue!.Post(message);
                }
            }
            byte[] value;
            ReceivedMessage? received = null;
            if (raw)
            {
                using RawBuffer input = transport.ReceiveBuffer(Wait);
                value = input.Read();
            }
            else
            {
                received = channel.Receive(Wait);
                if (received.Frames.Count != 2 || received.Frames[0].Timestamp != 42 || !received.Frames[1].Data.AsSpan().SequenceEqual("frame two"u8))
                    throw new InvalidOperationException("The peer returned different message metadata.");
                value = received.Frames[0].Data;
            }
            if (!value.AsSpan().SequenceEqual(payload))
                throw new InvalidOperationException("The peer returned different payload bytes.");
            if (server)
            {
                if (raw)
                {
                    using RawBuffer output = transport.GetBuffer(Wait);
                    output.Write(value);
                    output.Send();
                }
                else
                {
                    using Message message = received!.ToMessage(runtime);
                    queue!.Post(message);
                }
            }
        }
        channel.Flush(Wait);
        Console.WriteLine("PASS 16 exchanges");
    }
    private static int Main(string[] args)
    {
        Console.WriteLine("\nLwMQ C# examples\n");
        try
        {
            if (args.Length == 3 && args[0] == "ipc_direct")
            {
                IpcDirectExample.Run(args[1], args[2]);
                return 0;
            }
            if (args is ["ipc_direct_pair", "-one"] or ["ipc_direct_pair", "-eight"])
            {
                IpcDirectExample.RunPair(args[1] == "-eight");
                return 0;
            }
            if (args.Length == 4 && args[0] == "peer")
            {
                Peer(args[1], args[2], args[3]);
                return 0;
            }
            if (args.Length == 1)
            {
                switch (args[0])
                {
                    case "messages":
                        Messages();
                        return 0;
                    case "raw_buffers":
                        RawBuffers();
                        return 0;
                    case "cache":
                        Caching();
                        return 0;
                    case "hashing":
                        Hashes();
                        return 0;
                    case "compression":
                        Compress();
                        return 0;
                    case "storage":
                        Storage();
                        return 0;
                    case "files":
                        FileHash();
                        return 0;
                    case "timing":
                        ulong then = Timing.TickCountNs();
                        Console.WriteLine("Elapsed ns: " + Timing.ElapsedNsSince(then));
                        return 0;
                }
            }
            Console.WriteLine("Usage: LwMQ.Examples messages|raw_buffers|cache|hashing|compression|storage|files|timing");
            Console.WriteLine("       LwMQ.Examples peer server|client scheme://uri messages|raw");
            Console.WriteLine("       LwMQ.Examples ipc_direct -send|-receive|-send-many|-receive-many endpoint");
            Console.WriteLine("       LwMQ.Examples ipc_direct_pair -one|-eight");
            Console.WriteLine("Schemes: " + Schemes);
            Console.WriteLine("Peers need compatible protocols, matching buffers, and transport prerequisites. Inproc is limited to messages within one process.");
            return 2;
        }
        catch (Exception error) { Console.Error.WriteLine(error.Message); return 1; }
    }
}
