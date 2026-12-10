##################
Graphs of Switches
##################

Several switches can form a chain or a branched bus. Each switch forwards a
received buffer to every writable port except its ingress. This rule applies
at each hop. Forwarding stays at the raw buffer level: switches copy opaque
buffers without decoding and re-encoding messages. Switches forward the
buffers unchanged.

.. mermaid::

   flowchart LR
       A["Peer A"] <--> S0["Switch 0"]
       S0 <--> S1["Switch 1"]
       S1 <--> B["Peer B"]

This valid two-switch chain carries buffers from A to B and from B to A.
Configure the inter-switch connection as a bidirectional port at both ends. One end listens
and the other connects. All transports on each switch must use the same
buffer capacity. Use matching capacities along the route and at its peers.

Operator Responsibility
=======================

**The operator is responsible for connectivity, intended reachability, and
the absence of forwarding cycles across the complete deployment.**

``LmqSwitch`` validates its local port directions, buffer limits, and
transport descriptors. Operators validate the complete graph, configure a
cycle-free forwarding topology, and check remote endpoint reachability.
Check both the deployment description and the running connections.

Excluding the ingress prevents a buffer from being sent straight back on
that same port. It does **not** prevent a buffer from returning through
another connection. The operator prevents loops between switches. An
accidental forwarding cycle can repeat
traffic, consume buffers and CPU time, and prevent normal traffic from
making progress. It can also repeat commands at an application endpoint.

Use a Connected Tree for a Duplex Bus
=====================================

Use one connected tree of switches and peers for a duplex bus. Every node
has a path to the others. Each pair of nodes has exactly one undirected
path between them. Chains and branches are valid. A branch can forward to
several VMs, each through a different Hyper-V socket connection.

.. mermaid::

   flowchart LR
       Host["Host controller / audit"] <--> S0["Switch 0"]
       S0 <-->|"bidirectional link"| S1["Switch 1"]
       S0 <-->|"bidirectional link"| S2["Switch 2"]
       S1 <-->|"Hyper-V socket"| VM1["VM 1<br/>no guest networking"]
       S1 <-->|"Hyper-V socket"| VM2["VM 2<br/>no guest networking"]
       S2 <-->|"Hyper-V socket"| VM3["VM 3<br/>no guest networking"]
       class S0,S1,S2 switch
       class Host,VM1,VM2,VM3 peer
       classDef switch fill:#dbeafe,stroke:#2563eb,stroke-width:2px,color:#172554
       classDef peer fill:#dcfce7,stroke:#15803d,stroke-width:2px,color:#14532d
       classDef bad fill:#fee2e2,stroke:#b91c1c,stroke-width:2px,color:#7f1d1d

This valid three-switch tree can host all three switches on the Hyper-V
host. Inter-switch links can use IPC, named pipes, or TCP. The host
controller can broadcast; its receive direction also collects VM-to-VM
traffic for audit. A receive-only host attachment can collect traffic
without injecting it.

In a duplex tree, each destination has one route for a forwarded buffer.
Account for transport loss, reconnection, and application retries when
designing delivery and duplicate handling. Endpoints must not retransmit
received traffic back into the tree as new traffic unless the application
intends that behavior. Hyper-V socket connections run over VMBus.

Do not connect two ports of the same switch to each other. Do not add a
second duplex connection between the same two switches. Do not close a
chain into a ring. Parallel links form a cycle even when the diagram has
only two switch nodes. An extra return route through an application, relay,
multicast group, or another switch can create the same problem.

The graph here describes logical transport connections. Two switches can run on one host; one transport connection can use
several physical network devices. Give each switch, port, and logical
connection a distinct name in the deployment description.

Invalid Graph Examples
======================

**A ring of three duplex switches can circulate buffers indefinitely.** A buffer can
leave Switch 0 through Switch 1, go through Switch 2, and come back to a
different port of Switch 0. That port is a new ingress, so forwarding
continues.

.. mermaid::

   flowchart LR
       A["Peer A"] <--> S0["Switch 0"]
       S0 <-->|"cycle"| S1["Switch 1"]
       S1 <-->|"cycle"| S2["Switch 2"]
       S2 <-->|"cycle: returns by another port"| S0
       S2 <--> B["Peer B"]
       class S0,S1,S2 bad
       class A,B peer
       linkStyle 1,2,3 stroke:#b91c1c,stroke-width:3px
       classDef switch fill:#dbeafe,stroke:#2563eb,stroke-width:2px,color:#172554
       classDef peer fill:#dcfce7,stroke:#15803d,stroke-width:2px,color:#14532d
       classDef bad fill:#fee2e2,stroke:#b91c1c,stroke-width:2px,color:#7f1d1d

**Two parallel duplex links also form a cycle.** A buffer that enters
Switch 1 on connection 1 can leave through connection 2. Switch 0 can send
it through connection 1 again. The ingress rule applies to a port, not to
the identity of the remote switch. Two nodes are enough to create this loop.

.. mermaid::

   flowchart LR
       A["Peer A"] <--> S0["Switch 0"]
       S0 <-->|"connection 1: ports a to a"| S1["Switch 1"]
       S0 <-->|"connection 2: ports b to b"| S1
       S1 <--> B["Peer B"]
       class S0,S1 bad
       class A,B peer
       linkStyle 1,2 stroke:#b91c1c,stroke-width:3px
       classDef switch fill:#dbeafe,stroke:#2563eb,stroke-width:2px,color:#172554
       classDef peer fill:#dcfce7,stroke:#15803d,stroke-width:2px,color:#14532d
       classDef bad fill:#fee2e2,stroke:#b91c1c,stroke-width:2px,color:#7f1d1d

**A disconnected graph has no cycle, and it fails connectivity.** Both
switches can have correct local port configurations, and the command sender
has no route to VM 2. A successful local check does not find this split.

.. mermaid::

   flowchart LR
       A["Command sender"] --> S0["Switch 0"]
       S0 --> B["VM 1"]
       C["Separate sender"] --> S1["Switch 1"]
       S1 --> D["VM 2: unreachable from command sender"]
       class S0,S1 switch
       class A,B,C peer
       class D bad
       classDef switch fill:#dbeafe,stroke:#2563eb,stroke-width:2px,color:#172554
       classDef peer fill:#dcfce7,stroke:#15803d,stroke-width:2px,color:#14532d
       classDef bad fill:#fee2e2,stroke:#b91c1c,stroke-width:2px,color:#7f1d1d

Connectivity and Forwarding Cycles
==================================

Check connectivity and forwarding cycles in the logical graph. For a duplex
bus, use a connected tree. A listener port adds an edge for each peer that
it admits, while the switch runs. A peer that is another switch, or that
relays traffic, can close a ring or add a parallel link without any change
to the configuration. Limit the admit list of each listener port to the
peers that belong to the intended graph. A ring contains a forwarding cycle even when its
diagram has no crossing lines.

Directions and Reachability
===========================

A connected graph can still block intended traffic. An ``-out`` port cannot
receive a reply; an ``-in`` port cannot send one. For host-to-VM commands,
check that the host can reach every intended VM. That topology carries
commands in one direction. For a duplex bus, check reachability in both
directions.

.. mermaid::

   flowchart LR
       Host["Host command sender"] --> S0["Switch 0"]
       S0 -->|"send only"| S1["Switch 1"]
       S1 -->|"send only"| S2["Switch 2"]
       S1 -->|"Hyper-V socket"| VM1["VM 1<br/>receive only"]
       S2 -->|"Hyper-V socket"| VM2["VM 2<br/>receive only"]
       S2 -->|"Hyper-V socket"| VM3["VM 3<br/>receive only"]
       class S0,S1,S2 switch
       class Host,VM1,VM2,VM3 peer
       classDef switch fill:#dbeafe,stroke:#2563eb,stroke-width:2px,color:#172554
       classDef peer fill:#dcfce7,stroke:#15803d,stroke-width:2px,color:#14532d
       classDef bad fill:#fee2e2,stroke:#b91c1c,stroke-width:2px,color:#7f1d1d

This valid three-switch command tree carries commands in one direction. Each
switch listens
on its receive-only ingress and connects through its send-only egress ports.
All VMs receive commands; none sends a reply through this channel. The leaves
connect over Hyper-V sockets.

The tree rule is a conservative default. A more complex directed layout can
be safe even when its underlying graph contains a cycle, provided the port
directions prevent all forwarding cycles. Validate that property explicitly
before using such a layout; a later direction change can introduce a loop.

A topology review must account for port directions and ingress exclusion.
Local validation cannot check the complete deployment. Review every route
that traffic can take before enabling a directed layout.

Check multicast as well: one send port can reach several receive ports.
Represent each possible delivery in the graph. A sender and receiver on the
same multicast group can provide an unintended return path. The channel
does not know that two different transports belong to the same group.

Deployment Checklist
====================

Before starting the deployment:

* List every switch, peer, port direction, connection role, and actual
  connection. Include parallel connections and application relays.
* Check that the underlying graph is connected and that every intended
  source can reach its required destinations.
* Use a tree for a duplex bus, or check explicitly that forwarding paths
  have no cycle. Reject self-links and unintended parallel links.
* Check buffer capacities, transport limits, endpoint permissions, and the
  payload format expected by each application.
* Test live end-to-end delivery in each required direction.

Apply the same checks after a configuration change or a failover. Old and
new graphs that are safe one by one can form a cycle when both sets of
connections are active. Remove the old links before you add the
replacement links, or stop the affected forwarding during the change. Do
not keep an active backup duplex link outside the validated graph.

See :doc:`switch` for channel behavior, :doc:`lmqswitch` for commands, and
:doc:`permissions` for endpoint and setup rights.
