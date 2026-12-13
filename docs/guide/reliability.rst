############################
Reliability and Long-Running
############################

Set limits for queued work, observe the result of each exchange, and decide
what the application does after a peer disconnects. Use the recovery
exercise below to see what happens to messages posted during a disconnect.

.. contents:: On this page
   :local:
   :depth: 1

Delivery Contract
=================

LwMQ delivers complete messages on a best-effort basis. On a buffered path,
each encoded message must fit in one transport buffer. Several small messages
can share a buffer. A stream transport can carry a buffer in parts. LwMQ
assembles the buffer before it delivers its messages. Query the configured
transport's limits with :c:func:`LmqQueryTransportBufferLimits`.

A successful post accepts the message for the selected path. Connection loss,
process exit, resource exhaustion, or network loss can affect delivery after
that point. Complete messages already in a channel queue stay intact.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Situation
     - Result
   * - Message in flight on a stream transport
     - The peer can receive the message while the connection works.
       A disconnect can leave delivery unknown.
   * - Message in flight on UDP, MUDP, XDP, or LLDP
     - Delivered or lost. The application handles recovery.
   * - Message in flight on PGM
     - The receiver can request repair within the sender's repair window.
   * - Message in a send or receive queue
     - Kept until sent, received, discarded by queue policy, or released by
       close and destroy.
   * - Message received by the application
     - Owned by the application until it calls
       ``LmqDisposeReceivedMessage()``. It stays valid after channel close.

Use an application acknowledgment when the sender needs to confirm
processing. Include a request identifier. If a reply times out, the
receiver may already have acted. On retry, use the same identifier so the
receiver can detect a duplicate and return its earlier result. If a
duplicate command would cause damage, record the identifier and outcome
with the operation. See :doc:`../transports/addressing` for reconnection.

What Each Result Confirms
=========================

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Result
     - What you can conclude
   * - :c:func:`LmqPostMessage` succeeds
     - The channel accepted the supplied message reference. Queue policy
       can still discard or replace pending work.
   * - :c:func:`LmqFlushChannel` succeeds
     - Queued messages reached the sending transports.
   * - :c:func:`LmqReceiveMessage` returns the request
     - The receiving application has the complete request and owns the
       message it received.
   * - A matching application reply arrives
     - The sender can confirm the result that its application protocol
       defines for that reply.

When you test a path, decide which result is the acceptance criterion.
Use a reply that carries the request identifier if the test must verify
that the peer processed a particular request.

Peer Loss and Recovery
======================

A connection-based transport can resume communication on the same channel
after a disconnect. A listener can accept a new client. A connector can
retry. The transport and channel configuration determine the wait,
reconnect, and failure behavior.

.. figure:: /diagrams/guide-reliability-01.svg
   :alt: Peer Loss and Recovery. Opening the channel starts the wait for a peer. A connection opens the data path, peer loss returns it to waiting, and closing ends either state.
   :width: 305px
   :figclass: lwmq-diagram

Each transport page lists its peer-loss behavior:

* TCP, TLS, QUIC, named pipes, Hyper-V sockets, and RDMA use peer
  connections. Review each transport's reconnect behavior. A disconnect
  can lose in-flight data.
* Shared-memory IPC discards the shared window when the peer closes or exits.
  A restarted peer starts from a clean state. The application resends lost
  data.
* Transports that retain the host name can resolve it again on a retry.
  See :doc:`../transports/addressing` for the affected transports.

.. _peer-recovery-exercise:

Observe a Disconnect and Recovery
=================================

Build ``PeerRecovery`` as described in :doc:`samples`. Run it from the
repository root. It uses TCP loopback port 5601. Use a machine where
that port is free.

.. code-block:: powershell

   .\samples\bin\PeerRecovery\x64\Release\PeerRecovery.exe

1. Check that the initial receiver reads 20 numbered messages in order.
2. In phase 2, the sample destroys the receiver channel. The sender keeps
   its channel open and posts 20 more messages. The post count reports
   local acceptance.
3. In phase 3, a new receiver opens on the same descriptor. Find the line
   that reports how long it took for traffic to resume.
4. In phase 4, check that the new receiver reads another 20 messages in
   order. The program also checks the sender's failure status.

The sample reports the number of messages from phase 2 that reach the new
receiver. That count and the resume time can vary. The sender can
successfully post a message while the receiver is absent. Use a reply to
verify remote processing for a message that must be accounted for.

Bounded Resources
=================

Each layer limits one resource. Choose each limit from the application
protocol.

.. figure:: /diagrams/guide-reliability-02.svg
   :alt: Bounded Resources. Queue capacities, transport buffer limits, receiver limits, and application acknowledgments each bound a different step in delivery.
   :width: 279px
   :figclass: lwmq-diagram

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

.. seealso::

   * :doc:`troubleshooting` for starting from an observed failure or timeout.

   * :ref:`msmq-queue-tutorial`
     for a queued path that keeps accepted messages while a receiver is
     offline.
