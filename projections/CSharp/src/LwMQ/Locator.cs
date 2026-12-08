// SPDX-License-Identifier: MIT
using System.Runtime.CompilerServices;
using System.Runtime.InteropServices;
using LwMQ.Interop;

namespace LwMQ;

/// <summary>Bits of the service state mask (<c>LMQ_LOCATOR_STATE_*</c>).</summary>
[Flags]
public enum ServiceState : uint
{
    /// <summary>Select no state, or the ready state where a mask is optional.</summary>
    None = 0,
    /// <summary>The instance accepts new work.</summary>
    Ready = NativeConstants.LMQ_LOCATOR_STATE_READY,
    /// <summary>The instance completes its work and accepts no more.</summary>
    Draining = NativeConstants.LMQ_LOCATOR_STATE_DRAINING,
    /// <summary>The instance is stopped.</summary>
    Stopped = NativeConstants.LMQ_LOCATOR_STATE_STOPPED,
    /// <summary>Select every state.</summary>
    All = NativeConstants.LMQ_LOCATOR_STATE_ALL
}

/// <summary>Bits of the link flags (<c>LMQ_LOCATOR_LINK_*</c>).</summary>
[Flags]
public enum LinkAttributes : uint
{
    /// <summary>No flag.</summary>
    None = 0,
    /// <summary>A forward edge.</summary>
    Send = NativeConstants.LMQ_LOCATOR_LINK_SEND,
    /// <summary>A reverse edge.</summary>
    Receive = NativeConstants.LMQ_LOCATOR_LINK_RECEIVE,
    /// <summary>The link delivers reliably.</summary>
    Reliable = NativeConstants.LMQ_LOCATOR_LINK_RELIABLE,
    /// <summary>The link is authenticated.</summary>
    Authenticated = NativeConstants.LMQ_LOCATOR_LINK_AUTHENTICATED
}

/// <summary>Bits of the route option flags (<c>LMQ_LOCATOR_ROUTE_*</c>).</summary>
[Flags]
public enum RouteRequirements : uint
{
    /// <summary>No flag.</summary>
    None = 0,
    /// <summary>Select routes that have a reply path.</summary>
    RequireReply = NativeConstants.LMQ_LOCATOR_ROUTE_REQUIRE_REPLY,
    /// <summary>Select routes whose links are reliable.</summary>
    RequireReliable = NativeConstants.LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE
}

/// <summary>The record of one service instance. The locator assigns <see cref="PublisherNodeId"/>,
/// <see cref="RegistrationId"/>, <see cref="PublisherFlags"/> and <see cref="Revision"/>: they are
/// ignored when registering and updating.</summary>
public sealed record ServiceInfo
{
    /// <summary>The service.</summary>
    public Guid ServiceId { get; init; }
    /// <summary>The instance of the service.</summary>
    public Guid InstanceId { get; init; }
    /// <summary><see cref="Guid.Empty"/> selects the node of the connection when registering.</summary>
    public Guid HostingNodeId { get; init; }
    /// <summary>The node that published the record.</summary>
    public Guid PublisherNodeId { get; init; }
    /// <summary>The registration of the record.</summary>
    public Guid RegistrationId { get; init; }
    /// <summary>The state of the instance.</summary>
    public ServiceState State { get; init; } = ServiceState.Ready;
    /// <summary>Hundredths of a percent, from 0 to <see cref="Locator.MaxLoad"/>.</summary>
    public uint Load { get; init; }
    /// <summary>Zero selects 65,536 bytes when registering.</summary>
    public uint MaximumPayloadBytes { get; init; }
    /// <summary>The flags that the locator set for the publisher.</summary>
    public uint PublisherFlags { get; init; }
    /// <summary>Flags that the application defines.</summary>
    public ulong ApplicationFlags { get; init; }
    /// <summary>The revision that the locator assigned.</summary>
    public ulong Revision { get; init; }
    /// <summary>An application or LwMQ connection moniker of fewer than 512 characters.</summary>
    public string Endpoint { get; init; } = "";

    internal LMQ_LOCATOR_SERVICE_INFO ToNative()
    {
        Check.Text(Endpoint);
        LMQ_LOCATOR_SERVICE_INFO native = default;
        native.ServiceId = Locator.ToNative(ServiceId);
        native.InstanceId = Locator.ToNative(InstanceId);
        native.HostingNodeId = Locator.ToNative(HostingNodeId);
        native.State = (uint)State;
        native.Load = Load;
        native.MaximumPayloadBytes = MaximumPayloadBytes;
        native.ApplicationFlags = ApplicationFlags;
        unsafe
        {
            if (Endpoint.Length + 1 > 512)
                throw new ArgumentException("The endpoint must have fewer than 512 characters.", nameof(Endpoint));
            for (int i = 0; i < Endpoint.Length; i++)
                native.Endpoint[i] = Endpoint[i];
        }
        return native;
    }
    internal static unsafe ServiceInfo FromNative(in LMQ_LOCATOR_SERVICE_INFO native)
    {
        fixed (ushort* text = native.Endpoint)
            return new ServiceInfo
            {
                ServiceId = Locator.FromNative(native.ServiceId),
                InstanceId = Locator.FromNative(native.InstanceId),
                HostingNodeId = Locator.FromNative(native.HostingNodeId),
                PublisherNodeId = Locator.FromNative(native.PublisherNodeId),
                RegistrationId = Locator.FromNative(native.RegistrationId),
                State = (ServiceState)native.State,
                Load = native.Load,
                MaximumPayloadBytes = native.MaximumPayloadBytes,
                PublisherFlags = native.PublisherFlags,
                ApplicationFlags = native.ApplicationFlags,
                Revision = native.Revision,
                Endpoint = Locator.Text(text, 512)
            };
    }
}

/// <summary>The identity and state of a node.</summary>
/// <param name="Load">Hundredths of a percent, from 0 to <see cref="Locator.MaxLoad"/>. Zero means no published load.</param>
/// <param name="NodeId">The node.</param>
/// <param name="IncarnationId">The incarnation of the node.</param>
/// <param name="Epoch">The epoch of the node.</param>
/// <param name="Revision">The revision of the record.</param>
/// <param name="LastHeardAgeMs">Milliseconds since the node was last heard.</param>
/// <param name="ServiceCount">The number of services of the node.</param>
/// <param name="LinkCount">The number of links of the node.</param>
public sealed record NodeInfo(uint Load, Guid NodeId, Guid IncarnationId, ulong Epoch, ulong Revision, ulong LastHeardAgeMs, uint ServiceCount, uint LinkCount);

/// <summary>A directed link of the node of the connection.</summary>
/// <param name="LinkId">The link.</param>
/// <param name="SourceNodeId"><see cref="Guid.Empty"/> selects the node of the connection.</param>
/// <param name="DestinationNodeId">The node at the other end.</param>
/// <param name="Generation">Increase it for each configuration change.</param>
/// <param name="Cost">From 1 to 1,000,000.</param>
/// <param name="Flags"><see cref="LinkAttributes.Send"/> marks a forward edge.</param>
/// <param name="MaximumPayloadBytes">The largest payload of the link.</param>
public sealed record LinkInfo(Guid LinkId, Guid SourceNodeId, Guid DestinationNodeId, ulong Generation, uint Cost, LinkAttributes Flags, uint MaximumPayloadBytes);

/// <summary>Options of <see cref="Locator.ResolveRoute"/>. The default selects a forward route to a ready instance.</summary>
public sealed record RouteOptions
{
    /// <summary>Route requirements.</summary>
    public RouteRequirements Flags { get; init; }
    /// <summary>The smallest payload that the route must carry.</summary>
    public uint MinimumPayloadBytes { get; init; }
    /// <summary>A mask of state bits. <see cref="ServiceState.None"/> selects ready instances.</summary>
    public ServiceState RequiredState { get; init; }
    /// <summary>A ready service of this node, for a route with a reply path.</summary>
    public Guid ReplyServiceId { get; init; }
    /// <summary>The instance of the reply service.</summary>
    public Guid ReplyInstanceId { get; init; }
}

/// <summary>A node record of the forward or reply path of a route.</summary>
public sealed record RouteHop(Guid NodeId, Guid IncarnationId, Guid OutgoingLinkId, ulong NodeEpoch, ulong LinkGeneration, LinkAttributes LinkFlags, uint MaximumPayloadBytes);

/// <summary>The description of a route. <see cref="MeshId"/> is the namespace GUID.</summary>
public sealed record RouteInfo(
    Guid MeshId,
    Guid ServiceId,
    Guid InstanceId,
    Guid SourceNodeId,
    Guid DestinationNodeId,
    Guid ReplyServiceId,
    Guid ReplyInstanceId,
    uint Flags,
    uint MaximumPayloadBytes,
    uint ReplyMaximumPayloadBytes,
    uint ForwardHopCount,
    uint ReplyHopCount);

/// <summary>The node after another in a path of a route.</summary>
/// <param name="Hop">The record of the node that was searched.</param>
/// <param name="NextNodeId"><see cref="Guid.Empty"/> at the destination.</param>
/// <param name="IsDestination">The searched node is the destination of the path.</param>
public sealed record NextHop(RouteHop Hop, Guid NextNodeId, bool IsDestination);

/// <summary>A route with the direction and identifiers of a routing envelope or routed message. The caller owns <see cref="Route"/>.</summary>
/// <param name="Route">The route.</param>
/// <param name="ReplyPath">The message travels on the reply path.</param>
/// <param name="MessageId">The message.</param>
/// <param name="CorrelationId">The correlated message, or <see cref="Guid.Empty"/>.</param>
/// <param name="PayloadOffset">The offset of the payload after a parsed envelope, in bytes. Zero for a message.</param>
public sealed record MessageRoute(Route Route, bool ReplyPath, Guid MessageId, Guid CorrelationId, int PayloadOffset = 0);

/// <summary>A complete, immutable route. It stays valid after the connection that resolved it closes.</summary>
public sealed unsafe class Route : IDisposable
{
    internal Resource Handle
    {
        get;
    }
    internal Route(nint value, Lease pin)
    {
        if (value == 0)
        {
            pin.Dispose();
            throw new LwMQException(unchecked((int)0x8000FFFF));
        }
        Handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqRouteClose(p); }, pin);
    }
    /// <summary>Make a route from a moniker, which holds the complete route.</summary>
    public static Route ParseMoniker(MessagingRuntime runtime, string moniker)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        Check.Text(moniker);
        Lease pin = runtime.Pin();
        try
        {
            nint value;
            fixed (char* text = moniker)
                Check.Hr(NativeMethods.LmqRouteParseMoniker((ushort*)text, &value));
            return new Route(value, pin);
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>Read a routing envelope, with an optional raw payload after it.</summary>
    public static MessageRoute ParseEnvelope(MessagingRuntime runtime, ReadOnlySpan<byte> buffer)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        Lease pin = runtime.Pin();
        try
        {
            nint value;
            int reply;
            GUID messageId, correlationId;
            uint offset;
            fixed (byte* p = buffer)
                Check.Hr(NativeMethods.LmqRouteParseEnvelope((nint)p, checked((uint)buffer.Length), &value, &reply, &messageId, &correlationId, &offset));
            return new MessageRoute(new Route(value, pin), reply != 0, Locator.FromNative(messageId), Locator.FromNative(correlationId), checked((int)offset));
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>Copy the route from frame zero of a routed message.</summary>
    public static MessageRoute FromMessage(MessagingRuntime runtime, Message message)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        ArgumentNullException.ThrowIfNull(message);
        Lease pin = runtime.Pin();
        try
        {
            nint value;
            int reply;
            GUID messageId, correlationId;
            lock (message.Handle.Gate)
                Check.Hr(NativeMethods.LmqGetMessageRoute(message.Handle.Value, &value, &reply, &messageId, &correlationId));
            return new MessageRoute(new Route(value, pin), reply != 0, Locator.FromNative(messageId), Locator.FromNative(correlationId));
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>The description of the route.</summary>
    public RouteInfo Info()
    {
        LMQ_ROUTE_INFO native;
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqRouteGetInfo(Handle.Value, &native));
        return new RouteInfo(
            Locator.FromNative(native.MeshId),
            Locator.FromNative(native.ServiceId),
            Locator.FromNative(native.InstanceId),
            Locator.FromNative(native.SourceNodeId),
            Locator.FromNative(native.DestinationNodeId),
            Locator.FromNative(native.ReplyServiceId),
            Locator.FromNative(native.ReplyInstanceId),
            native.Flags,
            native.MaximumPayloadBytes,
            native.ReplyMaximumPayloadBytes,
            native.ForwardHopCount,
            native.ReplyHopCount);
    }
    private static RouteHop Convert(in LMQ_ROUTE_HOP hop) => new(
        Locator.FromNative(hop.NodeId),
        Locator.FromNative(hop.IncarnationId),
        Locator.FromNative(hop.OutgoingLinkId),
        hop.NodeEpoch,
        hop.LinkGeneration,
        (LinkAttributes)hop.LinkFlags,
        hop.MaximumPayloadBytes);
    /// <summary>A node record of the forward or reply path. An index outside the path throws
    /// <see cref="LwMQException"/> for ERROR_NO_MORE_ITEMS.</summary>
    public RouteHop Hop(uint index, bool replyPath = false)
    {
        LMQ_ROUTE_HOP native;
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqRouteGetHop(Handle.Value, replyPath ? 1 : 0, index, &native));
        return Convert(native);
    }
    /// <summary>Find a node in a path, and get its record and the next node.</summary>
    public NextHop NextHop(Guid nodeId, bool replyPath = false)
    {
        GUID node = Locator.ToNative(nodeId);
        LMQ_ROUTE_HOP hop;
        GUID next;
        Status status;
        lock (Handle.Gate)
            status = Check.Hr(NativeMethods.LmqRouteGetNextHop(Handle.Value, &node, replyPath ? 1 : 0, &hop, &next));
        return new NextHop(Convert(hop), Locator.FromNative(next), status.HResult == 1);
    }
    /// <summary>The route as a moniker string.</summary>
    public string Moniker()
    {
        lock (Handle.Gate)
        {
            nuint required;
            Check.Hr(NativeMethods.LmqRouteFormatMoniker(Handle.Value, null, 0, &required));
            char[] units = new char[checked((int)required)];
            nuint written;
            fixed (char* p = units)
                Check.Hr(NativeMethods.LmqRouteFormatMoniker(Handle.Value, (ushort*)p, required, &written));
            return Locator.Text(units);
        }
    }
    /// <summary>Write the routing envelope of the route. The raw payload follows the returned bytes.
    /// A null <paramref name="messageId"/> creates a new GUID; a null <paramref name="correlationId"/>
    /// selects GUID_NULL. A reply path that the route lacks throws <see cref="LwMQException"/> for ERROR_NOT_FOUND.</summary>
    public byte[] WriteEnvelope(bool replyPath = false, Guid? messageId = null, Guid? correlationId = null)
    {
        GUID message = Locator.ToNative(messageId ?? default), correlation = Locator.ToNative(correlationId ?? default);
        GUID* messagePointer = messageId is null ? null : &message, correlationPointer = correlationId is null ? null : &correlation;
        lock (Handle.Gate)
        {
            uint required;
            Check.Hr(NativeMethods.LmqRouteWriteEnvelope(Handle.Value, replyPath ? 1 : 0, messagePointer, correlationPointer, 0, 0, &required));
            byte[] buffer = new byte[checked((int)required)];
            uint written;
            fixed (byte* p = buffer)
                Check.Hr(NativeMethods.LmqRouteWriteEnvelope(Handle.Value, replyPath ? 1 : 0, messagePointer, correlationPointer, (nint)p, required, &written));
            return buffer.AsSpan(0, checked((int)written)).ToArray();
        }
    }
    /// <summary>Create a message that holds a copy of the route in frame zero. Append the
    /// application frames, then post it.</summary>
    public Message CreateMessage(MessagingRuntime runtime, bool replyPath = false, Guid? correlationId = null, ushort frameCountHint = 1)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        GUID correlation = Locator.ToNative(correlationId ?? default);
        Lease pin = runtime.Pin();
        try
        {
            nint message;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqCreateRoutedMessage(Handle.Value, replyPath ? 1 : 0, correlationId is null ? null : &correlation, frameCountHint, &message));
            return new Message(message, pin);
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>Close the route and return the native result.</summary>
    public Status Close() => Handle.CloseChecked();
    /// <summary>Close the route.</summary>
    public void Dispose() => Handle.CloseChecked();
}

/// <summary>A snapshot of service records. It stays valid after the connection closes.</summary>
public sealed unsafe class ServiceQuery : IDisposable
{
    internal Resource Handle
    {
        get;
    }
    internal ServiceQuery(nint value, Lease pin)
    {
        if (value == 0)
        {
            pin.Dispose();
            throw new LwMQException(unchecked((int)0x8000FFFF));
        }
        Handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqLocatorCloseQuery(p); }, pin);
    }
    /// <summary>The number of records.</summary>
    public int Count
    {
        get
        {
            uint count;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqLocatorGetQueryCount(Handle.Value, &count));
            return checked((int)count);
        }
    }
    /// <summary>A copy of one record. An index that is not less than the count throws
    /// <see cref="ArgumentOutOfRangeException"/>.</summary>
    public ServiceInfo this[int index]
    {
        get
        {
            ArgumentOutOfRangeException.ThrowIfNegative(index);
            ArgumentOutOfRangeException.ThrowIfGreaterThanOrEqual(index, Count);
            LMQ_LOCATOR_SERVICE_INFO native;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqLocatorGetQueryService(Handle.Value, (uint)index, &native));
            return ServiceInfo.FromNative(native);
        }
    }
    /// <summary>Copy all records.</summary>
    public IReadOnlyList<ServiceInfo> ToList()
    {
        int count = Count;
        var result = new ServiceInfo[count];
        for (int i = 0; i < count; i++)
            result[i] = this[i];
        return Array.AsReadOnly(result);
    }
    /// <summary>Close the snapshot and return the native result.</summary>
    public Status Close() => Handle.CloseChecked();
    /// <summary>Close the snapshot.</summary>
    public void Dispose() => Handle.CloseChecked();
}

/// <summary>A connection to a locator. It owns the registrations that it makes. Each connection
/// serializes its own calls, and a waiting call occupies it: use a separate connection for
/// simultaneous registration or query operations.</summary>
public sealed unsafe class Locator : IDisposable
{
    /// <summary>The load of a node is a number from 0 to this value, in hundredths of a percent.</summary>
    public const uint MaxLoad = NativeConstants.LMQ_LOCATOR_MAX_LOAD;
    /// <summary>The largest number of nodes in one path of a route.</summary>
    public const uint MaxRouteHops = NativeConstants.LMQ_LOCATOR_MAX_ROUTE_HOPS;
    /// <summary>The <see cref="ServiceInfo.PublisherFlags"/> bit that a locator sets for a trusted publisher.</summary>
    public const uint PublisherTrusted = NativeConstants.LMQ_LOCATOR_PUBLISHER_TRUSTED;

    internal Resource Handle
    {
        get;
    }
    private readonly MessagingRuntime runtime;

    internal static GUID ToNative(Guid value)
    {
        // A .NET Guid has the Windows byte layout.
        return Unsafe.As<Guid, GUID>(ref value);
    }
    internal static Guid FromNative(in GUID value) => Unsafe.As<GUID, Guid>(ref Unsafe.AsRef(in value));
    internal static string Text(ReadOnlySpan<char> units)
    {
        int end = units.IndexOf('\0');
        return new string(end < 0 ? units : units[..end]);
    }
    internal static string Text(ushort* units, int capacity) => Text(new ReadOnlySpan<char>(units, capacity));

    /// <summary>Connect to a locator. A null <paramref name="endpoint"/> selects the default endpoint;
    /// a null <paramref name="timeout"/> selects 30,000 ms for each call. <paramref name="expectedServerSid"/>
    /// (a binary SID) requires a locator that runs as that account or service; null accepts SYSTEM or the
    /// user of the calling process. A <paramref name="namespaceId"/> that the locator does not serve throws
    /// <see cref="LwMQException"/> for ERROR_NOT_FOUND; null or <see cref="Guid.Empty"/> selects its first namespace.</summary>
    public Locator(MessagingRuntime runtime, string? endpoint = null, TimeSpan? timeout = null, Guid? namespaceId = null, ReadOnlySpan<byte> expectedServerSid = default)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        if (endpoint is not null)
            Check.Text(endpoint);
        bool useSid = !expectedServerSid.IsEmpty;
        if (useSid && (expectedServerSid.Length < 8 || expectedServerSid[0] != 1 || expectedServerSid[1] > 15 || expectedServerSid.Length != 8 + 4 * expectedServerSid[1]))
            throw new ArgumentException("A valid binary security identifier is required.", nameof(expectedServerSid));
        uint limit = timeout is null ? 0 : Check.Timeout(timeout);
        GUID ns = ToNative(namespaceId ?? default);
        Lease pin = runtime.Pin();
        try
        {
            nint value;
            fixed (char* text = endpoint)
            fixed (byte* sid = expectedServerSid)
                Check.Hr(NativeMethods.LmqLocatorConnectNamespace((ushort*)text, namespaceId is null ? null : &ns, limit, useSid ? (nint)sid : 0, &value));
            if (value == 0)
                throw new LwMQException(unchecked((int)0x8000FFFF));
            Handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqLocatorClose(p); }, pin);
            this.runtime = runtime;
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>The identity and state of the local node, and the namespace of the connection.</summary>
    public (NodeInfo Node, Guid NamespaceId) GetNodeInfo()
    {
        LMQ_LOCATOR_NODE_INFO native = default;
        native.Size = (uint)sizeof(LMQ_LOCATOR_NODE_INFO);
        GUID ns;
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqLocatorGetNodeInfo(Handle.Value, &native, &ns));
        return (Convert(native), FromNative(ns));
    }
    private static NodeInfo Convert(in LMQ_LOCATOR_NODE_INFO n) => new(n.Load, FromNative(n.NodeId), FromNative(n.IncarnationId), n.Epoch, n.Revision, n.LastHeardAgeMs, n.ServiceCount, n.LinkCount);
    /// <summary>The state of a node of the namespace. A null node selects the local node; a node that the
    /// directory does not hold throws <see cref="LwMQException"/> for ERROR_NOT_FOUND.</summary>
    public NodeInfo QueryNode(Guid? nodeId = null)
    {
        GUID node = ToNative(nodeId ?? default);
        LMQ_LOCATOR_NODE_INFO native = default;
        native.Size = (uint)sizeof(LMQ_LOCATOR_NODE_INFO);
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqLocatorQueryNode(Handle.Value, nodeId is null ? null : &node, &native));
        return Convert(native);
    }
    /// <summary>Register a service instance. The connection owns the registration.</summary>
    public Guid RegisterService(ServiceInfo service)
    {
        ArgumentNullException.ThrowIfNull(service);
        LMQ_LOCATOR_SERVICE_INFO native = service.ToNative();
        GUID registration;
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqLocatorRegisterService(Handle.Value, &native, &registration));
        return FromNative(registration);
    }
    /// <summary>Update a registration of this connection.</summary>
    public Status UpdateService(Guid registrationId, ServiceInfo service)
    {
        ArgumentNullException.ThrowIfNull(service);
        LMQ_LOCATOR_SERVICE_INFO native = service.ToNative();
        GUID registration = ToNative(registrationId);
        lock (Handle.Gate)
            return Check.Hr(NativeMethods.LmqLocatorUpdateService(Handle.Value, &registration, &native));
    }
    /// <summary>Withdraw a registration of this connection.</summary>
    public Status UnregisterService(Guid registrationId)
    {
        GUID registration = ToNative(registrationId);
        lock (Handle.Gate)
            return Check.Hr(NativeMethods.LmqLocatorUnregisterService(Handle.Value, &registration));
    }
    /// <summary>A snapshot of the service records that agree with the filter. A null service selects all
    /// services; <see cref="ServiceState.None"/> selects all states.</summary>
    public ServiceQuery QueryServices(Guid? serviceId = null, ServiceState requiredState = ServiceState.None)
    {
        GUID service = ToNative(serviceId ?? default);
        Lease pin = runtime.Pin();
        try
        {
            nint query;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqLocatorQueryServices(Handle.Value, serviceId is null ? null : &service, (uint)requiredState, &query));
            return new ServiceQuery(query, pin);
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>Select a reachable instance of a service and return its route.</summary>
    public Route ResolveRoute(Guid serviceId, Guid? instanceId = null, RouteOptions? options = null)
    {
        GUID service = ToNative(serviceId), instance = ToNative(instanceId ?? default);
        LMQ_LOCATOR_ROUTE_OPTIONS native = default;
        if (options is not null)
        {
            native.Size = (uint)sizeof(LMQ_LOCATOR_ROUTE_OPTIONS);
            native.Flags = (uint)options.Flags;
            native.MinimumPayloadBytes = options.MinimumPayloadBytes;
            native.RequiredState = (uint)options.RequiredState;
            native.ReplyServiceId = ToNative(options.ReplyServiceId);
            native.ReplyInstanceId = ToNative(options.ReplyInstanceId);
        }
        Lease pin = runtime.Pin();
        try
        {
            nint route;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqLocatorResolveRoute(Handle.Value, &service, instanceId is null ? null : &instance, options is null ? null : &native, &route));
            return new Route(route, pin);
        }
        catch { pin.Dispose(); throw; }
    }
    /// <summary>Register a directed link from the local node. It needs locator administration rights.</summary>
    public Guid RegisterLink(LinkInfo link)
    {
        ArgumentNullException.ThrowIfNull(link);
        LMQ_LOCATOR_LINK_INFO native = default;
        native.LinkId = ToNative(link.LinkId);
        native.SourceNodeId = ToNative(link.SourceNodeId);
        native.DestinationNodeId = ToNative(link.DestinationNodeId);
        native.Generation = link.Generation;
        native.Cost = link.Cost;
        native.Flags = (uint)link.Flags;
        native.MaximumPayloadBytes = link.MaximumPayloadBytes;
        GUID registration;
        lock (Handle.Gate)
            Check.Hr(NativeMethods.LmqLocatorRegisterLink(Handle.Value, &native, &registration));
        return FromNative(registration);
    }
    /// <summary>Withdraw a link registration of this connection.</summary>
    public Status UnregisterLink(Guid registrationId)
    {
        GUID registration = ToNative(registrationId);
        lock (Handle.Gate)
            return Check.Hr(NativeMethods.LmqLocatorUnregisterLink(Handle.Value, &registration));
    }
    /// <summary>The current generation of the local directory.</summary>
    public ulong Generation
    {
        get
        {
            ulong generation;
            lock (Handle.Gate)
                Check.Hr(NativeMethods.LmqLocatorGetGeneration(Handle.Value, &generation));
            return generation;
        }
    }
    /// <summary>Wait until the generation differs from <paramref name="previous"/>, and return the new one.
    /// A null timeout waits for a change or a failure; zero polls. Returns null when the generation stayed
    /// unchanged. The call occupies the connection.</summary>
    public ulong? WaitForChange(ulong previous, TimeSpan? timeout = null)
    {
        uint limit = Check.Timeout(timeout);
        ulong generation;
        int result;
        lock (Handle.Gate)
            result = NativeMethods.LmqLocatorWaitForChange(Handle.Value, previous, limit, &generation);
        if (result == unchecked((int)0x80070102))
            return null;
        Check.Hr(result);
        return generation;
    }
    /// <summary>Close the connection and withdraw its registrations. The connection is closed also when the
    /// notification to the locator fails.</summary>
    public Status Close() => Handle.CloseChecked();
    /// <summary>Close the connection.</summary>
    public void Dispose() => Handle.CloseChecked();
}
