************************
Transport Wire Protocols
************************

An independent peer must implement two layers: the connection and buffer
protocol of the selected transport, and the agreed buffer contents.
Message channels use :doc:`wire-format`. Raw channels can use an
application-defined payload inside the transport envelope. The peers must
agree on that choice. The envelopes below do not negotiate it.

These layouts describe the current protocol versions. Check version fields
and test against the runtime release used by the peer. Transport capacities,
access controls, TLS policy, and loss behavior still apply; see the individual
transport pages. Define application acknowledgments and sender authorization
for the workload.

Unless a section says otherwise, integers below are unsigned, little-endian,
and packed at the byte offsets shown. Magic strings are the exact ASCII bytes
shown, without a null terminator. Reserved fields are sent as zero.

Stream Transports
=================

Unix domain sockets, TCP, TCP+RIO, TLS, TLS+RIO, QUIC, and Hyper-V sockets use
the following preamble and frame layout, with different magic strings:

.. list-table::
   :header-rows: 1
   :widths: 40 20 20 20

   * - Schemes
     - Preamble magic
     - Frame magic
     - Placement
   * - ``unix://``
     - ``LwUP``
     - ``LwUF``
     - Unix domain socket stream
   * - ``tcp://``, ``tcp+rio://``, ``bth://``
     - ``LwTP``
     - ``LwTF``
     - TCP stream, or Bluetooth RFCOMM stream
   * - ``tls://``, ``tls+rio://``
     - ``LwSP``
     - ``LwSF``
     - TLS application data
   * - ``quic://``
     - ``LwQP``
     - ``LwQF``
     - One bidirectional QUIC stream
   * - ``hvsocket://``
     - ``LwHP``
     - ``LwHF``
     - Hyper-V socket stream

Connection Preamble
-------------------

Both peers send a 16-byte preamble after the underlying connection is ready,
before sending buffer frames. Send the local preamble without first waiting
for the peer's preamble, so that both endpoints can make progress.

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset
     - Bytes
     - Field
     - Value
   * - 0
     - 4
     - Magic
     - Scheme-specific preamble magic from the table above.
   * - 4
     - 2
     - Version
     - 1.
   * - 6
     - 2
     - Flags
     - Bit 0: can send. Bit 1: can receive. Set the enabled directions.
   * - 8
     - 4
     - Buffer capacity
     - Nonzero maximum buffer payload accepted by this endpoint.
   * - 12
     - 4
     - Reserved
     - Zero.

Do not send a buffer larger than the peer's advertised capacity. Configure
compatible directions. Send application data only to a peer that
advertises the receive flag. The peer can advertise capacity with that flag
clear.

Each buffer is preceded by an eight-byte header:

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset
     - Bytes
     - Field
     - Value
   * - 0
     - 4
     - Magic
     - Scheme-specific frame magic.
   * - 4
     - 4
     - Payload length
     - Nonzero count of bytes following this header, within the peer's capacity.

The payload follows immediately. No padding or terminator is added. A stream
read can contain part of a header, part of a payload, or several frames;
read boundaries do not define buffer boundaries. Invalid or truncated framing
can close the connection. A new connection starts with new preambles.

TLS and QUIC
------------

TLS and TLS+RIO negotiate the ALPN identifier ``lwmq/1``. Complete TLS setup
before exchanging LwMQ preambles. The frame bytes are TLS application data;
TLS record boundaries do not define LwMQ buffer boundaries. Follow the
certificate and protocol requirements in :doc:`tls`.

QUIC uses the same ALPN. The client opens one bidirectional stream. Both peers
exchange the QUIC-specific LwMQ preambles on that stream, followed by frames.
Additional application streams and QUIC DATAGRAM payloads are not used. The
current adapter uses application close code 0 for closing and 1 for invalid
framing. See :doc:`quic` for its TLS and connection requirements.

TCP Byte Example
----------------

A duplex TCP endpoint with a 65,536-byte capacity sends this preamble:

.. code:: text

   4C 77 54 50  01 00  03 00  00 00 01 00  00 00 00 00
   L  w  T  P  version flags capacity      reserved

A single-frame message containing ASCII ``A`` occupies three payload bytes.
Its TCP frame, after the preamble exchange, is:

.. code:: text

   4C 77 54 46  03 00 00 00  20 00 41
   L  w  T  F  payload size  encoded message

Named Pipes
===========

``npipe://`` uses a message-mode Windows named pipe. The pipe name is
``\\host\pipe\LwMQ-NP1-name`` for a descriptor ``npipe://host/name``;
the local form uses the local machine in place of ``host``.

Both ends first write a separate 16-byte pipe message containing the stream
preamble layout above with magic ``LwNP`` and version 1. Each subsequent pipe
message is one complete transport buffer. There is no per-buffer ``LwTF``
header. Do not combine the preamble and the first buffer in one pipe message.

WS and WSS
==========

Use an HTTP/1.1 WebSocket Upgrade with the configured path and query. The
adapter negotiates no WebSocket subprotocol or extensions. WSS performs TLS
setup before the HTTP exchange; it does not use the TLS transport's
``lwmq/1`` ALPN requirement or ``LwSP`` preamble. WSS offers ALPN
``http/1.1`` for the HTTP/1.1 Upgrade handshake.

After Upgrade, each nonempty binary WebSocket message is one transport
buffer. There is no LwMQ transport preamble or frame header. WebSocket
fragmentation can split a WebSocket message. Apply the transport buffer
limit to the complete reassembled message. Follow the WebSocket masking rules for clients and servers.
Text and empty binary messages are rejected. Ping, pong, and close frames
are handled as WebSocket protocol control traffic.

An independent client can use raw buffers with its own agreed binary payload.
To communicate with a message channel, encode the binary message contents
as specified in :doc:`wire-format`. See :doc:`ws` and :doc:`wss` for URI,
security, and size requirements.

UDP, UDP+RIO, and XDP
=====================

One UDP datagram contains a transport payload followed by this 16-byte
trailer. A control datagram contains only the trailer.

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset in trailer
     - Bytes
     - Field
     - Value
   * - 0
     - 4
     - Magic
     - ``LwUD``.
   * - 4
     - 1
     - Version
     - 1.
   * - 5
     - 1
     - Kind
     - DATA=1, HELLO=2, HELLO_ACK=3, HEARTBEAT=4, BYE=5.
   * - 6
     - 2
     - Reserved
     - Zero.
   * - 8
     - 4
     - Session ID
     - Sender's nonzero session identifier.
   * - 12
     - 4
     - Sequence
     - Meaning depends on Kind, as described below.

The client sends HELLO with its session ID and Sequence=0, repeating until
it receives HELLO_ACK. The server replies to each HELLO with HELLO_ACK, which
contains a nonzero server session ID for that client and echoes the client
session ID in Sequence. The server starts no session at a HELLO.

The client then sends HEARTBEAT at once, with its session ID and the server
session ID of the HELLO_ACK in Sequence. The server starts the session when
that HEARTBEAT arrives from the source address of the HELLO, and answers with
one HEARTBEAT. The client starts the session when it receives that HEARTBEAT,
or DATA, from the server in the session. Until then it repeats HELLO, and
sends the HEARTBEAT again for each HELLO_ACK. Each side accepts and sends DATA
only after its session started. A client that restarts at the same address
with a new session ID starts a new server session in the same way.

A server implementation must make the session ID of its HELLO_ACK
unpredictable for a host that does not receive the datagram, and must accept
it only from the address that it was sent to: the source address of a HELLO
is not authenticated. The LwMQ server derives the ID from the client address,
the client session ID, and a secret key, and an ID stops being valid when the
server starts another session.

While the peer of a session is alive, a server drops HELLO and the first
HEARTBEAT from another address. A repeat HELLO for the active client session
receives HELLO_ACK with the session ID of that session again, and then a
HEARTBEAT of the session: the client that repeats HELLO did not hear the
server. A server must send both. HELLO and HELLO_ACK do not count as traffic
for the heartbeat interval.

DATA contains one nonempty transport buffer and the sender's session ID.
Its Sequence starts at one and advances once per data buffer in that session.
HEARTBEAT and BYE have no payload; their Sequence is the peer's session ID.
Accept data and liveness traffic only for the established peer address and
session. Use session identifiers to correlate connection traffic and
application security mechanisms to authenticate peers.

Peers send HEARTBEAT when no DATA or HEARTBEAT was sent during the heartbeat
interval, and return to connection setup after the peer timeout. BYE announces
closure. Use the configured retry, heartbeat, and peer-timeout values described
in :doc:`udp`. UDP can lose, duplicate, or reorder datagrams.
Define recovery handling in the application when required.

UDP and UDP+RIO use the same datagrams. XDP uses this same UDP payload inside
ordinary Ethernet, IP, and UDP headers, subject to the packet restrictions
in :doc:`xdp`. The XDP path does not fragment a transport buffer across
Ethernet frames.

UDP Multicast and PGM
=====================

These use the same 16-byte trailer field offsets as UDP, with different magic,
version, and kind values:

.. list-table::
   :header-rows: 1
   :widths: 30 18 12 40

   * - Schemes
     - Magic
     - Version
     - Kinds
   * - ``mudp://``, ``mudp+rio://``
     - ``MUDP``
     - 1
     - DATA=1, HEARTBEAT=2, BYE=3.
   * - ``pgm://``
     - ``LwPG``
     - 1
     - DATA=1.

A multicast DATA record is one nonempty transport buffer followed by the
trailer. Session ID is the sender's nonzero session ID. Sequence starts at
one and advances per data buffer. A UDP multicast HEARTBEAT or BYE contains
only its trailer and uses Sequence=0. UDP multicast receivers track senders
by source and session; they discard duplicate or stale DATA. There is no
HELLO/ACK exchange or common ordering across senders.

PGM places each payload and trailer in one PGM application record. PGM itself
handles network fragmentation and repair; those packet fields are not part
of the LwMQ trailer. The RMCAST record cap includes the trailer. See
:doc:`pgm` before choosing the payload capacity.

RDMA
====

The NetworkDirect connection private data begins with these 24 bytes.
Provider-specific padding can follow them.

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset
     - Bytes
     - Field
     - Value
   * - 0
     - 4
     - Magic
     - ASCII ``LMQR``.
   * - 4
     - 2
     - Version
     - 1.
   * - 6
     - 2
     - Reserved
     - Zero.
   * - 8
     - 4
     - Buffer capacity
     - Maximum transport payload bytes.
   * - 12
     - 4
     - Receive depth
     - Data receive capacity; zero if receive is disabled.
   * - 16
     - 4
     - Send depth
     - Data send capacity; zero if send is disabled.
   * - 20
     - 4
     - Initial credits
     - Data receives available to the peer for this connection; at most Receive depth.

A sender's configured buffer capacity must fit the receiving endpoint's
capacity. Each reliable-connected SEND begins with this 16-byte header:

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset
     - Bytes
     - Field
     - Value
   * - 0
     - 1
     - Type
     - HELLO=1, CREDITS=2, DATA=3.
   * - 1
     - 1
     - Reserved
     - Zero.
   * - 2
     - 2
     - Credits
     - Data receive credits returned to the peer.
   * - 4
     - 12
     - Reserved
     - Zero.

A DATA SEND contains that header followed by one transport buffer. The receive
completion length, less 16, is the payload length. HELLO and CREDITS are
header-only messages. The client sends HELLO first after connection setup;
the server waits for it before accepting application DATA. This also satisfies
the active-side-first requirement of the iWARP path.

One DATA SEND uses one credit. Start with the Initial credits of the peer.
Return credits when data receive capacity is available again, in the
Credits field of an outgoing message or in a CREDITS message. Do not use
data credits for control messages. Keep receive capacity for control
traffic in addition to the advertised data receive depth. Credit state
belongs to one connection. A new connection starts with new credit state.

ALPC
====

For ``alpc://name``, the Windows ALPC port is
``\RPC Control\LwMQ-AL1-name``. The connection request and reply carry the
16-byte preamble layout from the stream section. Set these fields: magic
``LwAL``, version 1, direction flags (1 = send, 2 = receive), capacity, and
zero Reserved. Each local direction needs the complementary peer direction.
The ALPC message DataLength is 16 for that preamble, and DataInfoOffset is
zero. After connection setup, each ALPC data message contains one complete
transport buffer, without an LwMQ frame header. Use the Windows ALPC message
header and API semantics for the target platform. See :doc:`alpc` for names
and capacity limits.

LLDP
====

The LLDP envelope uses **big-endian** integers. The layout below starts at
the Ethernet destination MAC and excludes the Ethernet FCS. The destination is
``01:80:C2:00:00:0E`` and EtherType is ``0x88CC``. It is a link-local protocol;
bridges do not forward that destination as normal multicast traffic.

An LLDP TLV header is two bytes: its high seven bits are the type and its low
nine bits are the value length. The current LwMQ envelope requires this
ordered sequence:

1. Chassis ID TLV: type 1, length 7, subtype 4, then the six-byte source MAC.
   That MAC equals the Ethernet source address.
2. Port ID TLV: type 2, length 7, subtype 7, ASCII ``LwMQ``, then the two-byte
   logical port.
3. TTL TLV: type 3, length 2, value 20 seconds.
4. Organization-specific header TLV: type 127, length 16, containing the
   header value below.
5. Organization-specific data TLVs, in payload order. Each value is CID
   ``0A 4C 57``, subtype ``11``, then up to 507 payload bytes. Use full
   507-byte chunks except for the last chunk.
6. End TLV: type 0, length 0.

The private header TLV's 16-byte value is:

.. list-table::
   :header-rows: 1
   :widths: 12 12 26 50

   * - Offset in value
     - Bytes
     - Field
     - Value
   * - 0
     - 3
     - Private CID
     - ``0A 4C 57``; a locally used identifier, unregistered with IEEE.
   * - 3
     - 1
     - Subtype
     - ``10`` hexadecimal.
   * - 4
     - 4
     - Magic
     - ASCII ``LwLL``.
   * - 8
     - 2
     - Version
     - 1.
   * - 10
     - 2
     - Logical port
     - Same nonzero port as in the Port ID TLV.
   * - 12
     - 4
     - Payload length
     - Total transport-buffer bytes in the following data TLVs.

The complete buffer and all its TLVs fit in one Ethernet frame. There is no
fragmentation across frames. Only zero padding to the minimum Ethernet frame
length is accepted after End. Ordinary LLDP discovery frames and the probe's
other private TLV subtypes are not LwMQ transport buffers. See :doc:`lldp`
for driver access and interface limits.

Microsoft Message Queuing
=========================

Each MSMQ message body contains one complete LwMQ transport buffer as a
byte array (``PROPID_M_BODY``, ``VT_VECTOR | VT_UI1``). Use a
nontransactional queue. A raw channel defines the byte layout of its own
transport buffer. For a message channel, use :doc:`wire-format`.

Match the body size to the receiver's configured buffer capacity. A
receiver discards a body that exceeds that capacity. See :doc:`msmq` for
queue names, access policy, and delivery options.

In-Process and Shared-Memory Peers
==================================

``inproc://`` exchanges process-local messages and has no byte-stream
protocol. ``ipc://`` (regular shared-memory IPC) and ``ipc+direct://``
(IPC Direct) use Windows shared objects. This page does not specify a
shared-memory ABI for independent implementations. Use the published C API
for those transports. To implement a separate client, use a documented
stream or datagram protocol.

Interoperability Checks
=======================

Start with a raw endpoint when testing the transport envelope alone. Then
check message encoding with empty frames, multiple frames, timestamps,
multiple messages in one buffer, and sizes near the configured limits.
Exercise stream splits and coalesced reads, malformed lengths, reconnects,
and peer loss. Use matching payload interpretation and security settings at
both endpoints. Verify the received payloads and operation results.

.. seealso::

   * :doc:`../guide/linux-interop`
     for a runnable independent implementation of the supported sample
     protocols.
   * :doc:`wireshark` for checking packet framing with the dissector.
