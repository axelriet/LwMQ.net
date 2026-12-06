***************
LwMQ Transports
***************

A transport connects channel endpoints. The scheme in the descriptor that
you give to ``LmqAddTransport()`` selects the transport. Transport direction
and channel role are separate choices. The creation flags select send,
receive, or both. The channel role selects listening or connecting, for
transports that use these roles.

Standard channels can combine different protocols or several instances of
the same protocol. IPC Direct uses one transport per channel. See
:doc:`../guide/switch` for channel cardinalities and forwarding topologies.
Network multicast is a transport capability. Channel fan-out is a channel
policy.

For host names, address changes, certificate names, and reconnection limits,
see :doc:`addressing`.

Available Transports
====================

.. list-table::
   :header-rows: 1
   :widths: 20 40 40

   * - Scheme
     - Scope
     - Requirements or purpose
   * - ``inproc://``
     - Same process
     - Message channels; no raw buffer access
   * - ``ipc://``
     - Same machine
     - Shared memory; same Windows account, medium integrity or higher
   * - ``ipc+direct://``
     - Same Windows session
     - Shared-memory single-frame messages between trusted peers
   * - ``alpc://``
     - Same machine
     - Windows ALPC
   * - ``npipe://``
     - Local or remote Windows processes
     - Windows named pipes and endpoint permissions
   * - ``unix://``
     - Same machine
     - Windows Unix domain sockets and socket-file permissions
   * - ``tcp://``, ``tcp+rio://``
     - IP network
     - TCP; the RIO variant needs provider support
   * - ``tls://``, ``tls+rio://``
     - IP network
     - TLS, server certificate, and client trust configuration
   * - ``quic://``
     - IP network
     - MsQuic, TLS 1.3, and server certificate
   * - ``ws://``, ``wss://``
     - IP network
     - WebSocket compatibility; WSS adds TLS
   * - ``udp://``, ``udp+rio://``
     - IP network
     - UDP unicast; loss is not repaired
   * - ``xdp://``
     - IP network
     - XDP for Windows driver and socket access rights
   * - ``mudp://``, ``mudp+rio://``
     - IP multicast network
     - Multicast-capable network and interface
   * - ``pgm://``
     - IPv4 multicast network
     - Windows Reliable Multicast feature; sender access rights
   * - ``hvsocket://``
     - Within or between Hyper-V partitions
     - Hyper-V sockets. Cross-partition access can require host service registration.
   * - ``rdma://``
     - RDMA-capable network
     - NetworkDirect v2 hardware, driver, and provider
   * - ``lldp://``
     - Layer 2 link
     - Separately installed LwMQ LLDP driver and device access rights

Delivery and Interoperability
=============================

A successful local post or send accepts work for the selected path.
Connection loss, process exit, resource exhaustion, or network loss can
affect delivery. Check operation results and transport statistics. Include
acknowledgment and recovery in the application protocol when required.

UDP, UDP+RIO, XDP, MUDP, MUDP+RIO, and LLDP do not retransmit lost data.
PGM repair depends on the sender's repair window and the network path.
Read the selected transport page for ordering, loss, and peer-wait behavior.

The following adapter pairs can be peers: TCP and TCP+RIO; TLS and TLS+RIO;
UDP and UDP+RIO; MUDP and MUDP+RIO. XDP can be a peer of UDP or UDP+RIO
within its packet and interface limits.

Buffered message-channel peers must implement the :doc:`wire-format` and
the selected :doc:`transport-protocols`. They can use the LwMQ API or an
independent client implementation. Raw channels use application-defined
buffer contents; the endpoints must agree on that payload format.

Buffer Configuration
====================

Query ``LmqQueryTransportBufferLimits()`` for each descriptor. Limits can
depend on the OS, driver, adapter, provider, or PGM configuration. A reported
maximum is a configuration bound. The application reserves the required
resources through its buffer settings.

For buffered message transports, the complete encoded message must fit in
a send buffer. Keep space for message metadata in addition to the payload.
When a channel has several sending transports, its messages must fit all
their send buffers. The ``inproc://`` transport does not use transport
buffers and does not support raw channels.

Forwarding channels require the same buffer size on all their ports. Receive
buffers must accept the sizes that peers send. XDP and LLDP also limit each
buffer to what fits their selected interface. For UDP-based transports,
consider the path MTU: loss of one IP fragment loses the datagram.

Choose buffer counts for the expected concurrent work and memory budget.
Holding received raw buffers reduces the buffers available for later input.
Dispose of buffers as required by the raw-channel API, including on errors.

Performance Tuning
==================

Each transport page includes performance tips for its path. See
:doc:`performance` for assessment methods, buffer and queue settings,
TCP DCTCP/ECN configuration, adapter tuning, and DCB/RDMA fabric guidance.

Access and Deployment
=====================

Requirements differ by operation. Installing a driver, registering a
Hyper-V service, changing firewall policy, and opening a protected
device can require different rights. See :doc:`../guide/permissions` and
the transport's requirements. Elevation supplies the privilege only. Install
the required hardware, drivers, certificates, and network connectivity
separately.

.. toctree::
   :maxdepth: 1

   inproc
   ipc
   ipc-direct
   alpc
   npipe
   unix
   tcp
   tcp+rio
   tls
   tls+rio
   quic
   ws
   wss
   udp
   udp+rio
   xdp
   mudp
   mudp+rio
   pgm
   hvsocket
   rdma
   lldp
   addressing
   performance
   wire-format
   transport-protocols
   wireshark
