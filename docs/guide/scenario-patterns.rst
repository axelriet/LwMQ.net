##########################################
Advanced Application Architecture Patterns
##########################################

Combine service discovery, channel policies, and transports to build a
distributed Windows application. This page develops six patterns with distinct
data and control paths. See :doc:`scenarios` for the broader scenario catalog
and :doc:`locator-switch-scenarios` for namespace and nested-realm commands.

The diagrams show application architectures. Solid lines carry work and data;
dashed lines carry discovery or control traffic. Each application defines its
payload, authorization, acknowledgment, and recovery rules. Each Windows realm
has one locator; a locator can serve several configured namespaces.

.. contents:: On this page
   :local:
   :depth: 1

Choose a Pattern
================

.. list-table::
   :header-rows: 1
   :widths: 26 39 35

   * - Workload
     - LwMQ capabilities to combine
     - Application policy to define
   * - Isolated worker fleet
     - Locator, private HvSocket channels, one-way switch feed
     - Job assignment, deadlines, worker permissions
   * - Acquisition and analysis pipeline
     - Raw IPC, raw RDMA, locator, optional switch branch
     - Chunk format, buffer ownership, slow-consumer handling
   * - Market data and current state
     - MUDP or PGM, tagged queues, a discovery-backed snapshot service
     - Topic IDs, sequence gaps, snapshot consistency
   * - Simulation and synchronized viewers
     - Shared feed, private replies, local barriers
     - Phase completion, late participants, timeout action
   * - Rolling service replacement
     - Service state/load, directory change waits, fresh route resolution
     - In-flight request completion and duplicate handling
   * - Fleet diagnostics and archive collection
     - Locator, small control messages, raw transfer channels, files/hashes
     - Access policy, retention, chunk verification and retry

Isolated Agents, Renderers, and Risk Workers
============================================

Run a host orchestrator and several headless Windows VMs. Each VM publishes
its worker service through its locator. HvSocket carries directory traffic,
private jobs, and results across the host boundary. The VMs can have no
network adapter or guest IP configuration. Register the required Hyper-V
service GUIDs on the host and permit only the intended endpoints.

.. figure:: /diagrams/guide-scenario-patterns-01.svg
   :alt: Isolated Agents, Renderers, and Risk Workers. The host locates ready workers, sends shared commands through a switch, and exchanges individual jobs and results over private Hyper-V socket channels.
   :width: 1030px
   :figclass: lwmq-diagram

Use one channel per private worker connection. The orchestrator queries
READY instances and chooses a worker using the application's capacity and
placement rules. A shared switch feed distributes control messages to the
VMs; each worker reports completion on its private connection. Keep private
data off a shared bus when other participants must not receive it.

The same topology supports document rendering, file inspection, model tools,
and a finance risk engine that accepts a bounded calculation request and
returns a result. Validate every request, cap payload and frame count, and
limit outstanding work per worker. VM isolation and endpoint policy define
the boundary; application code validates data received through that boundary.

A container inside a VM can use a named pipe mapped by its container runtime
to a VM-side router. That router can use HvSocket toward the host. Select the
container boundary transport from what the runtime exposes. See the
``NamespaceGateway`` and ``NestedRealmRouting`` samples for explicit forwarding
and per-namespace connections.

Acquisition to Analysis with IPC and RDMA
=========================================

An acquisition process produces image tiles, measurements, or batches of
samples. A local stage exchanges raw buffers through true shared-memory IPC.
A network stage uses RDMA to reach an analysis service on another Windows
machine. The locators advertise service instances and their buffer limits;
application channels carry the actual data.

.. figure:: /diagrams/guide-scenario-patterns-02.svg
   :alt: Acquisition to Analysis with IPC and RDMA. Acquisition passes raw blocks over local IPC and RDMA. The locator finds the analysis service, and a separate path carries its results.
   :width: 1608px
   :figclass: lwmq-diagram

The local IPC link shares its payload memory between its peers. RDMA requires
compatible NetworkDirect v2 providers and a configured InfiniBand, RoCEv2,
iWARP, or :ref:`USB4 link <rdma-over-usb4>`. Each link has its
own acquired buffers and ownership rules. Use explicit adapter addresses when
the node has more than one network path.

Define a chunk header with an object identifier, sequence, byte count, and
format version. Query buffer limits and split an object larger than one
transport buffer. Release received buffers promptly. For IPC, check disposal
validity before committing data derived from a received raw buffer.

An LmqSwitch branch can feed analysis and an archive consumer when all ports
use the same capacity and payload format. Account for replication bandwidth
and each consumer's rate: a slow archive consumer can delay the entire branch.
Use separate acquisition paths when the consumers need independent progress.
See :doc:`switch` and the ``RawChannels`` sample.

Current-State Feeds with Snapshot Recovery
==========================================

Publish market prices, instrument status, object positions, or plant state
through a multicast group. Network multicast replicates one group feed to
receivers. Use MUDP for a lossy feed or PGM for repair within its configured
window. Each subscriber filters the topic or object identifier in the
application payload.

.. figure:: /diagrams/guide-scenario-patterns-03.svg
   :alt: Current-State Feeds with Snapshot Recovery. Subscribers take updates from a multicast group and can request a private snapshot when joining or detecting a revision gap.
   :width: 636px
   :figclass: lwmq-diagram

Use a tagged send queue when only the newest pending value for a topic is
needed. Queue tags act locally. Put the topic ID and revision into the
message as well, so subscribers can filter and detect gaps. Preserve every
event that matters on a queue whose policy retains each entry.

The snapshot service is application code. It can use the cache for current
values and storage for retained data. Define how a snapshot revision relates
to live updates. A joining subscriber obtains a snapshot and merges later
revisions according to that protocol. A sequence gap triggers the same
recovery path. This also covers gaps beyond a PGM repair window.

Use an authenticated private channel for access-controlled recovery. Keep
the multicast scope and network configuration appropriate to the deployment.
See :doc:`pub-sub`, :doc:`queues`, and :doc:`caching`.

Simulation Phases and Synchronized Displays
===========================================

A coordinator distributes a scenario update to simulation services, operator
stations, or image viewers. Each participant acknowledges the phase after its
own work is complete. The coordinator releases the next phase according to
the application policy.

.. figure:: /diagrams/guide-scenario-patterns-04.svg
   :alt: Simulation Phases and Synchronized Displays. The coordinator sends phase data through a local barrier and a shared feed, collects completion replies, and releases the next phase.
   :width: 1210px
   :figclass: lwmq-diagram

The barrier orders local sending and signals that local processing reached
the barrier. The replies establish participant completion. Use a queue that
keeps the barrier. Send the replies on a channel that stays active when
sending is paused. A timeout on the barrier resumes the queue. Post
approval-dependent work only after the approval arrives.

Put phase IDs, source IDs, and data versions in the payload. Define the
required participants, how to handle a late or restarted participant, and
whether a missed deadline cancels or degrades the phase. Different hosts
have different arrival and execution times; the application supplies any
clock synchronization and presentation schedule it needs.

See :doc:`barriers` for maintenance and calibration. See
:doc:`barrier-patterns` for timed capture, GPU completion, and epoch release.
The same controls can coordinate a robotics calibration batch or an
industrial recipe change with explicit participant replies.

Rolling Replacement and Alternate Routes
========================================

Publish each running instance under a stable service GUID and a distinct
instance GUID. A new instance opens its data endpoint, then advertises READY.
An old instance changes to DRAINING, and the application completes its
accepted work. Clients resolve READY instances for new work.

.. figure:: /diagrams/guide-scenario-patterns-05.svg
   :alt: Rolling Replacement and Alternate Routes. New requests select a ready replacement instance. The draining instance finishes previously accepted work and sends replies on the configured path.
   :width: 1024px
   :figclass: lwmq-diagram

Use a separate locator connection for ``LmqLocatorWaitForChange()``. Refresh
the query or route after a change. Existing query and route handles remain
snapshots. Register reverse links and a local READY reply service when using
``LMQ_LOCATOR_ROUTE_REQUIRE_REPLY``; one-way forward and reply links can use
different paths and protocols.

A router maps each registered link GUID to a configured egress transport.
It validates the route and link generation before forwarding. LmqSwitch
can form a buffer-carrying segment on that path. Its ports mirror traffic
according to their directions; the router selects the directed next hop.
See :doc:`locator-switch-scenarios` for concrete alternate-link examples.

Keep request identifiers across retries and decide how the service detects
duplicates. Report instance state and load from application readiness and
capacity. Authenticate the resolved endpoint. Publisher policy on each node
controls which local accounts may register selected service GUIDs.

Fleet Diagnostics and Artifact Collection
=========================================

An operations service discovers diagnostic agents across hosts and isolated
VMs. Small command messages request a trace session, crash dump, or log range.
Agents send status and results on private channels. Bulk artifacts use
separate raw-buffer transfers so that a large dump has its own resource budget.

.. figure:: /diagrams/guide-scenario-patterns-06.svg
   :alt: Fleet Diagnostics and Artifact Collection. The coordinator discovers agents, sends diagnostic commands, and collects status and artifacts over separate links.
   :width: 954px
   :figclass: lwmq-diagram

Use an explicit target set for a command switch. Every writable egress
receives each input buffer. So separate the groups by topology, or
validate target IDs in the application. Include command IDs, permitted
operations, and deadlines. The agent checks authorization before it starts
a protected Windows operation. Give the service account only the access it
needs.

The transfer protocol supplies artifact IDs, chunk offsets, total size,
integrity checks, and retry or resume rules. LwMQ hashing, compression, and file
APIs can support those application operations. Keep paths within an approved
destination, bound allocations and outstanding chunks, and release raw
buffers after use. Define completion as an application result after the
collector has verified and retained the artifact.

Deployment Checklist
====================

* Configure directory peer links separately from application data channels.
  Use port 21057 for locator network examples and a distinct application port.
* Choose a namespace and key for each directory administration domain.
  Local clients can select namespaces served by their locator. Endpoint ACLs,
  publisher policies, and application authorization control access.
* Use equal buffer capacities along each switch path. Include route-envelope
  space when forwarding routed payloads, and query every transport's limits.
* Keep switch graphs connected and free of forwarding cycles. Directory meshes
  can have alternate links. See :doc:`switch-graphs`.
* Match IPC accounts, register HvSocket service GUIDs, and configure provider,
  driver, certificate, and firewall prerequisites for each selected transport.
* Exercise slow receivers, link loss, process restart, resource limits, and
  shutdown. Inspect channel statistics, host performance counters, and events.

Use :doc:`coding-assistants` to find the matching API and complete sample for
each part of an implementation. The :doc:`sdk` includes end-to-end scenario
tests for discovery, routed payloads, and mixed-protocol switch trees.

.. seealso::

   * :doc:`reliability`
     for recovery, resource limits, and shutdown behavior across the patterns.
