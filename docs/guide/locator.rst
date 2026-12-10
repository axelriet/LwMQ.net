##############################
Service Discovery and Routing
##############################

LmqLocator provides a replicated service directory. A service GUID identifies
an application service. Each running instance has its own instance GUID.
Applications query a local locator to obtain the advertised instances, their
hosting nodes, states, reported loads, payload limits, and endpoint strings.

``LmqLocator.exe`` runs in a console or as a Windows service.
``api-lwmq-locator-1-0.dll`` supplies the C API. The SDK includes the public
headers, import library, and ``api-lwmq-locator-1-0.winmd`` metadata.

Deploy one locator host in each Windows realm for its logon sessions and
applications. A Windows VM has its own realm. A container with its own Windows
object namespace forms a separate realm; containers that share a realm use
that realm's locator. Each realm selects one local endpoint and persistent
state file. Multiple switch instances can use that locator.
Use the same endpoint name for the realm's applications and service. A second
host under the same account stops with a diagnostic. Endpoint registration
also prevents another account from starting a host on the occupied endpoint.
See :doc:`../api/locator` for the API and :doc:`../api/locator-wire` for the
interoperability contracts.

Why a Locator?
==============

A client program must know the address of the service that it calls. A
fixed address in each client breaks when the service moves to another
computer, runs in several copies, or restarts on another port. A locator
keeps a directory of the running instances. A service registers when it
starts. A client asks for the service by its GUID and gets the addresses of
the instances that run now.

**Use it when**

- Several instances of a service run, and clients must pick one.
- Services move between computers or virtual machines.
- Clients must not hold addresses in their configuration.

**Limits**

- The locator reports what services register. The application still
  connects, authenticates, and handles failure.
- A fixed address is simpler when one instance runs at a known place. Use
  the transport descriptor directly in that case.

Communication Paths
===================

The locator uses two communication paths:

.. list-table::
   :header-rows: 1
   :widths: 25 30 45

   * - Participants
     - Mechanism
     - Purpose
   * - Local application and locator
     - Authenticated Windows local RPC (``ncalrpc``)
     - Register, query, resolve routes, and wait for directory changes.
   * - Locator peers
     - LwMQ raw channels over configured transports
     - Replicate service and link records, exchange heartbeats, and refresh state.

The client DLL creates its local RPC connection to ``LmqLocator.exe``.
Windows RPC authenticates the local caller and supports automatic cleanup
when that connection is lost. Each configured mesh peer has its own LwMQ
raw channel. A multicast discovery group uses separate send and receive
transports for the group.

Applications open their work and data channels separately. A query can
supply an endpoint that the application uses directly. A resolved route
describes the directed application links across several nodes. See
:doc:`distributed-systems` for end-to-end topologies that combine the
locator, channels, and switches.

Directory mesh
==============

Each locator has a stable node GUID. It owns the registrations made through
its local client connections and replicates those registrations to its peers.
Queries return publisher-owned records; the publisher and registration GUIDs
distinguish advertisements. Coordinate one publisher for each running
service instance.

Closing a client connection, or ending its process, withdraws its
registrations. A proxy publisher can advertise a service hosted on another
node. The proxy owns the registration lifetime and reports its service state.
Host liveness also affects that service's eligibility.

Each locator keeps a replica of the directory. A registration, an update,
or an unregistration sends that one record to the other locators. An update
that changes no field of the record sends nothing. Locators exchange compact
heartbeats, which carry the node load. A peer that joins receives the
directory's advertised state. Owner leases control when
silent-node records become ineligible. Relayed records retain the owner's
silence age. A directory mesh can include cycles and alternate paths. Each
resolved data path lists distinct nodes.

.. mermaid::

   flowchart LR
       subgraph A[Windows machine A]
           AppA[Services and applications] --> LA[Local locator A]
       end
       subgraph B[Windows machine B]
           AppB[Services and applications] --> LB[Local locator B]
       end
       subgraph C[Windows machine C]
           AppC[Services and applications] --> LC[Local locator C]
       end
       LA <-->|TCP peer link| LB
       LB <-->|TCP peer link| LC
       LC <-->|Alternate peer link| LA

The links can use the same protocol or different protocols. Use MUDP discovery
on a multicast-enabled LAN, and configured peer links across network or guest
boundaries. A listener accepts up to 64 peers with ``tcp://``,
``tcp+rio://``, ``tls://``, ``tls+rio://``, ``quic://``, ``npipe://``,
``ipc://``, ``hvsocket://`` and ``rdma://``, and one peer with other
transports.

A peer gets HELLO packets only until it sends an authentic packet with the
mesh key. A listener disconnects a peer that sends no authentic packet for 10
seconds. When that peer never sent one, the listener refuses its address for
60 seconds: the IP address without the port, the VM GUID of a Hyper-V socket,
or the user SID of a named pipe or IPC client. The listener also refuses, for
60 seconds, an address whose connections left three times within 60 seconds
before they sent an authentic packet. Locators behind one NAT address share
that refusal.

A listener holds at most 16 connections that have not sent an authentic
packet, 4 from one address, and refuses the others until one sends an
authentic packet or leaves. An address that sent an authentic packet to the
listener before has 8 more: connections without the key do not keep a known
node out. A listener remembers the 64 addresses that sent an authentic packet
last, until the locator stops.

Namespaces
==========

A namespace GUID identifies one mesh and its directory of services, nodes,
and links. A lookup uses a namespace and a service GUID. The same service
GUID can have separate instances in several namespaces. Several meshes can
use the same network, including the same multicast group and port; each
locator accepts the packets of its own namespaces only.

One locator serves one namespace by default. ``-namespace GUID`` selects the
namespace; a locator without the option uses the default namespace GUID
``28bb018f-761c-47ce-a44d-b8441cd392b1``. Repeat ``-namespace`` to serve up to
16 namespaces from the same host. ``-keyfile``, ``-peer``, ``-listen``,
``-discover``, ``-interface``, ``-advertise``, ``-autolink``, and
``-autolink-allow`` apply to the most recent ``-namespace``. Give each
namespace that has links its own ``-keyfile`` option. The node GUID,
epoch, lease, local endpoint, and state file are common to the namespaces of
the host.

.. code-block:: powershell

   LmqLocator.exe -state C:\LwMQ\node.state `
       -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d `
       -keyfile C:\LwMQ\plant.key -discover mudp://239.255.76.77:21057 `
       -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21 `
       -keyfile C:\LwMQ\office.key -peer tcp://192.168.1.20:21057

The first namespace is the default namespace of the host.
``LmqLocatorConnect()`` and ``LmqLocatorConnectEx()`` use it.
``LmqLocatorConnectNamespace()`` selects one namespace by GUID. Each
connection uses one namespace for its registrations, queries, routes, links,
and change waits. An application that takes part in two namespaces opens one
connection for each. The state file records the first namespace; keep the
same first namespace across restarts.
See :doc:`locator-switch-scenarios` for deployments with several namespaces.

Network endpoints
=================

Use port **21057** for locator network endpoints. Specify the complete URI in
``-listen``, ``-peer``, or ``-discover``. For a TCP peer link, a listener and its
peer can use ``tcp://192.168.1.10:21057``. For multicast discovery:

.. code-block:: powershell

   LmqLocator.exe -keyfile C:\LwMQ\mesh.key `
       -discover mudp://239.255.76.77:21057 -interface 192.168.1.10

Create and protect the shared key file before starting the mesh. Select the
local interface and permit the chosen transport and port through the firewall.
``-discover`` also accepts ``mudp+rio://``. Local client RPC uses its configured
endpoint name. See :ref:`locator-operation-access` for access and key settings.

Automatic links
===============

Multicast discovery reaches the locators of one network. Across routed
networks, a locator can make more links by itself to locators that advertise
a link URI. Automatic links are off by default.

- ``-advertise URI`` publishes the URI of a ``-listen`` link of the locator.
  The URI is a scheme, a numeric IPv4 address or a bracketed IPv6 address,
  and a port, with nothing after the port, for example
  ``tcp://192.168.1.10:21057``. It must be an address that other locators can
  connect to. The directory carries it to every locator of the namespace as
  an instance of the service ``4573233f-85b3-442d-8b22-c1fb021d369e``, with
  the node GUID of the locator as the instance GUID. The service is reserved
  for the locator: ``LmqLocatorRegisterService()`` refuses it with
  ``E_ACCESSDENIED``.
- ``-autolink COUNT`` keeps up to ``COUNT`` (1 to 8) automatic links.
- ``-autolink-allow ENTRY`` gives the URIs that automatic links can connect
  to, case ignored. An entry that ends with ``.``, ``:``, ``/`` or ``]`` is a
  prefix, such as ``tcp://10.1.0.``; any other entry is one complete URI
  with a numeric address and a port, such as ``tcp://10.1.0.10:21057``. The
  locator does not start with an entry that is neither. Repeat it up to 8
  times. ``-autolink`` needs at least one entry.

``-advertise`` and ``-autolink`` need ``-keyfile``. Every 5 seconds, a
locator with a free automatic link connects to one advertised URI that an
entry admits, of a locator that is not already its neighbor. Each scan starts
after the locator that the last scan took. A locator connects only to URIs
with a numeric address and a port, and not to ``mudp://`` or ``mudp+rio://``
URIs.

An automatic link carries the packets of the locator that advertised the URI
only. The locator closes an automatic link when:

- the link closes;
- a packet of another locator arrives on it;
- the advertising locator does not confirm the mesh key within 10 seconds of
  the connection, or within 30 seconds of its last confirmation.

The locator then waits 30 seconds before it connects to that locator again,
twice as long after each failure, up to 10 minutes.

Give the narrowest entries that cover the locators of the mesh, such as the
address of each remote site.

.. code-block:: powershell

   LmqLocator.exe -keyfile C:\LwMQ\mesh.key `
       -listen tcp://10.1.0.10:21057 -advertise tcp://10.1.0.10:21057 `
       -peer tcp://10.2.0.10:21057 `
       -autolink 2 -autolink-allow tcp://10.1.0. -autolink-allow tcp://10.2.0.

Nested VMs and containers
=========================

Run a locator at each boundary that participates in discovery. For a
Hyper-V boundary, configure an HvSocket parent link. Guest networking can be
absent. For a process-isolated container, configure a mapped named pipe to its
containing Windows instance. See :doc:`../transports/hvsocket` for endpoint
registration and :doc:`../transports/npipe` for named pipes.

.. mermaid::

   flowchart LR
       subgraph MA[Physical Windows host A]
           HA[Host locator A]
           subgraph VMA[VM A]
               VA[VM locator A]
               subgraph CA[Process-isolated container A]
                   SA[Service A] --> LA[Container locator A]
               end
               LA <-->|Mapped named pipe| VA
           end
           VA <-->|HvSocket parent link| HA
       end
       subgraph MB[Physical Windows host B]
           HB[Host locator B]
           subgraph VMB[VM B]
               VB[VM locator B]
               subgraph CB[Process-isolated container B]
                   SB[Service B] --> LB[Container locator B]
               end
               LB <-->|Mapped named pipe| VB
           end
           VB <-->|HvSocket parent link| HB
       end
       HA <-->|TCP or another network protocol| HB

Each locator uses its own node GUID and persistent state file. Keep the state
file across restarts. Create a fresh identity file for each clone. Node GUIDs
identify mesh participants; VM GUIDs and container runtime IDs identify their
Windows connection endpoints.

Service lookup
==============

An application uses ``LmqLocatorConnect()`` and
``LmqLocatorRegisterService()`` to advertise an instance. Register after its
endpoint is ready. Use ``LmqLocatorUpdateService()`` to change state, load,
payload limits, or endpoint information. Use
``LmqLocatorQueryServices()`` to obtain an owned snapshot of matching records.
An empty result has zero entries.

State masks select eligible records. ``READY``, ``DRAINING``, and ``STOPPED``
are supplied state bits. Lower load values are preferred when path costs are
equal. Endpoint strings describe application or LwMQ connection endpoints.
Service GUIDs identify services; applications apply authorization at their
endpoints.

``LmqLocatorWaitForChange()`` waits for a new directory generation. Use a
separate connection when another thread needs to register or query during
that wait. Finish all uses of a connection, query, or route before closing it.
Query and route snapshots have their own lifetimes.

Directed routes and reply paths
===============================

Application routers advertise their directed links through
``LmqLocatorRegisterLink()``. A link names its source, destination, cost,
generation, capabilities, and maximum complete payload size. The router
maintains the mapping from each link GUID to its egress transport. Increment
the generation when that forwarding configuration changes.

``LmqLocatorResolveRoute()`` chooses a reachable instance and returns an
immutable ordered path. Link direction, payload requirements, and requested
reliability apply during selection. A required reply path is resolved
independently to a READY reply service on the source node. The combined path
cost, reported load, and GUIDs determine instance selection.

.. mermaid::

   flowchart LR
       A[Service A / source node] -->|Forward: IPC| H[Host router]
       H -->|Forward: HvSocket| B[Service B / destination node]
       B -->|Reply: a separate link| R[Reply router]
       R -->|Reply: TCP| A

Each hop records its node GUID, incarnation, epoch, outgoing link GUID, and
link generation. A router finds its own entry with ``LmqRouteGetNextHop()``.
It checks the recorded identities and generation against its active
configuration, then selects the next egress. ``S_FALSE`` marks the terminal
node. Applications resolve a fresh route after the selected route becomes
unusable.

``LmqRouteFormatMoniker()`` produces a ``lmqroute:1:`` moniker containing both
ordered paths. ``LmqRouteParseMoniker()`` restores an owned route.

Messages and raw buffers
========================

Call ``LmqInitialize()`` before using the message helpers.
``LmqCreateRoutedMessage()`` creates a message with an owned route envelope in
frame zero. Append application frames, then post it through a send queue.
``LmqGetMessageRoute()`` returns the envelope's route, message GUID, correlation
GUID, and selected direction. A reply can use the request's message GUID as
its correlation GUID and select the independently resolved reply path.

Raw-buffer applications call ``LmqRouteWriteEnvelope()`` and put their data
after the returned envelope size. ``LmqRouteParseEnvelope()`` returns the
payload offset and an owned route. An application router forwards the
complete buffer through its selected egress and keeps the envelope. Follow
the ownership and disposal-validity rules of the transport.

Mesh peer options connect directory replication. Applications configure their
data ingress and egress transports separately. LmqSwitch provides n:m raw
buffer mirroring. An application router or the directed mode of LmqSwitch
uses explicit link-GUID-to-egress mappings. See
:ref:`directed-switch-two-hosts` for the setup and the complete local sample.
Use a channel dedicated to one complete route when a router forwards
message batches as opaque buffers.

.. _locator-operation-access:

Operation and access
====================

The runtime and SDK installers place ``LmqLocator.exe`` and its
``LmqLocator.md`` guide in ``%SystemRoot%\System32\LwMQ``. Administrators
create and configure each service through Service Control Manager (SCM).

SCM starts the executable with the arguments stored in its service
``ImagePath``. Include ``-service NAME``, a local endpoint, and an absolute
state-file path. A networked deployment also supplies its namespace GUID, protected
key file, and listener, peer, or discovery options on that command line.

For a local directory, use elevated PowerShell 7.3 or later:

.. code-block:: powershell

   $PSNativeCommandArgumentPassing = 'Standard'
   $Locator = Join-Path $env:SystemRoot 'System32\LwMQ\LmqLocator.exe'
   $Name = 'LmqLocator'
   $Data = Join-Path $env:ProgramData 'LwMQ\Locator'
   New-Item -ItemType Directory -Path $Data -Force | Out-Null
   icacls.exe $Data /inheritance:r /grant:r '*S-1-5-18:(OI)(CI)F' '*S-1-5-32-544:(OI)(CI)F'
   $State = Join-Path $Data 'node.state'
   $ImagePath = '"{0}" -service "{1}" -endpoint LwMQ.Locator -state "{2}"' -f $Locator, $Name, $State

   sc.exe create $Name type= own start= demand obj= LocalSystem displayName= 'LwMQ Service Locator' binPath= $ImagePath
   sc.exe qc $Name
   sc.exe start $Name

Check ``$LASTEXITCODE`` after the ``icacls.exe`` command and after each
``sc.exe`` command. The ``icacls.exe`` command gives the state directory to
Local System and the Administrators group only. For a service account other
than Local System, also grant that account access to the directory. The
realm's locator uses this endpoint and state file across restarts.

A service takes its node GUID and epoch from the state file. It uses an
existing state file only when all of these conditions are true:

- Local System, the Administrators group, or the service account owns the
  file.
- No other account has an access that changes the file, its access control
  list, or its owner.
- The file is a regular file. A symbolic link or a mount point is refused.

When the service refuses a state file, it reports the file and the account in
its failure event and stops. Delete the file, or correct its owner and access
control list, then start the service.

To change settings, stop the service, set ``$ImagePath`` to the complete new
command line, and run ``sc.exe config $Name binPath= $ImagePath``. Start the
service after configuration is complete. Stop configured locator and switch
services before updating or removing the runtime. Remove their SCM entries
with ``sc.exe delete`` when retiring the deployment.

In a console, the process uses the current token. ``-service NAME`` selects
Service Control Manager hosting. Service installation and configuration need
SCM configuration access; use **Run as administrator** for the usual
administrative setup. Start and stop operations use their corresponding SCM
permissions. Accounts with delegated access can perform the operations granted
to them.

Connections authenticate a server running as SYSTEM or the calling process's
user. ``LmqLocatorConnectEx()`` selects one explicit server account or service
SID. Local clients manage their own registrations. The locator owner, SYSTEM,
and enabled Administrators can publish proxies and manage forwarding links.

The locator authenticates its callers. Every authenticated local account can
register an instance of a service GUID. A publisher policy limits that for
the services that it names. ``-publisher GUID=SDDL`` gives a service GUID,
and a security descriptor string with the accounts that can register its
instances. The string needs an owner and a group. An access control entry
with ``GA``, ``GW``, or the access mask ``0x1`` admits its account::

   LmqLocator -publisher 5a1c7a9e-0d1b-4c56-9f0e-2a4d6b8c0e11=O:SYG:SYD:(A;;GA;;;SY)(A;;GA;;;S-1-5-21-1004336348-1177238915-682003330-1104)

Repeat the option for up to 64 services. The policy applies to all
namespaces of the host and to registrations on this node. A registration
of a listed service by another account returns ``E_ACCESSDENIED``. Services
without an entry stay open. A policy on one node does not control the
registrations on other nodes of the mesh. So applications authenticate
the endpoint that they resolve, for example with a TLS server name or the
Windows identity of the peer.

A record carries the flag ``LMQ_LOCATOR_PUBLISHER_TRUSTED`` when one of
these accounts registered its instance:

- The account of the locator.
- SYSTEM.
- An enabled member of Administrators.
- An account that the publisher policy of the service names.

The flag travels with the record to every node of the mesh. When a service
has instances with the flag and instances without it, route resolution uses
the instances with the flag. Cost and load decide among those. A query
returns the flag in ``PublisherFlags``. The flag states what the locator of
the publishing node saw: every node that holds the mesh key can set it in
its own records.

Mesh peers share a 32-byte binary HMAC-SHA256 key and one namespace GUID.
Protect the key for the service account and its administrators. Key-holding
peers form one trusted directory administration domain. The key
authenticates the sender of each packet. Each packet carries the UTC time
of its sender. A locator discards a packet whose time differs from its own
clock by more than 120 seconds, and reports ``ERROR_TIME_SKEW``. Keep the
clocks of the mesh members synchronized, for example with the Windows Time
service.

A host that can send to the multicast group, or inject into a peer link,
can replay a captured packet within that interval. A replayed packet can
cause snapshot re-sends. At a locator that has no record of a node, it can
also restore the records of that node if it left the mesh less than 120
seconds earlier. When metadata needs confidentiality or full replay
protection, use protected network segments or encrypted tunnels. Give
separate trust domains different keys.

A ``-listen`` or ``-peer`` link carries directory records when its peer
confirms the mesh key. The locator sends its hello packet on the link. It
sends directory records after an authentic packet arrives from the peer,
and stops after five seconds without one. A ``-listen`` endpoint closes a
connection that supplies no authentic packet for ten seconds, and accepts
again. A host without the key that can reach a listener can hold its
connection for that interval and connect again. Use ``tls://`` peer links
or a protected network segment when other hosts can reach the port. TLS
authenticates the listener to the connecting side.

A ``-peer`` link accepts authentic packets that another host forwards. A
host without the key that answers at the address of a ``-peer`` link, and
that can reach a listener of the mesh, can forward the packets between the
two and read the directory records that both send. Use a ``tls://`` peer
link with the server name of the listener when another host can answer at
that address.

Use configured TCP peer links for bulk directory replication on networks
with packet loss. A fragmented MUDP snapshot needs every fragment before
its owner update becomes visible; loss can delay convergence.

IPC peer links require both locator processes to use the same Windows account
at medium integrity or higher. XDP requires its runtime and administrator rights. LLDP requires its separate driver and
device access. Host Hyper-V service registration requires administrative
setup. See :doc:`permissions` for transport access requirements.

Local client capacity
=====================

The host serves 4,096 local connections and reserves 256 of those for
accounts with locator administration rights. An account without those rights
can hold 256 connections, 256 service registrations across its connections,
and 64 active change-wait calls. Administrative callers use the host-wide
limits. Exceeding a quota returns
``HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_QUOTA)``. Reuse connections and close them
when their owner finishes. Use a separate connection for a change wait that
runs alongside registration, query, or route operations.

Capacity and timing
===================

The default owner lease is 10,000 ms. ``-lease`` accepts 3,000 through 3,600,000
ms. Include heartbeat intervals, network delays, and expected burst queueing
when selecting the lease. A locator sends the heartbeat of its node every
second. In a mesh of more than about 1,200 nodes it sends it less often, up
to once in a quarter of the lease, so that the heartbeats of all nodes stay
within 64 KiB per second on each mesh link.

Each locator measures the load factor of its node about once a second and
publishes it with its heartbeats: the weighted mean of processor use (all
processors), memory use (the larger of the physical memory in use and the
commit charge against the commit limit), and disk use (the busiest physical
disk), in hundredths of a percent from 0 to 10,000. Each sample is averaged
with the previous value, so a change reaches about 90 percent within four
seconds. ``-load-weights PROCESSOR,MEMORY,DISK`` sets the three weights, each
from 0 to 1,000 and not all zero; the default is ``1,1,1``. A node whose
disks cannot be read leaves the disk weight out. Reading the disk counters
needs no elevation. ``LmqSwitch -balance`` gives each buffer to the service
instance on the least loaded node (see :doc:`lmqswitch`).

One running locator accepts up to 64 configured peer links across its
namespaces. Each namespace accepts 4,096 distinct node identities and 32,768
service records. In each namespace, a publisher can advertise 1,024 services
and 512 links. Node identity capacity counts distinct GUIDs observed in that
namespace during the process lifetime. Routes contain at most 32 nodes in each direction.
Endpoint strings contain at most 511 UTF-16 code units plus the terminator.

Directory traffic uses small control buffers independently of application
data-channel capacities. Larger service advertisements use several buffers;
the complete publisher update becomes visible together. Directory size, peer
count, and transport resources contribute to process memory use. Local queries
can return records from several publishers. See :doc:`../api/locator-wire` for
the packet sizes and fragmentation rules needed by interoperable peers.

Scenario tests
==============

The SDK includes locator scenarios in ``LwMQ.ScenarioTests.dll``. They cover
client-owned registrations, abrupt client and node loss, restart, mixed
TCP/named-pipe relays, key separation, and fragmented MUDP discovery. Additional
scenarios send maximum publisher snapshots through a two-switch tree, recover
after a partition, and exchange routed messages and raw envelopes after service
discovery. A startup-failure scenario checks port and identity-file cleanup.
These switch paths use TCP and named pipes with small buffer pools. Run them
with x64 TAEF:

.. code-block:: powershell

   te.exe LwMQ.ScenarioTests.dll /select:"@Name='LocatorScenarios::*'"

The loopback locator scenarios use ordinary user access. The SDK supplies
``LmqLocator.ScenarioHost.exe`` beside the scenario DLL to simulate several
isolated realms. The scenario host also takes ``-fixed-load LOAD``, 0 to
10,000: it publishes that load factor in place of the measured one, for
tests that order nodes by load. Set ``LWMQ_TESTS_LOCATOR_EXE`` to select a matching scenario
host. The production-singleton scenario uses the matching installed ``LmqLocator.exe``
and needs a realm with no active production locator. See :doc:`sdk`
for TAEF installation and execution. The complete scenario suite requires
elevation and each tested transport's prerequisites.

Performance counters
--------------------

The runtime and SDK installers register the ``LwMQ Locator`` counter set.
Each host publishes an instance identified by its configured name and process ID.
Cumulative totals start at zero in each process. Windows calculates rates from
successive samples. Values can have small collection-time skews.

Registered Services counts service instances across all served namespaces.
Local Services counts instances owned by this node across those namespaces.
Known Peers counts active remote node entries across the namespaces; a node
present in two namespaces contributes to both. Heartbeat totals count owner heartbeats, relayed ones
included; a heartbeat packet carries up to 21 of them. Service queries
and route-resolution requests have separate totals and rates.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Counter
     - Meaning
   * - ``Registered Services``
     - Current service instances in the replicated directory.
   * - ``Local Services``
     - Current service instances owned by this locator node.
   * - ``Known Peers``
     - Active remote owner nodes in the replicated directory.
   * - ``Heartbeats Sent``
     - Owner heartbeats in authenticated heartbeat packets submitted to mesh transports, including relayed ones.
   * - ``Heartbeats Received``
     - Owner heartbeats in authenticated and structurally valid heartbeat packets received, including duplicate or expired ones.
   * - ``Queries``
     - Service-directory queries processed by the local RPC server.
   * - ``Queries/sec``
     - Service-directory queries per second.
   * - ``Query Failures``
     - Service-directory queries that return a failure status.
   * - ``Route Resolutions``
     - Route-resolution requests processed by the local RPC server.
   * - ``Route Resolutions/sec``
     - Route-resolution requests per second.
   * - ``Route Resolution Failures``
     - Route-resolution requests that return a failure status.
   * - ``Peer Expirations``
     - Remote owner leases that expired.
   * - ``Snapshots Sent``
     - Completed owner snapshots submitted to mesh transports.
   * - ``Snapshots Received``
     - Complete owner snapshots applied successfully, including unchanged records.
   * - ``Mesh Buffers Sent``
     - Mesh packets submitted successfully to transports.
   * - ``Mesh Buffers Received``
     - Mesh packets with valid transport-buffer contents, before authentication.
   * - ``Mesh Bytes Sent``
     - Mesh packet bytes submitted successfully, including packet headers.
   * - ``Mesh Bytes Received``
     - Mesh packet bytes received, including packet headers.
   * - ``Rejected Mesh Buffers``
     - Malformed, oversized, or unauthorized mesh packets discarded.
   * - ``Uptime``
     - Seconds since locator startup completed.
   * - ``Process ID``
     - Process identifier of this locator instance.
   * - ``Error Events``
     - Error events reported by this locator process.

Collect samples from PowerShell::

    Get-Counter '\LwMQ Locator(*)\Queries/sec' -SampleInterval 1 -MaxSamples 10

For manual deployment, put ``LmqLocatorCounters.man`` beside ``LmqLocator.exe``.
Use elevated 64-bit PowerShell to register its counter descriptions::

    $Manifest = Join-Path $env:SystemRoot 'System32\LwMQ\LmqLocatorCounters.man'
    & "$env:SystemRoot\System32\lodctr.exe" "/m:$Manifest"

This command changes the protected Windows performance-counter catalog under
HKLM. Use **Run as administrator**. Host execution after registration uses its
ordinary account permissions. Counter access follows Windows performance-data
permissions. Before removing a manual deployment, unregister the manifest::

    & "$env:SystemRoot\System32\unlodctr.exe" "/m:$Manifest"

The MSI manages registration and removal for its installed files.

Application events
------------------

The ``LmqLocator`` source in the Application log records host starting, ready,
stopped, and error events. Errors include an HRESULT and process ID. The stopped
event includes the local endpoint and final HRESULT. The runtime and SDK
installers register the source and the executable's message resource.

``LmqLocator`` limits its failure reports, on the console and in the event log.
In each 60-second interval it writes up to 4 reports for one HRESULT and up to
32 reports in total. It counts the other failures. The next report of the same
HRESULT after the interval states that count.

View recent events with PowerShell::

    Get-WinEvent -FilterHashtable @{ LogName = 'Application'; ProviderName = 'LmqLocator' } -MaxEvents 20

For a manual deployment, register the source with ``EventMessageFile`` set to the
full executable path and ``TypesSupported`` set to 7 under
``HKLM\SYSTEM\CurrentControlSet\Services\EventLog\Application\LmqLocator``.
This changes protected Event Log settings and requires **Run as administrator**.
