#########################
Message Barrier Workflows
#########################

Message barriers put local coordination operations in a message send queue.
At a point in that queue, an application can signal a coordinator, pause
channel sending on an event or a timer, and release another phase of work.
Barriers can connect application events to command and control (C2),
industrial sequences, simulation steps, and presentation updates.

A barrier controls local message sending. Use it on a message channel with
a local send queue. Peers receive the application messages before and after
the barrier. Coordinate raw-buffer exchanges in the application.

.. contents:: On this page
   :local:
   :depth: 1

Why Barriers?
=============

Some workflows have phases. The next phase must start only when the earlier
messages have gone out, or when a partner confirms completion. A barrier is
a marker in a send queue. When the channel reaches it, the channel signals
your program, waits for a release or a timer, and then continues. The
barrier keeps the order of the phases without extra threads in your code.

**Use it when**

- A step of a command sequence must complete before the next step starts.
- A simulation or presentation advances in lock step.
- The application waits for a reply from a peer before it sends the next
  batch.

**Limits**

- A barrier controls local sending only. A peer confirms its completion with
  an application message.
- A barrier needs a message channel with a local send queue.

Local Coordination and Remote Completion
========================================

.. mermaid::

   flowchart LR
       A["Earlier messages<br/>One local send queue"] --> B["Signal-and-wait barrier"]
       B --> C["Later messages<br/>Same queue"]
       B -.->|"Signal: local position reached"| O["Application coordinator"]
       O -.->|"Release event"| B
       R["Peer completion replies<br/>Independent receive path"] --> O

The channel processes a barrier according to its queue's order and priority.
A wait pauses local message sending from all send queues on that channel
until the wait completes or times out. Other channels and incoming-buffer
forwarding on an n:m channel continue independently. Use application
coordination when several queues or channels must reach the same phase.

Reaching a signal barrier means the channel has processed earlier entries
from that queue. It confirms the local queue state. Use application
acknowledgments to confirm delivery to every destination, remote processing,
or durable storage. The channel hands the messages that
it processed before the barrier, including the earlier entries of that
queue, to its transports before the barrier executes.

Use application replies when the next action depends on remote completion.
Before a wait that depends on those replies, finish the required outgoing
transfer with ``LmqFlushChannel()`` and check its result. Perform that
operation before posting the wait barrier. A flush confirms local sending. Use
an application acknowledgment to confirm remote receipt or processing. Collect
replies through an independent control path
that does not depend on further sends from the paused channel.

Choose a Barrier Operation
==========================

.. list-table::
   :header-rows: 1
   :widths: 22 39 39

   * - Operation
     - Local action
     - Application use
   * - Signal
     - Set an event and continue sending.
     - Notify a coordinator that a queue position was reached.
   * - Wait
     - Wait for an object or a timeout, then continue sending.
     - Gate a sending phase on an event or waitable timer.
   * - Signal and wait
     - Set an event, then wait for another object or a timeout.
     - Announce a phase boundary and wait for local release.

Create these with ``LmqCreateMessageBarrier()`` and post them with
``LmqPostMessageBarrier()``. Signal barriers require an event handle, no
wait handle, and a zero wait timeout. Wait barriers require a wait handle
and no signal handle. Signal-and-wait barriers require both handles.
Waitable timers let the application release sending at a chosen time.
Scheduling and delivery delay depend on the system and the network.

Keep these rules in the application design:

* A wait timeout resumes processing. It does not cancel later messages or
  report a failed prerequisite to the posting call. If approval is mandatory,
  keep dependent commands out of the queue until the application approves
  them. Do not use a timeout as a safety or authorization interlock.
* An operation that fails after the barrier was posted is logged, and the
  channel continues. A successful post confirms that the queue accepted the
  barrier. The barrier operation can still fail later.
* Use finite waits and supply a release path during shutdown.
  ``LmqCloseChannel()`` ends the wait of a wait barrier, and of a
  signal-and-wait barrier whose signal handle is an event. A
  signal-and-wait barrier whose signal handle is a semaphore or a mutex
  keeps its wait. That wait ends when the wait handle is signaled or the
  wait times out, and the close returns after it. The channel releases the
  barriers that it did not execute before the close, without executing
  them. Do not depend on a send from that paused channel to release its own
  wait.
* Keep signal and wait handles valid until the barrier can no longer use
  them. The application owns these handles. Reset and reuse events only
  after coordinating with the previous operation; separate events per phase
  can make this simpler.
* A successful post transfers the barrier to LwMQ and clears the caller's
  handle. After a failed post, the caller still owns it and must retry or
  call ``LmqDestroyUnpostedMessageBarrier()``.

Keep coordination barriers on a nondiscarding queue. A queue's discard or
tag-replacement policy also applies to its barrier entries; removing a
barrier removes that local coordination operation. The queue releases a
barrier that it replaces or discards without executing it: no signal, no
wait, and no callback.

The ``BarrierPhases`` sample runs a finite local phase gate with two send
queues and verifies that both are paused. See :doc:`samples` and
:doc:`queues` for the related queue-policy examples.

See :doc:`../api/messaging` for signatures, tagged posting, and callback forms.

.. _barrier-c2-maintenance:

C2 Maintenance and Configuration Changes
========================================

A host controller can coordinate a maintenance phase for services or
isolated VM workers. It stops new job assignments, requests diagnostics,
installs the configuration, and authorizes the return to service. Use
separate work and control channels, so that a paused work stream does not
block diagnostic requests or completion replies.

.. mermaid::

   flowchart TB
       Q["Work channel<br/>Current jobs, then signal-and-wait barrier"]
       C["Host coordinator<br/>Stop producers and collect completion replies"]
       W["Windows service or isolated VM workers"]
       D["Independent control channels<br/>Diagnostics, configuration, completion replies"]
       Q -->|"Work messages; barrier stays local"| W
       Q -.->|"Local phase reached"| C
       C <-->|"Application commands and replies"| D
       D <--> W
       C -.->|"Approve new jobs, then release work channel"| Q

1. Stop producers from adding work to the affected queues. Finish the
   outgoing batch before posting a barrier if remote completion is needed.
2. Use a signal-and-wait barrier to notify the local coordinator and pause
   further work-channel sending. Keep dependent jobs out of the queue.
3. Collect worker completion replies, perform the maintenance protocol, and
   verify the configuration revision through the independent control path.
4. After approval, post the next work phase and release the gate. If the wait
   already timed out, these commands are still posted only after approval.

For several work channels, use one reached event and one release event per
channel. The controller decides which participants must report completion
and how to handle an absent participant. Use an application reply to confirm
that a remote worker has completed its task.
See :ref:`scenario-command-distribution` and :ref:`scenario-node-management`.

.. _barrier-industrial-phases:

Calibration Followed by Acquisition
===================================

An industrial application can separate device configuration, calibration,
acquisition, analysis, and presentation. A barrier connects local queue
progress to the coordinator. Telemetry continues on its own path.

.. mermaid::

   flowchart LR
       C["Sequence coordinator"] --> Q["Command channel<br/>Configure, then local barrier"]
       Q --> D["Device service<br/>Calibration and acquisition"]
       D -->|"Status, calibration result, revision"| R["Independent result channel"]
       R --> C
       D -->|"Measurement data"| P["IPC or RDMA pipeline<br/>Analysis and display"]
       C -.->|"Validate result; post capture commands; release"| Q

The device service reports calibration success and the active configuration
revision. The coordinator checks these results before it posts acquisition
commands. A gate can hold channel sending during the local phase change;
it coordinates sending only. The physical device and its control logic act
independently.

Keep bulk measurements and status on paths that remain usable during the
gate. Correlate commands and results with a run identifier and revision.
On timeout or failure, the application decides whether to retry, reconfigure,
or stop the sequence. Device interlocks and operational safety controls
remain separate from message scheduling. See :ref:`scenario-local-pipeline`
and :ref:`scenario-robotics`.

.. _barrier-simulation-steps:

Simulation Steps Across Several Participants
============================================

A simulation coordinator can use a barrier on each participant's outgoing
work channel. Each participant reports the completion of step K through an
independent result path. The coordinator checks the required reports before
it posts step K+1 and releases the relevant gates.

.. mermaid::

   flowchart LR
       C["Step coordinator<br/>Collect step K reports; approve K+1"]
       C --> A["Work channel A<br/>Local phase gate"]
       C --> B["Work channel B<br/>Local phase gate"]
       A --> P["Simulation participant A"]
       B --> Q["Simulation participant B"]
       P -->|"Step K result"| R["Independent result paths"]
       Q -->|"Step K result"| R
       R --> C

This supports application-defined lockstep simulation, distributed test
phases, and wargaming turns. The application defines the participant set,
step identifiers, completion conditions, and recovery for a missing report.
Each participant rejects stale or duplicate commands according to that
protocol.

When the model needs a common execution time, synchronize the clocks and
include an explicit target time in the messages. Use barriers to coordinate
local message release. See
:ref:`scenario-test-bench`.

.. _barrier-coordinated-viewers:

Prepare Content, Then Release Presentation
==========================================

For a display wall or several image viewers, separate content preparation
from presentation. Send each viewer the content identifier and view state.
Collect application replies that confirm the required revision is loaded.
Only then post the presentation commands.

.. mermaid::

   sequenceDiagram
       participant C as Presentation coordinator
       participant Q as Local message channel
       participant V as Viewer applications
       C->>Q: Prepare content and view revision
       Q->>V: Preparation messages
       V->>C: Loaded revision replies on independent path
       C->>Q: Post timer wait barrier, then approved presentation commands
       Note over Q: Wait for local timer or timeout
       Q->>V: Presentation commands with target time

A waitable-timer barrier can defer local transmission. Set its wait timeout
to match the application's policy for late release; expiration also resumes
sending. Use a separate channel for traffic that must continue during the
wait. Display refresh synchronization still requires suitable application,
clock, and display support. Use a barrier together with a shared clock to
synchronize pixels.
See :ref:`scenario-image-viewers`.

Callback-Based Follow-Up Work
=============================

Callback barriers offer three execution contexts. A direct callback runs
on the channel's sending thread and blocks sending until it returns. Keep
it short and do not wait for work that needs that channel. An APC is queued
to a designated thread and follows that thread's APC delivery requirements.
A user-work-item barrier queues work to the process thread pool; sending can
continue before that work finishes, and multiple work items can overlap.

.. mermaid::

   flowchart LR
       Q["Channel reaches barrier"] --> D["Direct callback on sending thread"]
       Q --> A["APC queued to designated thread"]
       Q --> P["Work item queued to thread pool"]
       A -.-> C["Application tracks completion"]
       P -.-> C

These forms can notify a local state machine or schedule bookkeeping at a
queue position. Completion of queued APC or thread-pool work needs separate
coordination. Keep the callback context alive until the execution is
complete. A successful post is not sufficient. For a coordinator that needs
no callback, use an event signal, and let an application thread do the
follow-up.
