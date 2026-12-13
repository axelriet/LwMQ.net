**********************
LwMQ TLS+RIO Transport
**********************

TLS+RIO uses Windows Registered I/O (RIO) for TLS connections. It can be a
peer of :doc:`tls`; either endpoint can use either adapter. Both adapters
use the LwMQ TLS transport framing. Use :doc:`wss` for WebSocket framing
over TLS.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why TLS+RIO?
============

TLS+RIO combines the protection of :doc:`tls` with the Registered I/O path
that :doc:`tcp+rio` describes. The wire protocol is the LwMQ TLS framing, so
a ``tls+rio://`` endpoint and a ``tls://`` endpoint are peers.

**Use it when**

- Data needs encryption and server authentication, and the link carries
  many messages each second.
- The CPU budget matters. Encryption and I/O both use CPU, and RIO reduces
  the cost of the I/O part.
- The Winsock provider supports RIO.

**Strengths**

- Everything that TLS provides: confidentiality, integrity, server
  certificate validation.
- Each side selects its adapter independently.

**Limits**

- The OS and certificate requirements of TLS, and the RIO provider
  requirement. There is no fallback to ``tls://``.
- Registration resources add to the memory budget, together with the memory
  that TLS needs.
- Measure both adapters with the same certificate policy, payloads, and CPU
  budget before you choose.

**Compare**

- :doc:`tls`: the same protection with no provider requirement.
- :doc:`tcp+rio`: the same I/O path with no encryption, for trusted
  networks.

URI and Requirements
====================

Use ``tls+rio://address:port``. Address syntax and channel roles follow
:doc:`tls`.

Examples: ``tls+rio://127.0.0.1:5555``, ``tls+rio://[::1]:5555``, and
``tls+rio://*:5555``.

The OS and certificate requirements are the same as TLS. The Winsock
provider must also support Registered I/O. There is no fallback to the
TLS adapter; select ``tls://`` if RIO is unavailable.

Certificates and Controls
=========================

Set a server certificate before opening. Clients validate the server
certificate by default. Configure the expected server name when it differs
from the numeric address. The certificate, minimum TLS version, retry,
local-address, service-thread, and statistics controls are those of
:doc:`tls`, and so are the client certificate controls. Disabling certificate
validation is for controlled tests only.

Buffers and Peer Loss
=====================

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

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

* Compare ``tls://`` and ``tls+rio://`` with the same certificate policy,
  payloads, buffer counts, and CPU budget. Account for RIO registration resources.
* Use connections again where possible. Measure handshakes separately
  from steady traffic. Keep peer validation on during the measurements.
* Evaluate application batching and the TCP DCTCP/ECN and network adapter
  settings in :doc:`performance` on a configured data-center path.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`transport-certificates`
     for selecting the server certificate and expected peer identity.
