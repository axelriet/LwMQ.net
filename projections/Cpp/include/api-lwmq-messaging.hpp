/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    api-lwmq-messaging.hpp

Abstract:

    Messaging runtime, channel and message ownership, and transport operations.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-messaging.h>
#include <api-lwmq-common.hpp>
#include <memory>
#include <optional>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace lwmq::messaging
{
inline constexpr detail::StatusCall<&::LmqInitialize> Initialize{};
inline constexpr detail::StatusCall<&::LmqTerminate> Terminate{};
inline constexpr detail::StatusCall<&::LmqCreateChannel> CreateChannel{};
inline constexpr detail::StatusCall<&::LmqOpenChannel> OpenChannel{};
inline constexpr detail::StatusCall<&::LmqChannelControl> ChannelControl{};
inline constexpr detail::StatusCall<&::LmqFlushChannel> FlushChannel{};
inline constexpr detail::StatusCall<&::LmqCloseChannel> CloseChannel{};
inline constexpr detail::StatusCall<&::LmqDestroyChannel> DestroyChannel{};
inline constexpr detail::StatusCall<&::LmqAddSendQueue> AddSendQueue{};
inline constexpr detail::StatusCall<&::LmqQueryTransportBufferLimits> QueryTransportBufferLimits{};
inline constexpr detail::StatusCall<&::LmqAddTransport> AddTransport{};
inline constexpr detail::StatusCall<&::LmqSetTransportRole> SetTransportRole{};
inline constexpr detail::StatusCall<&::LmqTransportControl> TransportControl{};
inline constexpr detail::StatusCall<&::LmqRawChannelGetBuffer> RawChannelGetBuffer{};
inline constexpr detail::StatusCall<&::LmqRawChannelSendBuffer> RawChannelSendBuffer{};
inline constexpr detail::StatusCall<&::LmqRawChannelReceiveBuffer> RawChannelReceiveBuffer{};
inline constexpr detail::StatusCall<&::LmqRawChannelDisposeBuffer> RawChannelDisposeBuffer{};
inline constexpr detail::StatusCall<&::LmqCreateMessage> CreateMessage{};
inline constexpr detail::StatusCall<&::LmqCreateMessageRef> CreateMessageRef{};
inline constexpr detail::StatusCall<&::LmqAppendFrame> AppendFrame{};
inline constexpr detail::StatusCall<&::LmqAppendStaticFrame> AppendStaticFrame{};
inline constexpr detail::StatusCall<&::LmqAppendExternalFrame> AppendExternalFrame{};
inline constexpr detail::StatusCall<&::LmqGetFrameCount> GetFrameCount{};
inline constexpr detail::StatusCall<&::LmqGetFrameData> GetFrameData{};
inline constexpr detail::StatusCall<&::LmqInitFrameEnumHint> InitFrameEnumHint{};
inline constexpr detail::StatusCall<&::LmqQueryMaxInlineFrameSize> QueryMaxInlineFrameSize{};
inline constexpr detail::StatusCall<&::LmqCreateMessageBarrier> CreateMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqCreateCallbackMessageBarrier> CreateCallbackMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqCreateApcMessageBarrier> CreateApcMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqCreateUserWorkItemMessageBarrier> CreateUserWorkItemMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqCreateAutoIncrementMessageBarrier> CreateAutoIncrementMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqPostMessage> PostMessage{};
inline constexpr detail::StatusCall<&::LmqPostMessageWithTag> PostMessageWithTag{};
inline constexpr detail::StatusCall<&::LmqDestroyUnpostedMessage> DestroyUnpostedMessage{};
inline constexpr detail::StatusCall<&::LmqReceiveMessage> ReceiveMessage{};
inline constexpr detail::StatusCall<&::LmqDisposeReceivedMessage> DisposeReceivedMessage{};
inline constexpr detail::StatusCall<&::LmqPostMessageBarrier> PostMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqPostMessageBarrierWithTag> PostMessageBarrierWithTag{};
inline constexpr detail::StatusCall<&::LmqDestroyUnpostedMessageBarrier> DestroyUnpostedMessageBarrier{};
inline constexpr detail::StatusCall<&::LmqWriteIpcDirectMessage> WriteIpcDirectMessage{};
inline constexpr detail::StatusCall<&::LmqReadIpcDirectMessage> ReadIpcDirectMessage{};

class Runtime
{
    struct State
    {
#pragma warning(suppress: 26455) // Native initialization can fail and reports its HRESULT.
        State ()
        {
            Initialize(LMQ_CURRENT_API_VERSION);
        }

        State (const State&) = delete;
        State& operator= (const State&) = delete;
        State (State&&) = delete;
        State& operator= (State&&) = delete;

        ~State ()
        {
            lwmq::detail::LmqiReportCleanup(::LmqTerminate());
        }
    };

public:
#pragma warning(suppress: 26455) // Runtime ownership includes fallible native initialization.
    Runtime ()
        : Value{ std::make_shared<State>() }
    {
    }

    Runtime (const Runtime&) noexcept = default;
    Runtime& operator= (const Runtime&) noexcept = default;

private:
    std::shared_ptr<State> Value;
};

struct Frame
{
    std::span<const std::byte> Data;
    ULONG64 Timestamp;
};

namespace detail
{

struct ChannelState
{
    ChannelState (
        const Runtime& Session,
        LMQ_CHANNELTYPE Type
        )
        : Session{ Session }
    {
        CreateChannel(Type, Owner.Put());
    }

    ChannelState (const ChannelState&) = delete;
    ChannelState& operator= (const ChannelState&) = delete;
    ChannelState (ChannelState&&) = delete;
    ChannelState& operator= (ChannelState&&) = delete;

    ~ChannelState ()
    {
        if (Open)
        {
            lwmq::detail::LmqiReportCleanup(::LmqCloseChannel(Owner.Get(), 0));
        }
    }

    Runtime Session;
    UniqueHandle<LMQ_CHANNEL, &::LmqDestroyChannel> Owner;
    bool Open{};
};

inline
Frame
LmqiGetFrame (
    LMQ_MESSAGE Message,
    USHORT Index
    )
{
    PCVOID Data{};
    UINT64 Size{};
    ULONG64 Timestamp{};

    GetFrameData(Message,
                 Index,
                 &Data,
                 &Size,
                 &Timestamp,
                 nullptr);

    return { lwmq::detail::LmqiBytes(Data, Size), Timestamp };
}

template<typename Visitor>
struct VisitContext
{
    static
    VOID
    CALLBACK
    LmqiVisit (
        PCVOID Data,
        UINT64 Size,
        ULONG64 Timestamp,
        PVOID Context
        ) noexcept
    {
        auto& State{ *static_cast<VisitContext*>(Context) };
        try
        {
            State.Callback(Frame{ lwmq::detail::LmqiBytes(Data, Size), Timestamp });
        }
        catch (...)
        {
            State.Error = std::current_exception();
        }
    }

    Visitor& Callback;
    std::exception_ptr Error;
};

}

class Sender;

class Message
{
public:
    explicit
    Message (
        const Runtime& Session,
        USHORT FrameCountHint = LMQ_MESSAGEFRAMECOUNT_DEFAULT
        )
        : Session{ Session }
    {
        CreateMessage(FrameCountHint, Owner.Put());
    }

    [[nodiscard]] LMQ_MESSAGE
    Get (
        VOID
        ) const noexcept
    {
        return Owner.Get();
    }

    HRESULT
    Append (
        std::span<const std::byte> Data,
        ULONG64 Timestamp = LMQ_TIMESTAMP_NONE
        )
    {
        return AppendFrame(Owner.Get(), Data.data(), Data.size(), Timestamp);
    }

    //
    // The source remains readable and unchanged while LwMQ holds this frame.
    //

    HRESULT
    AppendStatic (
        std::span<const std::byte> Data,
        ULONG64 Timestamp = LMQ_TIMESTAMP_NONE
        )
    {
        return AppendStaticFrame(Owner.Get(), Data.data(), Data.size(), Timestamp);
    }

private:
    friend class Sender;

    Runtime Session;
    UniqueHandle<LMQ_MESSAGE, &::LmqDestroyUnpostedMessage> Owner;
};

class ReceivedMessage
{
public:
    [[nodiscard]] LMQ_MESSAGE
    Get (
        VOID
        ) const noexcept
    {
        return Owner.Get();
    }

    [[nodiscard]] USHORT
    FrameCount (
        VOID
        ) const
    {
        USHORT Count{};
        GetFrameCount(Owner.Get(), &Count, nullptr);

        return Count;
    }

    [[nodiscard]] Frame
    GetFrame (
        USHORT Index
        ) const
    {
        return detail::LmqiGetFrame(Owner.Get(), Index);
    }

    HRESULT
    Dispose (
        VOID
        )
    {
        return Owner.Close();
    }

private:
    friend class Channel;

    explicit
    ReceivedMessage (
        const Runtime& Session
        ) noexcept
        : Session{ Session }
    {
    }

    Runtime Session;
    UniqueHandle<LMQ_MESSAGE, &::LmqDisposeReceivedMessage> Owner;
};

using Barrier = UniqueHandle<LMQ_MESSAGEBARRIER, &::LmqDestroyUnpostedMessageBarrier>;

class Sender
{
public:
    Sender (Sender&&) noexcept = default;
    Sender& operator= (Sender&&) noexcept = default;

    [[nodiscard]] LMQ_SENDQUEUE
    Get (
        VOID
        ) const noexcept
    {
        return Queue;
    }

    //
    // A successful post consumes the message. A failed post leaves it owned.
    //

    HRESULT
    Post (
        Message& Value,
        UINT32 TimeoutMs = 0,
        std::optional<LONG_PTR> Tag = {}
        ) const
    {
        LMQ_MESSAGE Handle{ Value.Get() };
        const HRESULT Result{ Tag ? PostMessageWithTag(Queue, &Handle, *Tag, TimeoutMs) :
                                    PostMessage(Queue, &Handle, TimeoutMs) };

        static_cast<VOID>(Value.Owner.Release());

        return Result;
    }

    HRESULT
    Post (
        Barrier& Value,
        UINT32 TimeoutMs = 0,
        std::optional<LONG_PTR> Tag = {}
        ) const
    {
        LMQ_MESSAGEBARRIER Handle{ Value.Get() };
        const HRESULT Result{ Tag ? PostMessageBarrierWithTag(Queue, &Handle, *Tag, TimeoutMs) :
                                    PostMessageBarrier(Queue, &Handle, TimeoutMs) };

        static_cast<VOID>(Value.Release());

        return Result;
    }

    //
    // Use one producer thread for each IPC Direct sender.
    //

    HRESULT
    Write (
        std::span<const std::byte> Payload,
        UINT32 TimeoutMs,
        ULONG64 Timestamp = LMQ_TIMESTAMP_NONE
        ) const
    {
        return WriteIpcDirectMessage(Queue, Payload.data(), Payload.size(), Timestamp, TimeoutMs);
    }

private:
    friend class Channel;

    Sender (
        std::shared_ptr<detail::ChannelState> State,
        LMQ_SENDQUEUE Queue
        ) noexcept
        : State{ std::move(State) },
          Queue{ Queue }
    {
    }

    std::shared_ptr<detail::ChannelState> State;
    LMQ_SENDQUEUE Queue{};
};

//
// A raw buffer keeps the transport and channel alive. Serialize each transport's
// operations as required by the native API. Check a receive buffer's Dispose
// status before using data derived from its bytes.
//

template<bool Receiving>
class RawBuffer
{
public:
    RawBuffer (
        RawBuffer&& Other
        ) noexcept
        : State{ std::move(Other.State) },
          Handle{ Other.Handle },
          Value{ std::exchange(Other.Value, nullptr) },
          Capacity{ Other.Capacity }
    {
    }

    RawBuffer (const RawBuffer&) = delete;
    RawBuffer& operator= (const RawBuffer&) = delete;
    RawBuffer& operator= (RawBuffer&&) = delete;

    ~RawBuffer ()
    {
        if (Value != nullptr)
        {
            lwmq::detail::LmqiReportCleanup(::LmqRawChannelDisposeBuffer(Handle, &Value, FALSE));
        }
    }

    [[nodiscard]] std::span<std::byte>
    Bytes (
        VOID
        ) requires (!Receiving)
    {
        return std::as_writable_bytes(std::span{ LmqiBuffer().Buffer, Capacity });
    }

    [[nodiscard]] std::span<const std::byte>
    Bytes (
        VOID
        ) const requires Receiving
    {
        return lwmq::detail::LmqiBytes(LmqiBuffer().Buffer, Capacity);
    }

    HRESULT
    Send (
        SIZE_T Size,
        BOOL Erase = FALSE
        ) requires (!Receiving)
    {
        Check(Size <= Capacity ? S_OK : E_INVALIDARG);
        LmqiBuffer().BufferSizeBytes = Size;

        return RawChannelSendBuffer(Handle, &Value, Erase);
    }

    [[nodiscard]] HRESULT
    Dispose (
        BOOL Erase = FALSE
        )
    {
        return Value != nullptr ? RawChannelDisposeBuffer(Handle, &Value, Erase) : S_OK;
    }

private:
    friend class Transport;

    RawBuffer (
        std::shared_ptr<detail::ChannelState> State,
        LMQ_TRANSPORT Handle,
        UINT32 TimeoutMs
        )
        : State{ std::move(State) },
          Handle{ Handle }
    {
        if constexpr (Receiving)
        {
            RawChannelReceiveBuffer(Handle, TimeoutMs, &Value);
        }
        else
        {
            RawChannelGetBuffer(Handle, TimeoutMs, &Value);
        }

        Capacity = LmqiBuffer().BufferSizeBytes;
    }

    LMQ_TRANSPORTBUFFER&
    LmqiBuffer (
        VOID
        ) const
    {
        if (Value == nullptr)
        {
            throw Error{ E_HANDLE };
        }

        return *Value;
    }

    std::shared_ptr<detail::ChannelState> State;
    LMQ_TRANSPORT Handle{};
    PLMQ_TRANSPORTBUFFER Value{};
    SIZE_T Capacity{};
};

using SendBuffer = RawBuffer<false>;
using ReceiveBuffer = RawBuffer<true>;

class Transport
{
public:
    [[nodiscard]] LMQ_TRANSPORT
    Get (
        VOID
        ) const noexcept
    {
        return Handle;
    }

    [[nodiscard]] SendBuffer
    GetBuffer (
        UINT32 TimeoutMs
        ) const
    {
        return SendBuffer{ State, Handle, TimeoutMs };
    }

    [[nodiscard]] ReceiveBuffer
    Receive (
        UINT32 TimeoutMs
        ) const
    {
        return ReceiveBuffer{ State, Handle, TimeoutMs };
    }

private:
    friend class Channel;

    Transport (
        std::shared_ptr<detail::ChannelState> State,
        LMQ_TRANSPORT Handle
        ) noexcept
        : State{ std::move(State) },
          Handle{ Handle }
    {
    }

    std::shared_ptr<detail::ChannelState> State;
    LMQ_TRANSPORT Handle{};
};

struct TransportOptions
{
    SIZE_T BufferSize{ 65'536 };
    LONG SendBuffers{ 8 };
    LONG ReceiveBuffers{ 8 };
    UINT32 Flags{ LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE };
};

class Channel
{
public:
    explicit
    Channel (
        const Runtime& Session,
        LMQ_CHANNELTYPE Type = LMQ_CHANNELTYPE_ONE_TO_ONE
        )
        : State{ std::make_shared<detail::ChannelState>(Session, Type) }
    {
    }

    Channel (const Channel&) = delete;
    Channel& operator= (const Channel&) = delete;
    Channel (Channel&&) noexcept = default;
    Channel& operator= (Channel&&) noexcept = default;

    [[nodiscard]] LMQ_CHANNEL
    Get (
        VOID
        ) const noexcept
    {
        return State->Owner.Get();
    }

    [[nodiscard]] Transport
    AddTransport (
        PCWSTR Descriptor,
        TransportOptions Options = {}
        )
    {
        LMQ_TRANSPORT Handle{};

        messaging::AddTransport(Get(),
                                Descriptor,
                                Options.BufferSize,
                                Options.SendBuffers,
                                Options.ReceiveBuffers,
                                Options.Flags,
                                &Handle);

        return Transport{ State, Handle };
    }

    [[nodiscard]] Transport
    AddIpcDirectTransport (
        PCWSTR Descriptor,
        SIZE_T MaximumPayload,
        UINT32 Directions = LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE
        )
    {
        return AddTransport(Descriptor, {
            MaximumPayload,
            0,
            0,
            Directions | LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER
        });
    }

    [[nodiscard]] Sender
    AddSender (
        LMQ_SENDQUEUETYPE Type = LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED,
        LMQ_SENDQUEUEPRIORITY Priority = LMQ_SENDQUEUEPRIORITY_NORMAL,
        LONG Capacity = LMQ_QUEUECAPACITY_NA
        )
    {
        LMQ_SENDQUEUE Handle{};

        AddSendQueue(Get(),
                     Type,
                     Priority,
                     Capacity,
                     &Handle);

        return Sender{ State, Handle };
    }

    HRESULT
    Open (
        LMQ_CHANNELROLE Role,
        LMQ_RECEIVEQUEUETYPE Receiver = LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
        LONG Capacity = LMQ_QUEUECAPACITY_NA
        )
    {
        const HRESULT Result{ OpenChannel(Get(), Role, Receiver, Capacity) };
        State->Open = true;

        return Result;
    }

    //
    // Finish raw buffer operations before closing. The runtime stays alive
    // while any message, sender, transport or buffer that needs it is owned.
    //

    HRESULT
    Close (
        UINT32 LingerMs = 0
        )
    {
        if (!State->Open)
        {
            return S_OK;
        }

        const HRESULT Result{ CloseChannel(Get(), LingerMs) };
        State->Open = false;

        return Result;
    }

    [[nodiscard]] ReceivedMessage
    Receive (
        UINT32 TimeoutMs
        ) const
    {
        ReceivedMessage Message{ State->Session };

        ReceiveMessage(Get(),
                       TimeoutMs,
                       nullptr,
                       nullptr,
                       Message.Owner.Put());

        return Message;
    }

    //
    // Use the same receive thread for Receive and VisitIpcDirect. Use the frame
    // only inside the visitor. Keep operations on this channel outside it.
    //

    template<typename Visitor>
        requires std::is_invocable_v<Visitor&, Frame>
    VOID
    VisitIpcDirect (
        UINT32 TimeoutMs,
        Visitor&& Callback
        ) const
    {
        using Context = detail::VisitContext<std::remove_reference_t<Visitor>>;
        Context Visit{ Callback, {} };

        ReadIpcDirectMessage(Get(),
                             &Context::LmqiVisit,
                             &Visit,
                             TimeoutMs);

        if (Visit.Error)
        {
            std::rethrow_exception(Visit.Error);
        }
    }

private:
    std::shared_ptr<detail::ChannelState> State;
};
}

#pragma warning(pop)
