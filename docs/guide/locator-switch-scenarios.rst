##############################
Locator and Switch Scenarios
##############################

This page shows deployments that combine LmqLocator, LmqSwitch, and
application routers. Each scenario gives the topology, the configuration of
each component, and the rules that keep the deployment correct. See
:doc:`locator` for the locator options, :doc:`lmqswitch` for the switch
options, and :doc:`distributed-systems` for the basic patterns.

.. contents:: On this page
   :local:
   :depth: 1

Reading the diagrams
====================

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Element
     - Meaning
   * - Dashed line
     - Directory traffic: local RPC between an application and its locator,
       or a mesh link between two locators.
   * - Solid line
     - Application traffic: messages or raw buffers on application channels.
   * - Locator
     - One ``LmqLocator.exe`` host. It is one node of each namespace that it
       serves. A Windows realm (a machine, a VM, or a container with its own
       object namespace) has one locator host.
   * - Switch
     - One ``LmqSwitch.exe`` instance. It copies complete buffers between its
       ports and has no directory identity.
   * - Router
     - An application that registers directed links with its locator and
       forwards routed messages or buffers to the egress that a route names.

A namespace GUID identifies one mesh and its directory. A lookup uses the
namespace of the connection and a service GUID. Locator network endpoints
use port **21057**.

Local clients can select any namespace served by their locator. A namespace
organizes discovery and peer-key administration. Configure endpoint permissions,
publisher policy, and application authorization for the required access control.
The host's publisher policy for a service GUID applies across its namespaces.

Two namespaces on one network
=============================

Two groups of machines share one LAN and one multicast discovery group. Each
group has its own directory. Machine B takes part in both.

.. mermaid::

   flowchart LR
       subgraph A["Machine A"]
           AppA["Plant application"] -.->|"Local RPC"| LA["Locator: plant"]
       end
       subgraph B["Machine B"]
           AppB["Application in both namespaces"]
           LB["Locator: plant and office"]
           AppB -.->|"Connection 1: plant"| LB
           AppB -.->|"Connection 2: office"| LB
       end
       subgraph C["Machine C"]
           AppC["Office application"] -.->|"Local RPC"| LC["Locator: office"]
       end
       LA <-.->|"MUDP group, plant namespace and key"| LB
       LB <-.->|"MUDP group, office namespace and key"| LC

.. code-block:: powershell

   # Machine A
   LmqLocator.exe -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d `
       -keyfile C:\LwMQ\plant.key -discover mudp://239.255.76.77:21057

   # Machine B
   LmqLocator.exe `
       -namespace 0a793b6e-1480-42fd-a28b-d9dd3db46e6d `
       -keyfile C:\LwMQ\plant.key -discover mudp://239.255.76.77:21057 `
       -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21 `
       -keyfile C:\LwMQ\office.key -discover mudp://239.255.76.77:21057

   # Machine C
   LmqLocator.exe -namespace 5d0c2f5e-93a4-4c0b-8a55-0c6f1f3f7a21 `
       -keyfile C:\LwMQ\office.key -discover mudp://239.255.76.77:21057

- Each locator accepts the packets of its own namespaces. Machine A has no
  record of an office service, and machine C has no record of a plant service.
- Give each namespace its own key. A key holder can publish records in the
  namespaces that use that key.
- The application on machine B opens one connection for each namespace with
  ``LmqLocatorConnectNamespace()``. A service GUID can have one instance in
  the plant namespace and another one in the office namespace.
- A connection made with ``LmqLocatorConnect()`` uses the first namespace of
  the locator command line.

The ``NamespaceDiscovery`` sample publishes one service GUID in several
namespaces from one process and exchanges a routed message inside each one.

A gateway between two namespaces
================================

Clients use a front namespace. Backend services use a back namespace. A
gateway application takes part in both and is the one component that has a
record of each side.

.. mermaid::

   flowchart LR
       subgraph Front["Front namespace"]
           Client["Client"]
       end
       subgraph G["Gateway host"]
           Gateway["Gateway application"]
           LG["Locator: front and back"]
           Gateway -.->|"Connection: front, registers the gateway service"| LG
           Gateway -.->|"Connection: back, finds the backend service"| LG
       end
       subgraph Back["Back namespace"]
           Backend["Backend service"]
       end
       Client -->|"Routed message, front route"| Gateway
       Gateway -->|"Routed message, back route"| Backend

- A route belongs to one namespace. ``LMQ_ROUTE_INFO.MeshId`` holds its
  namespace GUID. The gateway resolves a new route in the back namespace for
  each request that it forwards.
- The gateway applies the access and validation policy between the two sides.
  A client has no endpoint of a backend service.
- Registrations stay separate. Closing the front connection of the gateway
  withdraws the gateway service and keeps its back connection.

The ``NamespaceGateway`` sample has the three roles of this diagram.

.. _scenario-nested-realms:

Nested realms and a host switch
===============================

A client in a container inside VM A sends routed buffers to a service in a
container inside VM B. The two VMs have no network link. Each VM has a
Hyper-V socket connection to an LmqSwitch instance on their host. The
switch copies each buffer from VM A to VM B.

The directory mesh follows the nesting. Each container locator joins the
locator of its VM through a mapped named pipe. Each VM locator joins the host
locator through a Hyper-V socket. The host locator relays the records between
the two VMs.

.. mermaid::

   flowchart TB
       subgraph Host["Windows Hyper-V host"]
           LH["Host locator"]
           subgraph VA["VM A"]
               LVA["VM A locator"]
               subgraph CA["Container A"]
                   Client["Client"] -.->|"Local RPC"| LCA["Container A locator"]
               end
               RA["Router A"] -.->|"Local RPC"| LVA
               LCA <-.->|"Mapped named pipe"| LVA
           end
           subgraph VB["VM B"]
               LVB["VM B locator"]
               subgraph CB["Container B"]
                   Service["Service"] -.->|"Local RPC"| LCB["Container B locator"]
               end
               RB["Router B"] -.->|"Local RPC"| LVB
               LCB <-.->|"Mapped named pipe"| LVB
           end
           LVA <-.->|"Hyper-V socket"| LH
           LVB <-.->|"Hyper-V socket"| LH
       end

The application data uses its own endpoints. The route has four nodes:
container A, VM A, VM B, and container B. The switch is between two route
nodes and forwards the complete buffers.

.. mermaid::

   flowchart LR
       subgraph VA["VM A"]
           subgraph CA["Container A"]
               Client["Client"]
           end
           RA["Router A"]
       end
       subgraph Host["Hyper-V host"]
           S["LmqSwitch: 1:1 forwarder"]
       end
       subgraph VB["VM B"]
           RB["Router B"]
           subgraph CB["Container B"]
               Service["Service"]
           end
       end
       Client -->|"Link 1: mapped named pipe"| RA
       RA -->|"Link 2: Hyper-V socket"| S
       S -->|"Link 2: Hyper-V socket"| RB
       RB -->|"Link 3: mapped named pipe"| Service

Each node except the destination registers the directed link to the next
node with ``LmqLocatorRegisterLink()``:

.. list-table::
   :header-rows: 1
   :widths: 14 22 22 42

   * - Link
     - Registered by
     - Destination node
     - Transport
   * - 1
     - Client, at the container A locator
     - VM A
     - Named pipe that VM A maps into container A
   * - 2
     - Router A, at the VM A locator
     - VM B
     - Hyper-V socket to the host switch, then Hyper-V socket to VM B
   * - 3
     - Router B, at the VM B locator
     - Container B
     - Named pipe that VM B maps into container B

The client calls ``LmqLocatorResolveRoute()``. The route becomes available
when the service record and the three links reach the container A locator
through the mesh. ``LmqRouteWriteEnvelope()`` writes the route at the start
of each buffer. Each router calls ``LmqRouteParseEnvelope()`` and
``LmqRouteGetNextHop()``. It checks that the hop names its own link GUID,
link generation, node incarnation, and node epoch. Then it sends the
complete buffer to its egress.

Configuration
-------------

Register two Hyper-V service GUIDs on the host, one for the directory links
and one for the data links. Registration writes a protected registry key and
needs an elevated administrator; see :doc:`../transports/hvsocket`. Give each
locator a fixed node GUID with ``-node`` so that each link can name its
destination node. All locators use the same namespace and key file.

.. code-block:: powershell

   # Host: the locator relays the directory; the switch forwards the data.
   LmqLocator.exe -node $HostNode -state C:\LwMQ\node.state -keyfile C:\LwMQ\mesh.key `
       -peer "hvsocket://${VmA}:$DirectoryService" -peer "hvsocket://${VmB}:$DirectoryService"

   LmqSwitch.exe -connect -in "hvsocket://${VmA}:$DataService" `
       -out "hvsocket://${VmB}:$DataService" -buffer-size 4096 -buffer-count 8

   # VM A: one listener for its container, one for the host.
   LmqLocator.exe -node $VmANode -state C:\LwMQ\node.state -keyfile C:\LwMQ\mesh.key `
       -listen npipe://lwmq-directory -listen "hvsocket://*:$DirectoryService"

   NestedRealmRouting.exe router -ingress npipe://lwmq-data `
       -listen -egress "hvsocket://*:$DataService" -next $VmBNode

   # VM B
   LmqLocator.exe -node $VmBNode -state C:\LwMQ\node.state -keyfile C:\LwMQ\mesh.key `
       -listen npipe://lwmq-directory -listen "hvsocket://*:$DirectoryService"

   NestedRealmRouting.exe router -ingress "hvsocket://*:$DataService" `
       -listen -egress npipe://lwmq-data -next $ContainerBNode

   # Container B: the mapped pipes connect to the listeners of VM B.
   LmqLocator.exe -node $ContainerBNode -state C:\LwMQ\node.state -keyfile C:\LwMQ\mesh.key `
       -peer npipe://lwmq-directory

   NestedRealmRouting.exe service -connect -ingress npipe://lwmq-data

   # Container A
   LmqLocator.exe -node $ContainerANode -state C:\LwMQ\node.state -keyfile C:\LwMQ\mesh.key `
       -peer npipe://lwmq-directory

   NestedRealmRouting.exe client -egress npipe://lwmq-data -next $VmANode

Start the locators, the switch, the service, and the routers before the
client. The ``NestedRealmRouting`` sample contains the three roles.
``Run-Loopback.ps1`` in the sample folder runs the complete path on one
Windows instance, with five locator hosts and Hyper-V socket loopback.

Rules
-----

- Use one buffer size on the switch, on both routers, on the client, and on
  the service. Advertise that size as the payload limit of the service and of
  each link. The size includes the route envelope.
- The switch has two ports and one direction in this scenario. A one-way
  switch with one egress forwards each buffer without a receive, copy, and
  send loop in an application.
- Link registration needs the account of the locator, LocalSystem, or an
  enabled administrator token. Run each router with the account of its
  locator, or use **Run as administrator**.
- A link lives as long as the locator connection that registered it. When a
  router stops, its link leaves the directory and the route stops resolving.
- The container runtime maps each named pipe into its container. The
  container side connects; the VM side listens.
- Each locator keeps its own state file. Create a fresh state file for each
  cloned VM or container image.

Request and reply across nested realms
======================================

A reply uses its own directed path. Add the reverse links and make the host
switch duplex. The client registers a reply service on its own node and asks
for a reply path when it resolves the route.

.. mermaid::

   flowchart LR
       Client["Client and reply service: container A"]
       RA["Router A: VM A"]
       S["LmqSwitch: duplex ports"]
       RB["Router B: VM B"]
       Service["Service: container B"]
       Client -->|"Forward link 1"| RA
       RA -->|"Forward link 2"| S
       S --> RB
       RB -->|"Forward link 3"| Service
       Service -->|"Reply link 1"| RB
       RB -->|"Reply link 2"| S
       S --> RA
       RA -->|"Reply link 3"| Client

.. code-block:: powershell

   LmqSwitch.exe -connect -inout "hvsocket://${VmA}:$DataService" `
       -connect -inout "hvsocket://${VmB}:$DataService" -buffer-size 4096

- Each router registers two links: one toward the service and one toward the
  client. The service registers the first reply link at its own locator.
- Set ``LMQ_LOCATOR_ROUTE_REQUIRE_REPLY`` and name a READY reply service that
  the client hosts and publishes through its own locator. The route then
  contains both ordered paths.
- A router reads the reply flag of the envelope and calls
  ``LmqRouteGetNextHop()`` with the matching path.
- The service writes its reply with the reply path of the received route and
  the message GUID of the request as the correlation GUID.
- With two duplex ports, the switch sends each buffer to the other port. Keep
  one path between the two routers: a second switch between the same routers
  creates a forwarding cycle. See :doc:`switch-graphs`.

.. _directed-switch-two-hosts:

Directed request and reply across two hosts
===========================================

A trading engine in Container A knows the service GUID of the risk engine in
Container B. Each container, VM, and host has a locator. The four intermediate
realms run directed switches for the application data. The containers run
their application endpoints.

Directory and route selection
-----------------------------

Use one common namespace and mesh key for these six locators. Give each node
a unique GUID and state file. Configure each mesh connection with one
listener and one connector. Use separate endpoints for directory and
application traffic.

.. mermaid::

   flowchart LR
       A["A"] -.->|"Local RPC: resolve risk service"| CA["Container A locator"]
       CA <-->|"HvSocket"| VA["VM A locator"]
       VA <-->|"HvSocket"| HA["Host A locator"]
       HA <-->|"RDMA"| HB["Host B locator"]
       HB <-->|"HvSocket"| VB["VM B locator"]
       VB <-->|"HvSocket"| CB["Container B locator"]
       B["B"] -.->|"Local RPC: publish READY"| CB

B opens its data endpoint, then registers its service and instance as
READY. A opens its reply endpoint and registers a READY reply service on
its own node. Register one directed link for each available direction.
Each link record gives the next node, outgoing link GUID, generation,
capabilities, cost, and maximum buffer size. Keep the registering
connections open while the records are active.

A calls ``LmqLocatorResolveRoute()`` with B's service GUID, the
``LMQ_LOCATOR_ROUTE_REQUIRE_REPLY`` flag, and A's reply service and
instance GUIDs. A's local locator selects a reachable instance and
resolves both paths. The reply has its own path and can use different
links. Applications use the result as a route snapshot.

Data forwarding
---------------

On each directed switch, map each outgoing link GUID to one egress port
and its adjacent node. Configure the local locator endpoint and namespace.
The directed service reads its node GUID, incarnation, and epoch from the
locator and owns the outgoing link registrations. The leaf applications
publish their own links. See :doc:`lmqswitch` for service configuration.
Use compatible buffer settings on both sides of each connection. Include
the complete route envelope in the maximum buffer size.

.. mermaid::

   sequenceDiagram
       participant A as Container A
       participant VA as VM A switch
       participant HA as Host A switch
       participant HB as Host B switch
       participant VB as VM B switch
       participant B as Container B
       A->>VA: HvSocket, request, index 1
       VA->>HA: HvSocket, index 2
       HA->>HB: RDMA, index 3
       HB->>VB: HvSocket, index 4
       VB->>B: HvSocket, index 5
       B->>VB: HvSocket, reply, index 1
       VB->>HB: HvSocket, index 2
       HB->>HA: RDMA, index 3
       HA->>VA: HvSocket, index 4
       VA->>A: HvSocket, index 5

The request carries one :ref:`routing envelope <directed-switch-envelope>`
and the application bytes. The hop index names the receiving node. A switch checks its position, ingress,
and outgoing link generation. It advances the index and sends the buffer
to the selected port. When that port has no free send buffer, the buffer
waits for one, in order; up to eight buffers wait per port, and a further
buffer for that port is dropped. A repeated node or a hop that fails
validation causes a drop. The index and path length bound one traversal. A deadline and
request-ID policy govern application retries and duplicate processing.

B reads the request at the final index. It sets the reply flag, starts at
index 1 of the reply path, and sets the correlation GUID to the request's
message GUID. A uses the correlation GUID to match the reply.

Windows and transport setup
---------------------------

* The container runtime must expose HvSocket to its containing VM and
  permit the application and directory connections. Configure separate
  service GUIDs and access for the two paths. See :doc:`../transports/hvsocket`
  for service registration, permissions, and roles.
* The two hosts need a compatible NetworkDirect v2 provider and a working
  RDMA path. Use separate endpoint ports for directory and data. Use port
  21057 in network examples for the locator. See :doc:`../transports/rdma`.
* Use route-aware forwarding on a shared branch that serves unrelated
  destinations. Use a stock mirroring switch when every reachable peer
  should receive the buffer. In a duplex tree, each peer has one path.
  Parallel or cyclic mirroring paths can repeat delivery. See
  :doc:`switch-graphs`.

.. mermaid::

   flowchart LR
       A["Ingress A"] --> D["Directed switch"]
       D -->|"Selected port"| B["B"]
       D -.- C["Unselected port"]
       M["Ingress A"] --> S["Mirroring switch"]
       S --> P["B"]
       S --> Q["Other writable port"]

.. _directed-switch-local-sample:

Putting it all together
-----------------------

The complete `directed_switch.py <https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/directed_switch.py>`_
sample runs all six locators and four switches on one Windows instance. The
driver plays A and B through separate raw channels. It registers links and
both services, resolves both paths through real locator RPC calls, checks
the correlated reply, and verifies that an extra switch port receives no data.
The local sample uses named pipes for the directory and data connections. The two-host arrangement
above uses the configured HvSocket and RDMA connections.

Install the LwMQ SDK and use an ``LmqSwitch.exe`` build whose help lists
``-directed``. Install the :doc:`python` projection and run this command from
the sample checkout:

.. code-block:: powershell

   python samples/Python/directed_switch.py

For a local native build, use ``-runtime PATH`` with the directory that
contains its DLLs, ``LmqLocator.ScenarioHost.exe``, and ``LmqSwitch.exe``.
The sample uses temporary endpoints and keeps the directory records active
until the reply arrives. It stops the processes it starts.

.. mermaid::

   flowchart LR
       Start["Start six locators"] --> Register["Register directed links"]
       Register --> StartData["Start four switches and open raw peers"]
       StartData --> Resolve["Register both services and resolve both paths"]
       Resolve --> Exchange["Check request, reply, and extra port"]
       Exchange --> Close["Close handles and stop the lab processes"]

Tenant namespaces on one Hyper-V host
=====================================

One host runs VMs of two tenants. The host locator serves one namespace for
each tenant. Each VM locator serves the namespace of its tenant. Each tenant
has its own switch, so the buffers of one tenant go to the VMs of that tenant
only.

.. mermaid::

   flowchart TB
       subgraph Host["Windows Hyper-V host"]
           LH["Host locator: red and blue namespaces"]
           SR["LmqSwitch: red bus"]
           SB["LmqSwitch: blue bus"]
           Admin["Host management application"]
           Admin -.->|"Connection: red"| LH
           Admin -.->|"Connection: blue"| LH
       end
       subgraph R1["Red VM 1"]
           LR1["Locator: red"]
           AR1["Red service"]
       end
       subgraph R2["Red VM 2"]
           LR2["Locator: red"]
           AR2["Red service"]
       end
       subgraph B1["Blue VM 1"]
           LB1["Locator: blue"]
           AB1["Blue service"]
       end
       LR1 <-.->|"Hyper-V socket, red key"| LH
       LR2 <-.->|"Hyper-V socket, red key"| LH
       LB1 <-.->|"Hyper-V socket, blue key"| LH
       AR1 <-->|"Hyper-V socket"| SR
       AR2 <-->|"Hyper-V socket"| SR
       AB1 <-->|"Hyper-V socket"| SB

.. code-block:: powershell

   # Host locator: one namespace, key, and set of links for each tenant.
   LmqLocator.exe -state C:\LwMQ\node.state `
       -namespace $Red -keyfile C:\LwMQ\red.key `
       -peer "hvsocket://${RedVm1}:$RedDirectory" -peer "hvsocket://${RedVm2}:$RedDirectory" `
       -namespace $Blue -keyfile C:\LwMQ\blue.key `
       -peer "hvsocket://${BlueVm1}:$BlueDirectory"

   # A red VM
   LmqLocator.exe -namespace $Red -state C:\LwMQ\node.state -keyfile C:\LwMQ\red.key `
       -listen "hvsocket://*:$RedDirectory"

- A red VM has the red key only. It has no record of a blue service and
  cannot publish one.
- The host management application opens one connection for each namespace
  and sees each tenant directory separately.
- Use separate Hyper-V service GUIDs and separate switches for each tenant.
  A switch copies each buffer to every writable port except its ingress.
- One locator host serves at most 16 namespaces and 64 peer links in total.

Two sites, two switch buses, one directory
==========================================

Each site has a host switch that connects local services. One TCP link joins
the two switches. The locators of the two sites share one namespace, so a
service at either site is found by its service GUID.

.. mermaid::

   flowchart LR
       subgraph SiteA["Site A"]
           LA["Locator A"]
           SA["LmqSwitch A: n:m"]
           A1["Service A1"] <-->|"IPC"| SA
           A2["VM service A2"] <-->|"Hyper-V socket"| SA
           A1 -.-> LA
       end
       subgraph SiteB["Site B"]
           LB["Locator B"]
           SB["LmqSwitch B: n:m"]
           B1["Service B1"] <-->|"IPC"| SB
           B2["VM service B2"] <-->|"Hyper-V socket"| SB
           B1 -.-> LB
       end
       SA <-->|"TCP: one inter-site link"| SB
       LA <-.->|"TCP 21057: directory"| LB

.. code-block:: powershell

   # Site A
   LmqLocator.exe -namespace $Namespace -keyfile C:\LwMQ\mesh.key -listen tcp://10.1.0.10:21057

   LmqSwitch.exe -inout ipc://BusA -connect -inout "hvsocket://${VmA2}:$BusService" `
       -inout tcp://10.1.0.10:5555 -buffer-size 4096

   # Site B
   LmqLocator.exe -namespace $Namespace -keyfile C:\LwMQ\mesh.key -peer tcp://10.1.0.10:21057

   LmqSwitch.exe -inout ipc://BusB -connect -inout "hvsocket://${VmB2}:$BusService" `
       -connect -inout tcp://10.1.0.10:5555 -buffer-size 4096

- A buffer from one participant reaches every other participant of both
  buses. Applications select their traffic by the service, topic, or recipient
  fields of their own payload.
- Each service registers its bus endpoint. A client queries the service GUID
  to learn which instances exist, their state, and their load.
- Keep the switch graph a connected tree: one link between the two switches.
  The directory mesh can have cycles and alternate links; the switch graph
  cannot.
- Use the same buffer size on both switches and on every participant.
- Use private channels or directed routes for traffic that one recipient
  must receive. Use a second namespace when the two sites need separate
  directories.

Alternate paths and link cost
=============================

Two routers have a preferred link through the host switch and a second link
over the network. Each link has a cost. The locator selects the path with the
lower total cost.

.. mermaid::

   flowchart LR
       Client["Client"] -->|"Link: cost 1"| RA["Router A: VM A"]
       RA -->|"Preferred link: cost 1"| S["Host LmqSwitch"]
       S --> RB["Router B: VM B"]
       RA -->|"Second link over TCP: cost 10"| RB
       RB -->|"Link: cost 1"| Service["Service"]

- Router A registers two links to the node of VM B, each with its own link
  GUID, cost, payload limit, and egress transport.
- A resolved route names one link GUID for each hop. Router A sends the
  buffer to the egress of that link.
- Router A closes the registration of a link whose transport fails, with
  ``LmqLocatorUnregisterLink()``. A route that the client resolves after the
  directory update uses the second link.
- A route snapshot keeps its original path. The client resolves a fresh
  route when a send fails or a reply does not arrive in its time limit.
- Increment the link generation when the forwarding configuration of a link
  changes. A router rejects a hop whose generation differs from its
  configuration.
- ``LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE`` selects links that report the
  reliable flag. A payload limit on the route selects links and instances
  that accept that size.

Checklist
=========

1. Give each realm one locator and one persistent state file.
2. Choose the namespaces, and give each namespace its own key.
3. Connect the directory mesh. A ``-listen`` endpoint accepts up to 64
   peers on the transports that have listeners, and one peer on the others.
4. Open the application endpoints, then register READY service instances.
5. For directed routes, register one link for each hop and direction, and
   keep a link GUID to egress mapping in each router.
6. Use one buffer size along a path and on each switch of that path.
7. Keep each switch graph a connected tree.
8. Test the loss of each link, the restart of each locator, and a slow
   receiver.

See :doc:`samples` for ``NamespaceDiscovery``, ``NamespaceGateway``, and
``NestedRealmRouting``, and :doc:`../api/locator` for the API contracts.
