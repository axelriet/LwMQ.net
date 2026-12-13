**********************
LwMQ TCP+RIO Transport
**********************

TCP+RIO uses Windows Registered I/O (RIO) for TCP connections. It can be a
peer of :doc:`tcp`; either endpoint can use either adapter.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why TCP+RIO?
============

Registered I/O (RIO) is a Winsock extension for applications that send and
receive many buffers at a high rate. With classic Winsock I/O, each call
hands a buffer to the kernel, which must prepare it for the operation. With
RIO, the application registers its buffers once. It then submits send and
receive requests to request queues, and it reads the results from
completion queues, several at a time. The design aims to reduce the cost of
each operation, which lowers CPU use at high message rates. Microsoft
documents RIO in the Winsock reference.

The protocol on the wire is TCP. A ``tcp+rio://`` endpoint talks to a
``tcp://`` endpoint, and each side selects its adapter independently.
Adopting RIO on one host needs no change on its peers.

**Use it when**

- The link carries many messages each second, and the CPU cost of each
  message limits the application.
- The Winsock provider on the host supports RIO.
- A measurement with the real payloads shows a benefit. See
  :doc:`performance`.

**Strengths**

- All the properties of TCP: reliable, ordered, flow controlled.
- Buffer registration happens once, when the transport opens.

**Limits**

- The Winsock provider must support RIO. There is no fallback to
  ``tcp://``; select ``tcp://`` where RIO is unavailable.
- Registered buffers use system resources.
- At low message rates the two adapters behave alike. RIO support does not
  determine which adapter suits a workload; measure the intended use.

**Compare**

- :doc:`tcp`: the same protocol, with no provider requirement.
- :doc:`tls+rio`: the same I/O path with encryption.
- :doc:`rdma`: the adapter moves the data between registered buffers on both
  machines. It needs RDMA hardware.

URI and Requirements
====================

Use ``tcp+rio://address:port``. Address syntax, channel roles, security,
and one-peer behavior follow :doc:`tcp`.

Examples: ``tcp+rio://127.0.0.1:5555``, ``tcp+rio://[::1]:5555``, and
``tcp+rio://*:5555``.

The Winsock provider must support Registered I/O. There is no fallback to
the TCP adapter; select ``tcp://`` if RIO is unavailable. RIO support does
not determine which adapter suits a workload; measure the intended use.

Adding a TCP+RIO Transport
==========================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"tcp+rio://127.0.0.1:5555",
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

The controls and statistics layout are the same as :doc:`tcp`. Set options
before opening the channel and query an open transport.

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

* Evaluate DCTCP on a managed data-center path with compatible endpoints and
  ECN marking enabled on the switches. TCP+RIO uses the Windows TCP congestion
  controls. ``New-NetTransportFilter -SettingName Datacenter -DestinationPrefix 10.0.0.0/24``
  selects that template; verify its DCTCP provider and ECN settings first.
  See :ref:`tcp-dctcp-tuning` for configuration, administrator rights, and cleanup.
* Compare ``tcp://`` and ``tcp+rio://`` with the same payloads, buffer counts,
  recipient set, and CPU budget. Include RIO buffer-registration resource costs.
* The adapter requests ``TCP_NODELAY``. Compare application batching, receive
  capacity, RSS, and interrupt moderation under the target load.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols` for the wire contract shared with TCP peers.
