*****************************
LwMQ Hyper-V Socket Transport
*****************************

The Hyper-V socket transport connects a Hyper-V host and its guests, or
processes in the same partition through loopback. It supports message
channels and raw buffer access.

.. figure:: /diagrams/transports-hvsocket-01.svg
   :alt: LwMQ Hyper-V Socket Transport. A host process exchanges data with processes inside guests over Hyper-V sockets carried by VMBus.
   :width: 486px
   :figclass: lwmq-diagram

The host and each guest communicate through VMBus. The guest connects over
VMBus.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why Hyper-V Sockets?
====================

Hyper-V sockets move data between a Hyper-V host and its virtual machines
over VMBus, the internal communication channel of Hyper-V. The path works
without requiring a guest network. A guest keeps its own network
configuration, including none.

**Use it when**

- A host process controls or monitors virtual machines: commands, telemetry,
  crash-dump requests, lifecycle management.
- A virtual machine has no network adapter or runs in an isolated network.
- Workers in virtual machines need a message path to the host and the
  deployment must not expose them on a network. See
  :ref:`hvsocket-without-networking`.
- A Linux guest with the ``hv_sock`` driver takes part. See
  :doc:`../guide/linux-interop`.

**Strengths**

- No guest IP configuration, no guest firewall rule, no network exposure.
- A host :doc:`LmqSwitch <../guide/lmqswitch>` can forward one ``ipc://``
  connection to one ``hvsocket://`` port for each machine, and screen the
  traffic.
- The same message and raw channel API as the other transports.

**Limits**

- Hyper-V only: a host and its guests, or processes in one partition through
  loopback.
- The host registers the service ID for host-to-guest and guest-to-host use.
- Looking up a machine by name needs administrator or Hyper-V Administrator
  access. A VM GUID works without the lookup.
- A container needs a runtime that exposes the Hyper-V socket endpoint.

**Compare**

- :doc:`tcp`: needs a configured virtual network.
- :doc:`ipc`: the same operating system instance only.
- :doc:`npipe`: needs network access between host and guest.

Requirements
============

The host and Windows guest need Hyper-V sockets (``AF_HYPERV``), available
on Windows 10 and Windows Server 2016 or later, and working Hyper-V
integration support. Register the service ID on the host for host-to-guest
or guest-to-host use. Peers must implement the Hyper-V socket envelope in
:doc:`transport-protocols` and agree on their buffer contents. They can use
the LwMQ API or an independent client implementation.

Resolving a VM name or index uses Host Compute Service (HCS), which
requires administrator or Hyper-V Administrator access. Use the VM GUID
when name lookup is unavailable. A GUID is used directly.
Endpoint access and host registration have separate permissions; not all
applications need elevation. See :doc:`../guide/permissions`.

.. _hvsocket-without-networking:

Communication Without Networking
================================

A Hyper-V socket connection runs over VMBus between the host and the VM. The
VM keeps its own network configuration, including none. It uses VMBus
independently of guest IP networking.

A host :doc:`LmqSwitch instance <../guide/lmqswitch>` can receive a local
``ipc://`` connection and forward to one ``hvsocket://`` port per VM.
See :doc:`../guide/switch` for send-only control distribution and duplex
bus topologies. A host switch can also screen traffic in both directions
and copy allowed buffers to an audit listener. See
:ref:`lmqswitch-screened-vm`.

Linux Guest Interoperability
============================

A Linux guest with the Hyper-V ``hv_sock`` driver uses ``AF_VSOCK`` for
the same host/guest socket path. Its numeric port maps to the service GUID
described below. The POSIX sample peer implements the HvSocket
preamble and buffer framing for message exchange and replies. See
:doc:`../guide/linux-interop` for the sample, setup, and platform scope.

Container Deployments
=====================

A Windows container deployment requires a runtime that exposes a Hyper-V
socket endpoint to the container and permits the required host connection.
The runtime's service configuration and endpoint access policy apply.
Microsoft's `HCS schema reference <https://learn.microsoft.com/en-us/virtualization/api/hcs/schemareference#container_hvsocket>`_
describes container HvSocket configuration.

The descriptor accepts container IDs and the ``silohost`` alias. A descriptor
identifies an endpoint; it does not create that endpoint or grant access to
it. Choose the container isolation mode for the workload's trust boundary.
See :ref:`scenario-render-workers` for a renderer topology.

URI Format
==========

Use ``hvsocket://vm:service``. The VM part can be:

- A VM or container GUID.
- ``*`` or ``any``: wildcard partition, for a listener.
- ``children``: guests of this host, for a listener.
- ``local``, ``localhost``, or ``loopback``: this partition.
- ``parent``: the host from a guest or container.
- ``silohost``: the host of a container.
- A compute-system name, or its index, resolved through HCS.

Aliases are lowercase. A client cannot connect to the wildcard or to
``children``. ``*`` is resolved first. The other forms are resolved in the
order of the list: a GUID, then the aliases, then a compute-system name or
index through HCS. Use the GUID of a compute system that has the name of an
alias. A name that two compute systems have does not resolve: use the GUID.

Use the hyphenated GUID format for both the VM and the service. Braces are
optional in each part.

The service part is a GUID, a locally registered service name, or a numeric
VSOCK port from 0 to ``0x7fffffff``. For example, port 5000 identifies
service ``00001388-facb-11e6-bd58-64006a7986d3``. A wildcard service is
not accepted.

Examples: ``hvsocket://loopback:5000``, ``hvsocket://parent:5000``,
``hvsocket://children:5000``, and ``hvsocket://MyVm:5000``.

The first example uses a VM GUID in braces. The second uses a service GUID
in braces.

.. code-block:: text

   hvsocket://{af5f35e3-fd7a-4573-9449-e47223939979}:5000
   hvsocket://parent:{00001388-facb-11e6-bd58-64006a7986d3}

Service Registration and Roles
==============================

LwMQ does not register services. Create the service GUID key, with a string
value ``ElementName``, using an account with write access to the protected
registry path below. This normally requires an elevated administrator:

.. code:: text

   HKLM\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Virtualization\GuestCommunicationServices

Loopback does not require this registration. See
`Microsoft's Hyper-V socket guide <https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/make-integration-service>`_
for the platform setup.

For host-to-guest use, the host client names the VM GUID and the guest
server can listen on ``*``. For guest-to-host use, the host server can
listen on ``children`` and the guest client connects to ``parent``. Each
transport has one peer at a time. Send, receive, and duplex directions are
independent of listening and connecting roles.

Adding a Hyper-V Socket Transport
=================================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"hvsocket://loopback:5000",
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

The local-address query returns an ``LMQ_ADDRESS_FORMAT_HYPERV`` address;
its ``Port`` field is not used. Statistics report received buffers, sent
buffers, invalid input, rejected connections, receive errors, send errors,
received bytes, and connection attempts.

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

A VM pause, shutdown, saved state, or migration can interrupt the
connection. Applications must handle interrupted communication. A VM
lifecycle transition does not confirm delivery.

Performance Tips
================

* Compare transport buffer sizes and counts for the host/guest workload.
  Include both sides' CPU use and raw-buffer hold times.
* Assess guest vCPU allocation, host scheduling pressure, and NUMA placement.
  Include competing VM workloads and idle-to-first-message latency.
* Reuse connections where appropriate. HvSocket uses VMBus; tune the Hyper-V
  and application resources described here and in :doc:`performance`.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`switch-ipc-vm-control`
     for sending host commands to isolated VM workers.
