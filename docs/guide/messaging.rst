############################
Process-to-Process Messaging
############################

LwMQ provides asynchronous messaging between channels. A message contains
zero or more data frames. An application posts messages to send queues and
receives messages from its channel's receive queue. Peers communicate
through direct channels or configured buffer forwarders. Use LmqLocator to
find service instances and resolve directed paths; see :doc:`locator`.

Select a transport for the required scope:

- In one process: ``inproc://``.
- On one machine, through regular shared-memory IPC: ``ipc://``.
- In one Windows session, between trusted peers, with single-frame
  messages: ``ipc+direct://`` (:doc:`../transports/ipc-direct`).
- On one machine, through ALPC: ``alpc://``.
- On one or more machines, through named pipes: ``npipe://``.
- On one machine, through Unix domain sockets: ``unix://``.
- Over TCP: ``tcp://`` or ``tcp+rio://``.
- With encryption and server authentication: ``tls://``, ``tls+rio://``, or
  ``quic://``.
- For integration with WebSocket peers: ``ws://`` or the TLS-protected
  ``wss://``.
- Over UDP: ``udp://``, ``udp+rio://``, or ``xdp://`` (XDP for Windows).
- To multicast receivers: ``mudp://``, ``mudp+rio://``, or ``pgm://``.
- To an MSMQ queue that can hold messages while the receiver is offline: ``msmq://``.
- Within or between Hyper-V partitions: ``hvsocket://``.
- Between two computers with paired Bluetooth radios: ``bth://``.
- Over an RDMA network: ``rdma://``.
- Across an Ethernet link, without IP: ``lldp://``.

See :doc:`../transports/index` for descriptors, buffer limits, permissions,
and dependencies. Use compatible transport protocols and framing at both
endpoints. TCP and TCP+RIO can communicate. UDP, UDP+RIO, and XDP share the
LwMQ UDP wire contract. Check the transport pages for supported combinations.

Use :doc:`messaging-lifecycle` for receive limits, message ownership across
close and destroy, concurrent shutdown, and raw-buffer lifetimes.

Channels and Queues
===================

A channel can send, receive, or do both, as its transports and creation flags
permit. Applications define request/reply exchanges, one-way commands,
shared feeds, and other communication protocols on these channels.

Send queues have priorities, concurrency rules, and capacity policies.
Use a single-producer queue when one application thread posts to it. Use a
multi-producer queue when several threads share it. Bounded queues limit
pending messages; discarding queues remove messages according to their
queue policy. Size queues for the expected traffic and memory budget.

A channel can have several send queues at once. Tagged queues can replace
an unsent current-state update for the same topic or object. Queue priorities
let the application give different traffic classes different service
preference. See :doc:`queues` for the complete policy table, bounded blocking,
discard rules, ownership, pub/sub patterns, and examples.

The 1:1 and n:1 channels are application endpoints. At open, 1:1 permits
at most one transport in each direction; n:1 permits multiple receiving
transports and at most one sending transport. A duplex transport counts in
both directions. See :doc:`channel-types` for topology and transport
examples, including IPC Direct.

Transport cardinality is separate from network multicast. One PGM or UDP
multicast transport can serve multiple network receivers. See the transport
pages for direction, loss, and recovery rules. See :doc:`pub-sub` for a
topic-frame and client-filtering pattern over hardware-assisted multicast.

Switch Channels
===============

A switch forwards each received transport buffer to every other writable
transport. A 1:n channel permits one receive-capable transport. An n:m
channel permits multiple receiving and sending transports. The switch excludes the ingress port from forwarding.
``MANY_TO_MANY`` also accepts optional send queues for local message
broadcasts. The one-to-many variants and ``RAW_MANY_TO_MANY`` have no local
send queues.

These channels forward opaque buffers without message decoding or
re-encoding. Both message and raw payloads can pass through a switch when
the endpoints agree on the payload format and buffer capacity.
See :doc:`switch` for configuration and :doc:`switch-graphs` for operator
responsibility when connecting multiple switches.

Raw Channels
============

``LMQ_CHANNELTYPE_RAW_ONE_TO_ONE`` and ``LMQ_CHANNELTYPE_RAW_MANY_TO_ONE``
expose transport buffers directly, without message queues. Use them for
an application protocol that manages its own data format. Each transfer
must fit the transport's buffer limits. The application must split larger
objects itself. The in-process transport does not support raw buffer access.
In n:1, the application receives from each input transport handle.

``RAW_ONE_TO_MANY`` and ``RAW_MANY_TO_MANY`` forward raw payloads automatically.
They do not expose their forwarding buffers to the application.

Synchronization Barriers
========================

A barrier is a local send-queue operation with no transmitted payload.
Three barrier types are available:

* Signal: signal an event handle.
* Wait: wait on an object, with a timeout.
* Signal and wait: signal an event, then wait on an object.

A wait barrier pauses message sending for the channel, including its other
send queues, until the wait completes or times out. Queue order and priority
affect when a barrier is processed. Avoid dependencies that require the
paused channel to send data before the wait can complete.

For example, a signal barrier after a group of messages can notify a local
thread when the channel has processed those messages from that queue.
This notification confirms local completion. Use an application acknowledgment
to confirm receipt or processing by a remote peer.

Use handles of the types supported by `WaitForSingleObject()`_. Keep each
handle valid for the lifetime required by the barrier API. See
:doc:`../api/messaging` for barrier creation and ownership rules.

See :doc:`barriers` for C2 maintenance, industrial calibration, simulation
steps, and coordinated presentation workflows, with architecture diagrams.
Use a signal barrier to notify local coordination code when sending reaches
that queue entry. Use ``LmqFlushChannel()`` to wait for queued sends.
A wait timeout resumes processing;
keep commands that require approval out of the queue until they are approved.

.. _WaitForSingleObject(): https://learn.microsoft.com/en-us/windows/win32/api/synchapi/nf-synchapi-waitforsingleobject

Delivery and Recovery
=====================

Message receivers receive complete messages with their frames. Except for
``inproc://``, an encoded message must fit in one transport buffer. Use
``LmqQueryTransportBufferLimits()`` to query supported capacities, and keep
space for the message encoding overhead. Configure compatible capacities at
both endpoints.

``LmqPostMessage()`` rejects a message that exceeds the configured sending
limit with ``HRESULT_FROM_WIN32(ERROR_MESSAGE_EXCEEDS_MAX_SIZE)``. The
caller retains ownership on that failure. A smaller capacity negotiated
with a peer can also cause a message to be dropped; inspect channel and
transport statistics when diagnosing missing traffic.

A successful post transfers ownership to the channel. When the application
requires durable delivery, add persistent records, peer acknowledgments,
and recovery handling to its protocol.

Connection loss can discard incomplete transfers and pending sends. The
reliability of a transport applies within its connection or repair window.
Define recovery across connections in the application protocol. A receive
can time out when no peer sends data. Permanent transport failures are
reported as errors. A receive loop ends when ``LmqReceiveMessage()`` returns
``E_UNEXPECTED`` after another thread closed the channel. A worker can
dispose of a received message after the channel is closed or destroyed.

Ordering, duplicate handling, loss, and reconnection behavior depend on the
transport. UDP, UDP+RIO, XDP, and LLDP do not retransmit lost data. A
successful local send confirms the local post. Use application sequence
numbers and acknowledgments to confirm end-to-end delivery and ordering.

Use ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE`` to limit received
message payloads, and ``LMQ_CHANNELCONTROLCODE_MAXRECEIVEFRAMECOUNT`` to
limit their frame counts. Set both maximums to bound the memory that a peer
can make the channel allocate for one message. Use ``LMQ_CHANNELCONTROLCODE_GETSTATISTICS`` to inspect
channel or transport counters, including dropped data. See
:doc:`../api/messaging` and :doc:`../transports/index` for details.

.. seealso::

   * :doc:`reliability`
     for handling connection loss and confirming remote processing.
   * :doc:`tutorial-buffers-and-frames`
     for code that creates frames and checks transport limits.
