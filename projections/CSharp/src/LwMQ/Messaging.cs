// SPDX-License-Identifier: MIT
using System.Runtime.CompilerServices;
using System.Runtime.ExceptionServices;
using System.Runtime.InteropServices;
using LwMQ.Interop;

namespace LwMQ;

/// <summary>Native channel cardinalities, for messages and raw buffers.</summary>
public enum ChannelType
{
    /// <summary>At most one receiving and one sending transport.</summary>
    OneToOne = 1,
    /// <summary>One receiving transport, multiple sending transports.</summary>
    OneToMany = 2,
    /// <summary>Multiple receiving transports, at most one sending transport.</summary>
    ManyToOne = 3,
    /// <summary>Multiple receiving and sending transports.</summary>
    ManyToMany = 4,
    /// <summary>Raw application channel, 1:1.</summary>
    RawOneToOne = 0x8001,
    /// <summary>Raw buffer fan-out, 1:n.</summary>
    RawOneToMany = 0x8002,
    /// <summary>Raw application channel, n:1.</summary>
    RawManyToOne = 0x8003,
    /// <summary>Raw buffer forwarding, n:m.</summary>
    RawManyToMany = 0x8004,
    /// <summary>One IPC Direct transport for trusted processes in the same Windows session.</summary>
    IpcDirectOneToOne = NativeConstants.LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE
}

/// <summary>Native connection role.</summary>
public enum Role
{
    /// <summary>Connect to the peer.</summary>
    Client = 1,
    /// <summary>Listen for the peer.</summary>
    Server = 2
}

/// <summary>Transport capabilities relative to this channel.</summary>
[Flags]
public enum Direction : uint
{
    /// <summary>No capabilities; not a valid transport configuration.</summary>
    None,
    /// <summary>Send buffers.</summary>
    Send,
    /// <summary>Receive buffers.</summary>
    Receive,
    /// <summary>Send and receive buffers.</summary>
    Duplex = Send | Receive
}

/// <summary>Queue discard policy. None selects an unbounded queue unless a send capacity is given.</summary>
public enum DiscardPolicy
{
    /// <summary>No discard policy.</summary>
    None,
    /// <summary>Discard the oldest queued item.</summary>
    Oldest,
    /// <summary>Discard the newest item.</summary>
    Newest
}

/// <summary>Native transport buffer configuration.</summary>
public sealed record TransportOptions
{
    /// <summary>Common buffer capacity.</summary>
    public nuint BufferSize { get; init; } = 65536;
    /// <summary>Send buffer count.</summary>
    public int SendBuffers { get; init; } = 16;
    /// <summary>Receive buffer count.</summary>
    public int ReceiveBuffers { get; init; } = 16;
    /// <summary>Capabilities relative to the channel.</summary>
    public Direction Direction { get; init; } = Direction.Duplex;
    /// <summary>Optional per-transport role overriding the channel role.</summary>
    public Role? Role
    {
        get; init;
    }
    /// <summary>Configuration for inproc message channels, which need no transport buffer pools.</summary>
    public static TransportOptions InProcess(Direction direction = Direction.Duplex) => new() { BufferSize = 0, SendBuffers = 0, ReceiveBuffers = 0, Direction = direction };
}

/// <summary>Reference-counted native messaging initialization, retained by its children.</summary>
public sealed unsafe class MessagingRuntime : IDisposable
{
    internal Resource Handle
    {
        get;
    }
    private static readonly object InitializationGate = new();
    /// <summary>Initialize the current published API version.</summary>
    public MessagingRuntime()
    {
        lock (InitializationGate)
            Check.Hr(NativeMethods.LmqInitialize(NativeConstants.LMQ_CURRENT_API_VERSION));
        Handle = new Resource(1, static (ref nint value) => { lock (InitializationGate) return NativeMethods.LmqTerminate(); });
    }
    private bool closed;
    internal Lease Pin()
    {
        lock (Handle.Gate)
        {
            ObjectDisposedException.ThrowIf(closed, this);
            _ = Handle.Value;
            return new Lease(Handle);
        }
    }
    /// <summary>Release this initialization reference. Children keep the native runtime initialized.</summary>
    public void Dispose()
    {
        lock (Handle.Gate)
        {
            closed = true;
            Handle.Dispose();
        }
    }
}

/// <summary>A copied message frame. Timestamp uses the native 64-bit representation.</summary>
public sealed record Frame(byte[] Data, ulong Timestamp = 0);

/// <summary>An incoming message containing only managed-owned frame copies.</summary>
public sealed record ReceivedMessage(IReadOnlyList<Frame> Frames)
{
    /// <summary>Create a new outgoing native message with copied frames.</summary>
    public Message ToMessage(MessagingRuntime runtime)
    {
        var result = new Message(runtime);
        try
        {
            foreach (Frame frame in Frames)
                result.Append(frame.Data, frame.Timestamp);
            return result;
        }
        catch { result.Dispose(); throw; }
    }
}

/// <summary>Consumes a read-only IPC Direct payload during a synchronous callback.</summary>
public delegate void IpcDirectVisitor(scoped ReadOnlySpan<byte> payload, ulong timestamp);

/// <summary>A native channel. Finish operations and return raw buffers before closing.</summary>
public sealed unsafe class Channel : IDisposable
{
    internal Resource Handle
    {
        get;
    }
    internal ChannelType Kind
    {
        get;
    }
    private bool opened;
    private int active;
    private int buffers;
    private readonly object receiveGate = new();
    private int directVisitorThread;
    /// <summary>Create a channel retained by its sender and transport wrappers.</summary>
    public Channel(MessagingRuntime runtime, ChannelType type = ChannelType.OneToOne)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        if (!Enum.IsDefined(type))
            throw new ArgumentOutOfRangeException(nameof(type));
        Lease pin = runtime.Pin();
        Kind = type;
        nint value;
        try
        {
            Check.Hr(NativeMethods.LmqCreateChannel((int)type, &value));
        }
        catch { pin.Dispose(); throw; }
        Handle = new Resource(value, Release, pin);
    }
    private int Release(ref nint value)
    {
        if (opened)
        {
            int result = NativeMethods.LmqCloseChannel(value, 0);
            if (result < 0)
                return result;
            opened = false;
        }
        fixed (nint* p = &value)
            return NativeMethods.LmqDestroyChannel(p);
    }
    private void Configurable()
    {
        _ = Handle.Value;
        if (opened)
            throw new InvalidOperationException("Configure the channel before opening it.");
    }
    /// <summary>Add a transport. Protocols and cardinalities are checked by the native API.</summary>
    public Transport AddTransport(string descriptor, TransportOptions? options = null) =>
        AddTransport(descriptor, options ?? new(), 0);

    /// <summary>Add the IPC Direct transport for a trusted peer. The size limits one frame's payload.</summary>
    public Transport AddIpcDirectTransport(string descriptor, nuint maxPayload,
        Direction direction = Direction.Duplex)
    {
        if (Kind != ChannelType.IpcDirectOneToOne)
            throw new InvalidOperationException("Create an IPC Direct channel first.");
        return AddTransport(descriptor, new TransportOptions
        {
            BufferSize = maxPayload,
            SendBuffers = 0,
            ReceiveBuffers = 0,
            Direction = direction
        }, NativeConstants.LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER);
    }

    private Transport AddTransport(string descriptor, TransportOptions options, uint flags)
    {
        Check.Text(descriptor);
        ArgumentOutOfRangeException.ThrowIfNegative(options.SendBuffers);
        ArgumentOutOfRangeException.ThrowIfNegative(options.ReceiveBuffers);
        if (options.Direction is < Direction.Send or > Direction.Duplex)
            throw new ArgumentOutOfRangeException(nameof(options));
        if (options.Role is not null && !Enum.IsDefined(options.Role.Value))
            throw new ArgumentOutOfRangeException(nameof(options));
        nint value;
        lock (Handle.Gate)
        {
            Configurable();
            fixed (char* p = descriptor)
                Check.Hr(NativeMethods.LmqAddTransport(Handle.Value, (ushort*)p, options.BufferSize,
                (options.Direction & Direction.Send) != 0 ? options.SendBuffers : 0,
                (options.Direction & Direction.Receive) != 0 ? options.ReceiveBuffers : 0, (uint)options.Direction | flags, &value));
            if (options.Role is not null)
                Check.Hr(NativeMethods.LmqSetTransportRole(value, (int)options.Role.Value));
        }
        return new Transport(this, value, options.Direction);
    }
    /// <summary>Add a multiproducer send queue. A bounded queue without discard can wait when full.</summary>
    public Sender AddSender(int capacity = 0, bool tagged = false, DiscardPolicy discard = DiscardPolicy.None, int priority = 3)
    {
        ArgumentOutOfRangeException.ThrowIfNegative(capacity);
        if (priority is < 0 or > 6)
            throw new ArgumentOutOfRangeException(nameof(priority));
        if (!Enum.IsDefined(discard) || (discard != DiscardPolicy.None && capacity == 0))
            throw new ArgumentOutOfRangeException(nameof(discard));
        int kind = discard switch
        {
            DiscardPolicy.Oldest => tagged ? 6 : 4,
            DiscardPolicy.Newest => tagged ? 7 : 5,
            _ => tagged ? 3 : 2
        };
        nint value;
        lock (Handle.Gate)
        {
            Configurable();
            Check.Hr(NativeMethods.LmqAddSendQueue(Handle.Value, kind, priority, capacity, &value));
        }
        return new Sender(this, value, capacity != 0 && discard == DiscardPolicy.None, tagged);
    }
    /// <summary>Add one IPC Direct queue. Use a separate sender for each producing thread.</summary>
    public IpcDirectSender AddIpcDirectSender()
    {
        if (Kind != ChannelType.IpcDirectOneToOne)
            throw new InvalidOperationException("Create an IPC Direct channel first.");
        nint value;
        lock (Handle.Gate)
        {
            Configurable();
            Check.Hr(NativeMethods.LmqAddSendQueue(Handle.Value, NativeConstants.LMQ_SENDQUEUETYPE_IPC_DIRECT,
                NativeConstants.LMQ_SENDQUEUEPRIORITY_NORMAL, (int)NativeConstants.LMQ_QUEUECAPACITY_NA, &value));
        }
        return new IpcDirectSender(this, value);
    }

    /// <summary>Seal configuration and open. Bounded receive queues need an explicit discard policy.</summary>
    public Status Open(Role role, bool receive = true, int capacity = 0, DiscardPolicy discard = DiscardPolicy.None)
    {
        RejectDirectVisitorReentry();
        if (!Enum.IsDefined(role))
            throw new ArgumentOutOfRangeException(nameof(role));
        ArgumentOutOfRangeException.ThrowIfNegative(capacity);
        if (!Enum.IsDefined(discard) || (discard != DiscardPolicy.None && (capacity == 0 || !receive)) || (capacity != 0 && discard == DiscardPolicy.None))
            throw new ArgumentOutOfRangeException(nameof(discard));
        int kind = !receive ? 0 : discard switch
        {
            DiscardPolicy.Oldest => 3,
            DiscardPolicy.Newest => 4,
            _ => 1
        };
        lock (Handle.Gate)
        {
            _ = Handle.Value;
            Status result = Check.Hr(NativeMethods.LmqOpenChannel(Handle.Value, (int)role, kind, capacity));
            opened = true;
            return result;
        }
    }
    private void RejectDirectVisitorReentry()
    {
        int visitorThread = Volatile.Read(ref directVisitorThread);
        if (visitorThread != 0 && visitorThread == Environment.CurrentManagedThreadId)
            throw new InvalidOperationException("Keep channel operations outside its IPC Direct visitor.");
    }
    internal Operation Enter()
    {
        RejectDirectVisitorReentry();
        lock (Handle.Gate)
        {
            nint value = Handle.Value;
            if (!opened)
                throw new InvalidOperationException("Open the channel first.");
            active++;
            return new Operation(this, value);
        }
    }
    internal sealed class Operation(Channel channel, nint value) : IDisposable
    {
        private Channel? owner = channel;
        internal nint Value { get; } = value;
        public void Dispose()
        {
            Channel? current = Interlocked.Exchange(ref owner, null);
            if (current is not null)
            {
                lock (current.Handle.Gate)
                    current.active--;
            }
        }
    }
    internal void RetainBuffer()
    {
        lock (Handle.Gate)
            buffers++;
    }
    internal void ReturnBuffer()
    {
        lock (Handle.Gate)
            buffers--;
    }
    /// <summary>Wait for locally queued sends within a finite timeout, or null for INFINITE.</summary>
    public Status Flush(TimeSpan? timeout)
    {
        using Operation operation = Enter();
        return Check.Hr(NativeMethods.LmqFlushChannel(operation.Value, Check.Timeout(timeout)));
    }
    /// <summary>Receive and copy every frame, then dispose the native received message.</summary>
    public ReceivedMessage Receive(TimeSpan? timeout)
    {
        lock (receiveGate)
        {
            using Operation operation = Enter();
            nint value;
            Check.Hr(NativeMethods.LmqReceiveMessage(operation.Value, Check.Timeout(timeout), null, null, &value));
            try
            {
                return new ReceivedMessage(Message.CopyFrames(value));
            }
            finally { Check.Hr(NativeMethods.LmqDisposeReceivedMessage(&value)); }
        }
    }
    /// <summary>Read one IPC Direct frame into managed memory before the native borrow ends.</summary>
    public Frame ReadIpcDirect(TimeSpan? timeout)
    {
        Frame? frame = null;
        VisitIpcDirect((payload, timestamp) => frame = new Frame(payload.ToArray(), timestamp), timeout);
        return frame ?? throw new InvalidOperationException("IPC Direct did not return a frame.");
    }

    /// <summary>Visit one IPC Direct payload in shared memory. The span is valid only during the callback.</summary>
    /// <remarks>Use one receiving thread. Keep operations on this channel outside the visitor.</remarks>
    public void VisitIpcDirect(IpcDirectVisitor visitor, TimeSpan? timeout)
    {
        ArgumentNullException.ThrowIfNull(visitor);
        if (Kind != ChannelType.IpcDirectOneToOne)
            throw new InvalidOperationException("Read from an IPC Direct channel.");
        RejectDirectVisitorReentry();
        lock (receiveGate)
        {
            using Operation operation = Enter();
            var read = new DirectRead(this, visitor);
            GCHandle context = GCHandle.Alloc(read);
            try
            {
                Check.Hr(NativeMethods.LmqReadIpcDirectMessage(operation.Value, &VisitDirectFrame,
                    GCHandle.ToIntPtr(context), Check.Timeout(timeout)));
                if (read.Error is not null)
                    ExceptionDispatchInfo.Throw(read.Error);
                if (!read.Visited)
                    throw new InvalidOperationException("IPC Direct did not return a frame.");
            }
            finally { context.Free(); }
        }
    }

    private sealed class DirectRead(Channel channel, IpcDirectVisitor visitor)
    {
        internal Channel Channel { get; } = channel;
        internal IpcDirectVisitor Visitor { get; } = visitor;
        internal Exception? Error;
        internal bool Visited;
    }

    [UnmanagedCallersOnly(CallConvs = [typeof(CallConvStdcall)])]
    private static void VisitDirectFrame(nint data, ulong size, ulong timestamp, nint context)
    {
        var read = (DirectRead)GCHandle.FromIntPtr(context).Target!;
        try
        {
            if (size != 0 && data == 0)
                throw new InvalidOperationException("Native IPC Direct frame pointer is null.");
            var payload = new ReadOnlySpan<byte>((void*)data, checked((int)size));
            Volatile.Write(ref read.Channel.directVisitorThread, Environment.CurrentManagedThreadId);
            read.Visitor(payload, timestamp);
            read.Visited = true;
        }
        catch (Exception error)
        {
            read.Error = error;
        }
        finally { Volatile.Write(ref read.Channel.directVisitorThread, 0); }
    }

    /// <summary>Read native channel counters.</summary>
    public LMQ_CHANNELSTATISTICS Statistics()
    {
        using Operation operation = Enter();
        LMQ_CHANNELSTATISTICS result = default;
        Check.Hr(NativeMethods.LmqChannelControl(operation.Value, NativeConstants.LMQ_CHANNELCONTROLCODE_GETSTATISTICS, 0, 0, (nint)(&result), (uint)sizeof(LMQ_CHANNELSTATISTICS), null));
        return result;
    }
    /// <summary>Read the native permanent-failure state.</summary>
    public LMQ_CHANNELFAILURESTATUS FailureStatus()
    {
        using Operation operation = Enter();
        LMQ_CHANNELFAILURESTATUS result = default;
        Check.Hr(NativeMethods.LmqChannelControl(operation.Value, NativeConstants.LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS, 0, 0, (nint)(&result), (uint)sizeof(LMQ_CHANNELFAILURESTATUS), null));
        return result;
    }
    /// <summary>Close and destroy. Active calls or outstanding raw buffers cause an exception.</summary>
    public Status Close(TimeSpan? linger)
    {
        RejectDirectVisitorReentry();
        lock (Handle.Gate)
        {
            if (Handle.IsClosed || Handle.IsInvalid)
                return default;
            if (active != 0 || buffers != 0)
                throw new InvalidOperationException("Finish active calls and return every raw buffer before closing.");
            if (opened)
            {
                Check.Hr(NativeMethods.LmqCloseChannel(Handle.Value, Check.Timeout(linger)));
                opened = false;
            }
            return Handle.CloseChecked();
        }
    }
    /// <summary>Close without lingering and destroy the channel.</summary>
    public void Dispose() => Close(TimeSpan.Zero);
}

/// <summary>An outgoing native message. Successful posting transfers ownership.</summary>
public sealed unsafe class Message : IDisposable
{
    internal Resource Handle
    {
        get;
    }
    /// <summary>Native timestamp sentinel for system time.</summary>
    public const ulong SystemTime = ulong.MaxValue;
    /// <summary>Native timestamp sentinel for precise system time.</summary>
    public const ulong PreciseSystemTime = ulong.MaxValue - 1;
    /// <summary>Create an empty outgoing message retained by runtime initialization.</summary>
    public Message(MessagingRuntime runtime)
    {
        ArgumentNullException.ThrowIfNull(runtime);
        Lease pin = runtime.Pin();
        nint value;
        try
        {
            Check.Hr(NativeMethods.LmqCreateMessage(1, &value));
        }
        catch { pin.Dispose(); throw; }
        Handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqDestroyUnpostedMessage(p); }, pin);
    }
    internal Message(nint value, Lease pin)
    {
        Handle = new Resource(value, static (ref nint v) => { fixed (nint* p = &v) return NativeMethods.LmqDestroyUnpostedMessage(p); }, pin);
    }
    /// <summary>Append copied frame bytes.</summary>
    public Status Append(ReadOnlySpan<byte> data, ulong timestamp = 0)
    {
        lock (Handle.Gate)
            fixed (byte* p = data)
                return Check.Hr(NativeMethods.LmqAppendFrame(Handle.Value, (nint)p, (ulong)data.Length, timestamp));
    }
    internal static IReadOnlyList<Frame> CopyFrames(nint message)
    {
        ushort count;
        Check.Hr(NativeMethods.LmqGetFrameCount(message, &count, null));
        var result = new Frame[count];
        for (ushort i = 0; i < count; i++)
        {
            nint data;
            ulong size, timestamp;
            Check.Hr(NativeMethods.LmqGetFrameData(message, i, &data, &size, &timestamp, null));
            if (size != 0 && data == 0)
                throw new InvalidOperationException("Native message frame pointer is null.");
            result[i] = new Frame(new ReadOnlySpan<byte>((void*)data, checked((int)size)).ToArray(), timestamp);
        }
        return Array.AsReadOnly(result);
    }
    /// <summary>Copy the current frame list before ownership is transferred.</summary>
    public IReadOnlyList<Frame> Frames
    {
        get
        {
            lock (Handle.Gate)
                return CopyFrames(Handle.Value);
        }
    }
    /// <summary>Destroy an unposted message. Already transferred messages need no cleanup.</summary>
    public void Dispose() => Handle.CloseChecked();
}

/// <summary>A multiproducer channel send queue, retaining its channel owner.</summary>
public sealed unsafe class Sender
{
    private readonly Channel channel;
    private readonly nint queue;
    private readonly bool blocking;
    private readonly bool tagged;
    internal Sender(Channel channel, nint queue, bool blocking, bool tagged)
    {
        this.channel = channel;
        this.queue = queue;
        this.blocking = blocking;
        this.tagged = tagged;
    }
    /// <summary>Post an owned message. On native failure the caller retains it and can retry.</summary>
    public Status Post(Message message, TimeSpan timeout = default, nint? tag = null)
    {
        ArgumentNullException.ThrowIfNull(message);
        uint milliseconds = Check.Timeout(timeout);
        if (milliseconds != 0 && !blocking)
            throw new ArgumentException("Nonblocking queues require timeout=0.", nameof(timeout));
        if (tag is not null && !tagged)
            throw new ArgumentException("A tag requires a tagged send queue.", nameof(tag));
        using Channel.Operation operation = channel.Enter();
        lock (message.Handle.Gate)
        {
            nint value = message.Handle.Value;
            Status result = Check.Hr(tag is null ? NativeMethods.LmqPostMessage(queue, &value, milliseconds) : NativeMethods.LmqPostMessageWithTag(queue, &value, tag.Value, milliseconds));
            message.Handle.Transfer();
            return result;
        }
    }
}

/// <summary>One IPC Direct queue for one producing thread.</summary>
public sealed unsafe class IpcDirectSender
{
    private readonly Channel channel;
    private readonly nint queue;
    private int writing;

    internal IpcDirectSender(Channel channel, nint queue)
    {
        this.channel = channel;
        this.queue = queue;
    }

    /// <summary>Copy and publish one message. Use null to wait indefinitely and zero to poll.</summary>
    public Status Write(ReadOnlySpan<byte> data, TimeSpan? timeout, ulong timestamp = 0)
    {
        if (Interlocked.Exchange(ref writing, 1) != 0)
            throw new InvalidOperationException("Use a separate IPC Direct queue for each producing thread.");
        try
        {
            using Channel.Operation operation = channel.Enter();
            fixed (byte* pointer = data)
                return Check.Hr(NativeMethods.LmqWriteIpcDirectMessage(queue, (nint)pointer,
                    (ulong)data.Length, timestamp, Check.Timeout(timeout)));
        }
        finally { Volatile.Write(ref writing, 0); }
    }
}

/// <summary>A transport token, including serialized raw send and receive access.</summary>
public sealed unsafe class Transport
{
    internal Channel Channel
    {
        get;
    }
    internal nint Handle
    {
        get;
    }
    private readonly Direction direction;
    private readonly object[] gates = [new(), new()];
    private readonly bool[] outstanding = new bool[2];
    internal Transport(Channel channel, nint handle, Direction direction)
    {
        Channel = channel;
        Handle = handle;
        this.direction = direction;
    }
    /// <summary>Query native limits without creating a channel.</summary>
    public static LMQ_TRANSPORTBUFFERLIMITS BufferLimits(string descriptor)
    {
        Check.Text(descriptor);
        LMQ_TRANSPORTBUFFERLIMITS result = default;
        fixed (char* p = descriptor)
            Check.Hr(NativeMethods.LmqQueryTransportBufferLimits((ushort*)p, &result, (uint)sizeof(LMQ_TRANSPORTBUFFERLIMITS)));
        return result;
    }
    private RawBuffer Get(bool receive, TimeSpan? timeout)
    {
        if (Channel.Kind is not (ChannelType.RawOneToOne or ChannelType.RawManyToOne))
            throw new InvalidOperationException("Direct buffers need an application raw channel.");
        if ((direction & (receive ? Direction.Receive : Direction.Send)) == 0)
            throw new InvalidOperationException("The transport does not support this direction.");
        int index = receive ? 1 : 0;
        lock (gates[index])
        {
            if (outstanding[index])
                throw new InvalidOperationException("Return the previous buffer in this direction first.");
            using Channel.Operation operation = Channel.Enter();
            LMQ_TRANSPORTBUFFER* buffer;
            Check.Hr(receive ? NativeMethods.LmqRawChannelReceiveBuffer(Handle, Check.Timeout(timeout), &buffer) : NativeMethods.LmqRawChannelGetBuffer(Handle, Check.Timeout(timeout), &buffer));
            if (buffer == null)
                throw new InvalidOperationException("Native transport returned no buffer.");
            if (buffer->BufferSizeBytes > int.MaxValue || (buffer->BufferSizeBytes != 0 && buffer->Buffer == null))
            {
                Check.Hr(NativeMethods.LmqRawChannelDisposeBuffer(Handle, &buffer, 0));
                throw new InvalidOperationException("Native buffer extent exceeds the managed limit.");
            }
            Channel.RetainBuffer();
            outstanding[index] = true;
            return new RawBuffer(this, (nint)buffer, receive, (int)buffer->BufferSizeBytes);
        }
    }
    internal void Return(bool receive)
    {
        lock (gates[receive ? 1 : 0])
        {
            outstanding[receive ? 1 : 0] = false;
            Channel.ReturnBuffer();
        }
    }
    /// <summary>Obtain a send buffer. Null timeout means INFINITE.</summary>
    public RawBuffer GetBuffer(TimeSpan? timeout) => Get(false, timeout);
    /// <summary>Obtain a received buffer. Null timeout means INFINITE.</summary>
    public RawBuffer ReceiveBuffer(TimeSpan? timeout) => Get(true, timeout);
}

/// <summary>A lost-connection receive buffer was discarded (native S_FALSE).</summary>
public sealed class BufferDiscardedException : Exception
{
    /// <summary>Create the discard diagnostic.</summary>
    public BufferDiscardedException() : base("Discard the received bytes: native disposal reported S_FALSE.") { }
    /// <summary>Create a diagnostic with a caller message.</summary>
    public BufferDiscardedException(string? message) : base(message) { }
    /// <summary>Create a diagnostic with a message and cause.</summary>
    public BufferDiscardedException(string? message, Exception? innerException) : base(message, innerException) { }
    /// <summary>The native non-error discard status.</summary>
    public Status Status { get; } = new(1);
}

/// <summary>An owned raw buffer guard. Copy methods prevent views from escaping its lifetime.</summary>
public sealed unsafe class RawBuffer : IDisposable
{
    private readonly Transport transport;
    private readonly bool receive;
    private readonly object gate = new();
    private nint pointer;
    private int written;
    /// <summary>Send capacity or received byte count.</summary>
    public int Capacity
    {
        get;
    }
    internal RawBuffer(Transport transport, nint pointer, bool receive, int capacity)
    {
        this.transport = transport;
        this.pointer = pointer;
        this.receive = receive;
        Capacity = capacity;
    }
    private LMQ_TRANSPORTBUFFER* Buffer
    {
        get
        {
            ObjectDisposedException.ThrowIf(pointer == 0, this);
            return (LMQ_TRANSPORTBUFFER*)pointer;
        }
    }
    /// <summary>Copy and initialize the beginning of a send buffer.</summary>
    public int Write(ReadOnlySpan<byte> data)
    {
        lock (gate)
        {
            if (receive)
                throw new InvalidOperationException("Write requires a send buffer.");
            if (data.Length > Capacity)
                throw new ArgumentOutOfRangeException(nameof(data));
            data.CopyTo(new Span<byte>((void*)Buffer->Buffer, Capacity));
            written = data.Length;
            return written;
        }
    }
    private void Finish()
    {
        pointer = 0;
        transport.Return(receive);
    }
    /// <summary>Transfer initialized bytes. A failed native send leaves this guard owned and retryable.</summary>
    public Status Send(int? size = null, bool erase = false)
    {
        lock (gate)
        {
            if (receive)
                throw new InvalidOperationException("Send requires a send buffer.");
            int count = size ?? written;
            if (count < 0 || count > written)
                throw new ArgumentOutOfRangeException(nameof(size));
            LMQ_TRANSPORTBUFFER* buffer = Buffer;
            buffer->BufferSizeBytes = (nuint)count;
            Status result = Check.Hr(NativeMethods.LmqRawChannelSendBuffer(transport.Handle, &buffer, erase ? 1 : 0));
            Finish();
            return result;
        }
    }
    /// <summary>Copy and return a receive buffer. S_FALSE rejects the copied bytes.</summary>
    public byte[] Read()
    {
        lock (gate)
        {
            if (!receive)
                throw new InvalidOperationException("Read requires a receive buffer.");
            byte[] result = new ReadOnlySpan<byte>((void*)Buffer->Buffer, Capacity).ToArray();
            Status status = Close();
            if (!status.IsOk)
                throw new BufferDiscardedException();
            return result;
        }
    }
    /// <summary>Return an unused send buffer or a received buffer; preserve S_FALSE.</summary>
    public Status Close(bool erase = false)
    {
        lock (gate)
        {
            if (pointer == 0)
                return default;
            LMQ_TRANSPORTBUFFER* buffer = Buffer;
            if (!receive)
                buffer->BufferSizeBytes = (nuint)Capacity;
            Status result = Check.Hr(NativeMethods.LmqRawChannelDisposeBuffer(transport.Handle, &buffer, erase ? 1 : 0));
            Finish();
            return result;
        }
    }
    /// <summary>Return this buffer. Use Read or Close to inspect a native discard status.</summary>
    public void Dispose()
    {
        Close();
        GC.SuppressFinalize(this);
    }
    // Native buffer cleanup is a last resort. The transport reference retains the
    // channel, so its handle cannot be finalized before this buffer is returned.
    /// <summary>Return an abandoned raw buffer while retaining its native channel.</summary>
    ~RawBuffer()
    {
        if (pointer == 0)
            return;
        LMQ_TRANSPORTBUFFER* buffer = (LMQ_TRANSPORTBUFFER*)pointer;
        if (!receive)
            buffer->BufferSizeBytes = (nuint)Capacity;
        if (NativeMethods.LmqRawChannelDisposeBuffer(transport.Handle, &buffer, 0) >= 0)
            transport.Return(receive);
    }
}
