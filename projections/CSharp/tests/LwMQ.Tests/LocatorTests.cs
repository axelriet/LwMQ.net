// SPDX-License-Identifier: MIT
using System.Buffers.Binary;
using LwMQ;

internal static unsafe partial class Program
{
    private static Guid TestGuid(byte seed)
    {
        byte[] bytes = new byte[16];
        Array.Fill(bytes, seed);
        bytes[0] = (byte)(bytes[0] + 1);
        return new Guid(bytes);
    }
    private static void PutHop(List<byte> wire, Guid node, Guid link, ulong generation, uint flags, uint payload)
    {
        byte[] hop = new byte[72];
        node.TryWriteBytes(hop.AsSpan(0, 16));
        TestGuid(0x70).TryWriteBytes(hop.AsSpan(16, 16));
        link.TryWriteBytes(hop.AsSpan(32, 16));
        BinaryPrimitives.WriteUInt64LittleEndian(hop.AsSpan(48), 1);
        BinaryPrimitives.WriteUInt64LittleEndian(hop.AsSpan(56), generation);
        BinaryPrimitives.WriteUInt32LittleEndian(hop.AsSpan(64), flags);
        BinaryPrimitives.WriteUInt32LittleEndian(hop.AsSpan(68), payload);
        wire.AddRange(hop);
    }
    private static byte[] RouteWire(bool withReply)
    {
        Guid a = TestGuid(0x10), b = TestGuid(0x11);
        uint replyHops = withReply ? 2u : 0u;
        uint size = 152 + 72 * (2 + replyHops);
        var wire = new List<byte>();
        void U32(uint value) { byte[] bytes = new byte[4]; BinaryPrimitives.WriteUInt32LittleEndian(bytes, value); wire.AddRange(bytes); }
        void Id(Guid value) { byte[] bytes = new byte[16]; value.TryWriteBytes(bytes); wire.AddRange(bytes); }
        U32(0x52716d4c); U32(1); U32(size); U32(0);
        foreach (Guid id in new[] { TestGuid(0x20), TestGuid(0x21), TestGuid(0x22), a, b })
            Id(id);
        Id(withReply ? TestGuid(0x23) : Guid.Empty);
        Id(withReply ? TestGuid(0x24) : Guid.Empty);
        U32(withReply ? 1u : 0u); U32(1024); U32(withReply ? 512u : 0u); U32(2); U32(replyHops); U32(0);
        uint send = (uint)(LinkAttributes.Send | LinkAttributes.Reliable);
        PutHop(wire, a, TestGuid(0x30), 1, send, 4096);
        PutHop(wire, b, Guid.Empty, 0, 0, 0);
        if (withReply)
        {
            PutHop(wire, b, TestGuid(0x31), 1, send, 4096);
            PutHop(wire, a, Guid.Empty, 0, 0, 0);
        }
        Assert(wire.Count == size);
        return [.. wire];
    }
    private static string RouteMoniker(byte[] wire) => "lmqroute:1:" + Convert.ToBase64String(wire);
    private static void LocatorRoutes()
    {
        using var runtime = new MessagingRuntime();
        const int NoMoreItems = unchecked((int)0x80070103), NotFound = unchecked((int)0x80070490);
        using (Route route = Route.ParseMoniker(runtime, RouteMoniker(RouteWire(true))))
        {
            RouteInfo info = route.Info();
            Assert(info.ServiceId == TestGuid(0x21) && info.SourceNodeId == TestGuid(0x10) && info.DestinationNodeId == TestGuid(0x11));
            Assert(info.ForwardHopCount == 2 && info.ReplyHopCount == 2 && info.MaximumPayloadBytes == 1024 && info.ReplyMaximumPayloadBytes == 512);
            Assert(route.Hop(0).NodeId == TestGuid(0x10) && route.Hop(0, true).NodeId == TestGuid(0x11));
            Assert(Assert2<LwMQException>(() => route.Hop(2)).HResult == NoMoreItems);
            string text = route.Moniker();
            Assert(text.StartsWith("lmqroute:1:", StringComparison.Ordinal));
            using (Route again = Route.ParseMoniker(runtime, text))
                Assert(again.Info() == info);
            byte[] buffer = [.. route.WriteEnvelope(false, TestGuid(0x40), TestGuid(0x41)), .. "payload"u8.ToArray()];
            MessageRoute parsed = Route.ParseEnvelope(runtime, buffer);
            using (parsed.Route)
            {
                Assert(!parsed.ReplyPath && parsed.MessageId == TestGuid(0x40) && parsed.CorrelationId == TestGuid(0x41));
                Equal(buffer.AsSpan(parsed.PayloadOffset), "payload"u8);
                Assert(parsed.Route.Info() == info);
            }
            using (Route.ParseEnvelope(runtime, route.WriteEnvelope(true, null, TestGuid(0x40))).Route) { }
            Throws<LwMQException>(() => Route.ParseEnvelope(runtime, buffer.AsSpan(0, 8)));
            using Message message = route.CreateMessage(runtime, true, TestGuid(0x42), 1);
            message.Append("body"u8);
            Assert(message.Frames.Count == 2);
            MessageRoute routed = Route.FromMessage(runtime, message);
            using (routed.Route)
                Assert(routed.ReplyPath && routed.CorrelationId == TestGuid(0x42) && routed.Route.Info() == info);
        }
        using (Route route = Route.ParseMoniker(runtime, RouteMoniker(RouteWire(false))))
        {
            NextHop first = route.NextHop(TestGuid(0x10));
            Assert(!first.IsDestination && first.NextNodeId == TestGuid(0x11) && first.Hop.MaximumPayloadBytes == 4096);
            NextHop last = route.NextHop(TestGuid(0x11));
            Assert(last.IsDestination && last.NextNodeId == Guid.Empty);
            Assert(Assert2<LwMQException>(() => route.NextHop(TestGuid(0x55))).HResult == NotFound);
            Assert(Assert2<LwMQException>(() => route.WriteEnvelope(true)).HResult == NotFound);
        }
        byte[] corrupt = RouteWire(false);
        corrupt[0] ^= 0xff;
        Throws<LwMQException>(() => Route.ParseMoniker(runtime, RouteMoniker(corrupt)));
        Throws<LwMQException>(() => Route.ParseMoniker(runtime, "not a moniker"));
        Route closed = Route.ParseMoniker(runtime, RouteMoniker(RouteWire(false)));
        closed.Close();
        Throws<ObjectDisposedException>(() => closed.Info());
        Throws<ArgumentException>(() => { using var bad = new Locator(runtime, null, null, null, new byte[] { 2, 1, 0, 0, 0, 0, 0, 5, 18, 0, 0, 0 }); });
        Throws<LwMQException>(() => { using var missing = new Locator(runtime, "LwMQ.CSharp.Missing." + Environment.ProcessId, TimeSpan.FromMilliseconds(500)); });
    }
    private static T Assert2<T>(Action action) where T : Exception
    {
        try
        {
            action();
        }
        catch (T error) { return error; }
        throw new InvalidOperationException("Expected " + typeof(T).Name);
    }
}
