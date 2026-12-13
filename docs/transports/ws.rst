************************
LwMQ WebSocket Transport
************************

The WS transport connects applications and gateways that use WebSocket.
Use it for protocol compatibility. It supports message channels and raw
buffer access.

WS does not encrypt traffic or authenticate the server. Use :doc:`wss`
when those protections are needed. Application authorization remains a
separate responsibility.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why WebSocket?
==============

WebSocket (RFC 6455) starts as an HTTP request and upgrades the connection
to a two-way message channel. Browsers, HTTP proxies, and many gateways
support it. The ``ws://`` transport exists for compatibility with these
peers.

**Use it when**

- A peer or a gateway offers only WebSocket.
- An independent client, for example a browser application or a program in
  another language with a WebSocket library, exchanges LwMQ buffers.
- The network permits HTTP traffic and restricts other protocols.

**Strengths**

- WebSocket libraries are available on most platforms.
- The protocol keeps message boundaries.
- The path and query of the descriptor select an endpoint on the server.

**Limits**

- No encryption and no server authentication. Use :doc:`wss` for these.
- Each connection starts with an HTTP Upgrade. No WebSocket subprotocol or
  extension is negotiated.
- The server does not check the ``Origin`` header. Restrict browser access
  with network and application controls.
- Raw channels exchange nonempty binary messages. Both ends need compatible
  buffer capacities, and a larger message closes the connection with status
  1009.
- One peer for each transport.

**Compare**

- :doc:`tcp`: the native adapter, with no HTTP layer and no compatibility
  requirement.
- :doc:`wss`: WebSocket with TLS.

URI and Roles
=============

Use ``ws://address:port/path?query``. An omitted port is 80 and an
omitted path is ``/``. Put IPv6 addresses in brackets; scoped IPv6 addresses
are not accepted. Configure the same path and query at both endpoints.
Credentials and fragments are not accepted in the descriptor.

The complete descriptor must fit in 239 UTF-8 bytes. Percent-encode
non-ASCII path and query bytes; raw Unicode targets are rejected. The
encoded path and query are preserved. For example:

.. code:: text

   ws://127.0.0.1:5555/lwmq
   ws://[::1]:5555/lwmq

A server listens and a client connects using HTTP/1.1 WebSocket Upgrade.
Each transport has one peer at a time. No WebSocket subprotocol or
extensions are negotiated. A different request target is rejected.

The server reads at most 16 KB of request headers, with at most 64 header
lines. It rejects a request that has a ``Transfer-Encoding`` header or a
nonzero ``Content-Length``. It answers a different request target with
``404 Not Found`` and closes the connection. The server does not check the
``Origin`` header or the value of the ``Host`` header. Restrict access to a
``ws://`` endpoint that a browser can reach with network and application
controls. A server gives a new connection 5 seconds to complete the
Upgrade. A client waits 20 seconds for the response.

Raw Buffer Compatibility
========================

Raw channels exchange nonempty binary WebSocket messages. A binary message
must fit the configured transport buffer. Fragmentation does not increase
that capacity. Text and empty binary messages are not accepted. WebSocket
control messages are not delivered as application buffers.

Set compatible capacities at both ends; WebSocket does not negotiate the
LwMQ buffer size. ``LmqQueryTransportBufferLimits()`` reports local
configuration bounds. Configure the peer capacity separately. When a message
is larger than the configured buffer, the connection is dropped with close
status 1009, and the transport waits for a new peer.

Message channels use the encoding in :doc:`wire-format`. An independent
WebSocket client can implement that encoding, or use a raw channel with an
agreed application payload. See :doc:`transport-protocols` for the required
binary-message boundaries.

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

The local-address query returns the bound IP address and port. The
statistics have these counters:

- Binary messages received.
- Binary messages queued for send.
- Incorrect or incomplete messages.
- Rejected connections.
- Receive errors.
- Send errors.
- Received network bytes.
- Connection attempts.

To confirm receipt, use an application reply.

Forwarding and Peer Loss
========================

A :doc:`forwarding channel <../guide/switch>` can copy raw buffers between
WebSocket and other transports with the same buffer size. Both application
endpoints must understand the payload.
``lwmq-switch.exe`` can use WS ports. Its current options do not configure
certificates for a WSS listener; use an application for that endpoint.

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

* Reuse WebSocket connections and compare application batch sizes with the
  latency budget. Keep each complete binary payload within the queried limits.
* Measure framing and handshake costs with the actual interoperating client.
  The WebSocket adapter supplies a compatibility path.
* Evaluate buffer counts and the underlying TCP settings in :doc:`performance`,
  including DCTCP/ECN where the endpoints and network support that configuration.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`scenario-websocket-console`
     for a browser client connected to a raw Windows endpoint.
