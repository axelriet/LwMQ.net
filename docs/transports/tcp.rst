******************
LwMQ TCP Transport
******************

The TCP transport connects LwMQ endpoints over an IP network. It supports
message channels and raw buffer access. TCP and :doc:`tcp+rio` endpoints
can be peers.

TCP does not encrypt traffic or authenticate the peer. Use :doc:`tls` when
those protections are required.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why TCP?
========

.. figure:: /diagrams/transports-tcp-tcp-framing.svg
   :alt: LwMQ buffers on a TCP stream. TCP carries an ordered byte stream. LwMQ framing lets the receiver identify each complete transport buffer.
   :width: 278px
   :figclass: lwmq-diagram

TCP gives two endpoints a reliable, ordered stream of bytes. The network
stack numbers the data, sends it again when a segment is lost, and slows
down when the network is congested. LwMQ keeps message boundaries on top of
the stream: a message arrives whole or it does not arrive.

**Use it when**

- Two hosts on a trusted LAN, a data-center network, or a managed WAN
  exchange messages and need them in order, with retransmission by the
  network stack.
- The path crosses routers, NAT devices, and firewalls. Most networks
  pass TCP.
- A peer runs on another platform and implements the wire contracts in
  :doc:`transport-protocols`.
- No other transport is clearly better for the link. TCP is the default
  starting point for IP networks.

**Strengths**

- Reliable and ordered while the connection exists.
- Flow control stops a fast sender from overrunning a slow receiver.
- Congestion control shares the link with other traffic.
- IPv4, IPv6, and host names. The same code runs on the loopback address.

**Limits**

- No encryption and no peer authentication. Use :doc:`tls` for these.
- A lost segment delays all later data on the connection until it arrives
  again (head-of-line blocking).
- A new connection needs a handshake round trip before data flows.
- One peer for each transport. Data in flight can be lost when the
  connection fails, so the application defines acknowledgments and recovery.

**Compare**

- :doc:`tcp+rio`: the same protocol and the same peers, through a different
  Windows I/O path for high message rates.
- :doc:`tls`: TCP with encryption and server authentication.
- :doc:`udp`: no retransmission, no head-of-line delay. Use it when a late
  message has no value.
- :doc:`quic`: encrypted, over UDP.
- :doc:`rdma`: adapter-driven transfer between servers.
- :doc:`mudp` and :doc:`pgm`: one sender and many receivers.

URI and Roles
=============

Use ``tcp://address:port``. The address can be IPv4, an IPv6 address in
brackets, or a host name. A server can use ``*`` or ``[*]`` as a wildcard
address. The port can be numeric or a service name. A server can request an
assigned port with ``*`` and query it after opening. A client needs a
destination port.

Examples: ``tcp://127.0.0.1:5555``, ``tcp://[::1]:5555``, and
``tcp://*:5555``.

A server listens and accepts one peer at a time. A client tries again until
the server is available and has no peer. The transport creation flags set
the direction.

Adding a TCP Transport
======================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"tcp://127.0.0.1:5555",
                                65536,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. A server can query it after opening; a client must be connected.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

The local-address query includes the actual bound port. Statistics report
received buffers, sent buffers, invalid input, rejected connections, receive
errors, send errors, received bytes, and connection attempts, in that order.

Peer Loss
=========

The transport waits for a new peer after a connection is lost. A server
accepts another client, and a client retries its connection. Access errors
and other permanent failures are reported to the application.

Data in flight can be lost. Applications use acknowledgments, sequence
checks, and retry policy to establish which earlier sends were processed
and which require recovery after reconnection. Complete data already in a channel's
receive queue can remain available. Check send, receive, and disposal
results, and follow the raw-channel buffer ownership rules when using raw
access.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* On a managed data-center network, evaluate DCTCP with ECN turned on at
  the endpoints and ECN marking configured on the network switches. For
  example, ``New-NetTransportFilter -SettingName Datacenter -DestinationPrefix 10.0.0.0/24``
  selects the Datacenter template for that prefix. Make sure that the
  template selects DCTCP and turns on ECN. See :ref:`tcp-dctcp-tuning` for
  prerequisites, administrator rights, configuration, and cleanup.
* The adapter requests ``TCP_NODELAY``. Compare message sizes, application
  batching, buffer counts, and the network adapter settings in :doc:`performance`.
* Include congestion, competing traffic, and slow receivers. DCTCP and DCB
  settings require a coordinated network configuration.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`../guide/linux-interop`
     for a complete independent TCP peer and exchange test.
