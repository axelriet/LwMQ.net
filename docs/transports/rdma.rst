*******************
LwMQ RDMA Transport
*******************

The RDMA transport connects LwMQ endpoints through NetworkDirect v2.
It supports message channels and raw buffer access.

.. mermaid::

   flowchart LR
       A["Process A<br/>registered buffers"] --> NA["RDMA adapter<br/>NetworkDirect v2"]
       NA <-->|"InfiniBand, RoCEv2, or iWARP"| NB["RDMA adapter<br/>NetworkDirect v2"]
       NB --> B["Process B<br/>registered buffers"]

Each peer registers its transport buffers with its adapter. The adapters move
the data between the registered buffers.

Why RDMA?
=========

RDMA (remote direct memory access) lets a network adapter move data directly
between registered memory on two machines. The adapter performs the transfer,
and the CPU and the operating system network stack take little part in it.
The LwMQ transport uses NetworkDirect v2, the RDMA interface of Windows.

**Use it when**

- Servers in a data center exchange large volumes of data or need low
  latency: acquisition pipelines, data distribution between hosts, and
  other server-to-server flows.
- The CPU time that the network stack would use is needed by the
  application.
- Both hosts have RDMA-capable adapters on a fabric that supports RDMA.

**Strengths**

- Reliable delivery between registered buffers.
- InfiniBand, RoCEv2, and iWARP fabrics, through NetworkDirect v2.
- Ethernet RDMA can use existing Ethernet infrastructure that meets the
  adapter requirements.

**Limits**

- RDMA adapters, drivers, and a NetworkDirect v2 provider at both ends.
- The fabric needs configuration. RoCEv2 can need flow-control and
  congestion settings on the adapters and the switches.
- Registered buffers use adapter and memory resources. The hardware limits
  the buffer sizes and counts.
- One peer for each transport. The transport has no encryption and no
  authentication, so protect the fabric and authorize at the application.

**Compare**

- :doc:`tcp+rio`: software only, on any adapter that supports RIO.
- :doc:`tcp`: any network, with the network stack on the data path.
- :doc:`xdp`: UDP at packet level, without reliability.

Requirements
============

Both endpoints need compatible RDMA-capable adapters, drivers, and
NetworkDirect v2 providers. The network path must support the selected
RDMA technology and be configured for it. Verify that path with the
hardware vendor's tools before using it with LwMQ.

Hardware and provider limits affect buffer sizes, counts, and memory
registration. Query the limits for the selected descriptor.

RDMA applications can run under an ordinary account when the provider's
access policy permits it. Configure the adapter, provider, and address for
the selected path. See :doc:`../guide/permissions`.

Fabrics and Adapter Support
===========================

NetworkDirect is independent of the underlying RDMA fabric. Depending on the
adapter, firmware, Windows driver, and NetworkDirect v2 provider, that path
can use:

- **InfiniBand**: an InfiniBand fabric with compatible endpoints and fabric
  configuration.
- **RoCEv2**: RDMA over UDP/IP on Ethernet. Check the adapter vendor's network,
  flow-control, and congestion-management requirements.
- **iWARP**: RDMA over TCP/IP on Ethernet, using compatible RDMA adapters.

Ethernet RDMA can use existing Ethernet infrastructure where that
infrastructure meets the selected technology and adapter requirements.
Both endpoints need compatible RDMA technology, adapters, providers, and
a configured RDMA network path.

RDMA-capable hardware families include NVIDIA Mellanox ConnectX, Broadcom,
and Intel. Support depends on the exact model, firmware, Windows driver,
and provider.
See `NVIDIA's Network Direct interface guide`_ and `Intel's RDMA guide`_
for the transport and provider requirements.

.. _NVIDIA's Network Direct interface guide: https://networking-docs.nvidia.com/winof2driverum/240750000/network-direct-interface
.. _Intel's RDMA guide: https://www.intel.com/content/www/us/en/support/articles/000031905.html

URI and Roles
=============

Use ``rdma://address:port``. The address is IPv4, IPv6 in brackets, or a
host name. A server uses the adapter that owns its address. A client uses
an adapter that can reach the server. A loopback or wildcard address
selects an address supplied by the provider; it need not be a loopback
connection. Use explicit adapter addresses when testing a specific path.

A transport has one peer at a time. The creation flags select send,
receive, or both.

Adding an RDMA Transport
========================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"rdma://192.168.1.10:5555",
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

Set ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` before
opening the channel. Its input is a ``ULONG`` interval in milliseconds.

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

* Query limits for the selected adapter address. Try different buffer sizes
  and counts. Include registered memory and provider resources.
* Compare NIC, CPU, and memory placement on NUMA systems. Include both peers,
  concurrent links, bursts, and slow consumers.
* For RoCEv2, assess ECN/DCQCN and any required DCB PFC/ETS configuration with
  the adapter and switch vendors' tools. Coordinate priority mappings across
  endpoints and the fabric, and inspect congestion, pause, and discard counters.
* For iWARP, use provider-supported TCP/RDMA settings. For InfiniBand, use
  fabric-specific controls. See :doc:`performance` for the scope of each mechanism.

See :doc:`performance` for assessment methods and shared tuning guidance.

Trademark Attribution
=====================

NVIDIA, Mellanox, and ConnectX are trademarks and/or registered trademarks
of NVIDIA Corporation and/or its affiliates. Broadcom and Intel are
trademarks of their respective owners. InfiniBand is a trademark of the
InfiniBand Trade Association.
