****************************
LwMQ UDP Multicast Transport
****************************

The UDP multicast transport sends LwMQ traffic to an IP multicast group.
It supports message channels and raw buffer access. Senders and receivers
can use this adapter or :doc:`mudp+rio` in the same group.

UDP multicast does not retransmit lost traffic, encrypt it, or authenticate
senders. A receiver that joins later does not receive earlier traffic.

.. figure:: /diagrams/transports-mudp-01.svg
   :alt: LwMQ UDP Multicast Transport. Standard and RIO UDP multicast senders and receivers can use the same multicast group.
   :width: 746px
   :figclass: lwmq-diagram

Each transport has one direction. The network copies each packet to the
receivers in the group. A lost packet is not sent again.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why UDP Multicast?
==================

Multicast sends one packet to a group address, and the network copies it to
every receiver that joined the group. The cost for the sender does not grow
with the number of receivers. Receivers join and leave at any time, and the
sender does not track them.

**Use it when**

- Many receivers need the same data: price updates, status announcements,
  state that keeps viewers in sync.
- The network is a LAN or a managed network that supports multicast.
- Missing a packet is acceptable, because the next update replaces it or
  the application detects gaps.

**Strengths**

- One send for each message, whatever the number of receivers.
- No connection for each receiver.
- IPv4 and IPv6 groups. No optional Windows feature.

**Limits**

- A transport is send-only or receive-only.
- No retransmission. A receiver that joins later does not receive earlier
  traffic.
- Switches, routers, and firewalls must allow multicast. The TTL or hop
  limit sets the reach.
- No encryption and no authentication of senders.
- A receiver keeps the state of up to 256 senders.

**Compare**

- :doc:`pgm`: multicast with repair of lost packets, IPv4 only, and an
  optional Windows feature.
- :doc:`udp`: one receiver for each transport.
- :doc:`tcp` with a switch: each receiver has its own connection, delivery
  is reliable, and the sender work grows with the receiver count. See
  :doc:`../guide/switch`.
- :doc:`mudp+rio`: the same traffic through Registered I/O.

Network multicast is a transport capability. Channel broadcast is a channel
policy that copies each message to each peer. See
:doc:`../guide/channel-types`.

Requirements
============

The interface and network must support multicast. Transport use runs without
an optional Windows feature or general administrator privilege.
Firewall policy can block incoming multicast; configure access for the
application or selected port. Changing protected firewall or network
configuration can require administrative rights.

URI and Roles
=============

Use ``mudp://group:port``. The group is IPv4 multicast (``224.0.0.0/4``)
or IPv6 multicast (``ff00::/8``) in brackets. IPv6 can include a scope.
Examples: ``mudp://239.255.42.99:5555`` and
``mudp://[ff02::42%7]:5555``. A port is required. Unicast, wildcard, and
broadcast addresses are rejected.

Set exactly one of ``LMQ_TRANSPORTCREATIONFLAGS_SEND`` and
``LMQ_TRANSPORTCREATIONFLAGS_RECEIVE``. Duplex creation is not supported.
Both channel roles use the same group semantics. For traffic in both
directions, use separate transports and groups or ports.

Several receivers can join a group. A receiver can receive from several
senders. It keeps the state of up to 256 senders. It discards the traffic
of one more sender until one of them leaves or times out. Multicast is
separate from channel fan-out. Use a group transport on a 1:1 application
channel, or as a port of a :doc:`forwarding channel <../guide/switch>`.

Adding a UDP Multicast Transport
================================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"mudp://239.255.42.99:5555",
                                1400,
                                8,
                                0,
                                LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

Give receivers buffers at least as large as those used by senders. An
oversized datagram is discarded whole. A datagram
larger than the path MTU can require IP fragmentation; losing one fragment
loses the datagram. Check the path MTU when choosing a datagram size.

Control Codes
=============

Set options before opening; query an open transport:

- ``LMQ_TRANSPORTCONTROL_SETINTERFACE``: ``IN_ADDR`` for IPv4, ``ULONG``
  interface index for IPv6. Zero lets routing and any URI scope select it.
- ``LMQ_TRANSPORTCONTROL_SETTTL`` (``ULONG``): sender TTL or hop limit,
  from 0 to 255. The default is 1; zero confines traffic to this machine.
- ``LMQ_TRANSPORTCONTROL_SETMULTICASTLOOPBACK`` (``ULONG``): 1 turns on
  local loopback and 0 turns it off. The default is on.
- ``LMQ_TRANSPORTCONTROL_SETHEARTBEATINTERVALMS`` (``ULONG``): sender
  heartbeat interval in milliseconds.
- ``LMQ_TRANSPORTCONTROL_SETPEERTIMEOUTMS`` (``ULONG``): receiver peer
  timeout in milliseconds.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): group
  and port.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

Heartbeat and peer-timeout values range from 1 to 86,400,000 milliseconds.
Make the receiver timeout longer than several sender heartbeat intervals.

For use on one machine, turn on multicast loopback on the receiver. Windows
applies that option on the receiving socket. The setting of the sender does
not control local receipt.

The statistics have these counters, in this order:

1. Received data buffers.
2. Sent data buffers.
3. Incorrect input.
4. Duplicate or old input.
5. Estimated losses.
6. Sender activity.
7. Receive-buffer exhaustion events.
8. Send or receive errors.

Peer Wait and Delivery
======================

A sender does not wait for receivers or confirm their receipt. A receiver
waits for a sender and returns to waiting when no active sender remains.
Receive operations honor the caller's timeout.

Received traffic is ordered per sender, with duplicate and stale input
discarded. There is no ordering across senders. Loss estimates do not
repair gaps or confirm complete delivery. Data can be lost when receivers
cannot keep up, hold all their raw buffers, or lose network connectivity.
Dispose of received raw buffers promptly and size the receive capacity for
the expected bursts.

Topic-Based Pub/Sub
===================

Applications can use a topic frame followed by payload frames and filter
topics at each subscriber. One multicast feed can serve large subscriber
groups without a separate publisher send or TCP connection per recipient.
See :doc:`../guide/pub-sub` for the convention, scale, repair limits,
timing/skew, and access policy.

Performance Tips
================

* Select an explicit interface when a host has several multicast paths.
  Use a TTL that fits the network scope. Set local loopback for the needs
  of the receivers.
* Keep payloads within the path MTU when possible. Compare send rate,
  receive-buffer counts, and consumer speed. Monitor loss and drops during
  the test.
* Coordinate multicast membership, switch snooping, and querier
  configuration with the network operator. Test the expected receiver count
  and other traffic. See :doc:`../guide/pub-sub` for topic filtering and
  feed design.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the UDP multicast payload and trailer layout.
