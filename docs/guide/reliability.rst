############################
Reliability and Long-Running
############################

LwMQ keeps channels, queues, and buffers bounded and observable. This guide
describes how a channel behaves when a peer leaves, how each resource is
limited, how to observe a running system, and how to shut it down in order.
Use it to design services that run for months.

.. contents:: On this page
   :local:
   :depth: 1

Delivery Contract
=================

LwMQ delivers whole messages on a best-effort basis. A message travels in one
transport buffer that the underlying protocol transfers atomically. The
receiver gets the complete message. Several small messages can share one
buffer. The complete encoded message, with all its frames, fits in one send
buffer; query the limit with ``LmqQueryTransportBufferLimits()``.

A successful post accepts the message for the selected path. Connection loss,
process exit, resource exhaustion, or network loss can affect delivery after
that point. Complete messages already in a channel queue stay intact.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Situation
     - Result
   * - Message in flight on a stream transport
     - Delivered by the network stack, or lost when the connection closes.
   * - Message in flight on UDP, MUDP, XDP, or LLDP
     - Delivered or lost. The application handles recovery.
   * - Message in flight on PGM
     - Repaired within the sender's repair window.
   * - Message in a send or receive queue
     - Kept until sent, received, discarded by queue policy, or released by
       close and destroy.
   * - Message received by the application
     - Owned by the application until it calls
       ``LmqDisposeReceivedMessage()``. It stays valid after channel close.

The application protocol closes the loop. Use sequence numbers,
acknowledgments, and idempotent handlers for the messages that must arrive.
See :doc:`../transports/addressing` for recovery details.

Peer Loss and Recovery
======================

A transport waits for a new peer after a connection is lost. A server accepts
another client. A client retries its connection. Message flow resumes on the
same channel handle, in either role, any number of times. Permanent failures,
such as access errors, are reported to the application.

.. mermaid::

   stateDiagram-v2
       [*] --> Waiting: Open channel
       Waiting --> Opened: Peer connects
       Opened --> Waiting: Peer lost
       Opened --> [*]: Close channel
       Waiting --> [*]: Close channel

Each transport page lists its peer-loss behavior:

* Stream transports (TCP, TLS, QUIC, named pipes, Hyper-V sockets, RDMA)
  re-listen or reconnect. In-flight data can be lost.
* Shared-memory IPC discards the shared window when the peer closes or exits.
  A restarted peer starts from a clean state. The application resends lost
  data.
* Host names are resolved again on reconnection. A service that moves to a
  new address is found again.

Blocking calls wait for reconnection until their timeout ends. The sample ``PeerRecovery`` restarts a receiver
while a sender keeps posting numbered messages. See :doc:`samples`.

Bounded Resources
=================

Each layer limits one resource. Choose each limit from the application
protocol.

.. mermaid::

   flowchart TD
       P["Producer threads"] --> Q["Send queues<br/>capacity, discard policy, tags, priority"]
       Q --> C["Channel<br/>backpressure to producers"]
       C --> T["Transport buffers<br/>count and size"]
       T --> R["Receiver limits<br/>payload bytes, frame count"]
       R --> RQ["Receive queue<br/>capacity, discard policy"]
       RQ --> A["Application<br/>acknowledge, retry, recover"]

.. list-table::
   :header-rows: 1
   :widths: 25 45 30

   * - Resource
     - Control
     - Where to read more
   * - Pending sends
     - Queue type, capacity, discard policy, tags, priority
     - :doc:`queues`
   * - Pending receives
     - Bounded receive queue and discard policy
     - :doc:`queues`
   * - Message size
     - ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE``
     - :doc:`messaging-lifecycle`
   * - Frames per message
     - ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT``
     - :doc:`messaging-lifecycle`
   * - Transport buffers
     - Buffer size and counts in the transport descriptor
     - :doc:`../transports/performance`
   * - Connected peers
     - ``LMQ_CHANNELCONTROLCODE_MAXPEERS`` and the peer callback
     - :doc:`channel-types`

A message above the payload or frame-count limit is discarded and counted in
``MessagesDiscardedTooLarge``. A malformed buffer is discarded and counted in
``BuffersDiscardedMalformed``. Other valid messages in the same buffer stay
eligible for delivery.

Observe a Running System
========================

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Source
     - Content
   * - ``LMQ_CHANNELCONTROLCODE_GETSTATISTICS``
     - Channel counters, or the share of one transport.
   * - ``LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS``
     - Permanent transport failures since the last open.
   * - ``LMQ_TRANSPORTCONTROL_GETSTATISTICS``
     - Per-transport counters: buffers, bytes, errors, connection attempts.
   * - ETW TraceLogging
     - Diagnostic events. See :doc:`tracelogging`.
   * - Windows performance counters and Event Log
     - Installed for LmqSwitch and LmqLocator. See :doc:`lmqswitch` and
       :doc:`locator`.
   * - Crash dumps and symbols
     - Fail-fast terminations and the public symbol server. See
       :doc:`bugcheck` and :doc:`debugging`.

The ``ChannelStatistics`` sample reads these counters. Export the counters to
the application's own monitoring system and alert on discards, failures, and
growing queues.

Service Directories
===================

LmqLocator withdraws the registrations of a client when its connection closes
or its process exits. Locators exchange heartbeats and owner updates. Owner
leases retire the records of silent nodes. Applications report readiness and
load as workers change, and clients query again after a worker leaves. See
:doc:`locator`.

Replace Components Without Stopping the System
==============================================

1. Start the new instance and register it with the locator.
2. Move new work to it. Keep the old instance until its queues drain.
3. Withdraw the old registration and close the old instance.

Application replies confirm which work finished on each instance. See
:doc:`scenario-patterns` for rolling replacement with workers.

Shut Down in Order
==================

1. Stop creating new work for the channel.
2. Wait for application replies when shutdown depends on remote completion.
3. Call ``LmqFlushChannel()``. It waits until queued sends reach the
   transports.
4. Call ``LmqCloseChannel()`` from a control thread outside the channel's
   callbacks.
5. Destroy the channel after workers finish using its handles.

See :doc:`messaging-lifecycle` for ownership across close and destroy.

Long-Running Checklist
======================

* Set a capacity and discard policy on every queue.
* Set receive payload and frame-count limits.
* Add sequence numbers and acknowledgments to messages that must arrive.
* Track statistics and failure status in the monitoring system.
* Keep symbols for every deployed version.
* Run the SDK scenario tests on each target machine class. They cover bursts,
  buffer pressure, reconnection, and shutdown. See :doc:`sdk`.
* Test a peer restart under load before production.
* Apply the runtime update with a full repair when the processor changes. See
  :doc:`installation`.
