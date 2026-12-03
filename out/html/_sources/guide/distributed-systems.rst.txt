###################################
Service Discovery and System Design
###################################

Use LmqLocator to find service instances, LwMQ channels to exchange their
messages or raw buffers, and LmqSwitch to forward buffers between transport
endpoints. With these components, an application keeps stable service names
when its processes, VMs, and connection paths change.

The same protocol can serve every link. Different links can also use different
protocols: IPC within a host, HvSocket across a Hyper-V boundary, and TCP or
RDMA between machines. Choose each link for its scope, access requirements,
payload size, and loss behavior.

.. contents:: On this page
   :local:
   :depth: 1

For worked architectures that combine these components, see
:doc:`scenario-patterns` and :doc:`locator-switch-scenarios`.

Choose the Communication Pattern
================================

.. list-table::
   :header-rows: 1
   :widths: 25 35 40

   * - Need
     - Components
     - Result
   * - Find an available instance
     - Local locator query and a 1:1 application channel
     - The application selects an advertised endpoint and connects to it.
   * - Send the same data to a few destinations
     - A 1:n forwarding channel or LmqSwitch
     - Each input buffer is copied to every eligible output.
   * - Share traffic among cooperating services
     - An n:m forwarding channel or LmqSwitch
     - Each ingress reaches the other writable ports, including an optional observer.
   * - Reach a service across several boundaries
     - Locator routes and application routers
     - A resolved path identifies each directed link and its next hop.
   * - Distribute one feed to a large group
     - MUDP or PGM and subscriber-side filtering
     - The multicast network replicates the group feed.

A service record contains an application service GUID, an instance GUID, a
hosting node, reported state and load, a payload limit, and an endpoint.
Applications can query all matching instances or ask the locator to resolve
a directed route to an eligible instance. The application defines the
meaning of the service and its requests.

See :doc:`channel-types` for the 1:1, 1:n, n:1, and n:m channel types for
both messages and raw buffers. Use :doc:`locator` for registration and route
APIs, and :doc:`lmqswitch` for the forwarding tool.

Directory Links and Application Traffic
=======================================

A local client calls the locator DLL over authenticated Windows local RPC
(``ncalrpc``). Locators replicate directory records over their own LwMQ raw
channels. Application channels carry work, results, and bulk data through
separately configured endpoints.

.. mermaid::

   flowchart TB
       subgraph A["Windows host A"]
           AppA["Application A"]
           LA["LmqLocator A"]
           AppA -.->|"Local RPC: query and registration"| LA
       end
       subgraph B["Windows host B"]
           AppB["Application B"]
           LB["LmqLocator B"]
           AppB -.->|"Local RPC: registration"| LB
       end
       LA <-.->|"LwMQ raw channel: directory replication"| LB
       AppA <-->|"Application channel: messages or raw buffers"| AppB

The dashed links carry service and link advertisements. The solid link
carries application payloads. Directory records describe the endpoints and
links that operators and applications have configured.

The directory mesh supports cycles and alternate replication paths. A
resolved route contains distinct nodes. For a shared duplex switch bus, use
a connected tree with one path between each pair of participants. Operators
maintain that forwarding topology; see :doc:`switch-graphs`.

Isolated AI Workers and Rendering Services
==========================================

An orchestrator on a Windows Hyper-V host can discover worker instances by
service GUID. The worker's locator advertises its service through an HvSocket
parent link. Private HvSocket application channels carry jobs and results.
The guest VMs can run with no virtual NIC or guest IP configuration.

Use a separate send-only command feed for shared instructions such as drain,
reload, or cancel. LmqSwitch can receive that feed through host IPC and copy
it to each VM's HvSocket port. Private job channels keep each worker's work
and results on its own connection.

.. mermaid::

   flowchart TB
       subgraph Host["Windows Hyper-V host"]
           O["Orchestrator"]
           L["Host locator"]
           S["LmqSwitch: shared commands"]
           O -.->|"Local RPC: find workers"| L
           O -->|"IPC: drain / reload / cancel"| S
       end
       subgraph A["VM A: no IP network"]
           WA["Agent or renderer A"]
           LA["Locator A"]
           WA -.->|"Local RPC: register"| LA
       end
       subgraph B["VM B: no IP network"]
           WB["Agent or renderer B"]
           LB["Locator B"]
           WB -.->|"Local RPC: register"| LB
       end
       L <-.->|"HvSocket: directory"| LA
       L <-.->|"HvSocket: directory"| LB
       O <-->|"Private HvSocket: jobs / results"| WA
       O <-->|"Private HvSocket: jobs / results"| WB
       S -->|"Send-only HvSocket: commands"| WA
       S -->|"Send-only HvSocket: commands"| WB

This layout supports AI agent workers, HTML or document renderers, and
isolated risk engines. Windows and Hyper-V configuration provide the
isolation boundary. The host validates requests, grants tool access, and
applies its policy for worker failure and request timeouts.

Register after the worker endpoint is ready. Publish a DRAINING state before
stopping acceptance of new jobs. Close its locator connection to withdraw
its registrations. Applications use replies to confirm job completion.
See :ref:`scenario-isolated-agents`, :ref:`scenario-render-workers`, and
:ref:`scenario-isolated-risk-engine` for domain-specific choices.

A Shared VM Bus with Host Observation
=====================================

Cooperating VM services can exchange traffic through one host switch. Give
each VM a duplex HvSocket port. A host observer uses a receive-only
application connection to a send-only switch port. A separate host sender,
or a duplex host connection, can inject shared commands.

.. mermaid::

   flowchart LR
       A["VM service A"] <-->|"HvSocket"| S["Host LmqSwitch: n:m"]
       B["VM service B"] <-->|"HvSocket"| S
       C["VM service C"] <-->|"HvSocket"| S
       H["Host controller"] <-->|"IPC"| S
       S -->|"IPC: copy of each ingress"| Audit["Host audit collector"]

A buffer from A reaches B, C, the host controller, and the audit collector.
The switch excludes A's ingress port. With one duplex port for each of n
VMs, VM traffic reaches the other n - 1 VM ports. Each additional writable
host port receives its own copy.

Use this bus for node management, shared simulation events, cooperative
agents, or diagnostic collection where participants may receive shared
traffic. Keep the audit receiver draining: it participates in backpressure
like every other destination. Include producer and sequence identifiers
in the application payload when the audit record needs them.

Locators can advertise the participating services and their bus endpoints.
The switch copies each complete buffer to its configured destinations;
application consumers interpret service, topic, or recipient fields.
See :ref:`switch-vm-bus` for direction rules and failure behavior.

A Service Inside a Container Inside a VM
========================================

A container locator can join through a mapped named pipe to its containing
Windows instance. A VM locator can then join its host through HvSocket.
Host locators can use network transports to connect physical machines.
This gives each participating environment a local directory view.

.. mermaid::

   flowchart TB
       subgraph A["Windows host A"]
           direction TB
           RA["Host application router"]
           subgraph VA["VM A"]
               RVA["VM application router"]
               CA["Container: service A"]
               CA <-->|"Mapped named pipe"| RVA
           end
           RVA <-->|"HvSocket"| RA
       end
       subgraph B["Windows host B"]
           direction TB
           RB["Host application router"]
           subgraph VB["VM B"]
               RVB["VM application router"]
               CB["Container: service B"]
               RVB <-->|"Mapped named pipe"| CB
           end
           RB <-->|"HvSocket"| RVB
       end
       RA <-->|"Configured network link"| RB

This diagram shows the application data path. Each router registers its
directed links with the locator and maintains a link-GUID-to-egress mapping.
The sender calls ``LmqLocatorResolveRoute()`` to obtain the ordered path.
``LmqCreateRoutedMessage()`` embeds the route in frame zero. Each router uses
``LmqRouteGetNextHop()`` to select its egress and checks the link generation
and node identity before forwarding.

For opaque buffer forwarding, dedicate a channel to one complete route.
A message channel can batch several messages into one transport buffer.
An application router that handles several routes must route those messages
individually or keep their buffers on separate route-specific channels.

For a request and reply, advertise links in each necessary direction and
resolve a reply service on the source node. A send-only edge can serve the
forward path, and another path carries the reply. The route envelope
contains both paths and the request and correlation identifiers. A route
snapshot keeps its original path. Resolve again when that path becomes
unusable.

Configure container pipe mappings and Hyper-V service GUID access for the
runtime that hosts each workload. Each locator keeps its own persistent
node identity. Create a fresh identity for each cloned environment.
See :doc:`locator` and :doc:`../transports/hvsocket` for configuration.
:ref:`scenario-nested-realms` gives the complete configuration of a path
between two containers in two VMs through a host switch.

Raw Data from Acquisition to Analysis
=====================================

Use raw channels for image tiles, measurement blocks, or an application data
format. On one host, IPC exposes shared transport buffers to the peers.
Across machines, RDMA uses registered transport buffers and supported
NetworkDirect adapters. A switch can bridge the selected links with the same
buffer capacity and copy each received block to its configured outputs.

.. mermaid::

   flowchart LR
       A["Acquisition process"] -->|"IPC: raw blocks"| S["LmqSwitch: 1:n"]
       S -->|"RDMA: raw blocks"| P["Analysis machine"]
       S -->|"TCP: raw blocks"| R["Recorder"]
       LA["Local locator"] -.->|"Advertised analysis instances"| A

A locator record can identify an analysis service and its endpoint.
Applications choose direct acquisition-to-analysis links for a private
pipeline, or configure a switch when the recorder and analysis service
need the same blocks. Buffer capacity, ownership, and backpressure rules
apply at each transport hop.

For a directed multi-hop raw path, ``LmqRouteWriteEnvelope()`` writes a route
prefix ahead of application data. An application router parses the prefix
and forwards the complete buffer through the selected egress. Include the
envelope in the total buffer size. Match that size to every link and service
limit on the path.

A buffer forwarder copies bytes at each hop. It keeps the enclosed message
frames or application data intact. See :doc:`../transports/ipc`,
:doc:`../transports/rdma`, and :doc:`../api/locator` for the access contracts.

Market Feeds and Regional Distribution
======================================

A publisher can advertise a multicast feed as a service. Subscribers find the
feed through a local locator, join the advertised group, and filter topic
frames locally. MUDP supplies a lossy group feed; PGM provides packet repair
within its configured window. Network multicast replicates the traffic to
receivers, with practical scale determined by network and receiver capacity.

.. mermaid::

   flowchart LR
       P["Feed publisher"] -->|"MUDP or PGM"| G["Multicast-enabled network"]
       G --> T["Terminals"]
       G --> A["Analytics"]
       G --> R["Recorders"]
       P -.->|"Register feed service"| L["Locator mesh"]
       L -.->|"Query feed endpoint"| T

A local switch can feed several transport destinations at an application
boundary. For large subscriber groups, use one multicast output transport
and let the network replicate that group feed. Select a payload size supported
by every path segment, including PGM's configured message limit.
See :doc:`pub-sub` and :doc:`../transports/pgm`.

Simulation, Displays, and Phased Operations
===========================================

A simulation coordinator can discover model services and send shared scenario
state through a switch tree. The same topology suits image viewers,
visualization walls, training systems, and wargaming participants. Tagged
queues can replace pending absolute state per entity or topic. Ordered
command queues retain operations that every receiver must process.

.. mermaid::

   flowchart TB
       C["Scenario coordinator"] --> S0["Switch 0"]
       S0 --> S1["Switch 1"]
       S0 --> S2["Switch 2"]
       S1 --> M1["Model / viewer A"]
       S1 --> M2["Model / viewer B"]
       S2 --> M3["Model / viewer C"]
       M1 -.->|"Private completion reply"| C
       M2 -.->|"Private completion reply"| C
       M3 -.->|"Private completion reply"| C

A barrier can signal a local coordinator and hold the next send phase on a
local event. The coordinator collects application completion replies, then
releases that event according to its timeout and recovery policy. This
supports prepare/apply/release workflows across model services or displays.
See :doc:`barriers` and :doc:`queues` for the precise queue and barrier rules.

The operator keeps the forwarding graph connected and free of forwarding
cycles. A 1:n channel suits a relatively small set of dispatch destinations;
MUDP and PGM serve large multicast groups. Match the topology to the intended
recipient set and the workload's backpressure policy.

Build and Operate the Deployment
================================

1. Choose service GUIDs, instance lifetimes, and endpoint formats.
2. Configure access permissions and one persistent identity per locator.
3. Join locator peers with a common namespace GUID and a protected mesh key.
4. Open the application endpoints, then register READY service instances.
5. Choose a direct connection, a forwarding topology, or a directed route.
6. Set equal switch buffer capacities and compatible payload limits along
   each path. Advertise the complete payload limit of each directed link.
7. Define completion replies, request correlation, overload handling, and
   behavior after disconnects. Resolve a fresh route when the selected one
   becomes unusable.
8. Test registration withdrawal, node restart, slow consumers, and loss of
   each required link. Use the SDK scenario tests alongside application tests.

Use :doc:`lmqswitch` for console and service configuration, :doc:`locator` for
mesh setup and local access, and :doc:`permissions` for protected resources.
The :doc:`samples` include switch, raw-buffer, queue, barrier, and service
lookup examples. :doc:`sdk` explains how to run the shipped scenario tests.
:doc:`locator-switch-scenarios` shows namespaces, gateways, nested realms,
tenants, sites, and alternate paths with their configuration.
