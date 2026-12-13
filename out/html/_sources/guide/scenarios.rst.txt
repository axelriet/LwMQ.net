#####################
Application Scenarios
#####################

LwMQ connects parts of Windows applications across threads, processes,
Hyper-V partitions, and network hosts. The scenarios below emphasize
host-to-guest communication without guest networking, shared-memory IPC,
RDMA, multicast distribution, and forwarding between different transports.

The diagrams show application components and logical connections. A transport
can use messages or raw buffers where supported. Listening and connecting
roles are separate from send and receive directions. See :doc:`channel-types`
for channel selection and :doc:`../transports/index` for requirements.
Use :doc:`distributed-systems` to add service discovery, directed routes,
and switch topologies to these application layouts.

For implementation choices across discovery, control, and data paths, see
:doc:`scenario-patterns`. For namespace, gateway, and nested-realm commands,
see :doc:`locator-switch-scenarios`.

.. contents:: On this page
   :local:
   :depth: 1

.. _scenario-isolated-agents:

AI Workers in VMs Without Networking
====================================

Run the orchestrator on a Windows Hyper-V host and each AI worker in its own
Windows VM. Assign work and collect results through ``hvsocket://``. These
connections run over Hyper-V sockets between the host and each VM. The VMs use
their existing configuration. Hyper-V sockets use VMBus independently of
guest IP networking. See `Microsoft's Hyper-V socket guide`_.

.. mermaid::

   flowchart LR
       subgraph Host["Windows Hyper-V host"]
           O["Orchestrator<br/>Work dispatch and results<br/>Approved tools / model access"]
       end
       A["Windows VM A<br/>AI worker A<br/>No network adapter"]
       B["Windows VM B<br/>AI worker B<br/>No network adapter"]
       C["Windows VM C<br/>AI worker C<br/>No network adapter"]
       O <-->|"Hyper-V socket"| A
       O <-->|"Hyper-V socket"| B
       O <-->|"Hyper-V socket"| C

Use a separate 1:1 channel per worker for private jobs and replies. The host
selects the worker and can mediate requests for external models or tools,
without giving guests general network access. Workers use LwMQ-aware
endpoints or application wrappers around their agent code.

The VM and Windows security configuration provide isolation. The host applies
its access policy and checks worker requests and results. LwMQ carries those
requests across the boundary. See :doc:`../transports/hvsocket` for endpoint
registration and permissions.

.. _scenario-command-distribution:

Shared Commands for Isolated Workers
====================================

Distribute instructions such as stop new work, reload configuration, or
prepare for shutdown through a separate command path. A host application
can post to IPC, and a forwarder copies each buffer to a send-only Hyper-V
socket port for each VM.

.. mermaid::

   flowchart LR
       O["Host controller"] -->|"IPC"| S["LmqSwitch<br/>1:n command topology"]
       S -->|"Hyper-V socket: send only"| A["VM A<br/>No guest networking"]
       S -->|"Hyper-V socket: send only"| B["VM B<br/>No guest networking"]
       S -->|"Hyper-V socket: send only"| C["VM C<br/>No guest networking"]

This is a one-way command feed. Keep acknowledgments on private worker
connections when they are required. Message barriers
can coordinate local work-channel gates with these private control paths;
see :ref:`barrier-c2-maintenance`.

``LmqSwitch`` selects a raw 1:n channel for one ingress and send-only
VM ports. All ports use equal buffer capacities. A slow destination
can apply backpressure to the forwarder, so use separate paths when workers
must progress independently. See :ref:`switch-ipc-vm-control`. The controller
and the switch use the same account for IPC. Use a named pipe with suitable
permissions when they run under different accounts.

.. _scenario-render-workers:

HTML and Document Rendering Workers
===================================

A document service can send HTML, fonts, and approved resources to a separate
Windows render worker, then receive an image or document. A VM can provide
that worker environment without a guest IP connection. A Windows container
deployment needs a runtime that exposes a Hyper-V socket endpoint to the
worker and permits the required host connections.

.. mermaid::

   flowchart LR
       H["Host document service<br/>Jobs and output checks"]
       H <-->|"Hyper-V socket"| A["Windows render worker A<br/>VM or container"]
       H <-->|"Hyper-V socket"| B["Windows render worker B<br/>VM or container"]

This arrangement lets the host control access to input resources and replace
a worker without changing the application's job interface. The application
supplies the rendering engine and defines input, output, and execution limits.

Container isolation modes differ: process isolation shares the host kernel;
Hyper-V isolation provides a separate kernel. Choose the boundary required
by the content being processed. See `Microsoft's container isolation guide`_
and the `HCS schema reference`_ for container HvSocket configuration. Runtime
endpoint exposure and permissions are prerequisites for a container identifier
in a descriptor.

.. _scenario-file-inspection:

File Inspection in a VM Without Networking
==========================================

A host application can submit documents, archives, or media to an inspection
worker in a Windows VM with no network adapter. The worker returns findings
through a private Hyper-V socket connection. This applies to format parsers,
metadata extraction, and content-analysis tools.

.. mermaid::

   flowchart LR
       I["Host file intake"] --> H["Host inspection controller"]
       H <-->|"Hyper-V socket: input and findings"| W["Inspection worker VM<br/>No network adapter"]
       H --> R["Application decision<br/>Accept, reject, or review"]

The host can supply the required data through the command path without
exposing an IP service in the guest. Large inputs need application-defined
chunks that fit the transport buffer limits, or another controlled data path.

The inspection engine and its decisions belong to the application. Treat its
output as input to host policy, with explicit host-side authorization for each action.
VM configuration, file access, and the host request handler remain part of
the isolation design. See :doc:`../transports/hvsocket`.

.. _scenario-node-management:

Node Management and Diagnostic Collection
=========================================

Use a management service on each Windows node to receive configuration and
diagnostic commands. It can contact local guest agents through Hyper-V
sockets, and keep a network connection to an operations application. Guest
control then does not depend on the guest IP configuration.

.. mermaid::

   flowchart TB
       O["Operations application"] <-->|"TLS: commands and status"| A
       O <-->|"TLS: commands and status"| B
       subgraph NA["Windows node A"]
           A["Host management service"]
           A <-->|"Hyper-V socket"| GA["Guest agent"]
           A -.->|"Windows management APIs"| VA["VM lifecycle operations"]
       end
       subgraph NB["Windows node B"]
           B["Host management service"]
           B <-->|"Hyper-V socket"| GB["Guest agent"]
           B -.->|"Windows diagnostic APIs"| D["Dumps and ETW capture"]
       end

The application can request state reports, VM lifecycle actions, crash dumps,
or TraceLogging captures. Node services perform those actions through Windows
APIs with the required rights; LwMQ carries commands, results, and data. Keep
host management available when a guest is stopped or unresponsive.

Use separate send queues for commands, current node state, and diagnostics.
A tagged queue can keep the last pending absolute status for each node. A
bounded command queue and a lower-priority diagnostic queue can use
different backlog policies. If diagnostic backpressure must not hold up
commands, use separate channels. See :doc:`queues` and :doc:`barriers`.

Transfer large diagnostic artifacts in bounded chunks or through a separate
artifact path. Correlate each command with its result and define recovery
after a disconnect. See :doc:`permissions` and :doc:`tracelogging`.

.. _scenario-audited-vm-bus:

A VM Service Bus with a Host Audit Collector
============================================

Cooperating services in different VMs can share a host-based bus through
Hyper-V sockets, without configuring guest IP networks. Give VM ports send
and receive capability, and attach a receive-only host collector over IPC.

.. mermaid::

   flowchart LR
       A["VM service A"] <-->|"Hyper-V socket"| S["Host LmqSwitch<br/>n:m bus"]
       B["VM service B"] <-->|"Hyper-V socket"| S
       C["VM service C"] <-->|"Hyper-V socket"| S
       S -->|"IPC: audit copies"| L["Host audit collector"]

A buffer from one VM is forwarded to every other writable port, excluding
its ingress. The collector is an eligible destination for VM-to-VM traffic.
A separate host sender, or a duplex host port, can also inject commands.

This topology serves participants that have permission to share the
traffic. Use private connections for isolated workers or targeted data. The
switch copies opaque buffers to the other send-enabled ports. Applications
interpret the payload and any recipient or topic fields. See
:ref:`lmqswitch-vm-bus` and :doc:`switch-graphs` for flow and cycle rules.

.. _scenario-isolated-risk-engine:

Isolated Risk Engine in a Headless VM
=====================================

A trading or order service can run on a Windows or Windows Server host. It
can exchange risk inputs and decisions with a separate risk engine in a
headless Windows Server VM. Run the risk engine as a service. It runs without
an interactive desktop. Use a private 1:1 ``hvsocket://`` channel for requests
and responses. The guest uses the Hyper-V socket connection.

.. mermaid::

   flowchart LR
       subgraph Host["Windows / Windows Server host"]
           T["Trading or order service<br/>Input checks and decision handling"]
           C["Private 1:1 LwMQ channel"]
           T <--> C
       end
       subgraph Guest["Headless Windows Server VM<br/>No guest IP network"]
           R["Risk engine service<br/>Application risk logic"]
       end
       C <-->|"Hyper-V socket / VMBus<br/>Risk inputs and decisions"| R

This puts a VM boundary around the risk computation and keeps a direct
host-to-guest communication path. Hyper-V and Windows configuration supply
the isolation boundary. The host applies access policy and validates inputs
and responses. LwMQ carries the application traffic.

Balance boundary placement, message sizes, concurrency, and outstanding work
against the required decision latency and throughput. Measure the complete
decision path under the intended load, including pauses, slow responses,
and reconnection. The application defines request correlation, decision
deadlines, and the action taken after a timeout or engine failure. See
:doc:`../transports/hvsocket` and :doc:`../transports/index`.

.. _scenario-market-data:

Market Data for Many Terminals
==============================

Publish quotes, prices, or live measurements to an IP multicast group.
Terminals join the group on a multicast-capable network. Use ``mudp://``,
``mudp+rio://``, or ``pgm://`` to distribute one feed through network multicast.

.. mermaid::

   flowchart LR
       P["Feed publisher"] --> G["IP multicast group<br/>UDP multicast or PGM"]
       G --> A["Terminal A"]
       G --> B["Terminal B"]
       G --> N["Additional terminals"]
       R["Application snapshot service"] -.->|"TLS: state or gap recovery"| A
       R -.->|"TLS: state or gap recovery"| B

One multicast transport addresses the group. Multicast-capable switches and
routers replicate the feed through the network. The publisher uses one send
port for all receivers. The multicast group size depends on network multicast
support, traffic rate, and receiver resources. A 1:n forwarder instead serves
relatively small
routing and dispatch groups with one transport per destination.

The application repairs loss on UDP multicast. PGM repair is limited to its
repair
window. Applications can combine live updates with snapshots and gap
detection; a late joiner receives traffic from the time it joins, and obtains
earlier state through a snapshot.
Distinguish replaceable current values from events that must all be processed.
At the publisher, a tagged send queue can keep the last pending price per
topic. Include topic and revision in the message; subscribers maintain their
own current-value state. See :ref:`queue-tags` and the ``TaggedTopics`` sample.
Use a topic frame and subscriber-side filtering when several logical feeds
share one multicast group. See :doc:`pub-sub` for framing, reliability,
skew, and access-policy details. See :doc:`../transports/mudp`, :doc:`../transports/mudp+rio`, and
:doc:`../transports/pgm` for limits and access requirements.

.. _scenario-image-viewers:

Synchronized Image Viewers Across Computers
===========================================

A controller can direct image viewers on separate Windows computers in a
review room, inspection bench, or display wall. Send image selection, view
state, and presentation commands through LwMQ. Images can be stored locally
at each viewer or transferred through a separate data path.

.. mermaid::

   flowchart LR
       C["Presentation controller"] -->|"IPC"| S["1:n command forwarder"]
       S -->|"TLS"| A["Computer A<br/>Image viewer"]
       S -->|"TLS"| B["Computer B<br/>Image viewer"]
       S -->|"TLS"| D["Computer C<br/>Image viewer"]

A forwarder suits commands that every viewer needs. Private connections let
the controller choose different content for each viewer. The IPC ingress and
TLS egress ports can share a forwarder when their buffer capacities match.

Define synchronization in the application: a desired state, its revision,
and reports of loaded or presented content. Use a barrier or a shared clock to
synchronize display refresh with arrival order. Supply clock synchronization
separately when presentation
uses a shared time. Tagged posts can replace unsent intermediate view state
when that is acceptable; see :ref:`queue-tags` and ``TaggedTopics`` in
:doc:`samples`. Keep prepare/present commands on a nondiscarding queue.

For a prepare-then-present sequence, combine loaded-revision replies with
local barrier or timer gates. See :ref:`barrier-coordinated-viewers`.

.. _scenario-robotics:

Robotics and Distributed Perception Services
============================================

A robotics application can separate perception, planning, supervision, and
operator interfaces into processes on Windows or Windows Server nodes.
Use IPC within a node and RDMA or network transports between nodes. Keep
high-volume perception data and operational commands on separate paths
when their queue and pressure policies differ.

.. mermaid::

   flowchart LR
       subgraph Robot["Windows robotics node"]
           P["Perception service"] -->|"IPC: frames and features"| L["Planning service"]
           L -->|"Application commands"| S["Supervision service"]
       end
       P -->|"RDMA or network transport"| A["Windows Server<br/>Analysis / shared compute"]
       O["Operator tools"] <-->|"TLS: commands and status"| S
       S -->|"Telemetry"| T["Recording / diagnostics"]

The application supplies the robotics logic, command checks, timing model,
operational safety policy, and required safety interlocks. Budget scheduling,
processing, and transport delays against the application's deadlines. Define data age, request correlation,
and behavior after process failure or connection loss. See
:doc:`../transports/ipc`, :doc:`../transports/rdma`, and :doc:`channel-types`.

.. _scenario-local-pipeline:

Acquisition, Analysis, and Display on One Machine
=================================================

Separate device acquisition, analysis, and display into Windows processes.
Shared-memory IPC carries samples, images, and results without an IP
connection between the stages. Device access and user-interface work can
then have separate process lifetimes and access rights.

.. mermaid::

   flowchart LR
       A["Acquisition process<br/>Device access"] -->|"IPC: raw samples"| B["Analysis process"]
       B -->|"IPC: results"| C["Display process"]
       C -->|"IPC: settings"| A

Use raw 1:1 channels when stages own their data format and exchange transport
buffers directly. Use message channels for framed records and timestamps.
The API exposes both models without requiring a network service on the host.

Bound outstanding work and define how a slow display affects acquisition:
block, discard replaceable updates, or retain data elsewhere. Holding raw
buffers consumes receive capacity. Follow ownership and disposal rules,
including IPC's ``S_FALSE`` invalidation result. See
:doc:`../transports/ipc` and :doc:`../api/messaging`.

.. _scenario-local-direct-messages:

Single-Frame Work Items Between Trusted Processes
=================================================

Use IPC Direct to send work items from an acquisition process to an analysis
process in the same Windows session. Give each acquisition thread its own
send queue. Process each item in the receive callback, or retain it for
work that continues after the receive call.

.. mermaid::

   flowchart LR
       A["Acquisition thread A"] --> QA["Direct send queue A"]
       B["Acquisition thread B"] --> QB["Direct send queue B"]
       QA -->|"Single-frame work items"| R["Analysis process<br/>One receiving thread"]
       QB -->|"Single-frame work items"| R

Choose a payload limit that fits each work item. Set a send timeout that
matches the application's response to backpressure. Release retained
messages promptly. See :doc:`../transports/ipc-direct` for setup and
peer restart behavior.

.. _scenario-rdma-pipeline:

Image and Measurement Pipelines Over RDMA
=========================================

Connect Windows acquisition and analysis machines through an RDMA-capable
network. ``rdma://`` supports raw application blocks and framed messages
through the same channel API used for local IPC and other network paths.
An operator interface can use a separate TLS connection for results.

.. mermaid::

   flowchart LR
       A["Windows acquisition machine<br/>Images or measurements"] -->|"RDMA: data blocks"| B["Windows analysis service"]
       B -->|"TLS: results and status"| V["Operator workstation"]

Use this design when a data path must use existing RDMA hardware and the
application keeps the message or raw-buffer model of LwMQ. Both peers need
suitable adapters, NetworkDirect v2 providers, and a configured network.
Query the buffer limits for each selected endpoint.

The API exchanges buffers between peers. Split objects that exceed a buffer's
capacity at the application
level. Assess the intended workload in Release, including bursts and slow
consumers. See :doc:`../transports/rdma` for prerequisites and loss behavior.

.. _scenario-mixed-transport-relay:

A Bridge Between Local, VM, and Network Paths
=============================================

A host can receive data from a network instrument service and forward it to
a local process and an isolated VM. The connections can use different
protocols, and the payload format stays the same. The same design also
works with several instances of one protocol.

.. mermaid::

   flowchart LR
       I["Instrument service<br/>LwMQ endpoint"] -->|"TLS"| S["Host buffer forwarder"]
       S -->|"IPC"| A["Local analysis process"]
       S -->|"Hyper-V socket"| B["Windows VM consumer<br/>No guest networking"]

A switch copies opaque transport buffers without decoding and re-encoding
messages. This lets one application format cross a TLS, shared-memory, and
Hyper-V boundary without a payload-conversion service at each hop.

Every port on the forwarder needs the same nonzero buffer capacity. Peers
must understand the same payload. The switch forwards the payload through
the selected transports. Supply an application gateway when a
device uses another payload format. See :doc:`switch` and
:doc:`../transports/transport-protocols`.

.. _scenario-test-bench:

Hardware-in-the-Loop and Simulation Test Benches
================================================

A test controller, a Windows device service, and simulation processes can
exchange stimuli and observations through a shared bus. A simulator can run
inside a VM, and the device service stays on the host with access to the
physical hardware.

.. mermaid::

   flowchart LR
       C["Test controller"] <-->|"IPC"| S["n:m test bus"]
       D["Windows device service"] <-->|"IPC"| S
       V["Simulation VM"] <-->|"Hyper-V socket"| S
       S -->|"TLS: observations"| R["Run recorder"]

The bus reflects each input to the other writable ports. A receive-only
recorder can collect the shared traffic without injecting stimuli. This
combines host device access and VM execution without adding an IP interface
to the simulator.

The same communication model can connect distributed simulation and
wargaming participants, scenario controllers, and visualizers across Windows
and Windows Server nodes. Choose private channels for participant-specific
commands, and a shared bus or multicast feed for common state. The application
defines state ownership and simulation time management.

Define test phases, time interpretation, and result correlation in the
application. Define the ordering and execution deadlines that the model
needs. Separate command and bulk-data paths when their pressure policies
differ. To connect several duplex switches, use a tree. See
:doc:`switch-graphs`. Message barriers can coordinate phase release on local
work channels, and results use independent paths. See
:ref:`barrier-simulation-steps`.

.. _scenario-link-local-maintenance:

Maintenance on an Ethernet Link Without IP
==========================================

Two Windows services on an LLDP link can exchange diagnostic requests or
configuration data without IP addresses. Use this link to diagnose an IP
configuration problem, or to operate equipment whose application link does
not use IP.

.. mermaid::

   flowchart LR
       A["Windows maintenance console<br/>Selected Ethernet adapter"] <-->|"LLDP: no IP"| B["Windows equipment service<br/>Selected Ethernet adapter"]

``lldp://`` selects a local adapter and logical port. Both machines need the
separately installed LwMQ LLDP driver and device access. Use a direct Ethernet
link or a path that carries the reserved LLDP destination. Each payload must
fit the interface's frame limit.

The OS and endpoint service must be running. Apply an application access
policy, loss handling, and appropriate protection for sensitive data. See :doc:`../transports/lldp`.

.. _scenario-service-desktop:

A Windows Service Connected to Desktop Sessions
===============================================

A Windows service can communicate with desktop applications in other Windows
sessions through shared-memory IPC. The service keeps its device or system
access. The user interfaces run with their own tokens and lifetimes.

.. mermaid::

   flowchart LR
       S["Windows service<br/>Session 0"] <-->|"Named pipe with client ACL"| A["Desktop application<br/>User session A"]
       S <-->|"Named pipe with client ACL"| B["Desktop application<br/>User session B"]

Use a separate channel and endpoint for each private client connection.
A single duplex 1:1 channel has one send-capable and one receive-capable
transport.

IPC supports a service and clients that run under the same Windows account
at medium integrity or higher, including across sessions. For separate user
accounts, use the named-pipe topology above and grant each client the required
endpoint access. The service authenticates and authorizes each request.
See :doc:`permissions` and :doc:`../transports/ipc`.

.. _scenario-local-data-service:

A Local Data Service for Desktop Applications
=============================================

Several applications can share a service that owns an in-memory cache and a
persistent key-value store. The service accepts requests through local
channels and applies an application policy for access, expiration, and
updates. Frequently used metadata or rendered results can stay in the cache.

.. mermaid::

   flowchart LR
       A["Desktop application A"] <-->|"IPC or ALPC"| S["Application data service"]
       B["Desktop application B"] <-->|"IPC or ALPC"| S
       S --> C["In-process LwMQ cache"]
       S --> K["LwMQ persistent key-value store"]

This puts the store under one owning process. Other processes access it
through a service API. The application defines request formats, consistency,
and when a write is complete. Return an operation result after the data is
stored. A successful message post confirms the local post. Persistence needs
an application acknowledgment after the write.

Use the cache for in-memory data and the store for persistent key-value data.
Review their data and protection limits when choosing values and options. See :doc:`caching` and :doc:`storage`.

.. _scenario-inproc-stages:

Message Processing Between Threads in One Process
=================================================

An importer, a parser, and a result consumer can run on separate threads
and use ``inproc://`` channels between the stages. The processing stages
then have a message interface without a local socket or a separate process.

.. mermaid::

   flowchart LR
       subgraph P["One Windows process"]
           I["Importer thread"] -->|"inproc: messages"| A["Analysis thread"]
           A -->|"inproc: messages"| R["Result consumer thread"]
       end

The in-process transport moves message objects between stages that share
an address space. Use it with the message API. Choose a buffered transport
for raw channels and forwarding ports.

Choose queue concurrency for the callers that actually share each queue,
and capacity policies for overload. The process remains one failure and
security boundary; use separate processes or VMs when those boundaries need
to differ. See :doc:`../transports/inproc` and :doc:`messaging`.

.. _scenario-websocket-console:

A Browser Console for a Native Windows Service
==============================================

A native Windows service can expose status and application commands to a
WebSocket client through ``wss://``. A browser dashboard can use an agreed
binary payload over a raw channel. The service uses IPC or other transports
for its local data paths.

.. mermaid::

   flowchart LR
       B["Browser console<br/>Application binary payload"] <-->|"WSS"| S["Windows service<br/>Raw channel endpoint"]
       S <-->|"IPC"| D["Local data process"]
       W["Application web server"] -->|"HTTPS: page and scripts"| B

This is a compatibility path for WebSocket clients. The application supplies
the web content, authentication, authorization, and command handling. Its
payload codec defines the binary records exchanged through the adapter.

Use matching request targets and nonempty binary WebSocket messages within
the configured buffer capacity. Message-channel peers instead use the public
LwMQ message encoding. Configure server certificates and client trust for WSS.
See :doc:`../transports/ws`, :doc:`../transports/wss`, and
:doc:`../transports/wire-format`.

.. _scenario-independent-clients:

Clients in Other Languages or Operating Systems
===============================================

An independently implemented client can communicate with a Windows LwMQ
application using the published message encoding and transport wire protocol.
This is useful for a device application, another language runtime, or a peer
that cannot load Windows DLLs.

.. mermaid::

   flowchart LR
       A["Independent client<br/>Application and wire codec"] <-->|"TCP or TLS"| B["Windows LwMQ application"]
       B <-->|"IPC"| C["Local Windows component"]

The client implements the selected connection preamble, framing, byte order,
and version checks. It can exchange LwMQ messages or use an agreed raw-buffer
payload. TCP and TCP+RIO share a wire protocol, as do TLS and TLS+RIO, so the
Windows I/O choice need not become a different client protocol.

The Windows runtime packages and an independent client implementation are
distinct deployment choices. Match the documented protocol and security
settings for both endpoints. See
:doc:`../transports/wire-format` and :doc:`../transports/transport-protocols`.

Connection and Delivery Rules
=============================

Protocols can be the same or different across an application. Use locator
queries to find advertised instances and direct connections for private
workloads. Use a forwarding topology when its eligible destinations should
receive the same buffers. An application router maps a resolved route's
outgoing link GUID to the required egress.

Applications confirm remote processing with replies and define reconnect
behavior, overload policies, and access controls. Operators keep shared
switch graphs connected and free of forwarding cycles. Match buffer capacities on forwarding paths and follow
the selected transport's limits. See :doc:`samples` for API use,
:doc:`channel-types` for cardinalities, and :doc:`tools` for Release
measurements of the intended workload.

.. _Microsoft's Hyper-V socket guide: https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/make-integration-service
.. _HCS schema reference: https://learn.microsoft.com/en-us/virtualization/api/hcs/schemareference#container_hvsocket
.. _Microsoft's container isolation guide: https://learn.microsoft.com/en-us/virtualization/windowscontainers/manage-containers/hyperv-container
