*******************
LwMQ ALPC Transport
*******************

The ALPC transport connects processes on the same Windows machine. It
supports message channels and raw buffer access.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why ALPC?
=========

ALPC (Advanced Local Procedure Call) is the messaging facility that the
Windows kernel provides for communication on one machine. Windows
components use it, and local RPC runs on it. The LwMQ adapter names an
endpoint with a flat name. It needs no port, no file path, and no network.

**Use it when**

- Processes on one machine need an endpoint that only the creating user,
  SYSTEM, and Administrators can open: for example, a service that runs as
  SYSTEM and administrative tools.
- The endpoint must stay off the network. ALPC is a local transport.
- The deployment prefers an operating system object name to a socket file
  or a TCP port.

**Strengths**

- The kernel enforces access to the endpoint.
- No firewall rule, no certificate, and no file permission to manage.
- Message channels and raw buffers.

**Limits**

- Same machine only, and Windows only.
- One peer at a time.
- The permitted accounts are fixed: the creating user, SYSTEM, and
  Administrators. Other standard users cannot connect.

**Compare**

- :doc:`ipc`: shared memory with forwarding and every queue feature, for
  processes under the same account.
- :doc:`npipe`: the same account set, with optional remote access.
- :doc:`unix`: access control through the permissions of a folder, which can
  admit other standard users.

URI and Roles
=============

Use ``alpc://name``. The name is case sensitive and contains 1 to 100
letters, digits, hyphens, underscores, or periods. A port suffix is not
accepted.

Examples: ``alpc://example`` and ``alpc://company-product.channel``.

A server owns the named endpoint and accepts one peer at a time. A client
connects to that name and tries again until the server is available. Both
roles can send, receive, or both. The creation flags select the directions.

Adding an ALPC Transport
========================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"alpc://example",
                                4096,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

Security
========

The endpoint permits the creating user, SYSTEM, and Administrators. Access
depends on the effective process token and endpoint permissions. ALPC is a
local transport for processes on the same Windows machine.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. Available as soon as the transport is open, for both roles.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

The local-address query returns the endpoint name. Statistics report
received buffers, sent buffers, invalid input, rejected connections, receive
errors, send errors, received bytes, and established connections, in that order.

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

Performance Tips
================

* Query buffer limits and compare several buffer sizes and counts within
  those limits. Include process CPU use and memory in the results.
* For small messages, compare application batching when the latency budget
  permits it. Include idle-to-first-message latency and request/reply traffic.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the ALPC port name, preamble, and data message layout.
   * :doc:`../guide/permissions`
     for access rules on Windows transport resources.
