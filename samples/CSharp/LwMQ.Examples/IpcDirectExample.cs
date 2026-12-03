// SPDX-License-Identifier: MIT
using System.Buffers.Binary;
using System.Diagnostics;
using LwMQ;

internal static class IpcDirectExample
{
    private const int MessagesPerProducer = 128;
    private static readonly TimeSpan Wait = TimeSpan.FromSeconds(15);

    internal static void Run(string mode, string endpoint)
    {
        (bool send, int producers) = mode switch
        {
            "-send" => (true, 1),
            "-send-many" => (true, 8),
            "-receive" => (false, 1),
            "-receive-many" => (false, 8),
            _ => throw new ArgumentException("Expected -send, -receive, -send-many, or -receive-many.", nameof(mode))
        };
        using var runtime = new MessagingRuntime();
        using var channel = new Channel(runtime, ChannelType.IpcDirectOneToOne);
        channel.AddIpcDirectTransport("ipc+direct://" + endpoint, 8);
        var senders = new IpcDirectSender[send ? producers : 1];
        for (int producer = 0; producer < senders.Length; producer++)
            senders[producer] = channel.AddIpcDirectSender();
        channel.Open(send ? Role.Client : Role.Server);

        int total = producers * MessagesPerProducer;
        if (send)
        {
            if (producers == 1)
                Produce(senders[0], 0);
            else
                ProduceConcurrently(senders);
            channel.VisitIpcDirect((reply, _) =>
            {
                if (reply.Length != sizeof(uint) || BinaryPrimitives.ReadUInt32LittleEndian(reply) != total)
                    throw new InvalidOperationException("The peer did not acknowledge the expected message count.");
            }, Wait);
            Console.WriteLine($"Acknowledged {total} messages from {producers} producer thread(s).");
        }
        else
        {
            var next = new uint[producers];
            IpcDirectVisitor validate = (data, _) =>
            {
                if (data.Length != 8)
                    throw new InvalidOperationException("Unexpected payload length.");
                uint producer = BinaryPrimitives.ReadUInt32LittleEndian(data);
                uint sequence = BinaryPrimitives.ReadUInt32LittleEndian(data[4..]);
                if (producer >= next.Length || next[producer] >= MessagesPerProducer || sequence != next[producer])
                    throw new InvalidOperationException("Unexpected producer or sequence.");
                next[producer]++;
            };
            for (int i = 0; i < total; i++)
                channel.VisitIpcDirect(validate, Wait);
            Span<byte> reply = stackalloc byte[sizeof(uint)];
            BinaryPrimitives.WriteUInt32LittleEndian(reply, (uint)total);
            senders[0].Write(reply, Wait);
            Console.WriteLine($"Validated {total} messages from {producers} producer thread(s).");
        }
    }

    internal static void RunPair(bool many)
    {
        string endpoint = $"lwmq-csharp-direct-{Guid.NewGuid():N}";
        var start = new ProcessStartInfo(Path.Combine(AppContext.BaseDirectory, "LwMQ.Examples.exe"))
        {
            UseShellExecute = false
        };
        start.ArgumentList.Add("ipc_direct");
        start.ArgumentList.Add(many ? "-receive-many" : "-receive");
        start.ArgumentList.Add(endpoint);
        using Process peer = Process.Start(start) ??
            throw new InvalidOperationException("Could not start the IPC Direct receiver.");
        try
        {
            Run(many ? "-send-many" : "-send", endpoint);

            if (!peer.WaitForExit((int)Wait.TotalMilliseconds))
                throw new TimeoutException("The IPC Direct receiver did not exit.");
            if (peer.ExitCode != 0)
                throw new InvalidOperationException($"The IPC Direct receiver exited with code {peer.ExitCode}.");
        }
        finally
        {
            if (!peer.HasExited)
            {
                peer.Kill();
                peer.WaitForExit();
            }
        }
    }

    private static void Produce(IpcDirectSender sender, uint producer)
    {
        Span<byte> payload = stackalloc byte[8];
        BinaryPrimitives.WriteUInt32LittleEndian(payload, producer);
        for (uint sequence = 0; sequence < MessagesPerProducer; sequence++)
        {
            BinaryPrimitives.WriteUInt32LittleEndian(payload[4..], sequence);
            sender.Write(payload, Wait);
        }
    }

    private static void ProduceConcurrently(IpcDirectSender[] senders)
    {
        using var start = new ManualResetEventSlim();
        var errors = new Exception?[senders.Length];
        Thread[] threads = senders.Select((sender, producer) => new Thread(() =>
        {
            try
            {
                start.Wait();
                Produce(sender, (uint)producer);
            }
            catch (Exception error) { errors[producer] = error; }
        })).ToArray();
        int started = 0;
        try
        {
            for (; started < threads.Length; started++)
                threads[started].Start();
        }
        finally
        {
            start.Set();
            for (int i = 0; i < started; i++)
                threads[i].Join();
        }

        Exception[] failures = errors.OfType<Exception>().ToArray();
        if (failures.Length != 0)
            throw new AggregateException("An IPC Direct producer failed.", failures);
    }
}
