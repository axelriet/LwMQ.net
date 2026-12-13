******************
LwMQ Messaging API
******************

This section documents the core messaging APIs of LwMQ and the
transport-specific calls for :doc:`../transports/ipc-direct`.

With these APIs, applications create messages, append data frames to messages,
and post and receive messages through communication channels.

The APIs separate message handling from transport I/O. Select queues and
transports for the application's concurrency, capacity, and delivery needs.
See :doc:`../guide/messaging` for the delivery model.

Header File
===========

.. code:: cpp

    #include <api-lwmq-messaging.h>

Binaries
========

.. code:: cpp

    api-lwmq-messaging-1-0.dll

Dependencies
============

.. code:: cpp

    api-lwmq-heap-1-0.dll
    api-lwmq-time-1-0.dll
    api-lwmq-hash-1-0.dll

Overview
========

Types
-----

.. c:type:: LMQ_CHANNEL

    Opaque channel handle and pointer to a channel handle.

.. c:type:: PLMQ_SENDQUEUE

    Opaque send queue handle and pointer to a send queue handle.

.. c:type:: PLMQ_TRANSPORT

    Opaque transport handle and pointer to a transport handle.

.. c:type:: PLMQ_MESSAGE

    Opaque message handle and pointer to a message handle. Ownership depends on the operation; a successful post transfers ownership to the channel.

.. c:type:: LMQ_MESSAGEBARRIER

.. c:type:: PLMQ_MESSAGEBARRIER

    Opaque synchronization barrier handle and pointer to a barrier handle.

.. c:type:: LMQ_CHANNELTYPE

    Selects a 1:1 or n:1 application endpoint, or a 1:n or n:m buffer forwarder, with message or raw buffer payloads. ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE`` selects a single IPC Direct transport for shared-memory messages. See :doc:`../guide/channel-types` for direction limits and diagrams.

.. c:type:: LMQ_CHANNELROLE

    Selects the client or server role when opening a channel.

.. c:type:: LMQ_CHANNELCONTROLCODE

    Selects a channel query or configuration operation.

.. c:type:: LMQ_RECEIVEQUEUETYPE

    Selects the concurrency and capacity policy of a receive queue.

.. c:type:: PLMQ_TRANSPORTBUFFER

    Transport buffer and pointer to a transport buffer, used by raw channels and transport providers.

.. c:type:: PLMQ_TRANSPORTBUFFERLIMITS

    Buffer size and pending buffer limits returned by LmqQueryTransportBufferLimits().

.. c:type:: LMQ_MESSAGEFRAMEENUMHINT

.. c:type:: PLMQ_MESSAGEFRAMEENUMHINT

    Opaque frame enumeration state. Initialize it with LmqInitFrameEnumHint().

.. c:type:: PLMQ_MESSAGECALLBACK

    Callback function pointer for externally managed message frame data. It receives acquisition and release notifications.

Initialization and Termination
------------------------------

.. code:: cpp

    #define LMQ_CURRENT_API_VERSION MAKEWORD(1, 0)

    LMQAPI
    LmqInitialize (
        WORD VersionRequested
        );

    LMQAPI
    LmqTerminate (
        VOID
        );

Channels
--------

.. code:: cpp

    LMQAPI
    LmqCreateChannel (
        LMQ_CHANNELTYPE ChannelType,
        PLMQ_CHANNEL Channel
        );

    LMQAPI
    LmqOpenChannel (
        LMQ_CHANNEL Channel,
        LMQ_CHANNELROLE ChannelRole,
        LMQ_RECEIVEQUEUETYPE ReceiveQueueType,
        LONG ReceiveQueueCapacity
        );

    LMQAPI
    LmqChannelControl (
        LMQ_CHANNEL Channel,
        LMQ_CHANNELCONTROLCODE ControlCode,
        PVOID InputBuffer,
        ULONG InputBufferLengthBytes,
        PVOID OutputBuffer,
        ULONG OutputBufferLengthBytes,
        PULONG BytesReturned
        );

    LMQAPI
    LmqFlushChannel (
        LMQ_CHANNEL Channel,
        UINT32 TimeoutMs
        );

    LMQAPI
    LmqCloseChannel (
        LMQ_CHANNEL Channel,
        UINT32 LingerTimeoutMs
        );

    LMQAPI
    LmqDestroyChannel (
        PLMQ_CHANNEL Channel
        );

Queues
------

.. code:: cpp

    LMQAPI
    LmqAddSendQueue (
        LMQ_CHANNEL Channel,
        LMQ_SENDQUEUETYPE SendQueueType,
        LMQ_SENDQUEUEPRIORITY QueuePriority,
        LONG Capacity,
        PLMQ_SENDQUEUE SendQueue
        );

Transports
----------

.. code:: cpp

    LMQAPI
    LmqQueryTransportBufferLimits (
        PCWSTR TransportDescriptor,
        PLMQ_TRANSPORTBUFFERLIMITS BufferLimits,
        ULONG BufferLimitsSizeBytes
        );

    LMQAPI
    LmqAddTransport (
        LMQ_CHANNEL Channel,
        PCWSTR TransportDescriptor,
        SIZE_T BufferSizeBytes,
        LONG MaxPendingSendBuffers,
        LONG MaxPendingReceiveBuffers,
        UINT32 CreationFlags,
        PLMQ_TRANSPORT Transport
        );

    LMQAPI
    LmqSetTransportRole (
        LMQ_TRANSPORT Transport,
        LMQ_CHANNELROLE TransportRole
        ) LMQ_NOEXCEPT;

    LMQAPI
    LmqTransportControl (
        LMQ_TRANSPORT Transport,
        ULONG ControlCode,
        PVOID InputBuffer,
        ULONG InputBufferLengthBytes,
        PVOID OutputBuffer,
        ULONG OutputBufferLengthBytes,
        PULONG BytesReturned
        );

.. _messaging-direct-buffer-access:

Direct Buffer Access
--------------------

.. code:: cpp

    //
    // Important: the Direct Buffer Access APIs are intended for
    // advanced scenarios where the application needs to manage
    // transport buffers directly.
    //
    // These four functions are not thread-safe. Specifically, on a
    // particular transport instance, only one thread can be calling
    // GetBuffer at any given time, and then only one thread can be
    // calling SendBuffer at any given time. Moreover, buffers must
    // be sent in the order they were obtained.
    //
    // The application is responsible for synchronizing access to
    // the raw transport buffers.
    //
    // The same reasoning applies to ReceiveBuffer/DisposeBuffer.
    //
    // For most applications, the normal message posting and
    // receiving APIs are sufficient and easier to use, as they
    // allow LwMQ to manage transport buffers automatically.
    //

    LMQAPI
    LmqRawChannelGetBuffer (
        LMQ_TRANSPORT Transport,
        UINT32 TimeoutMs,
        PLMQ_TRANSPORTBUFFER* Buffer
        );

    LMQAPI
    LmqRawChannelSendBuffer (
        LMQ_TRANSPORT Transport,
        PLMQ_TRANSPORTBUFFER* Buffer,
        BOOL EraseBufferAfterSending
        );

    LMQAPI
    LmqRawChannelReceiveBuffer (
        LMQ_TRANSPORT Transport,
        UINT32 TimeoutMs,
        PLMQ_TRANSPORTBUFFER* Buffer
        );

    LMQAPI
    LmqRawChannelDisposeBuffer (
        LMQ_TRANSPORT Transport,
        PLMQ_TRANSPORTBUFFER* Buffer,
        BOOL EraseBufferBeforeDisposing
        );

Messages & Frames
-----------------

.. code:: cpp

    LMQAPI
    LmqCreateMessage (
        USHORT FrameCountHint,
        PLMQ_MESSAGE Message
        );

    LMQAPI
    LmqCreateMessageRef (
        LMQ_MESSAGE Message,
        PLMQ_MESSAGE MessageRef
        );

    LMQAPI
    LmqAppendFrame (
        LMQ_MESSAGE Message,
        PCVOID Data,
        UINT64 DataSize,
        ULONG64 Timestamp
        );

    LMQAPI
    LmqAppendStaticFrame (
        LMQ_MESSAGE Message,
        PCVOID Data,
        UINT64 DataSize,
        ULONG64 Timestamp
        );

    LMQAPI
    LmqAppendExternalFrame (
        LMQ_MESSAGE Message,
        PCVOID Data,
        UINT64 DataSize,
        ULONG64 Timestamp,
        PLMQ_MESSAGECALLBACK Callback,
        PVOID Context
        );

    LMQAPI
    LmqGetFrameCount (
        LMQ_MESSAGE Message,
        PUSHORT FrameCount,
        PUINT64 PayloadSizeBytes
        );

    LMQAPI
    LmqGetFrameData (
        LMQ_MESSAGE Message,
        USHORT FrameIndex,
        PCVOID* Data,
        PUINT64 DataSize,
        PULONG64 Timestamp,
        PLMQ_MESSAGEFRAMEENUMHINT EnumHint
        );

    LMQAPI
    LmqInitFrameEnumHint (
        _Pre_invalid_ PLMQ_MESSAGEFRAMEENUMHINT EnumHint
        );

    LMQAPI
    LmqQueryMaxInlineFrameSize (
        PUSHORT MaxInlineFrameSize
        );

    LMQAPI
    LmqDestroyUnpostedMessage (
        PLMQ_MESSAGE Message
        );

Post and Receive Messages
-------------------------

.. code:: cpp

    LMQAPI
    LmqPostMessage (
        LMQ_SENDQUEUE SendQueue,
        PLMQ_MESSAGE Message,
        UINT32 TimeoutMs
        );

    LMQAPI
    LmqPostMessageWithTag (
        LMQ_SENDQUEUE SendQueue,
        PLMQ_MESSAGE Message,
        LONG_PTR Tag,
        UINT32 TimeoutMs
        );

    LMQAPI
    LmqReceiveMessage (
        LMQ_CHANNEL Channel,
        UINT32 TimeoutMs,
        PUSHORT FrameCount,
        PUINT64 PayloadSizeBytes,
        PLMQ_MESSAGE Message
        );

    LMQAPI
    LmqDisposeReceivedMessage (
        PLMQ_MESSAGE Message
        );

Message Barriers
----------------

You can post message barriers to any send queue. When
the channel gets to a barrier in the message stream,
the barrier signals an event, or waits on a waitable
object, or both.

Advanced barriers can also call back into client
code, in three different ways:

* Simple, direct callback from the channel service thread.
* Callback through a User APC queued to a designated thread.
* Callback through a User Work Item running on a thread from the thread pool.

Callback barriers require coordination with the callback execution
context. For notification without a callback, use a signal barrier.

An auto-increment barrier adds one to a 64-bit counter that the
application owns. It does nothing else. The flags select a plain
increment followed by a store fence, or an interlocked increment, and
optionally wake one waiter or all waiters on the address of the counter,
as WakeByAddressSingle() or WakeByAddressAll() do. A barrier that the
channel releases without executing it does not change the counter.

A tagged or discarding send queue can replace or discard a barrier
before the channel processes it. The queue releases that barrier
without executing it: no signal, no wait, and no callback.

The channel hands the messages that it processed before a barrier
to its transports before the barrier executes. In the queue of the
barrier, these are the messages posted before the barrier.

When the channel closes (LmqCloseChannel()), these rules apply:

- A wait barrier stops its wait, and the channel releases the barrier.
- A signal-and-wait barrier whose signal handle is an event signals the
  event, stops its wait, and is released.
- A signal-and-wait barrier whose signal handle is a semaphore or a mutex
  keeps its wait. The wait ends when the wait handle is signaled or the
  wait times out. LmqCloseChannel() returns after that wait ends.
- The channel releases the barriers that it did not execute before the
  close. It does not execute them: no signal, no wait, and no callback.

See :doc:`../guide/barriers` for advanced workflows, local-versus-remote
completion rules, handle ownership, and timeout behavior.

LmqCreateMessageBarrier() returns E_INVALIDARG for an invalid barrier type.
LmqCreateAutoIncrementMessageBarrier() returns E_INVALIDARG for a null
counter, for a counter address that is not aligned on 8 bytes, for a flag
that LMQ_AUTOINCREMENT_FLAGS does not define, and for
LMQ_AUTOINCREMENT_WAKE_SINGLE combined with LMQ_AUTOINCREMENT_WAKE_ALL.
The counter must stay valid until the channel executes or releases the
barrier. See :doc:`../guide/barrier-autoincrement`.

.. code:: cpp

    //
    // Barrier creation.
    //

    LMQAPI
    LmqCreateMessageBarrier (
        LMQ_MESSAGEBARRIERTYPE MessageBarrierType,
        HANDLE SignalHandle,
        HANDLE WaitHandle,
        UINT32 WaitTimeoutMs,
        PLMQ_MESSAGEBARRIER MessageBarrier
        );

    typedef VOID(REENTRANT_CALLBACK* PLMQ_MESSAGEBARRIERCALLBACK) (
        ULONG_PTR Context
        ) LMQ_NOEXCEPT;

    LMQAPI
    LmqCreateCallbackMessageBarrier (
        PLMQ_MESSAGEBARRIERCALLBACK Callback,
        ULONG_PTR Context,
        PLMQ_MESSAGEBARRIER MessageBarrier
        ) LMQ_NOEXCEPT;

    LMQAPI
    LmqCreateApcMessageBarrier (
        HANDLE ThreadHandle,
        PLMQ_MESSAGEBARRIERCALLBACK Callback,
        ULONG_PTR Context,
        QUEUE_USER_APC_FLAGS Flags,
        PLMQ_MESSAGEBARRIER MessageBarrier
        );

    LMQAPI
    LmqCreateUserWorkItemMessageBarrier (
        PLMQ_MESSAGEBARRIERCALLBACK Callback,
        ULONG_PTR Context,
        ULONG Flags,
        PLMQ_MESSAGEBARRIER MessageBarrier
        );

    typedef enum _LMQ_AUTOINCREMENT_FLAGS
    {
        LMQ_AUTOINCREMENT_NONE = 0x00000000,        // Plain increment, then a store fence.
        LMQ_AUTOINCREMENT_INTERLOCKED = 0x00000001, // Interlocked increment.
        LMQ_AUTOINCREMENT_WAKE_SINGLE = 0x00000002, // Wake one waiter on the address.
        LMQ_AUTOINCREMENT_WAKE_ALL = 0x00000004     // Wake every waiter on the address.
    }
    LMQ_AUTOINCREMENT_FLAGS;

    LMQAPI
    LmqCreateAutoIncrementMessageBarrier (
        PUINT64 Counter,
        UINT32 Flags,
        PLMQ_MESSAGEBARRIER MessageBarrier
        );

    //
    // Barrier posting.
    //

    LMQAPI
    LmqPostMessageBarrier (
        LMQ_SENDQUEUE SendQueue,
        PLMQ_MESSAGEBARRIER MessageBarrier,
        UINT32 TimeoutMs
        );

    LMQAPI
    LmqPostMessageBarrierWithTag (
        LMQ_SENDQUEUE SendQueue,
        PLMQ_MESSAGEBARRIER MessageBarrier,
        LONG_PTR Tag,
        UINT32 TimeoutMs
        );

    //
    // Barrier destruction (in case posting failed).
    //

    LMQAPI
    LmqDestroyUnpostedMessageBarrier (
        PLMQ_MESSAGEBARRIER MessageBarrier
        );

Initialization and Termination
==============================

Macros
------

.. c:macro:: LMQ_CURRENT_API_VERSION

Functions
---------

.. c:function:: LMQAPI LmqInitialize(WORD VersionRequested)

    Initializes the messaging component.

    :param VersionRequested: Pass the supplied LMQ_CURRENT_API_VERSION macro.

    .. note:: Call this function before other messaging functions. Initialize
       messaging independently of the cache, storage, and hashing components.
       Match each successful initialization with a call to LmqTerminate().

    .. note:: The first call performs the one-time initialization of the
       library. If that initialization fails, the function returns its error.

.. c:function:: LMQAPI LmqTerminate()

    Shuts down the messaging component.

    .. note:: Call this function once for each call to LmqInitialize().

.. code:: cpp

    #include <api-lwmq-messaging.h>

    HRESULT hr = LmqInitialize(LMQ_CURRENT_API_VERSION);

    // ...

    hr = LmqTerminate();

Messages
========

A message contains zero or more data frames. The application holds a
message reference and follows the ownership rules of each operation.
A successful post transfers that reference to the channel. A failed post
leaves it with the caller.

Thread exit alone does not invalidate owned message data. Channel and
transport lifetime rules still apply. See :doc:`../transports/inproc` for
in-process ownership rules.

.. code:: cpp

    //
    // General idea with most error checking
    // and details omitted for clarity.
    //

    LMQ_MESSAGE Message;

    hr = LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT,
                          &Message);

    hr = LmqAppendFrame(Message,
                        MessageContent,
                        MessageSize,
                        Timestamp);

    //
    // Queue the message for sending. After a successful call, the
    // application can't access the message anymore as the
    // ownership has been transferred to LwMQ, and it will
    // be released after asynchronous processing.
    //

    if (FAILED(LmqPostMessage(SendQueue,
                              &Message,
                              TimeoutMs)))
    {
        //
        // Messages that failed to post can be retried or
        // must be destroyed to free their resources.
        //

        LmqDestroyUnpostedMessage(&Message);
    }

Types
-----

.. c:type:: LMQ_MESSAGE;

    An opaque message instance.

Functions
---------

.. c:function:: LMQAPI LmqCreateMessage(USHORT FrameCountHint, PLMQ_MESSAGE Message)

    Creates a new message instance.

    :param FrameCountHint: A hint for the number of frames that you will add to the message. For most applications, pass LMQ_MESSAGEFRAMECOUNT_DEFAULT.

    :param Message: A pointer to a variable that receives the created message instance.

    .. note:: FrameCountHint reserves space for the expected frame count. The message can grow beyond that count. Pass LMQ_MESSAGEFRAMECOUNT_DEFAULT when the count is unknown.

.. code:: cpp

    LMQ_MESSAGE Message;

    HRESULT hr = LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT,
                                  &Message);

.. c:function:: LMQAPI LmqCreateMessageRef(LMQ_MESSAGE Message, PLMQ_MESSAGE MessageRef)

    :param Message: The message to create a reference from.

    :param MessageRef: A pointer to a variable that receives the created message reference. The reference shares the data frames of the original message, and its lifetime is independent of the lifetime of the original message.

    .. note:: Create a separate reference before posting when the application needs to retain the message or post it to another channel. Posting transfers only the supplied reference. Destroy each reference that will not be posted with LmqDestroyUnpostedMessage(). Shared frame data must still meet the lifetime rules of static and external frames.

.. code:: cpp

    LMQ_MESSAGE MessageRef;

    HRESULT hr = LmqCreateMessageRef(Message,
                                     &MessageRef);

.. c:function:: LMQAPI LmqAppendFrame(LMQ_MESSAGE Message, PCVOID Data, UINT64 DataSize, ULONG64 Timestamp)

    :param Message: The message to append the frame to.

    :param Data: A pointer to the frame data. The function copies the data into the message: the caller can free or reuse it after the function returns.

    :param DataSize: The size of the frame data in bytes.

    :param Timestamp: An explicit timestamp, or LMQ_TIMESTAMP_NONE, LMQ_TIMESTAMP_USE_SYSTEMTIME, or LMQ_TIMESTAMP_USE_SYSTEMTIME_PRECISE. The last two request a timestamp from the corresponding Windows system-time clock. Clock resolution depends on Windows and the system.

    .. note:: An explicit timestamp uses Windows NT time: a 64-bit count
       of 100-nanosecond intervals since January 1, 1601, in UTC. Time-zone
       and daylight-saving settings leave this value unchanged.

.. code:: cpp

    HRESULT hr = LmqAppendFrame(Message,
                                "Hello, World!", // Copied.
                                13,
                                LMQ_TIMESTAMP_NONE);

.. c:function:: LMQAPI LmqAppendStaticFrame(LMQ_MESSAGE Message, PCVOID Data, UINT64 DataSize, ULONG64 Timestamp)

    :param Message: The message to append the frame to.

    :param Data: Pointer to borrowed frame data. Keep the data valid and
       unchanged for the lifetime of the destination channel and all message
       references created from it. LwMQ can read it asynchronously. Use
       LmqAppendFrame() to copy data that the application will reuse or release
       after the call.

    :param DataSize: Size of the borrowed frame data in bytes.

    :param Timestamp: An optional timestamp associated with the frame. See the Timestamp parameter of LmqAppendFrame() for important details.

.. code:: cpp

    HRESULT hr = LmqAppendStaticFrame(Message,
                                      "Hello, World!",
                                      13,
                                      LMQ_TIMESTAMP_USE_SYSTEMTIME);

.. c:function:: LMQAPI LmqAppendExternalFrame(LMQ_MESSAGE Message, PCVOID Data, UINT64 DataSize, ULONG64 Timestamp, PLMQ_MESSAGECALLBACK Callback, PVOID Context)

    :param Message: The message to append the frame to.

    :param Data: Pointer to borrowed frame data. The data is read-only: LwMQ
       reads it and the callback releases it without changing it. Keep it
       valid until RELEASE_DATA. If the callback is null, follow the
       static-frame lifetime rules.

    :param DataSize: Size of the borrowed frame data in bytes.

    :param Timestamp: An optional timestamp associated with the frame. See the Timestamp parameter of LmqAppendFrame() for important details.

    :param Callback: Optional callback for the borrowed data. LmqAppendExternalFrame() calls it with ACQUIRE_DATA during append and returns a failure if acquisition fails. After successful acquisition, LwMQ calls RELEASE_DATA when it no longer needs the data, including rollback if append later fails. Keep the data valid until release. If the callback is null, follow the data-lifetime rules of LmqAppendStaticFrame().

    :param Context: An optional user-defined context pointer or value that LwMQ passes to the callback function.

    .. note::

       ``LmqDestroyChannel()`` releases the channel's references to posted
       messages before it returns. Application-held references from
       ``LmqCreateMessageRef()`` can keep the frames alive after channel
       destruction. Keep the callback code, context, and data valid until
       ``RELEASE_DATA`` has run. The callback can run on an API caller's
       thread or on a channel thread.

.. code:: cpp

    //
    // From <api-lwmq-messaging.h>
    //

    typedef enum _LQM_MESSAGECALLBACKREASON
    {
        ACQUIRE_DATA,
        RELEASE_DATA
    }
    LQM_MESSAGECALLBACKREASON;

    typedef HRESULT(REENTRANT_CALLBACK* PLMQ_MESSAGECALLBACK) (
                    LQM_MESSAGECALLBACKREASON Reason,
                    PCVOID Data,
                    UINT64 DataSize,
                    PVOID Context) LMQ_NOEXCEPT;

    //
    // Example of appending an external frame with a callback to
    // release the data when the message is no longer needed by
    // the communication channel.
    //

    HRESULT hr = LmqAppendExternalFrame(Message,
                                        DataBuffer,
                                        DataBufferSizeBytes,
                                        LMQ_TIMESTAMP_NONE,
                                        CallbackFunction,
                                        CallbackContext);

.. c:function:: LMQAPI LmqGetFrameCount(LMQ_MESSAGE Message, PUSHORT FrameCount, PUINT64 PayloadSizeBytes)

    :param Message: The message to query.

    :param FrameCount: A pointer to a variable that receives the number of frames in the message.

    :param PayloadSizeBytes: An optional pointer to a variable that receives the total size of all frame payloads in bytes.

.. code:: cpp

    USHORT FrameCount;
    UINT64 PayloadSizeBytes;

    HRESULT hr = LmqGetFrameCount(Message,
                                  &FrameCount,
                                  &PayloadSizeBytes);

.. c:function:: LMQAPI LmqGetFrameData(LMQ_MESSAGE Message, USHORT FrameIndex, PCVOID* Data, PUINT64 DataSize, PULONG64 Timestamp, PLMQ_MESSAGEFRAMEENUMHINT EnumHint)

    :param Message: The message to query.

    :param FrameIndex: The zero-based index of the frame to query.

    :param Data: A pointer to a variable that receives a pointer to the frame data in the message. The data is read-only, and the message owns it. The caller must not change or free it.

    :param DataSize: A pointer to a variable that receives the size of the frame data in bytes.

    :param Timestamp: An optional pointer to a variable that receives the timestamp of the frame. The value is zero if the frame has no timestamp. See the Timestamp parameter of LmqAppendFrame() for important details.

    :param EnumHint: An optional pointer to an enumeration hint structure. The hint makes the enumeration of several frames of a message faster. Initialize it with LmqInitFrameEnumHint() before the first use. The hint stays valid for the calls to LmqGetFrameData() for the same message. It stops being valid when the message is destroyed, or when LmqInitFrameEnumHint() initializes the same hint structure again.

.. code:: cpp

        PCVOID Data{};
        UINT64 DataSizeBytes;
        ULONG64 Timestamp;

        HRESULT hr = LmqGetFrameData(Message,
                                     FrameIndex,
                                     &Data,
                                     &DataSizeBytes,
                                     &Timestamp,
                                     nullptr); // Hint not used.

.. c:function:: LMQAPI LmqInitFrameEnumHint(PLMQ_MESSAGEFRAMEENUMHINT EnumHint)

    :param EnumHint: A pointer to an opaque enumeration hint structure to initialize.

.. code:: cpp

    PCVOID Data{};
    UINT64 DataSizeBytes;
    ULONG64 Timestamp;
    LMQ_MESSAGEFRAMEENUMHINT EnumHint;

    HRESULT hr = LmqInitFrameEnumHint(&EnumHint);

    // ...

    hr = LmqGetFrameData(Message,
                         FrameIndex,
                         &Data,
                         &DataSizeBytes,
                         &Timestamp,
                         &EnumHint);

.. note:: The enumeration hint is optional. Initialize it before use, and do not use the same hint with a different message without reinitializing it.

.. c:function:: LMQAPI LmqQueryMaxInlineFrameSize(PUSHORT MaxInlineFrameSize)

    :param MaxInlineFrameSize: A pointer to a variable that receives the maximum frame payload size, in bytes, that the message stores "inline". An inline frame needs no additional internal memory allocation.

    .. note:: This informational value depends on the LwMQ build. Larger frames remain valid subject to the message and transport limits.

.. code:: cpp

    USHORT MaxInlineFrameSizeBytes;

    HRESULT hr = LmqQueryMaxInlineFrameSize(&MaxInlineFrameSizeBytes);

.. c:function:: LMQAPI LmqDestroyUnpostedMessage(PLMQ_MESSAGE Message)

    Destroys an application-owned, unposted message or message reference.
    Use it to release a message after an error or when cancelling a post.

    :param Message: A pointer to the message to destroy. The function sets the pointer to NULL before it returns.

    .. note:: A successful post transfers the supplied reference to LwMQ.
       LwMQ releases it after use. The application releases each unposted
       reference with this function. This includes references retained after
       a failed post.

.. code:: cpp

    LMQ_MESSAGE Message;

    HRESULT hr = LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT,
                                  &Message);

    if (SUCCEEDED(hr))
    {
        //
        // Message creation succeeded. A later step can
        // fail. For example, you could
        // not acquire the data to send, or you changed
        // your mind about sending the message.
        //
        // In this case you must destroy the message to
        // free its memory resources, since the message
        // will not be handed out to LwMQ and thus will
        // not be automatically destroyed.
        //

        if (SOME_ERROR_CONDITION)
        {
            //
            // The message that will never be sent.
            //

            hr = LmqDestroyUnpostedMessage(&Message);
        }
    }

Channels
========

Types
-----

.. c:type:: PLMQ_CHANNEL

    A pointer to an opaque channel handle, used to return or destroy an instance.

.. cpp:type:: LMQ_CHANNELTYPE

    An enumerated type for the type of a communication channel.

.. code:: cpp

    typedef enum _LMQ_CHANNELTYPE
    {
        LMQ_CHANNELTYPE_ONE_TO_ONE       = 0x00000001,
        LMQ_CHANNELTYPE_ONE_TO_MANY,
        LMQ_CHANNELTYPE_MANY_TO_ONE,
        LMQ_CHANNELTYPE_MANY_TO_MANY,
        LMQ_CHANNELTYPE_ROUND_ROBIN,
        LMQ_CHANNELTYPE_BROADCAST,

        LMQ_CHANNELTYPE_RAW_ONE_TO_ONE   = 0x00008001,
        LMQ_CHANNELTYPE_RAW_ONE_TO_MANY,
        LMQ_CHANNELTYPE_RAW_MANY_TO_ONE,
        LMQ_CHANNELTYPE_RAW_MANY_TO_MANY,
        LMQ_CHANNELTYPE_RAW_ROUND_ROBIN,
        LMQ_CHANNELTYPE_RAW_BROADCAST,

        LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE = 0x00080001
    }
    LMQ_CHANNELTYPE;

``ONE_TO_ONE`` and ``MANY_TO_ONE`` are application message endpoints. Their
raw variants give the application direct buffer access. At open, these
limits apply:

- 1:1 accepts at most one receive-capable and one send-capable transport.
- n:1 accepts several receiving transports and at most one sending
  transport.

A duplex transport counts in both directions. Send-only and receive-only
application endpoints are valid. A multicast transport can serve many
network receivers without more local ports. See
:doc:`../guide/channel-types` for channel types and topology diagrams.

``ONE_TO_MANY`` and ``RAW_ONE_TO_MANY`` accept at most one receive-capable
transport. They forward its buffers to every other send-capable port. A
duplex ingress is valid. Every other port must be send-only.
``MANY_TO_MANY`` and ``RAW_MANY_TO_MANY`` forward every ingress to every
other send-enabled port. All four forwarding types operate on opaque
buffers. They forward opaque buffers directly. ``MANY_TO_MANY`` also supports
optional local message send
queues. The raw names identify raw payloads. Both variants use the same
forwarding path and do not check the payload format. See
:doc:`../guide/switch` for configuration, backpressure, and examples. The
enum names above omit the ``LMQ_CHANNELTYPE_`` prefix.

``ROUND_ROBIN`` and ``BROADCAST`` are application endpoints with several
peers. Each transport of the channel is one peer, and the channel accepts
any number of sending and receiving transports. A received message records
the peer it came from (``LmqGetMessagePeer()``).

- ``ROUND_ROBIN`` sends each message to one peer: the peer that the message
  is addressed to (``LmqSetMessagePeer()``), or, for ``LMQ_PEER_ANY``, the
  next peer that has a free buffer. When no peer has a free buffer, an
  ``LMQ_PEER_ANY`` message waits for the first peer that frees one, and the
  messages posted after it wait too. The post of a message without a
  destination fails. A message addressed to a peer that has no free buffer
  waits for that peer, in order, and does not hold up the other peers.
- ``BROADCAST`` sends each message to every peer. A peer that has no free
  buffer misses the message, which is counted, unless the broadcast policy
  is ``LMQ_BROADCASTPOLICY_BLOCK``.

A peer is either a transport that the application adds, or a peer that
connects to a listener transport of the channel
(``LMQ_TRANSPORTCREATIONFLAGS_LISTENER``) and that the peer callback of the
channel admits (``LMQ_CHANNELCONTROLCODE_PEERCALLBACK``).

``RAW_ROUND_ROBIN`` and ``RAW_BROADCAST`` give the application the buffers of
several peers. The application names each peer by its ``LMQ_PEER`` and moves
its buffers with ``LmqRawChannelGetPeerBuffer()``,
``LmqRawChannelSendPeerBuffer()``, ``LmqRawChannelReceivePeerBuffer()`` and
``LmqRawChannelDisposePeerBuffer()`` (see "Raw Channels of Several Peers"
below). ``RAW_ROUND_ROBIN`` adds the round-robin get (``LMQ_PEER_ANY``);
``RAW_BROADCAST`` adds ``LmqRawChannelBroadcast()``. Both take listeners. See
:doc:`../guide/channel-types` for listeners, topics, subscriptions, and
complete programs.

.. cpp:type:: LMQ_CHANNELROLE

    An enumerated type for the role of a communication channel when it is open.

.. code:: cpp

    typedef enum _LMQ_CHANNELROLE
    {
        LMQ_CHANNELROLE_CLIENT = 1,
        LMQ_CHANNELROLE_SERVER
    }
    LMQ_CHANNELROLE;

.. cpp:type:: LMQ_RECEIVEQUEUETYPE

    An enumerated type for the type of receive queue for incoming messages, when you add one or more transports as receivers.

.. code:: cpp

    typedef enum _LMQ_RECEIVEQUEUETYPE
    {
        LMQ_RECEIVEQUEUETYPE_NA,
        LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
        LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED,
        LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST,
        LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_NEWEST
    }
    LMQ_RECEIVEQUEUETYPE;

.. cpp:type:: LMQ_CHANNELCONTROLCODE

    An enumerated type for the control codes of the control operations on a communication channel.

.. code:: cpp

    typedef enum _LMQ_CHANNELCONTROLCODE
    {
        LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR,
        LMQ_CHANNELCONTROLCODE_SERVICETHREADGROUPAFFINITY,
        LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE,
        LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
        LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS,
        LMQ_CHANNELCONTROLCODE_GETFORWARDINGSTATISTICS,
        LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT,
        LMQ_CHANNELCONTROLCODE_ROUNDROBINPOLICY,
        LMQ_CHANNELCONTROLCODE_BROADCASTPOLICY,
        LMQ_CHANNELCONTROLCODE_MAXPEERS,
        LMQ_CHANNELCONTROLCODE_PEERCALLBACK,
        LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS,
        LMQ_CHANNELCONTROLCODE_GETPEERINFO,
        LMQ_CHANNELCONTROLCODE_FINDPEER,
        LMQ_CHANNELCONTROLCODE_DISCONNECTPEER,
        LMQ_CHANNELCONTROLCODE_SETPEERGATE,
        LMQ_CHANNELCONTROLCODE_GETTRANSPORTPEER,
        LMQ_CHANNELCONTROLCODE_GETRECEIVEEVENT,
        LMQ_CHANNELCONTROLCODE_ADDPEER,
        LMQ_CHANNELCONTROLCODE_MAXPARKEDMESSAGES,
        LMQ_CHANNELCONTROLCODE_PEERSTATEEVENTCAPACITY,
        LMQ_CHANNELCONTROLCODE_GETPEERSTATEEVENT,
        LMQ_CHANNELCONTROLCODE_READPEERSTATEEVENTS,
        LMQ_CHANNELCONTROLCODE_GETPEERSTATES
    }
    LMQ_CHANNELCONTROLCODE;

    #define LMQ_DEFAULT_MAX_PEERS 64
    #define LMQ_MAX_PEERS 65536

``MAXPEERS`` takes a ``ULONG`` input from 1 to ``LMQ_MAX_PEERS``, the largest
number of peers of a round-robin or broadcast channel, its added transports
included, and optionally returns the previous value. The default is
``LMQ_DEFAULT_MAX_PEERS``. A listener refuses the peers that arrive when the
channel has that many peers, and counts them in ``PeersRefused``.

``PEERCALLBACK`` takes an ``LMQ_PEERCALLBACKREGISTRATION``. A round-robin or
broadcast channel with a listener transport does not open without it. Set
both codes before the channel is opened.

``ENUMERATEPEERS``, ``GETPEERINFO`` and ``FINDPEER`` describe the peers of an
open round-robin or broadcast channel:

- ``ENUMERATEPEERS`` takes an optional ``LMQ_PEER`` input, the last peer that
  the previous call returned; no input, or ``LMQ_PEER_NONE``, starts with the
  first peer. The output is an array of ``LMQ_PEER`` with room for one peer
  at least. The call writes the peers of the channel (its transports and the
  peers that its listeners admitted) in the order of their index, and sets
  ``BytesReturned``, which is required, to the size it wrote. It returns
  ``S_FALSE`` when more peers follow: call it again with the last peer
  returned. A peer that leaves between two calls is not returned again; a
  peer that arrives meanwhile can be returned or not.
- ``GETPEERINFO`` takes an ``LMQ_PEER`` input and returns an ``LMQ_PEERINFO``.
  It fails with ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)`` when the
  peer left.
- ``FINDPEER`` takes the address of a peer as input, as the peer callback
  received it, from 1 to ``LMQ_MAX_PEER_ADDRESS_BYTES`` bytes, and returns
  the ``LMQ_PEER`` of the admitted peer with that address. When several
  admitted peers have the address (several connections of one VM to one
  ``hvsocket://`` service), it returns the one with the lowest index. It
  fails with ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` when no admitted peer
  has the address, and with ``E_INVALIDARG`` on a channel without a listener.

``DISCONNECTPEER``, ``SETPEERGATE`` and ``GETTRANSPORTPEER`` act on the
peers of an open round-robin or broadcast channel, message or raw. Do not
call ``DISCONNECTPEER`` or ``SETPEERGATE`` from the peer callback.

- ``DISCONNECTPEER`` takes the ``LMQ_PEER`` of a peer that a listener
  admitted, or that the application dialed. The peer leaves: its ``LMQ_PEER`` fails from the return of the
  call, the messages that wait for it are dropped and counted in
  ``MessagesDroppedPeerGone``, its connection is closed, and the peer
  callback reports ``LMQ_PEEREVENT_LEAVE`` with
  ``HRESULT_FROM_WIN32(ERROR_REQUEST_ABORTED)``. What was sent to the peer
  before the call arrives or not. The call fails with
  ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)`` for a peer that left, and
  with ``E_INVALIDARG`` for a transport that the application added. An LwMQ
  client connects again after a lost connection: it arrives as a new peer,
  which the peer callback decides on again. A dialed peer does not come back:
  dial it again to add it again.
- ``SETPEERGATE`` takes an ``LMQ_PEERGATE`` and opens or closes the gate of a
  peer, admitted or added. A peer whose gate is closed takes no part in the
  shared traffic of the channel: round-robin messages with ``LMQ_PEER_ANY``,
  broadcast messages, the round-robin get of a raw channel, and
  ``LmqRawChannelBroadcast()``. The traffic addressed to the peer, and the
  traffic it sends, flow as usual. A peer that the peer callback admits with
  ``LMQ_PEERADMISSION_ALLOW_GATED`` starts with its gate closed; every other
  peer starts with its gate open. ``GETPEERINFO`` reports a closed gate
  with ``LMQ_PEERINFO_FLAG_GATED``.
- ``GETTRANSPORTPEER`` takes the ``LMQ_TRANSPORT`` of a transport that the
  application added (not a listener) and returns its ``LMQ_PEER``.
- ``GETRECEIVEEVENT`` takes no input and returns a ``HANDLE`` (output length
  ``sizeof(HANDLE)``) on a raw round-robin or broadcast channel, or on a
  message channel with a receive queue (not an IPC direct channel), once open:
  an auto-reset event that the channel owns. Do not close it; it is valid
  until ``LmqDestroyChannel()``, across a close and an open. See "Waiting on
  Several Channels" below.
- ``ADDPEER`` takes an ``LMQ_ADDPEER`` and returns the ``LMQ_PEER`` of a peer
  that the channel dials, on a round-robin or broadcast channel, raw or
  message, once open. See "Dialing Peers" below.
- ``MAXPARKEDMESSAGES`` takes a ``ULONG`` input, 1 at least, before the channel
  is opened: the largest number of messages that a round-robin message channel
  parks for one peer. A message addressed to a peer that has no free buffer
  waits for that peer, in order. When a peer has that many parked messages,
  the channel drops each further message addressed to it and counts it in
  ``MessagesDroppedNoBuffer``. The default is
  ``LMQ_DEFAULT_MAX_PARKED_MESSAGES``. ``LMQ_PEERINFO`` reports
  ``MessagesParked``.
- ``PEERSTATEEVENTCAPACITY``, ``GETPEERSTATEEVENT``, ``READPEERSTATEEVENTS``
  and ``GETPEERSTATES`` report the connection state of the peers. See
  "Peer Connection State" below.

.. code:: cpp

    typedef struct _LMQ_PEERGATE
    {
        LMQ_PEER Peer;
        BOOL Open;
        ULONG Reserved;     // Zero
    }
    LMQ_PEERGATE, *PLMQ_PEERGATE;

Dialing Peers
^^^^^^^^^^^^^

A round-robin or broadcast channel connects to peers that the application
names while the channel runs (``LMQ_CHANNELCONTROLCODE_ADDPEER``), for
example the instances of a service that a locator resolves. A listener lets
peers connect to the channel; a dialed peer is the other direction.

- The input names the peer as ``LmqAddTransport()`` does: a descriptor, a
  buffer size, the send and receive buffer counts, and the creation flags
  (``LMQ_TRANSPORTCREATIONFLAGS_SEND``, ``RECEIVE`` or ``SENDRECEIVE``, and
  ``LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER``). ``Controls`` lists transport
  control codes, applied in order to the new transport before it opens, such
  as the server name that validates a TLS certificate
  (``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEVALIDATION``). A failed control
  fails the call.
- The channel creates a client transport, opens it and returns its
  ``LMQ_PEER``. The peer connects, and connects again after a lost
  connection; its ``LMQ_PEER`` stays valid across connections.
- The peer takes a slot of the channel (``LMQ_CHANNELCONTROLCODE_MAXPEERS``):
  the call fails with ``E_BOUNDS`` when none is free. It takes part in the
  shared traffic unless ``LMQ_ADDPEER_FLAG_GATED`` starts it with its gate
  closed. ``GETPEERINFO`` reports it with ``LMQ_PEERINFO_FLAG_DIALED``.
- The peer callback does not report the arrival of a dialed peer. It reports
  its departure: after ``DISCONNECTPEER``, with
  ``HRESULT_FROM_WIN32(ERROR_REQUEST_ABORTED)``, and after a failure of its
  transport for good, such as a server certificate that fails validation,
  with that failure. ``Listener`` is null in these calls. A channel that only
  dials needs no peer callback.
- A raw round-robin or broadcast channel can open without a transport and
  only dial. A message channel needs a transport or a listener, and a dialed
  peer that sends needs a buffer of at least the largest message of the
  channel.

Peer Connection State
^^^^^^^^^^^^^^^^^^^^^

A round-robin or broadcast channel reports the connection of each of its peers
as a state and as a stream of events.

- A peer that a listener admitted is ``LMQ_PEERSTATE_CONNECTED`` when it is
  admitted, and ``LMQ_PEERSTATE_REMOVED`` when it leaves. A peer that the
  application dialed (``ADDPEER``), or added as a client transport, is
  ``LMQ_PEERSTATE_DISCONNECTED`` until it connects, becomes connected again
  after a lost connection, and is ``LMQ_PEERSTATE_REMOVED`` when it leaves the
  channel (``DISCONNECTPEER``, a failure of its transport for good, or the
  close of the channel).
- ``ConnectionGeneration`` counts the connections of a peer: zero before the
  first one, then one more for each connection.
- ``Reason`` is ``S_OK`` for a connection, the reason for a disconnection, and
  the reason of ``LMQ_PEEREVENT_LEAVE`` for a removal.
- The channel can report the connection of a dialed peer before ``ADDPEER``
  returns its ``LMQ_PEER``. The events are separate from the peer callback,
  which keeps reporting admissions and departures only.

``PEERSTATEEVENTCAPACITY`` takes a ``ULONG`` input from 0 to
``LMQ_MAX_PEER_STATE_EVENTS``, before the channel is opened: the capacity of
the event queue, and optionally returns the previous value. Zero, the default,
queues no events; ``GETPEERSTATES`` works without them.

``GETPEERSTATEEVENT`` takes no input and returns a ``HANDLE`` (output length
``sizeof(HANDLE)``), once the channel is open: a manual-reset event that the
channel owns and closes with the channel. It is set while the queue holds
events and clear after a read that emptied the queue. Wait on it together with
other handles, then read the events.

``READPEERSTATEEVENTS`` takes no input. The output is an array of
``LMQ_PEERSTATEEVENT`` with room for one event at least. The call removes the
oldest events from the queue, writes as many as fit, and sets
``BytesReturned``, which is required, to the size it wrote. It returns
``S_FALSE`` when events remain. Events have consecutive ``Sequence`` numbers,
starting at 1. When the queue is full, the channel drops its oldest event for
each new one: the next event read carries
``LMQ_PEERSTATEEVENT_FLAG_OVERFLOW``. After an overflow, read the states of all
peers with ``GETPEERSTATES`` and apply the events with a greater ``Sequence``
than the snapshot.

``GETPEERSTATES`` takes an optional ``LMQ_PEER`` input, the last peer of the
previous call, as ``ENUMERATEPEERS`` does. The output is an
``LMQ_PEERSTATESNAPSHOT`` followed by an array of ``LMQ_PEERSTATEINFO`` with
room for one element at least. It gives the state of the peers of the channel
in the order of their index, as one view: ``Sequence`` is the ``Sequence`` of
the last event that the states include. ``BytesReturned``, which is required,
receives the size written. The call returns ``S_FALSE`` when more peers follow.

.. code:: cpp

    #define LMQ_MAX_PEER_STATE_EVENTS               65536

    typedef enum _LMQ_PEERSTATE
    {
        LMQ_PEERSTATE_DISCONNECTED = 0,
        LMQ_PEERSTATE_CONNECTED = 1,
        LMQ_PEERSTATE_REMOVED = 2
    }
    LMQ_PEERSTATE;

    #define LMQ_PEERSTATEEVENT_FLAG_OVERFLOW        0x00000001

    typedef struct _LMQ_PEERSTATEEVENT
    {
        UINT64 Sequence;
        LMQ_PEER Peer;
        UINT64 ConnectionGeneration;
        HRESULT Reason;
        ULONG State;                // LMQ_PEERSTATE
        ULONG Flags;                // LMQ_PEERSTATEEVENT_FLAG_*
        ULONG Reserved;
    }
    LMQ_PEERSTATEEVENT, *PLMQ_PEERSTATEEVENT;

    typedef struct _LMQ_PEERSTATEINFO
    {
        LMQ_PEER Peer;
        UINT64 ConnectionGeneration;
        ULONG State;                // LMQ_PEERSTATE
        ULONG Reserved;
    }
    LMQ_PEERSTATEINFO, *PLMQ_PEERSTATEINFO;

    typedef struct _LMQ_PEERSTATESNAPSHOT
    {
        UINT64 Sequence;
        ULONG Count;                // The LMQ_PEERSTATEINFO elements that follow
        ULONG Reserved;
    }
    LMQ_PEERSTATESNAPSHOT, *PLMQ_PEERSTATESNAPSHOT;

.. code:: cpp

    typedef struct _LMQ_PEERTRANSPORTCONTROL
    {
        ULONG ControlCode;
        ULONG InputBufferLengthBytes;
        PVOID InputBuffer;
    }
    LMQ_PEERTRANSPORTCONTROL, *PLMQ_PEERTRANSPORTCONTROL;

    #define LMQ_ADDPEER_FLAG_GATED                  0x00000001

    typedef struct _LMQ_ADDPEER
    {
        PCWSTR Descriptor;
        SIZE_T BufferSizeBytes;
        LONG SendBufferCount;
        LONG ReceiveBufferCount;
        UINT32 CreationFlags;
        UINT32 Flags;
        const LMQ_PEERTRANSPORTCONTROL* Controls;   // Optional
        ULONG ControlCount;
        ULONG Reserved;                             // Zero
    }
    LMQ_ADDPEER, *PLMQ_ADDPEER;

``ROUNDROBINPOLICY`` and ``BROADCASTPOLICY`` take a ``ULONG`` input, an
``LMQ_ROUNDROBINPOLICY`` or ``LMQ_BROADCASTPOLICY`` value, and optionally
return the previous value. Set them before the channel is opened, on a
channel of the matching type. ``BROADCASTPOLICY`` also applies to a
forwarding channel with a listener: it decides for the peers that the
listener admits (see :doc:`../guide/switch`).

.. cpp:type:: LMQ_ROUNDROBINPOLICY

.. code:: cpp

    typedef enum _LMQ_ROUNDROBINPOLICY
    {
        LMQ_ROUNDROBINPOLICY_MESSAGE = 0,
        LMQ_ROUNDROBINPOLICY_BUFFER = 1
    }
    LMQ_ROUNDROBINPOLICY;

``MESSAGE``, the default, sends each round-robin message to the next ready
peer. ``BUFFER`` fills the open buffer of one peer before it moves to the
next peer: more messages share a buffer, and the balance between peers is
coarser.

.. cpp:type:: LMQ_BROADCASTPOLICY

.. code:: cpp

    typedef enum _LMQ_BROADCASTPOLICY
    {
        LMQ_BROADCASTPOLICY_DROP = 0,
        LMQ_BROADCASTPOLICY_BLOCK = 1
    }
    LMQ_BROADCASTPOLICY;

``DROP``, the default, skips a peer that has no free buffer for that
message and counts it in ``MessagesDroppedNoBuffer``. ``BLOCK`` waits for a
buffer of every peer: the slowest peer sets the pace of the channel.

.. c:struct:: LMQ_CHANNELFORWARDINGSTATISTICS

    Traffic totals and configured port counts for a forwarding channel.

.. code:: cpp

    typedef struct _LMQ_CHANNELFORWARDINGSTATISTICS
    {
        UINT64 ReceivedBuffers;
        UINT64 ReceivedBytes;
        UINT64 SubmittedBuffers;
        UINT64 SubmittedBytes;
        ULONG IngressTransports;
        ULONG EgressTransports;
    }
    LMQ_CHANNELFORWARDINGSTATISTICS;

Pass this structure to ``LmqChannelControl()`` with
``LMQ_CHANNELCONTROLCODE_GETFORWARDINGSTATISTICS``. Its Windows x64 size
is 40 bytes and its alignment is 8 bytes.

.. c:struct:: LMQ_CHANNELSTATISTICS

    A structure that receives the counters of a channel, or the share of one of its transports, returned by LMQ_CHANNELCONTROLCODE_GETSTATISTICS. The counters cover the full life of the channel: they are not reset when the channel is opened again. Reserved is zero.

.. code:: cpp

    typedef struct _LMQ_CHANNELSTATISTICS
    {
        //
        // Messages dropped for a transport because the complete message did
        // not fit its buffer. A peer can have a smaller buffer capacity.
        //

        UINT64 MessagesDroppedNotFittingBuffer;

        //
        // Malformed received buffers discarded without delivering their messages.
        //

        UINT64 BuffersDiscardedMalformed;

        //
        // Received messages discarded because their payload exceeded the maximum
        // (LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE) or their frame count
        // exceeded the maximum (LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT).
        //

        UINT64 MessagesDiscardedTooLarge;

        //
        // Messages that a broadcast channel did not send to a peer that had
        // no free buffer (LMQ_BROADCASTPOLICY_DROP).
        //

        UINT64 MessagesDroppedNoBuffer;

        //
        // Messages addressed to a peer that left after the post. They are
        // never sent to another peer.
        //

        UINT64 MessagesDroppedPeerGone;

        //
        // Received messages that a channel with subscriptions skipped: their
        // topic matches no subscription, or they have no topic.
        //

        UINT64 MessagesSkippedByFilter;
        UINT64 MessagesSkippedNoTopic;

        //
        // Peers of the listeners: admitted by the peer callback, denied by
        // it, refused because the channel had the largest number of peers,
        // and admitted peers that left.
        //

        UINT64 PeersAdmitted;
        UINT64 PeersDenied;
        UINT64 PeersRefused;
        UINT64 PeersLeft;

        UINT64 Reserved;
    }
    LMQ_CHANNELSTATISTICS, *PLMQ_CHANNELSTATISTICS;

Functions
---------

.. c:struct:: LMQ_CHANNELFAILURESTATUS

    Permanent transport failures since the channel was last opened. Reopening
    resets these fields. Timeouts and peer reconnection waits are excluded.

.. code:: cpp

    typedef struct _LMQ_CHANNELFAILURESTATUS
    {
        HRESULT SendFailure;
        HRESULT ReceiveFailure;
        ULONG FailedSendingTransports;
        ULONG FailedReceivingTransports;
    }
    LMQ_CHANNELFAILURESTATUS, *PLMQ_CHANNELFAILURESTATUS;

The counts include partial failures. Each HRESULT becomes nonzero only when
all transports in that direction have failed. A partial failure can have a
nonzero count with an ``S_OK`` HRESULT. The fields are observations: the
transport state can change at the same time.

.. c:function:: LMQAPI LmqCreateChannel(LMQ_CHANNELTYPE ChannelType, PLMQ_CHANNEL Channel)

    Creates a new communication channel.

    :param ChannelType: The channel type. Use ONE_TO_ONE or MANY_TO_ONE for application endpoints, and their raw variants for direct buffer access. ONE_TO_ONE limits each direction to one transport. MANY_TO_ONE limits the send direction to one. ONE_TO_MANY and RAW_ONE_TO_MANY accept one receive-capable ingress and several sending ports. MANY_TO_MANY and RAW_MANY_TO_MANY forward each ingress to every other writable port. Forwarding types copy opaque buffers without message decoding and have no application receive queue. MANY_TO_MANY also accepts optional send queues for locally posted messages. Its raw variant and the two one-to-many variants do not. Their names do not require network multicast. See :doc:`../guide/switch` for the forwarding rules. All enum names use the ``LMQ_CHANNELTYPE_`` prefix.

    :param Channel: A pointer to a variable that receives the created channel instance.

    Use ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE`` for the single-frame
    shared-memory endpoint described in :doc:`../transports/ipc-direct`.

.. code:: cpp

    LMQ_CHANNEL Channel;

    HRESULT hr = LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                  &Channel);

.. c:function:: LMQAPI LmqOpenChannel(LMQ_CHANNEL Channel, LMQ_CHANNELROLE ChannelRole, LMQ_RECEIVEQUEUETYPE ReceiveQueueType, LONG ReceiveQueueCapacity)

    Opens an application endpoint or starts a forwarding channel.

    :param Channel: The communication channel to open.

    :param ChannelRole: The role of the channel after the open: server or client. The server binds and listens. The client connects.

    :param ReceiveQueueType: The application receive queue for a ONE_TO_ONE or MANY_TO_ONE message channel. Its receiving transports share this queue. Pass LMQ_RECEIVEQUEUETYPE_NA when the channel has no receiving transport, for all raw channel types, and for all forwarding types.

    :param ReceiveQueueCapacity: The maximum pending message count for a bounded application receive queue. Pass zero for an unbounded queue, for no queue, and for all raw or forwarding channel types.

    On IPC Direct, use ``LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED`` for
    a receiving endpoint and ``LMQ_RECEIVEQUEUETYPE_NA`` for a send-only
    endpoint. Use ``LMQ_QUEUECAPACITY_NA`` for either. Add at least one
    direct send queue on each send-capable endpoint. The receiving endpoint
    uses bounded shared storage.

    .. note:: The function returns E_INVALIDARG in these conditions:

        - The receive queue type is not valid.
        - A discarding receive queue (LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST or LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_NEWEST) has a capacity of zero or less.
        - An unbounded receive queue has a capacity other than LMQ_QUEUECAPACITY_NA.

    .. note:: Add transports before the first open. The open seals the configuration. Application message channels need queues for their enabled directions. Forwarding channels need equal nonzero buffer capacities and no application receive queue. MANY_TO_MANY can also have optional local send queues. The other forwarding types cannot. A 1:n forwarder needs one receive-capable transport and at least one send-capable transport. A duplex port counts in both directions, and the ingress is always excluded. The open rejects more receiving ports. A switch needs at least one receive-enabled port and one send-enabled port. Client and server roles are independent of these directions.

.. code:: cpp

    //
    // Create channel, add transport, add send
    // queue if needed, then open the channel.
    //

    HRESULT hr = LmqOpenChannel(Channel,
                                LMQ_CHANNELROLE_SERVER,
                                LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                LMQ_QUEUECAPACITY_UNBOUNDED);

.. c:function:: LMQAPI LmqChannelControl(LMQ_CHANNEL Channel, LMQ_CHANNELCONTROLCODE ControlCode, PVOID InputBuffer, ULONG InputBufferLengthBytes, PVOID OutputBuffer, ULONG OutputBufferLengthBytes, PULONG BytesReturned)

    Performs a control operation on a communication channel.

    :param Channel: The communication channel to perform the control operation on.

    :param ControlCode: The control code representing the control operation to perform.

    :param InputBuffer: An optional pointer to a buffer containing input data for the control operation.

    :param InputBufferLengthBytes: The size of the input buffer in bytes.

    :param OutputBuffer: An optional pointer to a buffer that receives output data from the control operation.

    :param OutputBufferLengthBytes: The size of the output buffer in bytes.

    :param BytesReturned: An optional pointer to a variable that receives the size of the data returned in the output buffer in bytes.

    The following channel control codes are supported:

        * LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR

            Set the channel service thread's ideal processor.

            Input: Pointer to an initialized `PROCESSOR_NUMBER <https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-processor_number>`_ structure.

            Output: [Optional] Pointer a PROCESSOR_NUMBER structure receiving the previous processor number.

        * LMQ_CHANNELCONTROLCODE_SERVICETHREADGROUPAFFINITY

            Set the channel service thread's group affinity.

            Input: pointer to an initialized `GROUP_AFFINITY <https://learn.microsoft.com/en-us/windows/win32/api/winnt/ns-winnt-group_affinity>`_ structure.

            Output: [Optional] Pointer a GROUP_AFFINITY structure receiving the previous group information.

        * LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE

            Set the largest payload (the total size of the frames) of a received message, or zero for no limit, which is the default.

            Input: Pointer to a UINT64 holding the maximum payload size in bytes.

            Output: [Optional] Pointer to a UINT64 receiving the previous value.

            Messages above the current limit are discarded and counted in MessagesDiscardedTooLarge. The other correct messages in the same buffer stay available for delivery. The limit also applies to queued messages when LmqReceiveMessage() returns them. The function fails in these conditions:

            - E_POINTER: the input buffer is null.
            - HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER): the input or output length is not sizeof(UINT64).
            - E_INVALIDARG: the maximum is larger than LONG64_MAX, or a nonzero output length comes with a null output buffer.

        * LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT

            Set the largest frame count of a received message, or zero for no limit, which is the default.

            Input: Pointer to a UINT32 holding the maximum frame count.

            Output: [Optional] Pointer to a UINT32 receiving the previous value.

            Messages with more frames than the current limit are discarded and counted in MessagesDiscardedTooLarge, as messages above LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE are. A transport with buffers discards such a message before it allocates memory for it. It delivers the other correct messages of the same buffer. The limit also applies to queued messages when LmqReceiveMessage() returns them. Each frame of a received message takes memory in addition to its payload. Set both maximums to limit the memory that a peer can make the channel allocate for one message. The function fails in these conditions:

            - E_POINTER: the input buffer is null.
            - HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER): the input or output length is not sizeof(UINT32).
            - E_INVALIDARG: the maximum is larger than LONG_MAX, or a nonzero output length comes with a null output buffer.

        * LMQ_CHANNELCONTROLCODE_GETSTATISTICS

            Query the counters of the channel, or the share of one of its transports.

            Input: [Optional] Pointer to the LMQ_TRANSPORT of a transport of the channel (see LmqAddTransport()), to query the share of that transport. Pass a null pointer and zero to query the counters of the channel.

            Output: Pointer to a LMQ_CHANNELSTATISTICS structure receiving the counters.

            The channel counters count the messages that are discarded after queueing because the receive-size limit or the receive frame-count limit was decreased. The function fails in these conditions:

            - E_POINTER: the output buffer is null, or a nonzero input length comes with a null input buffer.
            - HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER): the input length is not sizeof(LMQ_TRANSPORT), or the output length is not sizeof(LMQ_CHANNELSTATISTICS).
            - E_INVALIDARG: the transport belongs to another channel.

        * LMQ_CHANNELCONTROLCODE_GETFORWARDINGSTATISTICS

            Query traffic totals for a 1:n or n:m forwarding channel.

            Input: None. Pass a null pointer and zero length.

            Output: Pointer to an LMQ_CHANNELFORWARDINGSTATISTICS structure,
            with output length exactly sizeof(LMQ_CHANNELFORWARDINGSTATISTICS).
            BytesReturned, if supplied, receives that size on success.

            ReceivedBuffers and ReceivedBytes count valid ingress buffers.
            SubmittedBuffers and SubmittedBytes count successful transport
            submissions, once per destination copy. Byte totals measure raw
            buffer contents. IngressTransports and EgressTransports count
            configured receive-capable and send-capable transports.

            Totals cover the channel lifetime and remain available after close.
            Values can have small collection-time skews. Transport acceptance
            and peer delivery follow the selected protocol. Other channel
            types or a supplied input buffer return E_INVALIDARG. A null output
            returns E_POINTER. An incorrect output length returns
            HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER).

        * LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS

            Query permanent failures, including failure of only one port.

            Input: None. Pass a null pointer and zero length.

            Output: Pointer to an LMQ_CHANNELFAILURESTATUS structure, with
            output length exactly sizeof(LMQ_CHANNELFAILURESTATUS).
            BytesReturned, if supplied, receives that size on success.
            Invalid buffers return E_INVALIDARG.

    .. note:: These control codes are valid at all times, also before the channel is opened: LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE, LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT, LMQ_CHANNELCONTROLCODE_GETSTATISTICS, LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS, and LMQ_CHANNELCONTROLCODE_GETFORWARDINGSTATISTICS. The other control codes need an open channel. If it is not open, they fail with E_UNEXPECTED. Input and output lengths must match their documented data sizes. Incorrect lengths fail with HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER), except for GETFAILURESTATUS, which returns E_INVALIDARG. An unknown control code fails with HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION).

.. code:: cpp

    HRESULT hr = LmqChannelControl(Channel,
                                   ControlCode,
                                   InputBuffer,
                                   InputBufferLengthBytes,
                                   OutputBuffer,
                                   OutputBufferLengthBytes,
                                   &BytesReturned);

.. code:: cpp

    //
    // Discard received messages with more than 1 MiB of payload,
    // then query the counters of the channel, and those of one
    // of its transports.
    //

    UINT64 MaxReceiveMessageSizeBytes = 1024 * 1024;

    HRESULT hr = LmqChannelControl(Channel,
                                   LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE,
                                   &MaxReceiveMessageSizeBytes,
                                   sizeof(MaxReceiveMessageSizeBytes),
                                   nullptr, // Previous value not needed.
                                   0,
                                   nullptr);

    LMQ_CHANNELSTATISTICS Statistics;

    hr = LmqChannelControl(Channel,
                           LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                           nullptr, // The whole channel.
                           0,
                           &Statistics,
                           sizeof(Statistics),
                           nullptr);

    hr = LmqChannelControl(Channel,
                           LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                           &Transport, // From LmqAddTransport().
                           sizeof(Transport),
                           &Statistics,
                           sizeof(Statistics),
                           nullptr);

.. c:function:: LMQAPI LmqFlushChannel(LMQ_CHANNEL Channel, UINT32 TimeoutMs)

    Waits for queued messages to be handed to the channel's sending transports.

    :param Channel: The communication channel to flush.

    :param TimeoutMs: The maximum time to wait for the flush operation to complete, in milliseconds. A value of INFINITE can be used to wait indefinitely. A value of zero polls: the function returns immediately, with S_OK if the channel is flushed and HRESULT_FROM_WIN32(WAIT_TIMEOUT) otherwise.

    .. note:: A successful flush means that the sending transports have the queued messages. To confirm receipt or processing by the peer, use an application acknowledgment. A wait for a peer can stop the flush from completing. The function returns these values:

        - S_OK when the channel is flushed.
        - HRESULT_FROM_WIN32(WAIT_TIMEOUT) if the timeout ends first.
        - E_UNEXPECTED if the channel is not open.

    .. note:: A timeout does not cancel pending work. Flush can help limit the accumulation of messages in an unbounded send queue. Wait duration depends on Windows scheduling and can exceed the requested interval.

    On an open IPC Direct channel, flush returns ``S_OK`` immediately.
    A successful write already published the message.

.. code:: cpp

    //
    // Wait up to 1 second for the channel to be flushed.
    //

    HRESULT hr = LmqFlushChannel(Channel,
                                 1000);

.. c:function:: LMQAPI LmqCloseChannel(LMQ_CHANNEL Channel, UINT32 LingerTimeoutMs)

    Closes a communication channel.

    :param Channel: The communication channel to close.

    :param LingerTimeoutMs: The flush wait before closing, in milliseconds. Pass zero to skip the flush wait.

    .. note:: A nonzero linger interval attempts to flush queued sends before closing. Closing proceeds if the flush wait expires, and unsent queued messages are discarded. This call does not wait for the peer application to receive or process messages. Windows scheduling and shutdown work can extend the call beyond the flush interval.

    .. note:: LmqCloseChannel() ends the calls in progress on the channel on other threads: LmqReceiveMessage(), LmqPostMessage(), LmqPostMessageWithTag(), LmqPostMessageBarrier(), and LmqPostMessageBarrierWithTag(). It returns after these calls have returned. These rules apply:

        - A receive that waits for a message returns E_UNEXPECTED, whatever its timeout. No message is received.
        - A post that waits for room in a bounded send queue returns E_UNEXPECTED, whatever its timeout. The caller still owns its message.
        - A call that already has its message or its room completes. The received message belongs to the caller. The posted message is discarded with the other messages that were not sent.
        - A call that starts after the close returns E_UNEXPECTED.
        - The raw channel functions follow the same rules. LmqRawChannelGetBuffer() and LmqRawChannelReceiveBuffer() calls that wait return HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0). LmqCloseChannel() returns after the raw calls in progress have returned.

    For IPC Direct, close ignores the linger interval. It wakes blocked
    reads and writes with ``E_UNEXPECTED`` and waits for active calls,
    including receive callbacks, to return.

    .. important:: Call LmqCloseChannel() from a thread that is outside these calls. Do not close a channel from a callback that LwMQ runs inside a post or a receive on that channel, such as the release callback of an external frame.

    .. note:: A message that LmqReceiveMessage() returned belongs to the application until LmqDisposeReceivedMessage(). It stays valid, with its frames, after LmqCloseChannel(), after the channel is opened again with LmqOpenChannel(), and after LmqDestroyChannel(). The application disposes of it at any later time, on any thread, and in any order. The messages that were received and that LmqReceiveMessage() did not return are discarded when the channel is opened again or destroyed.

.. code:: cpp

    //
    // Wait up to 1 second for any queued messages
    // to be sent before closing the channel.
    //

    HRESULT hr = LmqCloseChannel(Channel,
                                 1000);

.. c:function:: LMQAPI LmqDestroyChannel(PLMQ_CHANNEL Channel)

    Destroys a communication channel.

    :param Channel: A pointer to the communication channel to destroy.

    .. note:: Messages that LmqReceiveMessage() returned stay valid after the channel is destroyed. Dispose of each one with LmqDisposeReceivedMessage(). The received messages that LmqReceiveMessage() did not return are discarded.

.. code:: cpp

    HRESULT hr = LmqDestroyChannel(&Channel);

Peers and Topics
================

Types
-----

.. c:type:: LMQ_PEER

    A 64-bit peer identity: the index of the peer in the low 32 bits and a
    generation in the high 32 bits. The identity of a peer never names
    another peer. ``LMQ_PEER_NONE`` is zero. ``LMQ_PEER_ANY`` requests
    round-robin delivery on a round-robin channel.

.. c:type:: PLMQ_PEER

    Pointer to an :c:type:`LMQ_PEER` value.

.. c:type:: LMQ_TOPIC

    The topic of a message, a 16-byte ``LMQ_KEY``. ``QWord0`` is the class of
    the topic and ``QWord1`` its item. A message has at most one topic. The
    all-zero topic is not valid.

.. c:type:: PLMQ_TOPIC

    Pointer to a writable :c:type:`LMQ_TOPIC` value.

.. c:type:: PCLMQ_TOPIC

    Pointer to a read-only :c:type:`LMQ_TOPIC` value.

.. cpp:type:: LMQ_TOPICMATCH
    :no-typesetting:
    :no-index-entry:

.. c:type:: LMQ_TOPICMATCH

.. code:: cpp

    typedef enum _LMQ_TOPICMATCH
    {
        LMQ_TOPICMATCH_EXACT = 0,
        LMQ_TOPICMATCH_CLASS = 1
    }
    LMQ_TOPICMATCH;

``EXACT`` matches the whole topic. ``CLASS`` matches every topic whose
``QWord0`` is that of the subscription, whatever its ``QWord1``.

.. cpp:type:: LMQ_PEERINFO

.. code:: cpp

    #define LMQ_MAX_PEER_ADDRESS_BYTES              128

    #define LMQ_PEERINFO_FLAG_SENDS                 0x00000001
    #define LMQ_PEERINFO_FLAG_RECEIVES              0x00000002
    #define LMQ_PEERINFO_FLAG_ADMITTED              0x00000004
    #define LMQ_PEERINFO_FLAG_GATED                 0x00000008
    #define LMQ_PEERINFO_FLAG_DIALED                0x00000010

    typedef struct _LMQ_PEERINFO
    {
        LMQ_PEER Peer;
        ULONG Flags;
        ULONG AddressSizeBytes;
        BYTE Address[LMQ_MAX_PEER_ADDRESS_BYTES];
        UINT64 MessagesParked;
        LMQ_CHANNELSTATISTICS Statistics;
    }
    LMQ_PEERINFO, *PLMQ_PEERINFO;

A peer as ``LMQ_CHANNELCONTROLCODE_GETPEERINFO`` describes it. ``Flags``
says whether the channel sends to the peer (``SENDS``), receives from it
(``RECEIVES``), whether a listener admitted it (``ADMITTED``), and whether
its gate is closed (``GATED``).
``Address`` holds ``AddressSizeBytes`` bytes: the address that the peer
callback received, for an admitted peer. For a transport that the
application added, ``AddressSizeBytes`` is zero. ``MessagesParked`` counts the
messages of a round-robin channel that are addressed to the peer and wait for
one of its buffers. ``Statistics`` is the share of the peer in the counters
of the channel, as ``LMQ_CHANNELCONTROLCODE_GETSTATISTICS`` returns the share
of a transport.

.. cpp:type:: LMQ_PEEREVENT

.. code:: cpp

    typedef enum _LMQ_PEEREVENT
    {
        LMQ_PEEREVENT_ARRIVE = 0,
        LMQ_PEEREVENT_LEAVE = 1
    }
    LMQ_PEEREVENT;

.. cpp:type:: LMQ_PEERADMISSION

.. code:: cpp

    typedef enum _LMQ_PEERADMISSION
    {
        LMQ_PEERADMISSION_DENY = 0,
        LMQ_PEERADMISSION_ALLOW = 1,
        LMQ_PEERADMISSION_ALLOW_GATED = 2
    }
    LMQ_PEERADMISSION;

.. c:type:: PLMQ_PEERCALLBACK

.. code:: cpp

    typedef LMQ_PEERADMISSION(CALLBACK* PLMQ_PEERCALLBACK) (
        _In_ LMQ_CHANNEL Channel,
        _In_ LMQ_PEEREVENT Event,
        _In_ LMQ_PEER Peer,
        _In_ LMQ_TRANSPORT Listener,
        _In_ HRESULT Reason,
        _In_reads_bytes_(PeerAddressSizeBytes) PCVOID PeerAddress,
        _In_ ULONG PeerAddressSizeBytes,
        _In_opt_ PVOID Context
        );

    typedef struct _LMQ_PEERCALLBACKREGISTRATION
    {
        PLMQ_PEERCALLBACK Callback;
        PVOID Context;
    }
    LMQ_PEERCALLBACKREGISTRATION, *PLMQ_PEERCALLBACKREGISTRATION;

The channel calls the peer callback with ``LMQ_PEEREVENT_ARRIVE`` for each
connection to one of its listeners, after the transport handshake, with
``Reason`` set to ``S_OK``. The peer joins the channel only when the callback
returns ``LMQ_PEERADMISSION_ALLOW``, or ``LMQ_PEERADMISSION_ALLOW_GATED``,
which admits it with its gate closed (see
``LMQ_CHANNELCONTROLCODE_SETPEERGATE``). Admit with the gate closed a peer
that the application authenticates after the admission, and open the gate
once the peer confirmed who it is. Any other value denies the peer: the channel closes the connection, sends
nothing to the peer, and counts it in ``PeersDenied``. A peer that arrives
while the channel closes is denied. Each connection is decided once: a peer
that connects again is a new peer, with a new ``LMQ_PEER`` value.

``Listener`` is the listener that the peer connected to, as ``LmqAddTransport()``
returned it, on arrival and on departure. A channel with several listeners
applies a policy per listener with it, such as an address range per network
interface.

``PeerAddress`` is the address of the peer as the transport received it:

- A ``SOCKADDR_IN`` or a ``SOCKADDR_IN6`` for ``tcp://``, ``tcp+rio://``,
  ``tls://``, ``tls+rio://``, ``quic://`` and ``rdma://``. For ``rdma://``,
  it is the address of the RDMA adapter of the client.
- A ``SOCKADDR_HV`` (the VM id and the service id of the peer) for
  ``hvsocket://``.
- A ``SOCKADDR_BTH`` (the radio address and the service id) for ``bth://``.
- An ``LMQ_NPIPE_PEERADDRESS`` for ``npipe://``: the process id and the
  session id of the client, as the pipe reports them (a client on another
  machine reports its process and session on that machine), and the user SID
  of the client, read while the listener impersonates the client. For a
  remote client, the SID is that of its network logon. ``SidSizeBytes`` is
  zero when the client allows no impersonation.
- An ``LMQ_IPC_PEERADDRESS`` for ``ipc://``: the process id and the session
  id of the client, and the user SID of the client process.
  ``SidSizeBytes`` is zero when the process cannot be queried.

.. code:: cpp

    typedef struct _LMQ_NPIPE_PEERADDRESS
    {
        ULONG ProcessId;
        ULONG SessionId;
        ULONG SidSizeBytes;
        BYTE Sid[SECURITY_MAX_SID_SIZE];
    }
    LMQ_NPIPE_PEERADDRESS, *PLMQ_NPIPE_PEERADDRESS;

    typedef struct _LMQ_IPC_PEERADDRESS
    {
        ULONG ProcessId;
        ULONG SessionId;
        ULONG SidSizeBytes;
        BYTE Sid[SECURITY_MAX_SID_SIZE];
    }
    LMQ_IPC_PEERADDRESS, *PLMQ_IPC_PEERADDRESS;

The bytes of ``Sid`` after ``SidSizeBytes`` are zero, so the whole structure
can be passed to ``LMQ_CHANNELCONTROLCODE_FINDPEER``. Windows reuses process
ids: key a policy on the SID, not on the process id. An address identifies a
network endpoint, a process or a user. Admit a peer from the address only
where the path authenticates it; otherwise admit it with its gate closed and
authenticate it at the application level.

The channel calls the callback with ``LMQ_PEEREVENT_LEAVE`` after an admitted
peer left, or when the channel closes, and ignores its return value.
``Reason`` says why the peer left:

- ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)``: the connection was lost,
  or the peer closed it.
- ``HRESULT_FROM_WIN32(ERROR_REQUEST_ABORTED)``: the application
  disconnected it (``LMQ_CHANNELCONTROLCODE_DISCONNECTPEER``).
- ``HRESULT_FROM_WIN32(ERROR_OPERATION_ABORTED)``: the channel closed.
- Another failure: the transport of the peer failed with it.

The ``Peer`` value of a departed peer names no peer: the post of a message
addressed to it fails with ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)``.

One thread of each listener calls the callback, one peer at a time; the
next peers wait until it returns. Keep the callback short: look up what it
needs in memory, without I/O or waits. The callback must not close or
destroy the channel.

Functions
---------

.. c:function:: LMQAPI LmqGetMessagePeer(LMQ_MESSAGE Message, PLMQ_PEER Peer)

    :param Message: The message to query.

    :param Peer: A pointer to a variable that receives the peer that the
        message came from, or ``LMQ_PEER_NONE`` for a message that was not
        received.

.. c:function:: LMQAPI LmqSetMessagePeer(LMQ_MESSAGE Message, LMQ_PEER Peer)

    :param Message: A message that was not posted.

    :param Peer: A peer, from ``LmqGetMessagePeer()``, or ``LMQ_PEER_ANY``.
        The function fails with ``E_INVALIDARG`` for ``LMQ_PEER_NONE`` and
        for a value whose index is ``LMQ_MAX_PEERS`` or more.

    A round-robin channel sends a message only to the peer that it is
    addressed to, or, with ``LMQ_PEER_ANY``, to the next ready peer. The post
    of a message without a destination on such a channel fails with
    ``E_INVALIDARG``, and so does the post of a message with a destination on
    any other channel. The peer that a received message came from is not a
    destination. The post fails with
    ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)`` when the peer already
    left. A message whose peer leaves after the post is dropped and counted
    in ``MessagesDroppedPeerGone``, never sent to another peer.

.. code:: cpp

    LMQ_PEER Peer;

    HRESULT hr = LmqGetMessagePeer(Request,
                                   &Peer);

    hr = LmqSetMessagePeer(Reply,
                           Peer);

.. c:function:: LMQAPI LmqSetMessageExcludedPeer(LMQ_MESSAGE Message, LMQ_PEER Peer)

    :param Message: A message that was not posted.

    :param Peer: The peer to leave out, or ``LMQ_PEER_NONE`` to leave out
        nobody. The function fails with ``E_INVALIDARG`` for
        ``LMQ_PEER_ANY``.

    A broadcast channel sends the message to every peer except ``Peer``, for
    example to every peer except the one that a relayed message came from.
    The post of a message with an excluded peer fails with ``E_INVALIDARG``
    on any other channel. A peer that left excludes nobody. The excluded peer
    replaces a destination that ``LmqSetMessagePeer()`` set, and the
    reverse.

.. code:: cpp

    LMQ_PEER Ingress;

    HRESULT hr = LmqGetMessagePeer(Received,
                                   &Ingress);

    hr = LmqSetMessageExcludedPeer(Relayed,
                                   Ingress);

.. c:function:: LMQAPI LmqSetMessageTopic(LMQ_MESSAGE Message, PCLMQ_TOPIC Topic)

    :param Message: A message that was not posted.

    :param Topic: The topic, or ``nullptr`` to remove it.

.. c:function:: LMQAPI LmqGetMessageTopic(LMQ_MESSAGE Message, PLMQ_TOPIC Topic)

    :param Message: The message to query.

    :param Topic: A pointer to a variable that receives the topic, or the
        all-zero topic. The function returns ``S_FALSE`` for a message without
        a topic.

.. c:function:: LMQAPI LmqSubscribeTopic(LMQ_CHANNEL Channel, PCLMQ_TOPIC Topic, LMQ_TOPICMATCH Match)

.. c:function:: LMQAPI LmqSubscribeTopics(LMQ_CHANNEL Channel, PCLMQ_TOPIC Topics, ULONG TopicCount, LMQ_TOPICMATCH Match)

.. c:function:: LMQAPI LmqUnsubscribeTopic(LMQ_CHANNEL Channel, PCLMQ_TOPIC Topic, LMQ_TOPICMATCH Match)

.. c:function:: LMQAPI LmqUnsubscribeTopics(LMQ_CHANNEL Channel, PCLMQ_TOPIC Topics, ULONG TopicCount, LMQ_TOPICMATCH Match)

    :param Channel: A message channel that receives.

    :param Topic: The topic.

    :param Topics: An array of topics.

    :param TopicCount: The number of topics, from 1 to
        ``LMQ_MAX_TOPICS_PER_CALL`` (65536).

    :param Match: ``LMQ_TOPICMATCH_EXACT`` or ``LMQ_TOPICMATCH_CLASS``, for
        every topic of the call.

    The subscriptions stay in the channel: the sender sends every message to
    every peer, and the channel delivers only the messages whose topic
    matches a subscription. A channel without a subscription delivers every
    message. A channel with subscriptions skips the messages without a topic
    and counts the skipped messages. The check happens before the message is
    allocated. Subscriptions select messages for a cooperating application;
    they do not control which peers receive the data.

    The plural functions change all the topics or none. A function returns
    ``S_FALSE`` when nothing changed: the subscription existed, or did not
    exist. It fails with ``E_INVALIDARG`` for an all-zero topic, a class
    subscription with a zero ``QWord0``, an unknown match, a zero count or a
    count above ``LMQ_MAX_TOPICS_PER_CALL``, or a channel that does not
    receive messages. The functions can be called from
    any thread, before or after the channel is opened. A change applies from
    the next received buffer.

.. code:: cpp

    LMQ_TOPIC Prices{};

    Prices.QWord0 = PricesClass;

    HRESULT hr = LmqSubscribeTopic(Channel,
                                   &Prices,
                                   LMQ_TOPICMATCH_CLASS);

Send Queues
===========

Types
-----

.. c:type:: LMQ_SENDQUEUE

    An opaque send queue instance handle.

.. c:type:: LMQ_SENDQUEUETYPE

    An enumerated type representing the type of a send queue.

    A tagged queue replaces a queued message that was not sent yet with a new message that has the same tag (LmqPostMessageWithTag()). A bounded discarding queue that is full discards its oldest message (DISCARD_OLDEST) or the new message (DISCARD_NEWEST). The post returns S_OK in each case.

    The queue releases the message that it replaces or discards like a message that the channel did not send. The release callbacks of its external frames (LmqAppendExternalFrame()) run on the posting thread, inside the post call. A barrier that the queue replaces or discards is released without being executed: no signal, no wait, and no callback.

.. code:: cpp

    typedef enum _LMQ_SENDQUEUETYPE
    {
        LMQ_SENDQUEUETYPE_NA,
        LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED_TAGGED,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_DISCARD_OLDEST,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_DISCARD_NEWEST,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_OLDEST,
        LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_NEWEST,
        LMQ_SENDQUEUETYPE_IPC_DIRECT
    }
    LMQ_SENDQUEUETYPE;

.. c:type:: LMQ_SENDQUEUEPRIORITY

    An enumerated type representing the priority of a send queue relative to other send queues on the same channel.

.. code:: cpp

    typedef enum _LMQ_SENDQUEUEPRIORITY
    {
        LMQ_SENDQUEUEPRIORITY_TIME_CRITICAL,
        LMQ_SENDQUEUEPRIORITY_HIGHEST,
        LMQ_SENDQUEUEPRIORITY_ABOVE_NORMAL,
        LMQ_SENDQUEUEPRIORITY_NORMAL,
        LMQ_SENDQUEUEPRIORITY_BELOW_NORMAL,
        LMQ_SENDQUEUEPRIORITY_LOWEST,
        LMQ_SENDQUEUEPRIORITY_IDLE
    }
    LMQ_SENDQUEUEPRIORITY;

Functions
---------

.. c:function:: LMQAPI LmqAddSendQueue(LMQ_CHANNEL Channel, LMQ_SENDQUEUETYPE SendQueueType, LMQ_SENDQUEUEPRIORITY QueuePriority, LONG Capacity, PLMQ_SENDQUEUE SendQueue)

    Adds a send queue to a ONE_TO_ONE or MANY_TO_ONE message endpoint, or a MANY_TO_MANY forwarder. Raw channels and both one-to-many variants reject send queues with HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED). An invalid queue type returns E_INVALIDARG. A MANY_TO_MANY send queue broadcasts locally posted messages to all writable ports.

    :param Channel: The communication channel to add the send queue to.

    :param SendQueueType: The type of the send queue to add. Use ``LMQ_SENDQUEUETYPE_IPC_DIRECT`` for IPC Direct channels, one queue per producer thread. Use ``LMQ_SENDQUEUEPRIORITY_NORMAL`` and ``LMQ_QUEUECAPACITY_NA`` for those queues.

    :param QueuePriority: The priority of the send queue relative to other send queues on the same channel. This parameter is only relevant if the channel has multiple send queues. For most use cases, pass LMQ_SENDQUEUEPRIORITY_NORMAL.

    :param Capacity: Maximum pending queue entries. For MONOPRODUCER_UNBOUNDED, MULTIPRODUCER_UNBOUNDED, and MULTIPRODUCER_UNBOUNDED_TAGGED, zero (LMQ_QUEUECAPACITY_UNBOUNDED) selects unbounded behavior and a positive value selects bounded blocking behavior. All DISCARD types require a positive capacity. Negative capacities are invalid. The limit counts entries, including barriers, not payload bytes.

    See :doc:`../guide/queues` for policy selection, tag replacement, and
    receive-queue differences. Tagged queues replace a matching pending
    tag even when full; a post with no pending tag waits for room in a
    blocking queue and can time out. Successful message posting transfers
    ownership even if a discard policy removes the message.

    :param SendQueue: A pointer to a variable that receives the newly created send queue instance.

    .. note::

        A channel supports multiple send queues and at most one receive queue.

        Transports are added to the channel, and messages are sent through a specific send queue on the channel.

        Posted messages are directed to the channel's sending transports.
        Acceptance into a queue transfers ownership to the channel.
        Queue policies, transport failures, and buffer limits affect delivery.

        Priorities control the service order of the send queues. Higher
        priorities get preference. TIME_CRITICAL can starve other queues.
        Other traffic can starve IDLE. These enum names use the
        ``LMQ_SENDQUEUEPRIORITY_`` prefix.

        Messages within a queue retain their posting order, subject to the
        queue's discard or tag-replacement policy. Do not assume a total
        order across independent queues.

        Frame timestamps can record data creation time separately from
        receive time.

.. code:: cpp

    //
    // Example of adding an unbounded monoproducer send queue to a channel.
    //
    // Use a monoproducer queue only when one producer thread owns it.
    // Use a multiproducer queue when producer threads share the queue,
    // including tasks that can run on different thread-pool threads.
    //

    LMQ_SENDQUEUE SendQueue;

    HRESULT hr = LmqAddSendQueue(Channel,
                                 LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                 LMQ_SENDQUEUEPRIORITY_NORMAL,
                                 LMQ_QUEUECAPACITY_UNBOUNDED,
                                 &SendQueue);

Transports
==========

Types
-----

.. c:type:: LMQ_TRANSPORT

    An opaque transport instance handle.

.. c:struct:: LMQ_TRANSPORTBUFFERLIMITS

    A structure representing the buffer limits of a transport.

.. code:: cpp

    typedef struct _LMQ_TRANSPORTBUFFERLIMITS
    {
        SIZE_T MaxBufferSizeBytes;
        LONG MaxPendingSendBuffers;
        LONG MaxPendingReceiveBuffers;
        ULONG MaxInlineDataSize;
        ULONG Reserved;
    }
    LMQ_TRANSPORTBUFFERLIMITS, *PLMQ_TRANSPORTBUFFERLIMITS;

.. c:struct:: LMQ_TRANSPORTBUFFER

    A structure representing a raw transport buffer.

.. code:: cpp

    typedef struct _LMQ_TRANSPORTBUFFER
    {
        //
        // When returned from LmqRawChannelGetBuffer(), contains
        // the length of the buffer = maximum bytes to write
        // and must be set to effective bytes to send before
        // calling LmqRawChannelSendBuffer().
        //
        // When returned from LmqRawChannelReceiveBuffer(), this
        // contains the available data length, and therefore
        // the maximum number of bytes to read from the buffer.
        //
        SIZE_T BufferSizeBytes;

        //
        // The pointer is constant and must not be modified by
        // the caller.
        //

        const PBYTE Buffer;
    }
    LMQ_TRANSPORTBUFFER, *PLMQ_TRANSPORTBUFFER;

Functions
---------

.. c:function:: LMQAPI LmqAddTransport(LMQ_CHANNEL Channel, PCWSTR TransportDescriptor, SIZE_T BufferSizeBytes, LONG MaxPendingSendBuffers, LONG MaxPendingReceiveBuffers, UINT32 CreationFlags, PLMQ_TRANSPORT Transport)

    Adds a transport to a communication channel. The transport's capabilities
    must meet the channel's requirements for each requested direction. See
    :ref:`transport-channel-compatibility` for examples and rejected pairs.

    :param Channel: The communication channel to add the transport to.

    :param TransportDescriptor: The descriptor of the transport to add. The scheme selects the transport and the format of the rest of the descriptor is transport-specific: "inproc://name[:port]", "ipc://name[:port]", "ipc+direct://name", "alpc://name", "npipe://[host/]name", "unix://path", "tcp://address:port", "tcp+rio://address:port", "tls://address:port", "tls+rio://address:port", "quic://address:port", "ws://address:port/path", "wss://address:port/path", "udp://address:port", "udp+rio://address:port", "xdp://address:port", "mudp://group:port", "mudp+rio://group:port", "pgm://group:port", "hvsocket://vm:service", "bth://radio/service", "rdma://address:port", or "lldp://{adapter-guid}:port". See :doc:`../transports/index` for the details of each transport.

    :param BufferSizeBytes: The size of the buffers to use for sending and receiving messages through the transport, in bytes. See the note below for important details about the buffer size.

    :param MaxPendingSendBuffers: The maximum number of send buffers that can be pending for sending through the transport at any given time. Set it to zero for a transport that cannot send. Otherwise, use the transport-specific minimum and maximum reported by LmqQueryTransportBufferLimits(). For inproc, it must be zero.

    :param MaxPendingReceiveBuffers: The maximum number of receive buffers that can be pending for receiving through the transport at any given time. Set it to zero for a transport that cannot receive. Otherwise, use the transport-specific minimum and maximum reported by LmqQueryTransportBufferLimits(). For inproc, it must be zero.

    :param CreationFlags: Select LMQ_TRANSPORTCREATIONFLAGS_SEND, LMQ_TRANSPORTCREATIONFLAGS_RECEIVE, or LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE. PGM, MUDP, and MUDP+RIO take exactly one direction. Optionally combine the direction with LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER under the trust conditions below, or with LMQ_TRANSPORTCREATIONFLAGS_LISTENER on a round-robin or broadcast channel.

    :param Transport: An optional pointer to a variable that receives the created transport instance.

    IPC Direct requires ``LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER`` and
    one transport. Use ``BufferSizeBytes`` as the maximum frame payload
    and pass zero for both pending-buffer arguments. IPC Direct also accepts
    ``LMQ_TRANSPORTCREATIONFLAGS_LOW_LATENCY``, which selects the low-latency
    wait of the receiving endpoint; other transports return ``E_INVALIDARG``
    for it. See :doc:`../transports/ipc-direct` for the endpoint
    requirements and the receive waits.

    Leave LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER clear for the default peer
    handling. Set it only when every process that can open that transport's
    endpoint is trusted to follow its protocol. The flag permits trusted-peer
    forwarding optimizations, including shared-memory paths. Configure endpoint
    access permissions accordingly. It supplies no peer authentication;
    authenticate and authorize peers as required by the selected transport
    and application. All adapters accept the flag with a direction.

    ``LMQ_TRANSPORTCREATIONFLAGS_LISTENER`` makes the transport a listener
    of a round-robin, broadcast or forwarding channel (the listener of a
    one-to-many channel sends only). The listener binds to the
    address of the descriptor and accepts any number of connections. Each
    connection that passes the transport handshake becomes a peer of the
    channel, with the buffer size, buffer counts and directions of the
    listener, if the peer callback of the channel returns
    ``LMQ_PEERADMISSION_ALLOW``. The channel requires the callback
    (``LMQ_CHANNELCONTROLCODE_PEERCALLBACK``). ``tcp://``, ``tcp+rio://``,
    ``tls://``, ``tls+rio://``, ``quic://``, ``npipe://``, ``ipc://``,
    ``rdma://``, ``hvsocket://`` and ``bth://`` support listeners; other
    transports return
    ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``, and other channel types
    ``E_INVALIDARG``.

    .. note::

        On buffered message transports, a complete encoded message must fit
        in a transport buffer. Keep capacity for message encoding.
        LmqPostMessage() and LmqPostMessageWithTag() reject an encoded
        message larger than the smallest sending buffer capacity with
        HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE).

        If a message cannot fit a transport's buffer after posting, it is
        dropped for that transport and counted in
        MessagesDroppedNotFittingBuffer. A peer can have a smaller buffer
        capacity than the local configuration.

        Query the transport's buffer limits before choosing sizes and
        counts. Buffer counts affect memory use and the number of transfers
        that can be pending. Inproc requires all three buffer parameters
        to be zero and rejects nonzero values.

        A null TransportDescriptor returns E_POINTER.

.. code:: cpp

    HRESULT hr = LmqAddTransport(Channel,
                                 L"ipc://mycompany/myapp/myport",
                                 65536,    // Example buffer capacity.
                                 8,        // Send buffers.
                                 8,        // Receive buffers.
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                 nullptr); // Instance not needed.

.. _transport-channel-compatibility:

Transport and Channel Compatibility
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

Each transport has capabilities, including its supported directions and its
message or buffer interface. Each channel type has requirements for an
inbound transport and an outbound transport. ``LmqAddTransport()`` checks
these requirements before it creates the transport instance.

* ``RECEIVE`` selects an inbound attachment and requires receiving support.
* ``SEND`` selects an outbound attachment and requires sending support.
* ``SENDRECEIVE`` requires both directions on the same instance.
* Raw channels and message forwarding channels require a transport buffer
  interface. These are all raw types, plus message 1:n and n:m.
* ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE`` accepts one
  ``ipc+direct://`` transport. See :doc:`../transports/ipc-direct`.

The direction flags apply to one instance. For example, PGM supports sending
and receiving through separate instances. The same rule applies to MUDP and
MUDP+RIO. A receive-only instance is a valid ingress for a 1:n channel.

The function checks the selected adapter's capabilities as well as its
requested direction. For example, an adapter that supports receiving only
cannot provide a ``SEND`` attachment.

Valid combinations
~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 24 35 41

   * - Channel
     - Attachment
     - Why it fits
   * - Message 1:1
     - PGM with ``SEND``
     - PGM supports a sending instance. Configure a local send queue.
   * - Message n:1
     - Inproc with ``RECEIVE``
     - The application channel accepts direct message handover.
   * - Message or raw 1:n
     - One TCP ``RECEIVE`` ingress, with MUDP ``SEND`` egress ports
     - Each port supports its direction and supplies transport buffers.
   * - Message or raw n:m
     - IPC and TCP with ``SENDRECEIVE``
     - Both adapters support duplex buffer exchange.

This 1:n example takes TCP input and forwards each buffer to a MUDP group.
``FanOut`` is a channel created as ``LMQ_CHANNELTYPE_ONE_TO_MANY`` or
``LMQ_CHANNELTYPE_RAW_ONE_TO_MANY``. Both ports use the same capacity.

.. code:: cpp

    RETURN_IF_FAILED(LmqAddTransport(FanOut,
                                    L"tcp://*:9100",
                                    4096,
                                    0,
                                    4,
                                    LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                    &Ingress));

    RETURN_IF_FAILED(LmqAddTransport(FanOut,
                                    L"mudp://239.255.81.1:9101",
                                    4096,
                                    4,
                                    0,
                                    LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                    &Egress));

Set each port's listening or connecting role before opening the channel.
Roles and directions are separate settings. See ``LmqSetTransportRole()``
and :doc:`../guide/switch`.

Rejected combinations
~~~~~~~~~~~~~~~~~~~~~

.. list-table::
   :header-rows: 1
   :widths: 27 30 43

   * - Combination
     - Check and result
     - Reason and correction
   * - Inproc on any raw channel
     - Add: ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``
     - Raw channels require transport buffers. Use IPC, named pipes, or
       another buffer transport.
   * - Inproc on message 1:n or n:m
     - Add: ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``
     - Forwarding copies transport buffers. Use a buffer transport for each port.
   * - PGM, MUDP, or MUDP+RIO with ``SENDRECEIVE``
     - Add: ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``
     - Each instance supports one direction. Add separate sending and receiving
       instances under a channel policy that permits the resulting counts.
   * - Two ``SEND`` attachments on 1:1
     - Open: ``E_UNEXPECTED``
     - The channel permits at most one sender. Use n:m for multiple outputs
       and configure its required ingress.
   * - Two ``RECEIVE`` attachments on 1:n
     - Open: ``E_UNEXPECTED``
     - The channel permits at most one receiver. Use n:m for several ingress ports.

A failed add leaves the optional transport output null. An unsupported
scheme returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``. Invalid creation
flags return ``E_INVALIDARG``.

``LmqOpenChannel()`` checks the complete topology and queue configuration.
A duplex attachment counts as one sender and one receiver. Each forwarding
channel also needs at least one receive-capable and one send-capable port,
with equal nonzero buffer capacities. See :doc:`../guide/channel-types`.

.. c:function:: LMQAPI LmqQueryTransportBufferLimits(PCWSTR TransportDescriptor, PLMQ_TRANSPORTBUFFERLIMITS BufferLimits, ULONG BufferLimitsSizeBytes)

    Queries the buffer limits for a transport.

    :param TransportDescriptor: The descriptor of the transport to query.

    :param BufferLimits: A pointer to a variable that receives the buffer limits of the transport.

    :param BufferLimitsSizeBytes: The size of the BufferLimits structure in bytes. Set it to sizeof(LMQ_TRANSPORTBUFFERLIMITS).

    .. note:: MaxBufferSizeBytes is the buffer capacity; reserve space for message encoding when calculating the application payload limit. Inproc reports zero because it has no transport buffers. The function does not create a transport. RDMA limits depend on the selected adapter and require its provider. QUIC requires msquic.dll; if it is missing, the query returns HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND). See :doc:`../transports/quic`. A null TransportDescriptor returns E_POINTER.

.. code:: cpp

    LMQ_TRANSPORTBUFFERLIMITS BufferLimits;

    HRESULT hr = LmqQueryTransportBufferLimits(TransportDescriptor,
                                               &BufferLimits,
                                               sizeof(BufferLimits));

.. c:function:: LMQAPI LmqSetTransportRole(LMQ_TRANSPORT Transport, LMQ_CHANNELROLE TransportRole)

    Sets one transport to ``LMQ_CHANNELROLE_CLIENT`` or
    ``LMQ_CHANNELROLE_SERVER`` before its channel first opens. A transport
    without an override uses the role passed to ``LmqOpenChannel()``. The
    override remains set after the channel closes and opens again.

    Use this function to make a :doc:`switch <../guide/switch>` listen on one
    port and connect on another. It is also available on other channel types.
    An invalid role returns ``E_INVALIDARG``. A sealed channel returns
    ``UI_E_OBJECT_SEALED``.

.. c:function:: LMQAPI LmqTransportControl(LMQ_TRANSPORT Transport, ULONG ControlCode, PVOID InputBuffer, ULONG InputBufferLengthBytes, PVOID OutputBuffer, ULONG OutputBufferLengthBytes, PULONG BytesReturned)

    Performs a control operation on a transport.

    :param Transport: The transport to perform the control operation on.

    :param ControlCode: The control code of the operation. The codes are transport-specific. See :doc:`../transports/index` for the list of control codes and the transports that support them. The codes that set options are valid only before the channel is opened. The queries (service thread, local address, statistics) are valid only after the open.

    :param InputBuffer: An optional pointer to a buffer containing input data for the control operation.

    :param InputBufferLengthBytes: The size of the input buffer in bytes.

    :param OutputBuffer: An optional pointer to a buffer that receives output data from the control operation.

    :param OutputBufferLengthBytes: The size of the output buffer in bytes.

    :param BytesReturned: An optional pointer to a variable that receives the size of the data returned in the output buffer in bytes.

.. code:: cpp

    HRESULT hr = LmqTransportControl(Transport,
                                     ControlCode,
                                     InputBuffer,
                                     InputBufferLengthBytes,
                                     OutputBuffer,
                                     OutputBufferLengthBytes,
                                     &BytesReturned);

The header names the control codes (``LMQ_TRANSPORTCONTROLCODE``), the modes
of ``SETXDPMODE``, and the inputs of the certificate codes of the ``quic://``,
``tls://``, ``tls+rio://`` and ``wss://`` transports:

- ``LMQ_CERTIFICATEHASH`` (``SETSERVERCERTIFICATEHASH``,
  ``SETCLIENTCERTIFICATEHASH``): the SHA-1
  thumbprint of a certificate in a system store, ``MY`` when ``StoreName`` is
  empty, of the current user, or of the local machine with
  ``LMQ_CERTIFICATEHASH_FLAG_MACHINE_STORE``.
- ``LMQ_CERTIFICATEPKCS12`` (``SETSERVERCERTIFICATEPKCS12``,
  ``SETCLIENTCERTIFICATEPKCS12``): a PKCS#12 blob
  with the certificate and its private key, and its optional password. The
  transport copies both.
- ``LMQ_CERTIFICATEVALIDATION`` (``SETCLIENTCERTIFICATEVALIDATION``): the name
  that the certificate of the server is issued to, also sent as the SNI (empty
  for the numeric address of the server), and flags.
  ``LMQ_CERTIFICATEVALIDATION_FLAG_NO_VALIDATION`` accepts any certificate:
  use it for tests only.

.. code:: cpp

    typedef enum _LMQ_TRANSPORTCONTROLCODE
    {
        LMQ_TRANSPORTCONTROL_GETSERVICETHREAD                   = 0x00216003,
        LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS = 0x0021A007,
        LMQ_TRANSPORTCONTROL_GETLOCALADDRESS                    = 0x00216013,
        LMQ_TRANSPORTCONTROL_GETSTATISTICS                      = 0x00216017,
        LMQ_TRANSPORTCONTROL_SETINTERFACE                       = 0x0021A01B,
        LMQ_TRANSPORTCONTROL_SETSENDRATE                        = 0x0021A01F,
        LMQ_TRANSPORTCONTROL_SETTTL                             = 0x0021A023,
        LMQ_TRANSPORTCONTROL_SETLINGERMS                        = 0x0021A027,
        LMQ_TRANSPORTCONTROL_SETHEARTBEATINTERVALMS             = 0x0021A033,
        LMQ_TRANSPORTCONTROL_SETPEERTIMEOUTMS                   = 0x0021A037,
        LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEHASH           = 0x0021A03B,
        LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEPKCS12         = 0x0021A03F,
        LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEVALIDATION     = 0x0021A043,
        LMQ_TRANSPORTCONTROL_SETMINIMUMTLSVERSION               = 0x0021A047,
        LMQ_TRANSPORTCONTROL_SETMULTICASTLOOPBACK               = 0x0021A04B,
        LMQ_TRANSPORTCONTROL_SETXDPMODE                         = 0x0021A04F
    }
    LMQ_TRANSPORTCONTROLCODE;

    #define LMQ_XDPMODE_AUTO    0UL
    #define LMQ_XDPMODE_GENERIC 1UL
    #define LMQ_XDPMODE_NATIVE  2UL

    #define LMQ_CERTIFICATEHASH_FLAG_MACHINE_STORE 0x00000001U

    typedef struct _LMQ_CERTIFICATEHASH
    {
        UINT32 Flags;
        BYTE ShaHash[20];
        CHAR StoreName[128];                                            // Zero-terminated
    }
    LMQ_CERTIFICATEHASH, *PLMQ_CERTIFICATEHASH;

    typedef struct _LMQ_CERTIFICATEPKCS12
    {
        const BYTE* Blob;
        UINT32 BlobLengthBytes;
        PCSTR Password;                                                 // Optional, zero-terminated
    }
    LMQ_CERTIFICATEPKCS12, *PLMQ_CERTIFICATEPKCS12;

    #define LMQ_CERTIFICATEVALIDATION_FLAG_NO_VALIDATION             0x00000001U // Accept any certificate: tests only!
    #define LMQ_CERTIFICATEVALIDATION_FLAG_REVOCATION_CHECK_END_CERT 0x00000002U
    #define LMQ_CERTIFICATEVALIDATION_FLAG_REVOCATION_CHECK_CHAIN    0x00000004U

    typedef struct _LMQ_CERTIFICATEVALIDATION
    {
        UINT32 Flags;
        WCHAR ServerName[128];                                          // Zero-terminated, empty for the numeric address
    }
    LMQ_CERTIFICATEVALIDATION, *PLMQ_CERTIFICATEVALIDATION;

Direct Buffer Access
^^^^^^^^^^^^^^^^^^^^

.. important::

    The Direct Buffer Access APIs are intended for
    advanced scenarios where the application needs to manage
    transport buffers directly. Use
    ``LMQ_CHANNELTYPE_RAW_ONE_TO_ONE`` or ``LMQ_CHANNELTYPE_RAW_MANY_TO_ONE``
    for this access. In n:1, receive from each transport handle separately. Forwarding channels,
    including ``RAW_ONE_TO_MANY`` and ``RAW_MANY_TO_MANY``, manage their own buffers
    and reject these calls with ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``.

    On each transport instance, make at most one call of each raw buffer
    function at a time. Send buffers in acquisition order. Synchronize
    access to each operation.

    **The application is responsible for synchronizing access to
    the raw transport buffers**.

    The same reasoning applies to ReceiveBuffer/DisposeBuffer.

    For most applications, the message posting and receiving APIs are
    sufficient and easier to use. With them, LwMQ manages the transport
    buffers.

.. c:function:: LMQAPI LmqRawChannelGetBuffer(LMQ_TRANSPORT Transport, UINT32 TimeoutMs, PLMQ_TRANSPORTBUFFER* Buffer)

    Obtains a pointer to a transport buffer for sending a raw data block.

    :param Transport: The transport to obtain the buffer from.

    :param TimeoutMs: The maximum buffer wait in milliseconds, or INFINITE. A timeout does not cancel later buffer acquisition. If the transport is waiting for a peer, the wait includes connection time; peer loss alone is not returned as an error.

    :param Buffer: A pointer to a variable that receives a pointer to the obtained transport buffer.

    .. note:: The function returns E_UNEXPECTED if the channel is not open. It returns HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0) if LmqCloseChannel() closes the channel during the wait.

.. c:function:: LMQAPI LmqRawChannelSendBuffer(LMQ_TRANSPORT Transport, PLMQ_TRANSPORTBUFFER* Buffer, BOOL EraseBufferAfterSending)

    Sends a raw data block through a transport using a transport buffer obtained from LmqRawChannelGetBuffer().

    :param Transport: The transport to send the buffer through.

    :param Buffer: A pointer to the transport buffer to send.

    :param EraseBufferAfterSending: If TRUE, requests erasure of the buffer content before reuse. This does not erase other copies held by the application, system, or peer.

    .. note:: A buffer obtained before the connection was lost belongs to the lost connection: sending it drops it silently and the function succeeds. On failure the caller still owns the buffer. The function returns E_UNEXPECTED if the channel is not open.

.. c:function:: LMQAPI LmqRawChannelReceiveBuffer(LMQ_TRANSPORT Transport, UINT32 TimeoutMs, PLMQ_TRANSPORTBUFFER* Buffer)

    Receives a raw data block through a transport using a transport buffer.

    :param Transport: The transport to receive the buffer from.

    :param TimeoutMs: The maximum receive wait in milliseconds, or INFINITE. A timeout does not cancel a later receive. Peer loss alone is not returned as an error: the function waits for reconnection within the timeout. Complete buffers from the previous connection can still be returned before data from the next connection. Apply the invalidation check documented for LmqRawChannelDisposeBuffer().

    :param Buffer: A pointer to a variable that receives a pointer to the transport buffer containing the received data.

    .. note:: The function returns E_UNEXPECTED if the channel is not open. It returns HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0) if LmqCloseChannel() closes the channel during the wait.

.. c:function:: LMQAPI LmqRawChannelDisposeBuffer(LMQ_TRANSPORT Transport, PLMQ_TRANSPORTBUFFER* Buffer, BOOL EraseBufferBeforeDisposing)

    Disposes a transport buffer obtained from LmqRawChannelReceiveBuffer() once its data was consumed, or a buffer obtained from LmqRawChannelGetBuffer() that will never be sent.

    :param Transport: The transport the buffer belongs to.

    :param Buffer: A pointer to the transport buffer to dispose.

    :param EraseBufferBeforeDisposing: If TRUE, requests erasure of the buffer content before disposal. This does not erase other copies held by the application, system, or peer.

    .. important:: S_FALSE invalidates the received data. Discard everything read from that buffer and do not act on it. This result can occur with IPC if the connection was lost before disposal. Test for S_FALSE explicitly: SUCCEEDED() also accepts it. Defer actions that depend on received IPC data until disposal returns S_OK.

    .. note:: The function returns E_UNEXPECTED if the channel is not open.

Raw Channels of Several Peers
-----------------------------

A raw round-robin or raw broadcast channel moves the buffers of each of its
peers, the transports that the application added and the peers that its
listeners admitted. A peer is named by its ``LMQ_PEER``: from the peer
callback, ``LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS``, ``FINDPEER``,
``GETTRANSPORTPEER``, or the functions below with ``LMQ_PEER_ANY``. The
``LMQ_TRANSPORT`` functions above return
``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)`` on these channels.

- One thread at a time makes the sending calls of a channel (get, send,
  disposal of a buffer obtained for sending, ``LmqRawChannelNotifyWhenReady()``,
  ``LmqRawChannelBroadcast()``), and one thread at a time its receiving calls
  (receive, disposal of a received buffer). The two can be the same thread or
  two threads. A sending thread and a receiving thread of one channel run
  at the same time and do not wait for each other, so a bidirectional peer
  can receive on one thread and send on another. Threads that serve different
  channels are independent of each other.
- A peer that a listener admitted can leave. Its ``LMQ_PEER`` then fails with
  ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)`` for new buffers. The
  buffers that the application holds stay valid until it gives them back,
  and the buffers that the peer delivered before it left are still received,
  in order. Give back every buffer before ``LmqCloseChannel()``.
- A transport that the application added is a peer for as long as the
  channel is open. When its connection is lost, its calls wait for the
  connection, as on a raw one-to-one channel.

.. c:type:: LMQ_BROADCASTRESULT

    Counts peers served or skipped by :c:func:`LmqRawChannelBroadcast`.

.. c:type:: PLMQ_BROADCASTRESULT

    Pointer to an :c:type:`LMQ_BROADCASTRESULT` value.

.. code:: cpp

    typedef struct _LMQ_BROADCASTRESULT
    {
        ULONG PeersSent;
        ULONG PeersDroppedNoBuffer;
        ULONG PeersDroppedTooLarge;
        ULONG Reserved;
    }
    LMQ_BROADCASTRESULT, *PLMQ_BROADCASTRESULT;

.. c:function:: LMQAPI LmqRawChannelGetPeerBuffer(LMQ_CHANNEL Channel, LMQ_PEER Peer, UINT32 TimeoutMs, PLMQ_PEER SelectedPeer, PLMQ_TRANSPORTBUFFER* Buffer)

    Obtains an empty buffer of a peer, to be filled and sent with
    LmqRawChannelSendPeerBuffer(), or given back with
    LmqRawChannelDisposePeerBuffer().

    :param Channel: A raw round-robin or raw broadcast channel.

    :param Peer: A sending peer, or, on a raw round-robin channel,
        ``LMQ_PEER_ANY``: the next peer in round-robin order that has a free
        buffer and whose gate is open.

    :param TimeoutMs: The longest wait in milliseconds, zero to poll, or INFINITE.

    :param SelectedPeer: Receives the peer of the buffer. Required with ``LMQ_PEER_ANY``.

    :param Buffer: Receives the buffer. ``BufferSizeBytes`` is its capacity.

    .. note:: The function returns HRESULT_FROM_WIN32(WAIT_TIMEOUT) when no buffer came within the timeout, HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED) when the peer left, HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0) when the channel closes, and E_INVALIDARG for a peer that does not send or for ``LMQ_PEER_ANY`` on a raw broadcast channel.

.. c:function:: LMQAPI LmqRawChannelSendPeerBuffer(LMQ_CHANNEL Channel, LMQ_PEER Peer, PLMQ_TRANSPORTBUFFER* Buffer, BOOL EraseBufferAfterSending)

    Sends a buffer of a peer, whose ``BufferSizeBytes`` was set to the number of bytes to send. The buffer is delivered whole, or lost.

    :param Channel: The channel.

    :param Peer: The peer of the buffer.

    :param Buffer: The buffer. Nulled on success, and when the peer left: the buffer is then taken back, unsent, and the function returns HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED). On another failure the caller still owns the buffer.

    :param EraseBufferAfterSending: If TRUE, requests erasure of the buffer content once sent.

.. c:function:: LMQAPI LmqRawChannelReceivePeerBuffer(LMQ_CHANNEL Channel, LMQ_PEER Peer, UINT32 TimeoutMs, PLMQ_PEER SourcePeer, PLMQ_TRANSPORTBUFFER* Buffer)

    Receives a buffer of a peer, or, with ``LMQ_PEER_ANY``, of any peer. The
    peers that have buffers take turns, one buffer each, and the buffers of
    each peer come in the order of reception.

    :param Channel: The channel.

    :param Peer: A receiving peer, or ``LMQ_PEER_ANY``.

    :param TimeoutMs: The longest wait in milliseconds, zero to poll, or INFINITE.

    :param SourcePeer: Receives the peer of the buffer, or of the ready report. Required with ``LMQ_PEER_ANY``.

    :param Buffer: Receives the buffer: ``BufferSizeBytes`` valid bytes.

    .. important:: With ``LMQ_PEER_ANY``, the function returns S_FALSE and no buffer for a ready report: ``SourcePeer`` was armed with LmqRawChannelNotifyWhenReady() and has room to send now. Test for S_FALSE explicitly: SUCCEEDED() also accepts it.

    .. note:: The function returns HRESULT_FROM_WIN32(WAIT_TIMEOUT) when nothing came within the timeout, and HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED) when the peer left and none of its buffers is left.

Waiting on Several Channels
^^^^^^^^^^^^^^^^^^^^^^^^^^^

One thread can serve several raw round-robin and broadcast channels, and wait
on other handles of the application, such as a stop event or a timer, with
the receive event of each channel (``LMQ_CHANNELCONTROLCODE_GETRECEIVEEVENT``):

- After ``LmqRawChannelReceivePeerBuffer()`` with ``LMQ_PEER_ANY`` returned
  ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``, the channel signals its receive event
  when a buffer or a ready report arrives, when receiving fails for the whole
  channel, and when the channel closes.
- Wait on the events with ``WaitForMultipleObjects()`` or
  ``NtWaitForMultipleObjects()``. For each signaled channel, call
  ``LmqRawChannelReceivePeerBuffer()`` with ``LMQ_PEER_ANY`` and a zero timeout
  until it returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``: that call arms the
  event again. A buffer that arrives while the call arms the event signals
  it.
- A signal can come with nothing to take: the next receive returns
  ``WAIT_TIMEOUT`` and arms the event.
- The thread that waits on the event of a channel is the receiving thread of
  that channel.

A message channel with a receive queue has the same event, in the same way,
with ``LmqReceiveMessage()`` in place of ``LmqRawChannelReceivePeerBuffer()``:

- After ``LmqReceiveMessage()`` returned ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``,
  the channel signals its receive event when a message is queued. The event
  also signals when the control returns with messages queued already, so a
  thread can wait before it received.
- For each signaled channel, call ``LmqReceiveMessage()`` with a zero timeout
  until it returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``: that call arms the
  event again. A message that is queued while the call arms the event signals
  it.
- When the channel closes or receiving fails for the whole channel, the event
  stays signaled each time ``LmqReceiveMessage()`` fails. The receive returns
  the failure.
- The event signals for every receive queue type. The receive order of one
  channel is unchanged. The application chooses the order in which it serves
  the signaled channels.

.. code:: cpp

    HANDLE Events[3]{ StopEvent };

    for (ULONG Index = 0; Index < 2; Index++)
    {
        RETURN_IF_FAILED(LmqChannelControl(Channels[Index],
                                           LMQ_CHANNELCONTROLCODE_GETRECEIVEEVENT,
                                           nullptr,
                                           0,
                                           &Events[Index + 1],
                                           sizeof(HANDLE),
                                           nullptr));
    }

    for (;;)
    {
        //
        // Drain every channel: the last receive of each arms its event.
        //

        for (ULONG Index = 0; Index < 2; Index++)
        {
            LMQ_PEER Source{};
            PLMQ_TRANSPORTBUFFER Buffer{};

            while (LmqRawChannelReceivePeerBuffer(Channels[Index],
                                                  LMQ_PEER_ANY,
                                                  0,
                                                  &Source,
                                                  &Buffer) == S_OK)
            {
                Process(Index,
                        Source,
                        Buffer);

                RETURN_IF_FAILED(LmqRawChannelDisposePeerBuffer(Channels[Index],
                                                                Source,
                                                                &Buffer,
                                                                FALSE));
            }
        }

        if (WaitForMultipleObjects(ARRAYSIZE(Events),
                                   &Events[0],
                                   FALSE,
                                   INFINITE) == WAIT_OBJECT_0)
        {
            break;
        }
    }

The loop above treats any result other than ``S_OK`` as the end of the
drain. Check for ``S_FALSE`` (a ready report) and for failures as the
application needs.

.. c:function:: LMQAPI LmqRawChannelDisposePeerBuffer(LMQ_CHANNEL Channel, LMQ_PEER Peer, PLMQ_TRANSPORTBUFFER* Buffer, BOOL EraseBufferBeforeDisposing)

    Gives back a buffer of a peer: a received buffer once its data was consumed, or a buffer obtained for sending that will not be sent. It works when the peer left.

    :param Channel: The channel.

    :param Peer: The peer of the buffer.

    :param Buffer: The buffer. Nulled on success.

    :param EraseBufferBeforeDisposing: If TRUE, requests erasure of the buffer content first.

    .. important:: S_FALSE invalidates the received data, as for LmqRawChannelDisposeBuffer().

.. c:function:: LMQAPI LmqRawChannelNotifyWhenReady(LMQ_CHANNEL Channel, LMQ_PEER Peer)

    Asks for a report when a sending peer that has no free buffer has one: LmqRawChannelReceivePeerBuffer() with ``LMQ_PEER_ANY`` returns S_FALSE with the peer, once. Use it to keep a buffer for a full peer without a wait on that peer. A peer that leaves meanwhile is not reported.

    :param Channel: The channel.

    :param Peer: The peer.

    .. note:: The function returns S_OK when the report follows, S_FALSE when the peer has a free buffer now (no report follows), HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED) when the transport of the peer does not report free buffers (``ipc://``, and the transports without a listener: use a timed LmqRawChannelGetPeerBuffer() for that peer), and HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED) when the peer left.

.. c:function:: LMQAPI LmqRawChannelBroadcast(LMQ_CHANNEL Channel, PCVOID Data, SIZE_T DataSizeBytes, LMQ_PEER ExcludedPeer, UINT32 TimeoutMs, PLMQ_BROADCASTRESULT Result)

    Sends a copy of the data in one buffer of every sending peer of a raw broadcast channel whose gate is open, except ``ExcludedPeer``. The function reads the caller's memory and copies it once per peer.

    :param Channel: A raw broadcast channel.

    :param Data: The data.

    :param DataSizeBytes: Its size.

    :param ExcludedPeer: The peer to leave out, or ``LMQ_PEER_NONE``. A peer that left leaves out nobody.

    :param TimeoutMs: With ``LMQ_BROADCASTPOLICY_BLOCK``, the longest wait for the buffers of the peers, for the whole call. Ignored with ``LMQ_BROADCASTPOLICY_DROP``, the default.

    :param Result: Receives the number of peers served, and of the peers missed: without a free buffer (``PeersDroppedNoBuffer``, also counted in ``MessagesDroppedNoBuffer``), or with buffers smaller than the data (``PeersDroppedTooLarge``). Optional.

    .. note:: The function returns S_OK when it ran (see ``Result``), HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0) when the channel closes, and E_INVALIDARG on another channel type.

.. code:: cpp

    //
    // One loop for every neighbor: buffers from any peer, and the reports of
    // the peers that have room again.
    //

    LMQ_PEER From;
    PLMQ_TRANSPORTBUFFER In;

    HRESULT hr = LmqRawChannelReceivePeerBuffer(Channel,
                                                LMQ_PEER_ANY,
                                                1000,
                                                &From,
                                                &In);

    if (hr == S_FALSE)
    {
        // From has room: send what waits for it.
    }
    else if (hr == S_OK)
    {
        // Process In, then give it back.

        hr = LmqRawChannelDisposePeerBuffer(Channel,
                                            From,
                                            &In,
                                            FALSE);
    }

Posting and Receiving
=====================

.. c:function:: LMQAPI LmqPostMessage(LMQ_SENDQUEUE SendQueue, PLMQ_MESSAGE Message, UINT32 TimeoutMs)

    Queues a message for sending through a communication channel.

    :param SendQueue: The send queue to send the message through.

    :param Message: Pointer to the message handle. On success, the channel takes ownership and sets the handle to null. The caller must then stop using that reference. On failure, the caller retains ownership and must retry or destroy the unposted message.

    :param TimeoutMs: The maximum time to wait for the message to be accepted for sending, in milliseconds. A value of INFINITE can be used to wait indefinitely. Pass zero for an unbounded send queue; it does not wait for queue capacity.

    .. note:: On a standard queue, a post can succeed when the channel waits for a peer. A post can fail because of the channel state, the message validity or size, the queue capacity, or the permanent failure of all sending transports.

    An IPC Direct post waits for a peer and space for the payload. It
    copies and publishes one frame before returning success. Zero polls.
    A timeout returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``. A message
    with a frame count other than one returns
    ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``.

    .. note:: The function returns E_UNEXPECTED if the channel is not open. It also returns E_UNEXPECTED if LmqCloseChannel() closes the channel during the wait for room in a bounded send queue. The caller still owns the message.

    .. note:: A full discarding queue discards its oldest message, or the message posted, and the function returns S_OK. The discarded message is released inside this call: the release callbacks of its external frames run on the posting thread before the function returns.

    .. note:: On buffered message transports, the encoded message must fit in each sending transport's buffer capacity. If it exceeds the smallest configured capacity, the post fails with HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE). On failure, the caller still owns the message: retry or destroy it with LmqDestroyUnpostedMessage().

.. code:: cpp

    HRESULT hr = LmqPostMessage(SendQueue,
                                &Message,
                                1000); // Wait up to 1 second.

.. c:function:: LMQAPI LmqPostMessageWithTag(LMQ_SENDQUEUE SendQueue, PLMQ_MESSAGE Message, LONG_PTR Tag, UINT32 TimeoutMs)

    Queues a message for sending through a communication channel with an associated user-defined tag.

    :param SendQueue: The tagged send queue to send the message through.

    :param Message: Pointer to the message handle. On success, the channel takes ownership and sets the handle to null. The caller must then stop using that reference. On failure, the caller retains ownership and must retry or destroy the unposted message.

    :param Tag: A tag value that the application defines. LwMQ reads it when it queues the message. A queued message that is not sent yet and has the same tag is removed before the new message is queued. A value of 0 means "no tag": the message is queued in FIFO order.

    :param TimeoutMs: The maximum time to wait for the message to be accepted for sending, in milliseconds. A value of INFINITE can be used to wait indefinitely. Pass zero for an unbounded send queue; it does not wait for queue capacity.

    .. note:: A tag can replace an older pending value, for example a progress update. Replacement affects messages still in the queue; it cannot recall a message already being sent. Tags are local and are not transmitted. Use LMQ_SENDQUEUETYPE_MULTIPRODUCER_UNBOUNDED_TAGGED, LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_OLDEST, or LMQ_SENDQUEUETYPE_MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_NEWEST. Other queue types reject this call.

    .. note:: The ownership, peer-wait, and message-size rules of LmqPostMessage() also apply here. An IPC Direct send queue accepts tag zero. Other tags return ``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``.

    .. note:: The close and discard rules of LmqPostMessage() also apply here. The replaced or discarded message is released inside this call. The release callbacks of its external frames run on the posting thread before the function returns.

.. code:: cpp

    HRESULT hr = LmqPostMessageWithTag(SendQueue,
                                       &Message,
                                       ProgressMessageTag, // Coalesce per tag.
                                       1000); // Wait up to 1 second.

.. c:function:: LMQAPI LmqReceiveMessage(LMQ_CHANNEL Channel, UINT32 TimeoutMs, PUSHORT FrameCount, PUINT64 PayloadSizeBytes, PLMQ_MESSAGE Message)

    Receives a message from a communication channel.

    :param Channel: The communication channel to receive the message from.

    :param TimeoutMs: The maximum time to wait for a message to be received, in milliseconds. A value of INFINITE can be used to wait indefinitely. All types of receive queues are waitable. Use a value of zero to return immediately (with an error) on an empty queue. A timeout is reported as HRESULT_FROM_WIN32(WAIT_TIMEOUT).

    :param FrameCount: A pointer to a variable that receives the number of frames in the received message if successful. If the function fails, the value is set to zero.

    :param PayloadSizeBytes: An optional pointer to a variable that receives the total size of all frame payloads in bytes in the received message. If the function fails and this pointer was supplied, the value is set to zero.

    :param Message: A pointer to a variable that receives the received message instance on success. The application takes ownership of the received message and is responsible for destroying it when it is no longer needed by calling LmqDisposeReceivedMessage().

    .. note:: FrameCount and PayloadSizeBytes, when supplied, are set to zero on every failure, including a timeout, and Message is set to null.

    IPC Direct returns one frame. The received message holds its shared
    payload until its last reference is released. Use one receiving
    thread for this function and :c:func:`LmqReadIpcDirectMessage`.

    .. note:: Peer loss alone is not a receive error. Messages received before the loss stay available, and the channel can receive again after the peer reconnects. If all receiving transports fail permanently, the function returns the failure after the application consumes the pending received messages. The function returns E_UNEXPECTED if the channel is not open or has no receive queue. It also returns E_UNEXPECTED if LmqCloseChannel() closes the channel during the wait for a message, with any timeout, INFINITE included.

    .. note:: A returned message contains all its frames. On buffered message transports, a malformed received buffer is discarded without delivering its messages and is counted in BuffersDiscardedMalformed. Messages above LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE, and messages with more frames than LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT, are discarded and counted in MessagesDiscardedTooLarge.

    .. note:: The application can append frames to a received message with LmqAppendFrame(), LmqAppendStaticFrame(), or LmqAppendExternalFrame(), whatever its frame count, and forward it by posting a reference created with LmqCreateMessageRef(). The appended frames follow the received frames. A reference seals the message: append every frame before you create one. Static and external frame data follow the lifetime rules of those functions. Two kinds of received messages cannot take frames, and the append returns UI_E_OBJECT_SEALED: an inproc message that the sending application still references, and an IPC Direct message.

.. code:: cpp

    USHORT FrameCount;
    LMQ_MESSAGE Message;
    UINT64 PayloadSizeBytes;

    HRESULT hr = LmqReceiveMessage(Channel,
                                   INFINITE, // Wait indefinitely.
                                   &FrameCount,
                                   &PayloadSizeBytes,
                                   &Message);

.. c:function:: LMQAPI LmqDisposeReceivedMessage(PLMQ_MESSAGE Message)

    Disposes a received message that is no longer needed.

    :param Message: A pointer to the received message to dispose. The pointer is set to NULL before the function returns.

    .. note:: A received message can be disposed of on any thread and in any order, including after its channel is closed, opened again, or destroyed.

.. code:: cpp

    HRESULT hr = LmqDisposeReceivedMessage(&Message);

IPC Direct Messages
===================

Use these functions with :doc:`../transports/ipc-direct`.

.. c:type:: PLMQ_IPCDIRECTMESSAGECALLBACK

    Callback for a borrowed IPC Direct message.

    .. code:: cpp

        typedef VOID (CALLBACK *PLMQ_IPCDIRECTMESSAGECALLBACK)(
            PCVOID Data,
            UINT64 DataSize,
            ULONG64 Timestamp,
            PVOID Context
            ) LMQ_NOEXCEPT;

    ``Data`` points to read-only bytes valid until the callback returns.
    ``DataSize`` gives their length in bytes. ``Timestamp`` is the
    sender's frame timestamp. ``Context`` is the optional caller context.

.. c:function:: LMQAPI LmqWriteIpcDirectMessage(LMQ_SENDQUEUE SendQueue, PCVOID Data, UINT64 DataSize, ULONG64 Timestamp, UINT32 TimeoutMs)

    Copies and publishes one message on the calling thread.

    :param SendQueue: The IPC Direct send queue for this producer thread. Use one producer per queue.
    :param Data: Readable source bytes. A null pointer is valid if ``DataSize`` is zero. Keep the source readable and unchanged until the call returns.
    :param DataSize: Payload length in bytes.
    :param Timestamp: The frame timestamp, preserved as supplied.
    :param TimeoutMs: Wait for a peer and payload storage in milliseconds. Zero polls. ``INFINITE`` waits until publication, close, or failure.

    Returns ``S_OK`` after publication, ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``
    on timeout, ``HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE)`` if
    the payload exceeds the configured maximum, and ``E_UNEXPECTED`` if
    the channel is closed. An incompatible queue or a null source with
    nonzero length returns ``E_INVALIDARG``.

.. c:function:: LMQAPI LmqReadIpcDirectMessage(LMQ_CHANNEL Channel, PLMQ_IPCDIRECTMESSAGECALLBACK Callback, PVOID Context, UINT32 TimeoutMs)

    Calls the callback on the receiving thread for one message. Copy the
    payload inside the callback if it must outlive the callback.

    :param Channel: The receiving IPC Direct channel.
    :param Callback: The receive callback. It must return normally and must not call into the same channel.
    :param Context: An optional pointer passed to the callback.
    :param TimeoutMs: Wait for a message in milliseconds. Zero polls. ``INFINITE`` waits until a message arrives, the channel closes, or an error occurs.

    Returns ``S_OK`` after the callback returns,
    ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` on timeout, and ``E_UNEXPECTED``
    if the channel is closed or has no receiving transport. An
    incompatible channel type returns ``E_INVALIDARG``. Use the
    channel's one receiving thread for this function and
    :c:func:`LmqReceiveMessage`.

.. c:function:: LMQAPI LmqCopyOutIpcDirectMessage(LMQ_CHANNEL Channel, PVOID Buffer, UINT64 BufferSize, PUINT64 DataSize, PULONG64 Timestamp, UINT32 TimeoutMs)

    Copies one message into the caller's buffer and returns its storage to
    the sender before the call returns. It creates no message handle and
    calls no callback.

    :param Channel: The receiving IPC Direct channel.
    :param Buffer: Receives the message data. It can be ``nullptr`` when ``BufferSize`` is zero.
    :param BufferSize: The size of ``Buffer`` in bytes.
    :param DataSize: Receives the size of the message data in bytes, also when the call fails with ``ERROR_INSUFFICIENT_BUFFER``.
    :param Timestamp: Receives the timestamp of the message. Optional.
    :param TimeoutMs: Wait for a message in milliseconds. Zero polls. ``INFINITE`` waits until a message arrives, the channel closes, or an error occurs.

    Returns ``S_OK`` after the copy, and
    ``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)`` when the next message
    is larger than ``BufferSize``: the call copies nothing, the message
    stays for the next read, and ``DataSize`` receives its size. Returns
    ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` on timeout and ``E_UNEXPECTED`` if
    the channel is closed or has no receiving transport. An incompatible
    channel type, or a null ``Buffer`` with a nonzero ``BufferSize``,
    returns ``E_INVALIDARG``. Use the channel's one receiving thread for
    this function, :c:func:`LmqReadIpcDirectMessage` and
    :c:func:`LmqReceiveMessage`.

.. seealso::

   * :doc:`../guide/messaging-lifecycle`
     for ownership transfers, borrowed data, and shutdown order.
   * :doc:`../guide/tutorial-buffers-and-frames`
     for sample code that checks buffer limits and assembles multipart
     messages.
