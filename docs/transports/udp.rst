******************
LwMQ UDP Transport
******************

The UDP transport connects LwMQ endpoints over IP unicast. It supports
message channels and raw buffer access. UDP and :doc:`udp+rio` can be
peers; :doc:`xdp` can also be a peer within its packet limits.

Use :doc:`mudp` for multicast. Use :doc:`mudp`
for IP multicast. UDP does not encrypt traffic or authenticate senders.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why UDP?
========

UDP sends independent datagrams. It has no connection, no retransmission,
and no ordering guarantee. Each LwMQ transport buffer is one datagram. The
network can lose, duplicate, or reorder datagrams, and the transport does
not repair this.

**Use it when**

- Fresh data matters more than complete data. A newer reading replaces an
  older one: telemetry, status samples, position updates, live media.
- A late message has no value, so waiting for a retransmission only adds
  delay.
- Messages are small and the application numbers them. A gap in the numbers
  shows a loss.

**Strengths**

- A lost datagram does not delay the datagrams that follow it. There is no
  head-of-line blocking.
- No handshake before the first message.
- Low overhead for each message.

**Limits**

- Loss, duplicates, and reordering are not repaired. Loss counters are
  estimates.
- No flow control. A receiver that is too slow loses data.
- A datagram larger than the path MTU is fragmented, and the loss of one
  fragment loses the whole datagram. Keep buffers within the MTU.
- No encryption and no authentication. The handshake is not authenticated:
  restrict the server port to trusted senders with firewall policy.

**Compare**

- :doc:`tcp`: reliable and ordered, with possible delay after loss.
- :doc:`mudp`: one sender, many receivers.
- :doc:`pgm`: multicast with repair of lost packets.
- :doc:`udp+rio` and :doc:`xdp`: the same datagrams through faster paths.
- :doc:`quic`: reliable and encrypted, over UDP.

URI and Roles
=============

Use ``udp://address:port``. Address and port syntax follow :doc:`tcp`,
including IPv4, bracketed IPv6, host names, and wildcard server addresses.
A server binds the local endpoint and a client names its destination.
The creation flags select send, receive, or both.

Examples: ``udp://127.0.0.1:5555``, ``udp://[::1]:5555``, and
``udp://*:5555``.

Adding a UDP Transport
======================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"udp://127.0.0.1:5555",
                                1400,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

Each transport buffer is sent as one datagram. IP fragmentation can occur
when the datagram exceeds the path MTU. A receiver needs every fragment;
loss of one fragment loses the datagram. Avoid relying on fragmentation
where the network or firewall does not support it.

Control Codes
=============

Set options before opening; query an open transport:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_SETHEARTBEATINTERVALMS`` (``ULONG``): heartbeat
  interval in milliseconds.
- ``LMQ_TRANSPORTCONTROL_SETPEERTIMEOUTMS`` (``ULONG``): peer timeout in
  milliseconds.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): bound
  address and assigned port.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

Heartbeat and peer-timeout values range from 1 to 86,400,000 milliseconds.
The heartbeat interval must be smaller than the peer timeout. If it is not,
``LmqOpenChannel()`` fails with ``E_INVALIDARG``. Make the timeout longer
than several heartbeat intervals and the scheduling or network pauses that
you expect.

Statistics report received data buffers, sent data buffers, invalid input,
foreign input, receive errors, send errors, estimated losses, and peer
connection activity, in that order.

Peer Loss and Delivery
======================

The transport waits for a peer at startup and after peer loss. A timeout
can indicate a stopped peer, interrupted network, or delayed traffic.
Receive and raw-buffer waits honor the caller's timeout.

A server accepts the most recent client handshake: a new client replaces
the current peer, and the previous session ends. The handshake is not
authenticated; restrict the server port to trusted senders with firewall
policy.

UDP does not provide flow control or retransmission. Input can be lost when
the network drops it or receive resources are unavailable. Complete buffers
already received can remain queued. Delivery follows receive-queue order;
late or duplicate datagrams are not reordered or suppressed. Loss counters
are estimates, not confirmation that all other data arrived. Reconnection does not
replay lost data.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Select a payload size that fits the path MTU after all headers when the
  application can do so. Compare this with larger datagrams under packet loss.
* Experiment with receive-buffer counts and sender pacing in the application.
  Track receive errors, estimated losses, and the receiver's processing capacity.
* Compare RSS, interrupt moderation, and CPU placement using the settings in
  :doc:`performance`. Include bursts and competing traffic.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the UDP session exchange, payload, and trailer.
