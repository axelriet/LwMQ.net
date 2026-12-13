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
     - MSMQ Multicasting Support Windows feature; elevated sender
   * - ``msmq://``
     - Queues of this computer or another computer
     - Message Queuing (MSMQ) Windows feature
   * - ``hvsocket://``
     - Within or between Hyper-V partitions
     - Hyper-V sockets. Cross-partition access can require host service registration.
   * - ``bth://``
     - Two computers with paired Bluetooth radios
     - Bluetooth radios with RFCOMM support in Windows Sockets, paired in Windows
   * - ``rdma://``
     - InfiniBand, RoCEv2, iWARP, or a direct USB4 link
     - Compatible adapters, Windows drivers, and NetworkDirect v2 providers
   * - ``lldp://``
     - Layer 2 link
     - Separately installed LwMQ LLDP driver and device access rights

.. _external-transport-adapters:

External Transport Adapters
===========================

Most transports are part of ``api-lwmq-messaging-1-0.dll``. A transport that
needs a component that Windows does not include is a separate DLL, a
transport adapter. The adapter and the component that it needs install
together with the LwMQ runtime.

.. list-table::
   :header-rows: 1
   :widths: 14 40 46

   * - Scheme
     - Adapter file
     - Needs
   * - ``quic://``
     - ``lwmq-transport-adapter-1-0-QUIC.dll``
     - ``msquic.dll``, installed next to the adapter
   * - ``xdp://``
     - ``lwmq-transport-adapter-1-0-XDP.dll``
     - XDP for Windows runtime and driver
   * - ``lldp://``
     - ``lwmq-transport-adapter-1-0-LLDP.dll``
     - LwMQ LLDP driver

The adapters are in ``%SystemRoot%\System32\LwMQ``. The name of an adapter
carries the version of the adapter interface (``1-0``) and the transport
(``QUIC``, ``XDP``, ``LLDP``).

The messaging library loads an adapter the first time that an application
uses its scheme, for example in ``LmqAddTransport()``. An application does
not call the adapter and does not link to it. The adapter is the same for
every channel and every process on the machine. An application that does
not use the scheme never loads the adapter, so a missing adapter or a
missing component affects only the transports that need it.

Only a DLL that LwMQ signs loads as an adapter. If the adapter or its
component is not installed, or the library does not accept the DLL, the
call that names the scheme fails. For example, ``LmqAddTransport()`` returns
an error and the other transports are not affected. After the setup program
installs the runtime, check that the adapter file for the scheme is in
``%SystemRoot%\System32\LwMQ``.

A transport page lists its adapter file, or states that the transport is
internal, in the table at the start of the page.

Choosing a Transport
====================

First identify where the peers run. Then decide how the application handles
loss, reconnects, and slow consumers. Check the selected transport's
permissions, buffer limits, and security requirements. Use
:doc:`../guide/getting-started` to verify a loopback exchange before moving
to a deployment transport.

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - The peers are
     - Start with
   * - In the same process
     - :doc:`inproc`
   * - On one machine, same account
     - :doc:`ipc`, or :doc:`ipc-direct` for single-frame messages between
       trusted peers in one session
   * - On one machine, different accounts
     - :doc:`alpc`, :doc:`npipe`, or :doc:`unix`
   * - A Hyper-V host and its virtual machines
     - :doc:`hvsocket`
   * - On one Ethernet link, with no IP configuration
     - :doc:`lldp`
   * - Two computers that have paired Bluetooth radios and no shared network
     - :doc:`bth`
   * - On an IP network and the connection must preserve order
     - :doc:`tcp`, or :doc:`tls` or :doc:`quic` for encrypted transport
   * - On an IP network and fresh data matters more than complete data
     - :doc:`udp`
   * - One sender and many receivers
     - :doc:`mudp`, or :doc:`pgm` when lost packets need repair
   * - The receiver can be offline, and messages must wait for it
     - :doc:`msmq`
   * - Servers with RDMA adapters
     - :doc:`rdma`
   * - A browser or a WebSocket gateway
     - :doc:`ws`, or :doc:`wss` with encryption

Compare the Properties
----------------------

.. list-table::
   :header-rows: 1
   :widths: 22 24 18 36

   * - Transport
     - Loss handling
     - Encryption
     - Reach
   * - ``inproc``, ``ipc``, ``ipc+direct``, ``alpc``, ``unix``
     - Reliable while the peer exists
     - Access control by the OS
     - One machine
   * - ``npipe``
     - Reliable while the peer exists
     - Windows security
     - One machine or Windows peers over SMB
   * - ``tcp``, ``tcp+rio``
     - Retransmission by TCP
     - No
     - Any IP network
   * - ``tls``, ``tls+rio``, ``wss``
     - Retransmission by TCP
     - TLS
     - Any IP network
   * - ``quic``
     - Retransmission by QUIC
     - TLS 1.3
     - Any IP network that passes UDP
   * - ``ws``
     - Retransmission by TCP
     - No
     - Any IP network
   * - ``udp``, ``udp+rio``, ``xdp``
     - None
     - No
     - IP network
   * - ``mudp``, ``mudp+rio``
     - None
     - No
     - Multicast network
   * - ``pgm``
     - Repair within a window
     - No
     - IPv4 multicast network
   * - ``msmq``
     - Stored in a queue, on disk or in memory
     - Windows access control
     - Queues of this computer or another computer
   * - ``hvsocket``
     - Reliable while the peer exists
     - No
     - Host and guests
   * - ``bth``
     - Reliable while the link exists
     - Bluetooth link encryption
     - Two paired radios in range
   * - ``rdma``
     - Reliable connection
     - No
     - RDMA fabric
   * - ``lldp``
     - None
     - No
     - One Layer 2 link

What the RIO Variants Change
----------------------------

The ``+rio`` variants use the same wire protocol as their base transports.
They change how the application talks to Windows, not what travels on the
network. A ``tcp+rio://`` endpoint and a ``tcp://`` endpoint are peers. The
RIO variants help when the message rate is high and the cost of each
operation limits the application. Measure before you choose. See
:doc:`tcp+rio`.

Reliable, Fast, or Both
-----------------------

Reliable delivery needs acknowledgments and retransmission, which add delay
after a loss. Fast delivery with no repair keeps the delay constant and
loses the packets that the network drops. TCP, TLS, and QUIC retransmit. UDP,
UDP multicast, XDP, and LLDP do not. PGM repairs within a window. When
the application needs both speed and completeness, add its own sequence
numbers and acknowledgments to a transport that does not repair. See
:doc:`../guide/reliability`.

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
   msmq
   hvsocket
   bth
   rdma
   lldp
   addressing
   performance
   wire-format
   transport-protocols
   wireshark
