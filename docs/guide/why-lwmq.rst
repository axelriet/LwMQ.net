#########
Why LwMQ?
#########

New to messaging? :doc:`concepts` explains the terms in plain language.

LwMQ combines direct messaging with in-memory caching, persistent key-value
storage, compression, hashing, and file utilities. Applications use these
components through C APIs in Windows DLLs.

Messaging
=========

Applications select transports for communication within a process, between
processes, between virtual machines and their host, or across a network.
The available transports have different requirements and behavior. See
:doc:`../transports/index` before choosing a transport.

Channels provide message or raw-buffer access. A message channel can accept
several send queues with different producer contracts, capacities, and
priorities. Tagged queues can replace a pending current-state update for a
topic or object; bounded blocking and discard policies let applications
choose how to handle backlog. Raw channels let an application use its own
payload format. See :doc:`queues` for policy selection and runnable samples.

These are application building blocks, independent of the communication
path. Combine ordered commands, replaceable state, and background data as
the workload requires. :doc:`barriers` put waits and signals in the send
queue with the messages they coordinate. Prepare a batch before its release
time, signal a coordinator at local transport handoff, or pace a work channel
with a device event. See :doc:`barrier-tutorials` for runnable examples and
:doc:`barrier-patterns` for applications that depend on peer completion.

The API provides a common way to configure transports. Supported options,
buffer limits, permissions, ordering, and loss behavior remain
transport-dependent. Check these when changing a deployment.

Service Discovery and Buffer Forwarding
=======================================

LmqLocator keeps a replicated directory of service instances. Applications
query a local locator by service GUID, inspect the available endpoints, and
resolve directed paths when a service spans several connection boundaries.
Client-owned registrations follow their connection lifetimes. Peer heartbeats
and owner leases control the eligibility of remote records.

LmqSwitch connects transport endpoints and copies each received buffer to
the other send-enabled ports. A deployment can combine IPC, HvSocket, RDMA,
and network links, or use the same protocol on every link. Forwarding
preserves opaque payload bytes, which keeps message decoding at application
endpoints. A 1:n channel distributes a feed to a small set of destinations;
an n:m channel forms a shared bus among cooperating participants.

Together these capabilities support discoverable worker services, host-to-VM
command paths, observed VM buses, multi-host acquisition systems, and routed
services inside nested environments. See :doc:`distributed-systems` for
architectures and deployment choices, :doc:`locator` for discovery, and
:doc:`switch` for forwarding behavior. :doc:`scenario-patterns` develops worker
fleets, RDMA pipelines, current-state feeds, coordinated phases, rolling
replacement, and fleet diagnostics.

External Protocol Integration
=============================

Use LmqGateway when an application must exchange data with a system that
uses an external protocol. Each route uses a signed adapter. For example, a
Windows application can send measurements on a local TCP channel and publish
them to a configured MQTT topic through the MQTT adapter. See :doc:`lmqgateway`
for the command options and publication tutorial.

Caching and Storage
===================

The cache APIs provide expiration, replacement policies, read-through
callbacks, compression, and encryption options. The persistent key-value
store provides local storage that threads in one process can share.
See :doc:`caching` and :doc:`storage` for their limits and usage.

Origins and Scenarios
=====================

The original idea came from a need around 2008: control image viewers on
separate computers and keep their displayed state in sync. A later need, in
2023, was a C2 bus for a locally distributed system. That bus manages nodes
and VM lifecycles, requests crash dumps, and collects TraceLogging data.

These needs inform the choice of local, network, and Hyper-V transports.
See :doc:`scenarios` for deployment diagrams covering isolated workers,
image viewers, node management, multicast distribution, local services,
data pipelines, and independently implemented clients.

Application Responsibilities
============================

Define application acknowledgments, recovery, access policy, and persistence
according to the workload's requirements.

Evaluate the intended workload with Release builds,
including normal traffic, bursts, slow consumers, and connection loss.

See :doc:`getting-started` for setup and :doc:`samples` for examples.
