####################################
Message Ownership, Limits, and Close
####################################

Use this guide when a channel has several producer threads, borrowed frame
storage, or work that can remain active during shutdown. The function
contracts are in :doc:`../api/messaging`. Network recovery is described in
:doc:`../transports/addressing` and each transport's page.

.. contents:: On this page
   :local:
   :depth: 1

Posting and Receiving
=====================

A successful post transfers the supplied message reference to the channel
and clears the caller's handle. A failed post leaves the reference with the
caller. Retry it according to the application policy, or release it with
``LmqDestroyUnpostedMessage()``. To retain a reference or send through another
channel, create a separate reference with ``LmqCreateMessageRef()`` first.

A discarding queue can accept a post and release a message during that call.
A tagged queue can replace a pending message with the same tag. The release
callbacks of external frames then run on the posting thread. Keep those
callbacks short. Consider that execution context when the callbacks use
application locks. See :doc:`queues` for all capacity and replacement rules.

Each message returned by ``LmqReceiveMessage()`` belongs to the application.
It and its frames remain valid after channel close, reopen, and destruction.
Dispose of each received message with ``LmqDisposeReceivedMessage()`` when its
consumer finishes. Application-held messages retain memory until disposal.
Messages still pending in the receive queue are discarded on reopen or destroy.

.. figure:: /diagrams/guide-messaging-lifecycle-01.svg
   :alt: Posting and Receiving. A successful post transfers the supplied reference to the channel. A failed post leaves it with the caller. A returned receive message stays with the application until disposal.
   :width: 1731px
   :figclass: lwmq-diagram

Borrowed Frames and Raw Buffers
===============================

Static frame data and external frame data keep the lifetime rules of their
append function. An external-frame callback acquires the data during append
and releases it when LwMQ has finished with it. With no callback, use the
static-frame lifetime rules. Sharing a message reference also shares its
frames. Keep borrowed bytes valid and unchanged for the required lifetime.

Raw buffers belong to their transport. Send an acquired buffer, or dispose of
it if it will remain unused. Dispose of each received buffer after copying
or consuming it. Serialize each raw operation as required by the API, and
complete borrowed-buffer use before closing or destroying its transport.

For IPC, defer actions based on copied received data until disposal confirms
validity. ``S_FALSE`` invalidates those data even though ``SUCCEEDED()`` is
true. Discard the copy in that case. The lifetime of an application-owned
received message and the lifetime of a borrowed raw buffer are separate
contracts; use the appropriate release function for each.

Bound Incoming Work
===================

Set a payload limit and a frame-count limit for a message receiver. A message
with many empty frames can require memory despite a small payload. Set both
controls before opening the channel, and choose limits from the application
protocol. Zero selects unlimited behavior for that control.

This C++ fragment assumes a created message channel and uses WIL to propagate
each error. The values illustrate a protocol that permits 64 KiB of frame
payload and 16 frames in one message:

.. code-block:: cpp

   const UINT64 MaximumPayloadBytes{ 65536 };
   const UINT32 MaximumFrames{ 16 };

   RETURN_IF_FAILED(LmqChannelControl(Channel,
                                      LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE,
                                      &MaximumPayloadBytes,
                                      sizeof(MaximumPayloadBytes),
                                      nullptr,
                                      0,
                                      nullptr));

   RETURN_IF_FAILED(LmqChannelControl(Channel,
                                      LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT,
                                      &MaximumFrames,
                                      sizeof(MaximumFrames),
                                      nullptr,
                                      0,
                                      nullptr));

Messages above either limit are discarded and counted in
``MessagesDiscardedTooLarge``. Other valid messages in the same buffer remain
eligible for delivery. A malformed buffer is discarded and counted in
``BuffersDiscardedMalformed``. Size the receive queue and transport buffers as
well: the per-message controls and backlog limits address different resources.
Raw applications validate their own lengths, record counts, and payload fields.

Coordinate Shutdown
===================

1. Stop creating new application work for the channel.
2. Use application replies when shutdown depends on remote completion.
   ``LmqFlushChannel()`` waits for local queued sends to be handed to the
   transports. Transport acceptance can include a drop after peer loss.
3. Call ``LmqCloseChannel()`` from a control thread outside the channel's
   active post, receive, and frame-release callbacks.
4. Wait for application workers to finish using channel and transport handles,
   then destroy the channel. Dispose of application-owned received messages
   when their consumers finish.

Close ends blocking message receives and posts that wait for bounded-queue
capacity. They return ``E_UNEXPECTED``. A failed post retains its message.
A call that already obtained its message or queue capacity can complete under
its normal ownership rules. Close waits for active calls to return. Raw
acquisition and receive waits interrupted by close return
``HRESULT_FROM_WIN32(ERROR_ABANDONED_WAIT_0)``.

A callback running inside a channel operation must let that operation return
before another thread closes the channel. Use an event or an application
control queue to request shutdown from such a callback.

Barriers During Close
=====================

Messages processed before a barrier are handed to the transports before the
barrier executes. A wait barrier pauses sending across the channel's send
queues. A timeout resumes processing; applications release their own approved
work only when approval has arrived.

Close interrupts a wait barrier and an event-based signal-and-wait barrier.
A signal-and-wait barrier that signals a semaphore or mutex keeps its wait.
The wait ends when its wait object is signaled or its timeout ends. Close
waits for that end. Select a finite timeout when shutdown must complete
within an application deadline.

A barrier discarded by queue policy or released before execution performs
no signal, wait, or callback. Keep required coordination barriers on a queue
whose retention policy preserves them. See :doc:`barriers` for phase-control
patterns and :doc:`../api/messaging` for handle ownership.

.. seealso::

   * :doc:`tutorial-buffers-and-frames`
     for external-frame callbacks, buffer limits, and statistics.
   * :doc:`reliability` for application recovery after peer loss.
