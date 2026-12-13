############################################
Buffer Limits, Frames and Channel Statistics
############################################

This tutorial builds a small program that exchanges multipart messages
between two channels of one process over TCP loopback. You size the
transport buffers from the limits of the transport, build a message from
several frames and enumerate them, lend an application buffer to a message
as an external frame, bound the receive queue, and read the counters and
the failure status of a channel. The ``BufferLimits``,
``MultipartMessages``, ``ExternalFrames``, ``BoundedReceiveQueues``, and
``ChannelStatistics`` samples contain the complete programs; two of them,
``MultipartMessages`` and ``BoundedReceiveQueues``, use the in-process
transport. See :doc:`samples` for how to build and run them.

.. tip::

   Run :ref:`the sample instructions <run-frame-samples>` before working through the code.

   Start with ``MultipartMessages`` to see the frame boundaries. Then run
   ``BufferLimits`` to see how buffer size affects a TCP exchange. The default
   ``BoundedReceiveQueues`` run keeps messages 9 through 12 with discard-oldest
   and messages 1 through 4 with discard-newest.

The page builds on the delivery model of :doc:`messaging`: a message holds
zero or more frames, a successful post transfers the message to the channel,
and a peer receives a whole message or nothing. Send queue policies, tags,
and priorities are in :doc:`queues`. Local coordination with barriers is in
:doc:`barriers`. The signatures and the complete return codes are in
:doc:`../api/messaging`.

The snippets are C. They return the first failure to the caller through
``RETURN_IF_FAILED()``. The samples take that macro from the Windows
Implementation Libraries; a C program can define it as follows. The complete
programs also close and destroy the channels on every path.

.. code:: cpp

   #include <stdio.h>
   #include <api-lwmq-messaging.h>

   #define RETURN_IF_FAILED(expression)              \
       do                                            \
       {                                             \
           const HRESULT hrCheck = (expression);     \
           if (FAILED(hrCheck))                      \
           {                                         \
               return hrCheck;                       \
           }                                         \
       } while (0)

.. contents:: On this page
   :local:
   :depth: 1

Query the Transport Limits
==========================

.. figure:: /diagrams/guide-tutorial-buffers-and-frames-fit-a-message.svg
   :alt: Fit an encoded message in a buffer. Query the transport limits before choosing a buffer size. Include the wire headers and all frame bytes when checking that a message fits.
   :width: 518px
   :figclass: lwmq-diagram

``LmqQueryTransportBufferLimits()`` returns the limits of the transport that
handles a descriptor. It does not create a transport. For most transports,
only the scheme of the descriptor matters. The RDMA transport loads the
provider of the adapter that the descriptor selects, because its limits
depend on the adapter. For a configured USB4 link, query the limits with
the USB4 interface address in the ``rdma://`` descriptor. See
:ref:`deploy-usb4-rdma` to verify raw buffer transfers between two
Windows PCs before sending AI workload data.

.. code:: cpp

   LMQ_TRANSPORTBUFFERLIMITS Limits = { 0 };

   RETURN_IF_FAILED(LmqQueryTransportBufferLimits(L"tcp://127.0.0.1:5555",
                                                  &Limits,
                                                  sizeof(Limits)));

   printf("Buffers of at most %zu bytes, %ld send buffers, %ld receive buffers.\n",
          Limits.MaxBufferSizeBytes,
          Limits.MaxPendingSendBuffers,
          Limits.MaxPendingReceiveBuffers);

The structure has these fields:

* ``MaxBufferSizeBytes``: the largest transport buffer, in bytes. It is the
  largest encoded message, with all its frames and the encoding overhead,
  that the transport can carry.
* ``MaxPendingSendBuffers`` and ``MaxPendingReceiveBuffers``: the largest
  numbers of send and receive buffers that ``LmqAddTransport()`` accepts
  for the transport.
* ``MaxInlineDataSize``: used by the RDMA transport. The other transports
  report zero. ``Reserved`` is zero.

Pass ``sizeof(LMQ_TRANSPORTBUFFERLIMITS)`` as the size. Another size fails
with ``E_UNEXPECTED``, a null descriptor with ``E_POINTER``, and a
descriptor that no transport handles with
``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``. The query can also fail for a
transport-specific reason. The QUIC transport needs ``msquic.dll`` and
fails with ``HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)`` without it. The LLDP
transport reads the limits of the adapter from the LwMQ LLDP driver, whose
device only SYSTEM and administrators can open by default: the query fails
with ``HRESULT_FROM_WIN32(ERROR_ACCESS_DENIED)`` without elevation.

The ``inproc://`` transport has no transport buffers and reports zero for
the size and both counts. Pass zero for all three to ``LmqAddTransport()``.
A reported limit is a configuration bound. It does not reserve the memory or
the provider resources that a transport with those values needs at runtime.
See :doc:`../transports/index`.

The ``BufferLimits`` sample prints the limits of ``inproc://``, ``npipe://``,
``tcp://``, and ``udp://`` descriptors.

Size the Buffers and Open the Channels
======================================

LwMQ does not fragment messages. A whole encoded message, with all its
frames, must fit in one transport buffer, and the transport transfers the
buffer as a unit: the peer receives the whole message, or nothing. Several
small messages can share one buffer. The in-process transport has no
buffers, and this rule does not apply to it.

The encoding adds a few bytes to the message and to each frame: a one-byte
segment header, a variable-length size or count field, and eight bytes for
each timestamp. :doc:`../transports/wire-format` specifies the exact layout.
The ``BufferLimits`` sample reserves 32 bytes for each frame and 32 bytes
for the message, which is more than the encoding needs, and checks the
result against the limit. The same buffer later serves as the frame data.

.. code:: cpp

   const USHORT FrameCount = 4;
   const SIZE_T FrameSize = 1000;
   SIZE_T Payload = 0;
   SIZE_T Overhead = 0;
   SIZE_T BufferSize = 0;
   PBYTE Pattern = nullptr;

   RETURN_IF_FAILED(SizeTMult(FrameCount, FrameSize, &Payload));
   RETURN_IF_FAILED(SizeTMult(FrameCount + 1, 32, &Overhead));
   RETURN_IF_FAILED(SizeTAdd(Payload, Overhead, &BufferSize));

   if (BufferSize > Limits.MaxBufferSizeBytes)
   {
       return HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE);
   }

   Pattern = (PBYTE)HeapAlloc(GetProcessHeap(), HEAP_ZERO_MEMORY, BufferSize);

   if (Pattern == nullptr)
   {
       return E_OUTOFMEMORY;
   }

The counts select how many buffers can be in flight in each direction. They
cost memory and must stay within the limits. A transport that only receives
takes zero send buffers, and the reverse. Four buffers of each kind are
enough for this exchange:

.. code:: cpp

   const LONG SendBuffers = (Limits.MaxPendingSendBuffers < 4) ? Limits.MaxPendingSendBuffers : 4;
   const LONG ReceiveBuffers = (Limits.MaxPendingReceiveBuffers < 4) ? Limits.MaxPendingReceiveBuffers : 4;

Now create the two channels. The receiver listens on the loopback address
with a receive-only transport. The sender connects with a send-only
transport and one send queue. Add transports and queues before the open:
opening seals the configuration. The receiver keeps the ``LMQ_TRANSPORT``
of its transport for the per-transport counters later in this tutorial.

.. code:: cpp

   LMQ_CHANNEL Receiver = nullptr;
   LMQ_CHANNEL Sender = nullptr;
   LMQ_TRANSPORT ReceiverTransport = nullptr;
   LMQ_SENDQUEUE Queue = nullptr;

   RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

   RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE, &Receiver));
   RETURN_IF_FAILED(LmqAddTransport(Receiver,
                                    L"tcp://127.0.0.1:5555",
                                    BufferSize,
                                    0,
                                    ReceiveBuffers,
                                    LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                    &ReceiverTransport));
   RETURN_IF_FAILED(LmqOpenChannel(Receiver,
                                   LMQ_CHANNELROLE_SERVER,
                                   LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                   LMQ_QUEUECAPACITY_UNBOUNDED));

   RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE, &Sender));
   RETURN_IF_FAILED(LmqAddTransport(Sender,
                                    L"tcp://127.0.0.1:5555",
                                    BufferSize,
                                    SendBuffers,
                                    0,
                                    LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                    nullptr));
   RETURN_IF_FAILED(LmqAddSendQueue(Sender,
                                    LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                    LMQ_SENDQUEUEPRIORITY_NORMAL,
                                    LMQ_QUEUECAPACITY_UNBOUNDED,
                                    &Queue));
   RETURN_IF_FAILED(LmqOpenChannel(Sender,
                                   LMQ_CHANNELROLE_CLIENT,
                                   LMQ_RECEIVEQUEUETYPE_NA,
                                   LMQ_QUEUECAPACITY_NA));

Either side can open first. A transport whose peer is not there yet waits
for it, and a posted message waits in the send queue until a peer connects.

Both endpoints use the same ``BufferSizeBytes``. ``LmqPostMessage()`` and
``LmqPostMessageWithTag()`` compare the encoded size of the message with
the smallest ``BufferSizeBytes`` of the channel's sending transports. A
message that does not fit fails at post time with
``HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE)``, and the caller
keeps the message: post a smaller message, or destroy this one with
``LmqDestroyUnpostedMessage()``. A single frame of ``BufferSize`` bytes
leaves no room for the encoding:

.. code:: cpp

   LMQ_MESSAGE Message = nullptr;
   HRESULT hr;

   RETURN_IF_FAILED(LmqCreateMessage(LMQ_MESSAGEFRAMECOUNT_DEFAULT, &Message));
   RETURN_IF_FAILED(LmqAppendStaticFrame(Message, Pattern, BufferSize, LMQ_TIMESTAMP_NONE));

   hr = LmqPostMessage(Queue, &Message, 0);

   if (hr == HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE))
   {
       //
       // Message is not null: the caller still owns it.
       //

       RETURN_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
   }
   else
   {
       RETURN_IF_FAILED(hr);
   }

A peer can have smaller buffers than the local configuration, for example
when another application built its channel with other values. The check at
post time uses the local configuration only. When the channel later finds
that a message does not fit an empty buffer of a transport, it drops the
message for that transport and counts it in
``MessagesDroppedNotFittingBuffer``. The message is never sent in parts. The
``ChannelStatistics`` sample shows this with a 1024-byte server buffer and a
4096-byte client buffer. Inspect the counters when traffic goes missing.

Build a Multipart Message and Enumerate Its Frames
==================================================

``LmqCreateMessage()`` takes a hint for the number of frames. The hint
reserves room for that many frames; the message can grow beyond it, up to
65,535 frames. Pass ``LMQ_MESSAGEFRAMECOUNT_DEFAULT`` when the count is
unknown. Three functions append a frame:

* ``LmqAppendFrame()`` copies the data into the message. The application
  can reuse or free its buffer when the call returns.
* ``LmqAppendStaticFrame()`` borrows the data. Keep it valid and unchanged
  for the lifetime of the destination channel and of every reference
  created from the message. Use it for constant data.
* ``LmqAppendExternalFrame()`` borrows the data and tells the application
  when the data is free again. The next section covers it.

Each frame can carry a timestamp: ``LMQ_TIMESTAMP_NONE``, an explicit
Windows NT time, ``LMQ_TIMESTAMP_USE_SYSTEMTIME``, or
``LMQ_TIMESTAMP_USE_SYSTEMTIME_PRECISE``.

``LmqQueryMaxInlineFrameSize()`` returns the largest frame payload that a
message stores inline, without a separate memory allocation. The value is
informational and depends on the LwMQ build. Larger frames are valid within
the message and transport limits. Build the message with frame N holding
``FrameSize`` bytes of value N:

.. code:: cpp

   USHORT MaxInlineFrameSize = 0;
   USHORT Index;

   RETURN_IF_FAILED(LmqQueryMaxInlineFrameSize(&MaxInlineFrameSize));

   printf("A frame of up to %hu bytes is stored inline.\n", MaxInlineFrameSize);

   RETURN_IF_FAILED(LmqCreateMessage(FrameCount, &Message));

   for (Index = 0; Index < FrameCount; Index++)
   {
       //
       // LmqAppendFrame() copies the data: one buffer serves every frame.
       //

       FillMemory(Pattern, FrameSize, (BYTE)Index);

       RETURN_IF_FAILED(LmqAppendFrame(Message, Pattern, FrameSize, LMQ_TIMESTAMP_NONE));
   }

``LmqGetFrameCount()`` returns the number of frames and the total payload.
``LmqGetFrameData()`` returns a read-only pointer to the data of one frame,
its size, and its timestamp, which is zero when the frame has none. The
message owns the data: do not change or free it, and do not use the pointer
after the message is posted, destroyed, or disposed of. To read the frames
in order, initialize an enumeration hint once with
``LmqInitFrameEnumHint()`` and pass it to every call. Each call then
continues from the previous frame.
The hint stays valid for the same message until the message goes away or
the hint is initialized again. Initialize it again before you use it with
another message.

.. code:: cpp

   USHORT Frames = 0;
   UINT64 PayloadBytes = 0;
   LMQ_MESSAGEFRAMEENUMHINT Hint;

   RETURN_IF_FAILED(LmqGetFrameCount(Message, &Frames, &PayloadBytes));
   RETURN_IF_FAILED(LmqInitFrameEnumHint(&Hint));

   for (Index = 0; Index < Frames; Index++)
   {
       PCVOID Data = nullptr;
       UINT64 Size = 0;
       ULONG64 Timestamp = 0;

       RETURN_IF_FAILED(LmqGetFrameData(Message, Index, &Data, &Size, &Timestamp, &Hint));

       printf("Frame %hu: %llu bytes.\n", Index, Size);
   }

   printf("%hu frames, %llu payload bytes.\n", Frames, PayloadBytes);

Pass ``nullptr`` for the outputs you do not need. The ``MultipartMessages``
sample queries only the sizes.

Post the message, then receive it on the other channel.
``LmqReceiveMessage()`` returns the frame count and the payload size with
the message, and the frames are read the same way. The received message
belongs to the application until ``LmqDisposeReceivedMessage()``. The
timeout is in milliseconds; ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` reports
that no message arrived in time.

.. code:: cpp

   LMQ_MESSAGE Received = nullptr;
   USHORT ReceivedFrames = 0;
   UINT64 ReceivedBytes = 0;

   RETURN_IF_FAILED(LmqPostMessage(Queue, &Message, 0));
   RETURN_IF_FAILED(LmqReceiveMessage(Receiver, 5000, &ReceivedFrames, &ReceivedBytes, &Received));

   //
   // Enumerate the frames of Received as above, with a hint of its own.
   //

   RETURN_IF_FAILED(LmqDisposeReceivedMessage(&Received));

The ``BufferLimits`` sample verifies every byte of every frame on both
sides of this exchange.

A successful post clears the handle, so a message is posted once. To send
the same frames again, or through another channel, create a reference with
``LmqCreateMessageRef()`` before the post. A reference shares the frames of
the message and has a lifetime of its own. Append every frame before you
create a reference: the reference seals the message, and a later append
fails with ``UI_E_OBJECT_SEALED``. Post each reference separately, and
destroy a reference that is not posted with ``LmqDestroyUnpostedMessage()``.
The ``MultipartMessages`` sample posts a message and a reference to it over
``inproc://`` and reads both:

.. code:: cpp

   static const CHAR Text[] = "A frame can refer to static data.";
   const UINT64 Sequence = 42;
   LMQ_MESSAGE Reference = nullptr;

   RETURN_IF_FAILED(LmqCreateMessage(2, &Message));
   RETURN_IF_FAILED(LmqAppendFrame(Message, &Sequence, sizeof(Sequence), LMQ_TIMESTAMP_NONE));
   RETURN_IF_FAILED(LmqAppendStaticFrame(Message, Text, sizeof(Text), LMQ_TIMESTAMP_NONE));
   RETURN_IF_FAILED(LmqCreateMessageRef(Message, &Reference));
   RETURN_IF_FAILED(LmqPostMessage(Queue, &Message, 0));
   RETURN_IF_FAILED(LmqPostMessage(Queue, &Reference, 0));

Lend Application Memory with External Frames
============================================

``LmqAppendExternalFrame()`` appends a frame that refers to memory the
application owns. The message does not copy the data. The channel reads the
application memory when it encodes the message into a transport buffer. For
an in-process peer, it copies the data when it hands the message over. The
receiving application always gets its own copy of the data.

The call takes an optional callback and context. LwMQ calls the callback
with the pointer, the size, and the context given to
``LmqAppendExternalFrame()``, and with one of two reasons:

* ``ACQUIRE_DATA``: called on the calling thread, before
  ``LmqAppendExternalFrame()`` returns. Return ``S_OK`` to lend the data. A
  failure becomes the result of ``LmqAppendExternalFrame()``: the frame is
  not appended, the message is unchanged, and no ``RELEASE_DATA`` follows.
* ``RELEASE_DATA``: called exactly once for each frame that was acquired,
  when LwMQ no longer needs the data. The application can then change,
  reuse, or free the memory. The return value is logged and has no other
  effect.

``RELEASE_DATA`` arrives in one of these situations:

* On the service thread of the channel, after the message was encoded into
  the transport buffers of the channel's sending transports, or copied for
  an in-process peer.
* On the posting thread, inside ``LmqPostMessage()`` or
  ``LmqPostMessageWithTag()``, when a tagged or discarding send queue
  replaces or discards the message.
* When LwMQ releases another message that it does not send: a message that
  a transport drops because it does not fit an empty buffer, or a message
  that is still queued when the channel closes.
* On the calling thread, when ``LmqAppendExternalFrame()`` fails after a
  successful ``ACQUIRE_DATA``.
* On the calling thread, when ``LmqDestroyUnpostedMessage()`` destroys a
  message that was never posted.

When references of the message exist, the frames are released after the
message and every reference have been released.

The ownership rule: the application keeps the memory valid and unchanged
from a successful ``ACQUIRE_DATA`` until ``RELEASE_DATA``. The
``RELEASE_DATA`` notification is the signal that the memory is free. With a
null callback, the data follows the rules of ``LmqAppendStaticFrame()``.
Keep the callback short. ``RELEASE_DATA`` can run on the service thread of
the channel or on an application thread that calls the API, and the
callback must not wait for the channel or close it with
``LmqCloseChannel()``. Callbacks follow the
``LMQ_NOEXCEPT`` contract.

The ``ExternalFrames`` sample lends one buffer to every message and waits
for its release before it writes the next message into the buffer. The
callback records the release in an event:

.. code:: cpp

   typedef struct _FRAME_CONTEXT
   {
       PVOID Buffer;
       UINT64 BufferSize;
       HANDLE ReleasedEvent;
   }
   FRAME_CONTEXT;

   HRESULT
   REENTRANT_CALLBACK
   FrameCallback (
       LQM_MESSAGECALLBACKREASON Reason,
       PCVOID Data,
       UINT64 DataSize,
       PVOID Context
       ) LMQ_NOEXCEPT
   {
       FRAME_CONTEXT* Frame = (FRAME_CONTEXT*)Context;

       //
       // LwMQ passes the pointer, the size, and the context given to
       // LmqAppendExternalFrame().
       //

       if ((Frame == nullptr) || (Data != Frame->Buffer) || (DataSize != Frame->BufferSize))
       {
           return E_UNEXPECTED;
       }

       switch (Reason)
       {
       case ACQUIRE_DATA:

           //
           // Return a failure here to refuse: LmqAppendExternalFrame() then
           // fails with that result, and no RELEASE_DATA follows.
           //

           return S_OK;

       case RELEASE_DATA:

           //
           // LwMQ does not read the buffer anymore.
           //

           return SetEvent(Frame->ReleasedEvent) ? S_OK : HRESULT_FROM_WIN32(GetLastError());

       default:

           return E_INVALIDARG;
       }
   }

The application writes the buffer only while it owns it: before the post,
and again after the callback reported ``RELEASE_DATA``. While no peer is
connected, the message waits in the send queue, and the buffer stays lent.

.. code:: cpp

   FRAME_CONTEXT Frame = { 0 };

   Frame.Buffer = Pattern;
   Frame.BufferSize = FrameSize;
   Frame.ReleasedEvent = CreateEventW(nullptr, TRUE, FALSE, nullptr);

   if (Frame.ReleasedEvent == nullptr)
   {
       return HRESULT_FROM_WIN32(GetLastError());
   }

   FillMemory(Pattern, FrameSize, 0x5A);

   RETURN_IF_FAILED(LmqCreateMessage(2, &Message));
   RETURN_IF_FAILED(LmqAppendFrame(Message, &Sequence, sizeof(Sequence), LMQ_TIMESTAMP_NONE));
   RETURN_IF_FAILED(LmqAppendExternalFrame(Message,
                                           Pattern,
                                           FrameSize,
                                           LMQ_TIMESTAMP_USE_SYSTEMTIME,
                                           FrameCallback,
                                           &Frame));
   RETURN_IF_FAILED(LmqPostMessage(Queue, &Message, 0));

   //
   // The post transferred the message to the channel. The buffer stays lent
   // until the callback reports RELEASE_DATA.
   //

   if (WaitForSingleObject(Frame.ReleasedEvent, 30000) != WAIT_OBJECT_0)
   {
       return HRESULT_FROM_WIN32(WAIT_TIMEOUT);
   }

   //
   // The buffer is free again: Pattern can be changed, reused, or freed.
   //

A larger application keeps a pool of buffers in flight. The sample also
refuses one ``ACQUIRE_DATA`` on purpose,
checks that the message still has no frame, and counts every callback:
one ``ACQUIRE_DATA`` and one ``RELEASE_DATA`` for each message sent.

Bound the Receive Queue
=======================

The receive queue of a 1:1 or n:1 message endpoint is selected in
``LmqOpenChannel()``. :doc:`queues` lists the four types. Two of them are
bounded and discard messages when they are full:

* ``LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST`` removes the
  oldest queued message to make room for an arrival. The queue keeps the
  newest ``Capacity`` messages.
* ``LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_NEWEST`` discards
  the arriving message. The queue keeps the first ``Capacity`` messages
  that arrived.

Several consumer threads can call ``LmqReceiveMessage()`` on both types.
The policy applies to each arrival, and a full receive queue never blocks
the sender or the transport. LwMQ releases a discarded message: the
application never sees it, and ``LMQ_CHANNELSTATISTICS`` has no counter for
it. Put a sequence number in the messages when the consumer must detect
gaps.

``LmqOpenChannel()`` checks the capacity against the type:

* A discarding queue needs a capacity greater than zero. Zero or a negative
  value fails with ``E_INVALIDARG``.
* ``LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED``,
  ``LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED``, and
  ``LMQ_RECEIVEQUEUETYPE_NA`` take ``LMQ_QUEUECAPACITY_NA``, which is zero.
  Any other value fails with ``E_INVALIDARG``.
* A rejected open changes nothing. The channel stays closed and opens with
  valid arguments.

The capacity counts messages. The ``BoundedReceiveQueues``
sample posts a burst of 12 sequence numbers over ``inproc://`` into a
receive queue of capacity 4, flushes the sender, and checks which messages
the consumer gets: 9 to 12 with discard oldest, 1 to 4 with discard newest,
and all of them with an unbounded queue. ``LmqFlushChannel()`` returns when
the sender has handed every queued message to its transport, which for
``inproc://`` means that the message was handed to the receiving channel.
The sample creates a sender and a receiver for each policy, opens the
receiver with that policy, and flushes the sender after the burst:

.. code:: cpp

   RETURN_IF_FAILED(LmqOpenChannel(Receiver,
                                   LMQ_CHANNELROLE_SERVER,
                                   LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST,
                                   4));

   //
   // Post the burst, then wait until the sender has handed every message
   // to its transport. The consumer then receives the survivors.
   //

   RETURN_IF_FAILED(LmqFlushChannel(Sender, 5000));

Size the capacity for a burst that the consumers can process, and for the
memory of the queued messages. ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE``
and ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT``, below, bound the payload
and the frame count of each received message.

Read the Counters and the Failure Status
========================================

``LmqChannelControl()`` performs the channel settings and queries. Each
control code takes an input, an output, or both, and each length must be
exactly the size of that data. Other lengths fail with
``HRESULT_FROM_WIN32(ERROR_INVALID_USER_BUFFER)``, except for the failure
status, which fails with ``E_INVALIDARG``. An unknown control code fails
with ``HRESULT_FROM_WIN32(ERROR_INVALID_FUNCTION)``.

Limit the Received Payload
--------------------------

``LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE`` sets the largest payload,
the total size of the frames, of a received message. The input is a
``UINT64``; zero, the default, means no limit. The optional output receives
the previous value. The control is legal at any time, also before the
channel is opened. A value above ``LONG64_MAX`` fails with
``E_INVALIDARG``.

.. code:: cpp

   UINT64 Limit = 256;
   UINT64 PreviousLimit = 0;

   RETURN_IF_FAILED(LmqChannelControl(Receiver,
                                      LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE,
                                      &Limit,
                                      sizeof(Limit),
                                      &PreviousLimit,
                                      sizeof(PreviousLimit),
                                      nullptr));

A transport with buffers discards a received message with a larger payload
and counts it in ``MessagesDiscardedTooLarge``. It delivers the other
messages of the same buffer. The in-process transport checks the maximum of
the receiving channel when it hands a message over, and discards and counts
a larger message the same way. ``LmqReceiveMessage()`` checks the messages
that were queued before the maximum was lowered when it takes them from the
receive queue, and never returns a message whose payload exceeds the
maximum.

Limit the Received Frame Count
------------------------------

``LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT`` sets the largest frame
count of a received message. The input is a ``UINT32``; zero, the default,
means no limit. The optional output receives the previous value. The
control is legal at any time, also before the channel is opened. A value
above ``LONG_MAX`` fails with ``E_INVALIDARG``.

.. code:: cpp

   UINT32 MaxFrameCount = 16;
   UINT32 PreviousMaxFrameCount = 0;

   RETURN_IF_FAILED(LmqChannelControl(Receiver,
                                      LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT,
                                      &MaxFrameCount,
                                      sizeof(MaxFrameCount),
                                      &PreviousMaxFrameCount,
                                      sizeof(PreviousMaxFrameCount),
                                      nullptr));

A received message with more frames is discarded and counted in
``MessagesDiscardedTooLarge``, like a message with a larger payload, at the
same three places: a transport with buffers, the in-process transport, and
``LmqReceiveMessage()``. A transport with buffers discards it before it
allocates memory for the message. ``LmqReceiveMessage()`` never returns a
message with more frames than the maximum.

Each frame of a received message takes memory in addition to its payload.
Set both maximums to bound the memory that a peer can make the channel
allocate for one message.

Read the Counters
-----------------

``LMQ_CHANNELCONTROLCODE_GETSTATISTICS`` returns an
``LMQ_CHANNELSTATISTICS`` structure. Without an input, it returns the
counters of the channel. With the ``LMQ_TRANSPORT`` of one of its
transports as the input, it returns the share of that transport. The
counters cover the whole life of the channel: opening the channel again
does not reset them. A transport of another channel fails with
``E_INVALIDARG``.

.. code:: cpp

   LMQ_CHANNELSTATISTICS Statistics = { 0 };
   ULONG BytesReturned = 0;

   RETURN_IF_FAILED(LmqChannelControl(Receiver,
                                      LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                                      nullptr,
                                      0,
                                      &Statistics,
                                      sizeof(Statistics),
                                      &BytesReturned));

   printf("Dropped %llu, malformed %llu, too large %llu.\n",
          Statistics.MessagesDroppedNotFittingBuffer,
          Statistics.BuffersDiscardedMalformed,
          Statistics.MessagesDiscardedTooLarge);

   //
   // The share of one transport: pass the LMQ_TRANSPORT that
   // LmqAddTransport() returned.
   //

   RETURN_IF_FAILED(LmqChannelControl(Receiver,
                                      LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                                      &ReceiverTransport,
                                      sizeof(ReceiverTransport),
                                      &Statistics,
                                      sizeof(Statistics),
                                      nullptr));

The structure has these counters:

* ``MessagesDroppedNotFittingBuffer``: messages the channel dropped for one
  transport because they did not fit an empty buffer of that transport.
* ``BuffersDiscardedMalformed``: received buffers discarded as a whole
  because they were malformed. None of their messages is delivered.
* ``MessagesDiscardedTooLarge``: received messages discarded because their
  payload or their frame count exceeded the maximum.
* ``Reserved``: zero.

Only the counters of the channel count the messages that
``LmqReceiveMessage()`` discards, those queued before a maximum was
lowered. The ``ChannelStatistics`` sample posts one message larger than the server transport buffer and within the
client buffer capacity. It also posts two messages above the receive limit
and three small messages. It checks both channels' counters and the server
transport's share.

Read the Failure Status
-----------------------

``LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS`` takes no input and returns an
``LMQ_CHANNELFAILURESTATUS`` structure. It reports the permanent transport
failures since the channel was last opened. A lost peer, while the transport
waits for a new connection, and a caller timeout are not failures.

.. code:: cpp

   LMQ_CHANNELFAILURESTATUS Status = { 0 };

   RETURN_IF_FAILED(LmqChannelControl(Sender,
                                      LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS,
                                      nullptr,
                                      0,
                                      &Status,
                                      sizeof(Status),
                                      nullptr));

   if ((Status.FailedSendingTransports != 0) || (Status.FailedReceivingTransports != 0))
   {
       printf("Failed transports: %lu sending, %lu receiving.\n",
              Status.FailedSendingTransports,
              Status.FailedReceivingTransports);
   }

``FailedSendingTransports`` and ``FailedReceivingTransports`` count every
permanently failed transport in each direction. ``SendFailure`` and
``ReceiveFailure`` hold the ``HRESULT`` of the failure once every transport
in that direction has failed. A partial failure therefore has a nonzero
count and an ``S_OK`` HRESULT. The fields are a snapshot taken while the
transports can change state, and the next open resets them. Once every
sending transport has failed, ``LmqPostMessage()`` returns the same
``HRESULT`` as ``SendFailure``, and the caller keeps the message.

The ``ChannelStatistics`` sample shows the status of an ``inproc://`` sender
whose peer was created without ``LMQ_TRANSPORTCREATIONFLAGS_RECEIVE``. The
peer discards the messages, and the posts succeed: a peer that cannot receive
is not a failure of the channel, because the next peer can be one that
receives. After ``LmqFlushChannel()``, the status reports an ``S_OK``
``SendFailure`` and no failed sending transport.

Place the Service Thread
------------------------

``LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR`` and
``LMQ_CHANNELCONTROLCODE_SERVICETHREADGROUPAFFINITY`` act on the service
thread that sends the messages of the channel. They need an open channel
and fail with ``E_UNEXPECTED`` before the open. A channel without a send
queue has no such thread, and the controls fail with ``E_INVALIDARG``. The
inputs are an initialized ``PROCESSOR_NUMBER`` and an initialized
``GROUP_AFFINITY``. The optional outputs receive the previous values. The
``ChannelStatistics`` sample selects the highest processor of the group of
the calling thread, makes it the ideal processor of the service thread,
then restricts the thread to that processor:

.. code:: cpp

   GROUP_AFFINITY Current = { 0 };
   ULONG Highest = 0;
   PROCESSOR_NUMBER Ideal = { 0 };
   PROCESSOR_NUMBER PreviousIdeal = { 0 };
   GROUP_AFFINITY Affinity = { 0 };
   GROUP_AFFINITY PreviousAffinity = { 0 };

   if (!GetThreadGroupAffinity(GetCurrentThread(), &Current))
   {
       return HRESULT_FROM_WIN32(GetLastError());
   }

   if (!BitScanReverse64(&Highest, Current.Mask))
   {
       return E_UNEXPECTED;
   }

   Ideal.Group = Current.Group;
   Ideal.Number = (BYTE)Highest;

   RETURN_IF_FAILED(LmqChannelControl(Sender,
                                      LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR,
                                      &Ideal,
                                      sizeof(Ideal),
                                      &PreviousIdeal,
                                      sizeof(PreviousIdeal),
                                      nullptr));

   Affinity.Group = Current.Group;
   Affinity.Mask = (KAFFINITY)1 << Highest;

   RETURN_IF_FAILED(LmqChannelControl(Sender,
                                      LMQ_CHANNELCONTROLCODE_SERVICETHREADGROUPAFFINITY,
                                      &Affinity,
                                      sizeof(Affinity),
                                      &PreviousAffinity,
                                      sizeof(PreviousAffinity),
                                      nullptr));

Close and Destroy the Channels
==============================

``LmqCloseChannel()`` takes a linger timeout in milliseconds. A nonzero
value waits up to that long for the queued messages to be handed to the
sending transports, then closes. Messages still queued when the wait
expires are discarded. The receiver has nothing to send: pass zero. Then
destroy both channels and terminate the library once for each
``LmqInitialize()``. A channel that was never opened is destroyed without a
close. Free a lent buffer only after its ``RELEASE_DATA``.

.. code:: cpp

   RETURN_IF_FAILED(LmqCloseChannel(Sender, 5000));
   RETURN_IF_FAILED(LmqCloseChannel(Receiver, 0));
   RETURN_IF_FAILED(LmqDestroyChannel(&Sender));
   RETURN_IF_FAILED(LmqDestroyChannel(&Receiver));
   RETURN_IF_FAILED(LmqTerminate());

   if (!CloseHandle(Frame.ReleasedEvent) || !HeapFree(GetProcessHeap(), 0, Pattern))
   {
       return HRESULT_FROM_WIN32(GetLastError());
   }

A flush or a close confirms that the messages were handed to the
transports. It does not confirm that a peer received or processed them. Add
application acknowledgments when that confirmation is required, as
described in :doc:`messaging`.

When another thread closes a channel, a call to ``LmqReceiveMessage()``
that waits for a message, and a post that waits for room in a bounded send
queue, return ``E_UNEXPECTED``. The caller of the post still owns its
message. ``LmqCloseChannel()`` returns after these calls have returned. A
received message stays valid after the close and the destroy: dispose of it
at any later time, on any thread.

.. _run-frame-samples:

Run the Samples
===============

Every sample of this tutorial runs both endpoints in one process and
returns a nonzero exit code on failure. The TCP samples listen on
``127.0.0.1`` and need no elevation and no firewall rule; their port must
be free. The in-process samples need no network configuration.

* ``BufferLimits [-frames COUNT] [-bytes SIZE] [-port PORT]`` prints the
  limits of four descriptors and the inline frame size, sizes the TCP
  buffers for the selected message, shows the rejected oversized post, and
  verifies a multipart message over TCP loopback. The defaults are 4 frames
  of 1000 bytes on port 5555.
* ``MultipartMessages`` sends a message with a copied and a static frame
  and a reference to it over ``inproc://``, and prints the size of each
  received frame.
* ``ExternalFrames [-count MESSAGES] [-size BYTES] [-port PORT]`` refuses
  one acquisition, then lends one buffer to each message over TCP loopback
  and counts the callbacks. The defaults are 16 messages of 1 MiB on
  port 5590.
* ``BoundedReceiveQueues [-capacity N] [-burst N]`` runs both discard
  policies and the unbounded queue over ``inproc://``, verifies which
  messages survive, and checks the capacity rules. The defaults are a
  capacity of 4 and a burst of 12.
* ``ChannelStatistics [-port PORT]`` sets the receive limit, reads the
  counters of both channels and of one transport, places the service
  thread, and reads the failure status of a healthy channel and of a
  channel with a permanent failure. The default port is 5556.

Try changing one variable in ``BoundedReceiveQueues``. From the repository
root, run:

.. code-block:: powershell

   .\samples\bin\BoundedReceiveQueues\x64\Release\BoundedReceiveQueues.exe -capacity 3 -burst 8

Predict which sequence numbers remain after the burst. Discard-oldest keeps
6 through 8. Discard-newest keeps 1 through 3. The unbounded queue keeps
all eight. The program checks these ranges after it lets the queue fill
and before the consumer starts removing messages.

See :doc:`samples` for build steps and :doc:`queues` for the separate send
queue policies.

.. seealso::

   * :doc:`messaging-lifecycle`
     for the lifetimes of external frames and borrowed raw buffers.
   * :doc:`lmqgateway` for publishing selected frames to an MQTT test broker.
