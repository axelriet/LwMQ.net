##################
Graphs of Switches
##################

Several switches can form a chain or a branched bus. Each switch forwards a
received buffer to every writable port except its ingress. This rule applies
at each hop. Forwarding stays at the raw buffer level: switches copy opaque
buffers without decoding and re-encoding messages. Switches forward the
buffers unchanged.

.. figure:: /diagrams/guide-switch-graphs-01.svg
   :alt: Graphs of Switches. Two switches connect peers A and B in a chain.
   :width: 592px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-switch-graphs-02.svg
   :alt: Use a Connected Tree for a Duplex Bus. A connected tree of duplex switches connects the host controller and its VM peers without a cycle.
   :width: 1040px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-switch-graphs-03.svg
   :alt: A switch ring forms a forwarding loop. A ring of three switches lets the buffer return to the first switch through a different ingress port.
   :width: 900px
   :figclass: lwmq-diagram

**Two parallel duplex links also form a cycle.** A buffer that enters
Switch 1 on connection 1 can leave through connection 2. Switch 0 can send
it through connection 1 again. The ingress rule applies to a port, not to
the identity of the remote switch. Two nodes are enough to create this loop.

.. figure:: /diagrams/guide-switch-graphs-04.svg
   :alt: Parallel links form a forwarding loop. Two duplex links between the same switches create a loop that a buffer can follow through different ports.
   :width: 779px
   :figclass: lwmq-diagram

**A disconnected graph has no cycle, and it fails connectivity.** Both
switches can have correct local port configurations, and the command sender
has no route to VM 2. A successful local check does not find this split.

.. figure:: /diagrams/guide-switch-graphs-05.svg
   :alt: Disconnected switches leave part of the graph unreachable. Two disconnected switches form separate paths. The command sender on switch 0 cannot reach the VM on switch 1.
   :width: 640px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-switch-graphs-06.svg
   :alt: Directions and Reachability. A send-only command path passes through a tree to receive-only VM ports.
   :width: 1230px
   :figclass: lwmq-diagram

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

.. seealso::

   * :doc:`locator-switch-scenarios`
     for directory and data paths across VM, container, and host boundaries.
