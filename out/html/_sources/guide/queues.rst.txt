################################
Queues, Tags, and Priorities
################################

A channel can have several application **send queues**. These are inputs
to the channel: producer threads post messages to them, and the channel
sends those messages through its writable transports. The channel's one
application **receive queue** serves the opposite direction. It holds
received messages until consumer threads take them.

Use separate send queues to give different traffic classes their own
producer rules, capacity policies, tags, and priorities. This is independent
of transport selection. A current-state feed, an ordered command stream,
and background diagnostics can share a channel without sharing a queue
policy. Select a transport to reach the intended processes or machines.

.. contents:: On this page
   :local:
   :depth: 1

Why Queues and Priorities?
==========================

Different messages have different needs. A command must arrive in order. A
status value is useful only while it is current, and a newer value replaces
an older one. A diagnostic message can wait. If all of them share one line,
a burst of diagnostics delays the commands.

Send queues keep the traffic classes apart. Each queue has its own capacity,
priority, and policy for a full queue: wait, discard, or replace a pending
message about the same subject (a tag). The channel takes messages from the
queues in priority order.

**Use it when**

- Urgent and background traffic share one channel.
- A receiver is slower than the sender and only the latest state matters.
- The sender must not block when the receiver falls behind.

**Choose a policy**

- Commands: a bounded queue that makes the sender wait, so that no command
  is lost.
- Current state: a tagged queue that replaces the pending update.
- Diagnostics: a queue that discards the oldest message when it is full.

IPC Direct Queues
=================

For IPC Direct, add one ``LMQ_SENDQUEUETYPE_IPC_DIRECT`` queue per
producer thread, up to eight queues. Use normal priority and
``LMQ_QUEUECAPACITY_NA``. The receiver uses one thread. See
:doc:`../transports/ipc-direct` for configuration, ownership, and backpressure.

Several Inputs, One Channel
===========================

.. mermaid::

   flowchart LR
       C["Control thread"] --> Q1["Send queue: commands<br/>Single producer / bounded blocking"]
       W1["Worker A"] --> Q2["Send queue: current state<br/>Multiple producers / tagged"]
       W2["Worker B"] --> Q2
       D["Diagnostic producers"] --> Q3["Send queue: diagnostics<br/>Bounded / discard oldest / lower priority"]
       Q1 --> CH["Message channel"]
       Q2 --> CH
       Q3 --> CH
       CH --> T["Writable transport or transports<br/>Subject to channel cardinality"]
       T --> P["Peers"]

Create queues with ``LmqAddSendQueue()`` before ``LmqOpenChannel()``.
The message 1:1 and n:1 endpoint types accept send queues. A message n:m
forwarder also accepts queues for local broadcasts. A 1:n forwarder and
all raw channel types reject send queues. See :doc:`channel-types`.

On an n:m forwarder, send-queue tags and priorities apply to locally posted
messages. They do not classify, prioritize, or replace traffic received
and forwarded from an ingress transport. See :doc:`switch` for that flow.

Queues on one channel share its outgoing transports and their backpressure.
For traffic that must continue when another path is blocked, use separate
channels. Define the coordination rules between them in the application.

Choose the Producer Contract
============================

* **Single producer:** use ``LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED``
  when one producer thread posts to that queue. Several threads on the
  same channel can each own a separate single-producer queue.
* **Multiple producers:** use a ``MULTIPRODUCER`` type when threads share
  one queue. Use this contract for work posted by different thread-pool
  threads, even if the tasks belong to one logical component.

Concurrent producers do not establish an application order between their
calls. Add an application sequence or coordinate producers when that order
matters. Do not infer a total order across separate send queues from the
order in which application threads call the API.

The ``SendQueues`` sample demonstrates both contracts on one channel and
checks order within each producer's sequence. See :doc:`samples`.

Choose Capacity and Overflow Behavior
=====================================

The following names use the ``LMQ_SENDQUEUETYPE_`` prefix. Capacity is a
message-entry count. Account for payload bytes separately. Barriers are queue entries too.

.. list-table::
   :header-rows: 1
   :widths: 40 20 40

   * - Queue type suffix
     - Capacity
     - Behavior
   * - ``MONOPRODUCER_UNBOUNDED``
     - Zero or positive
     - One producer; zero is unbounded, positive is bounded blocking.
   * - ``MULTIPRODUCER_UNBOUNDED``
     - Zero or positive
     - Multiple producers; zero is unbounded, positive is bounded blocking.
   * - ``MULTIPRODUCER_UNBOUNDED_TAGGED``
     - Zero or positive
     - Multiple producers with tag replacement; positive capacity adds blocking.
   * - ``MULTIPRODUCER_BOUNDED_DISCARD_OLDEST``
     - Positive
     - On overflow, remove the oldest pending entry and accept the new entry.
   * - ``MULTIPRODUCER_BOUNDED_DISCARD_NEWEST``
     - Positive
     - On overflow, discard the incoming entry and keep the existing entries.
   * - ``MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_OLDEST``
     - Positive
     - Replace a matching pending tag; otherwise discard the oldest entry if full.
   * - ``MULTIPRODUCER_BOUNDED_TAGGED_DISCARD_NEWEST``
     - Positive
     - Replace a matching pending tag; otherwise discard the incoming entry if full.

Despite the first three enum names, a positive ``Capacity`` selects a
bounded blocking queue. Pass ``LMQ_QUEUECAPACITY_UNBOUNDED`` (zero) for
unbounded behavior. Do not pass a negative capacity.

For a bounded blocking queue, ``TimeoutMs`` in the posting call controls
the wait for room. Zero requests an immediate attempt. A timeout returns
``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` and leaves the message owned by the
caller. Retry it or call ``LmqDestroyUnpostedMessage()``. The message has
already been sealed by the posting attempt; do not modify its frames. When
another thread closes the channel during the wait, the post returns
``E_UNEXPECTED`` and the caller still owns the message.

An unbounded queue has no configured entry limit. It still consumes memory
and can fail when resources are exhausted. It is suitable only when the
application controls its backlog or accepts that memory exposure.

Discarding queues do not wait for capacity. Use a zero posting timeout. A
successful post consumes the message, also when a discard policy removes
it. The post does not report whether this message will reach a peer. Do
not destroy or post again a message after its handle was cleared. The queue
releases the discarded message (the oldest one, or the one posted) inside
the posting call. The release callbacks of its external frames run on the
posting thread before the post returns.

.. mermaid::

   flowchart TB
       A["Full queue: A, B<br/>Incoming: C"] --> B["Blocking<br/>Wait for room or return timeout"]
       A --> C["Discard oldest<br/>Keep B, C"]
       A --> D["Discard newest<br/>Keep A, B"]

The ``QueuePolicies`` sample holds sending at a local barrier so the
backlog is controlled. It verifies blocking timeouts and both discard
policies, including their tagged forms. It uses ``inproc://`` and needs no
elevation or network configuration.

.. _queue-tags:

Tags: Last Pending Value per Key
================================

``LmqPostMessageWithTag()`` adds a local ``LONG_PTR`` tag when posting to
a tagged queue. A nonzero tag replaces the still-pending entry with the
same tag in that **same queue**. The new entry goes to the tail. Zero means
no tag: entries posted with zero do not replace each other. The queue
releases the replaced entry inside the posting call, like a discarded entry.

The useful rule is **last pending message counts**. A tag cannot recall a
message that has left the queue, retract a delivered message, or change a
peer's state. Tags from different queues do not interact. The tag is not
transmitted; put the topic or object identifier in the message if peers
need it.

.. mermaid::

   flowchart LR
       P["Posts<br/>Topic A: revision 1<br/>Topic B: revision 1<br/>Topic A: revision 2"]
       Q["Pending tagged queue<br/>Topic B: revision 1<br/>Topic A: revision 2"]
       R["Peer<br/>Topic ID and revision are message data"]
       P -->|"Tag A replaces pending Tag A"| Q
       Q -->|"Send when serviced"| R

Replacement is appropriate for absolute current state: a price, a viewer
position, a target setpoint, or a worker's current status. It is generally
inappropriate for trades, relative movements, increments, audit records,
or commands that must each execute. Removing an intermediate update must
leave the remaining update meaningful on its own.

In the bounded **blocking** tagged variant, a post must first get room. As
a result, a full queue can time out even when a matching tag is pending. In
a bounded **discarding** tagged queue, a matching pending tag is replaced
even when the queue is full. If there is no match, the configured overflow
policy applies. Give the queue capacity for the active tags and for the
untagged entries. The queue holds entries for the tags that are pending.

Use stable, nonzero identifiers that fit ``LONG_PTR``. Do not use a truncated
hash as an identity unless the application resolves collisions. With
concurrent writers, local posting order does not necessarily match a
source's revision order. Coordinate updates or reject stale revisions
before posting where required.

``TaggedTopics`` is a runnable example. It puts the topic ID and the
revision in message frames. It replaces several pending updates for each
topic, and keeps two untagged events in the same bounded queue. Its local
barrier makes the replacement observable without a dependency on thread
timing.

Current Prices over Pub/Sub
===========================

A publisher can use an instrument's topic ID as its local queue tag. Put
the topic in frame 0 and an absolute value plus revision in later frames.
Subscribers filter frame 0 and retain the newest applicable revision.
Use MUDP or PGM for multicast distribution as described in :doc:`pub-sub`.

.. mermaid::

   flowchart LR
       S["Price sources"] --> Q["Publisher's tagged send queue<br/>Pending current value per instrument"]
       Q --> M["MUDP or PGM feed<br/>Topic frame + value + revision"]
       M --> A["Terminal A<br/>Filter topics; keep current revision"]
       M --> B["Terminal B<br/>Filter topics; keep current revision"]
       M --> C["Risk engine<br/>Filter topics; check freshness"]
       X["Application snapshot / recovery service"] -.-> A
       X -.-> C

Coalescing reduces obsolete pending updates at the publisher. Applications
that need a topic store, a snapshot for late joiners, or per-topic replay
provide them at the application level. Keep trade and order events on an
event-preserving path. Define
freshness checks and a snapshot/recovery protocol when a missed update
would leave a subscriber with stale state. PGM packet repair does not
recover an update deliberately replaced before it was transmitted.

Tags apply to send queues; each receive queue type is untagged. A subscriber
that needs one
current value per topic can maintain an application map or cache after
filtering. A send-queue tag is a local replacement key.

Queue Priorities
================

Priorities are relative to other send queues on the same channel. The
levels, from highest to lowest, use the ``LMQ_SENDQUEUEPRIORITY_`` prefix:

* ``TIME_CRITICAL``
* ``HIGHEST``
* ``ABOVE_NORMAL``
* ``NORMAL``
* ``BELOW_NORMAL``
* ``LOWEST``
* ``IDLE``

Start with ``NORMAL``. Use higher levels for traffic that should receive
more service than other queues. Reserve ``TIME_CRITICAL`` for rare,
important traffic; sustained use can delay the other queues and reduce
overall throughput. ``IDLE`` is serviced only when other work is absent
and can starve under sustained traffic.

Queue priority controls the relative service of local send queues.
An in-progress send finishes before the scheduler selects more work, and
transport backpressure applies to all queues on that channel. Consumer
scheduling and network conditions also affect when a peer acts on a message.

For example, use a bounded command queue at ``ABOVE_NORMAL``, a tagged
state queue at ``NORMAL``, and a discarding diagnostic queue at
``BELOW_NORMAL``. Confirm that the command volume and diagnostic losses
fit the application requirements. Do not put commands in a discarding
queue when each command must be preserved.

One Receive Queue, One or Several Consumers
===========================================

For a receiving 1:1 or n:1 message endpoint, select the receive queue in
``LmqOpenChannel()``. Its producer side is supplied by receiving transports;
the application selects how many consumer threads can call receive.

.. list-table::
   :header-rows: 1
   :widths: 45 55

   * - ``LMQ_RECEIVEQUEUETYPE_`` suffix
     - Application behavior
   * - ``MONOCONSUMER_UNBOUNDED``
     - One consumer; pass zero capacity.
   * - ``MULTICONSUMER_UNBOUNDED``
     - Multiple consumers share the queue; pass zero capacity.
   * - ``MULTICONSUMER_BOUNDED_DISCARD_OLDEST``
     - Positive capacity; favor more recent arrivals when full.
   * - ``MULTICONSUMER_BOUNDED_DISCARD_NEWEST``
     - Positive capacity; preserve queued arrivals when full.

A shared multiple-consumer queue assigns each message to one consumer. Processing can complete
out of order. Use application sequencing if completion order matters.
``ReceiveWorkers`` demonstrates two consumers, per-task validation, and
ordered stop markers. The work split can vary between runs. See :doc:`samples`.

Unbounded receive queues require zero capacity. Bounded receive queues use
one of the discard policies listed above.

.. mermaid::

   flowchart LR
       T1["Receiving transport A"] --> Q["One application receive queue"]
       T2["Receiving transport B<br/>n:1 endpoint"] --> Q
       Q --> W1["Consumer A"]
       Q --> W2["Consumer B<br/>Multiple-consumer policy"]

Pass ``NA`` and zero capacity when the channel has no application receive
queue. Forwarding and raw channel rules are in :doc:`channel-types`.
Dispose every received message with ``LmqDisposeReceivedMessage()``.
Do not use ``LmqDestroyUnpostedMessage()`` for a received message.
A received message stays valid after the channel is closed, opened again,
or destroyed. A worker can dispose of it at any later time, on any thread.

Budgeting Queue Memory
======================

Account for payload sizes as well as entry counts. Also account for
messages being built, message references, external frame data, transport
buffers, received messages held by application workers, and other queues.
An entry limit bounds only that queue's pending entries.

A slow or absent peer can create backlog. Decide which data to preserve,
which data can be replaced, which data can be discarded, and when to stop
producers. Size the queue for a bounded burst that the application can
process. Set a separate policy for sustained overload. Use sequence
and revision fields to distinguish intended coalescing from missing data.

A successful post clears the caller's handle and transfers ownership.
Use application acknowledgments and storage when peer confirmation or durable
records are required. A failed post retains ownership. External-frame callbacks must respect their own
data-lifetime contract even when a queue replaces or discards the message.
See :doc:`../api/messaging` for those contracts.

Combine Queues with Barriers
============================

Barriers are local queue entries. A signal-and-wait barrier can announce a
phase boundary and pause local message sending from **all send queues** on
that channel. Use it to stage simulation work, to coordinate a viewer
update, or to pause new jobs when a controller changes the configuration.

Keep barriers and must-preserve control entries on a nondiscarding queue.
Use no tag for a barrier unless replacement is deliberate. A barrier in
a discarding queue can itself be discarded. A barrier that a queue replaces
or discards is released without being executed: no signal, no wait, and no
callback. A wait timeout resumes sending.

``BarrierPhases`` demonstrates a reached event, a finite wait, and release
of two send queues. It posts the next phase only after local approval and
checks that the other queue is paused too. See :doc:`barriers` for remote
acknowledgments, independent control paths, shutdown, and callback caveats.

Patterns to Adapt
=================

.. list-table::
   :header-rows: 1
   :widths: 28 42 30

   * - Workload
     - Queue choice
     - Application responsibility
   * - Current prices or sensor state
     - Tagged queue; topic or sensor ID as tag.
     - Absolute values, revisions, freshness, and recovery.
   * - Image viewers or robot target positions
     - Tagged queue for each object's latest target.
     - Distinguish replaceable targets from required relative moves.
   * - Commands to isolated VM workers
     - Bounded blocking queue; separate tagged status and lower-priority logs.
     - Authorization, command IDs, replies, and retry rules.
   * - Simulation phases
     - Ordered work queue with local barriers.
     - Participant completion replies and simulation time management.
   * - Diagnostics under overload
     - Bounded discard-oldest queue at a lower priority.
     - Decide acceptable loss and retain critical records elsewhere.
   * - Parallel application processing
     - Multiple-consumer receive queue.
     - Resource limits and completion ordering.

These policies can be combined with framed payloads, application
authentication, compression, caches, and storage. They are explicit
application choices. See
:doc:`supporting-features`, :doc:`scenarios`, and the runnable
:doc:`samples` for examples across those API areas.
