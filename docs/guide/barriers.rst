#########################
Message Barrier Workflows
#########################

A message barrier queues a local action at a position in a message send
queue. Post a batch, then post a signal barrier to mark its handoff to
the local transports. Post a wait barrier before a batch to hold it
until a Windows event or waitable timer is signaled. Combine both
operations to announce a phase boundary and wait for release. Post an
auto-increment barrier to count the positions that the queue reached.

.. contents:: On this page
   :local:
   :depth: 1

Why Put the Operation in the Queue?
===================================

A producer can prepare the next batch while the current batch is
sending. The barrier carries the dependency with the queued work. The
producer can return to preparing data while the channel waits for a
timer, an I/O completion event, or a coordinator.

Use a barrier to release a prepared batch on a schedule, mark a source
batch as handed to the transport, or let an external operation release
the next phase. A barrier is local to a message channel. Use application
coordination for raw-buffer exchanges. Start with
:doc:`barrier-tutorials` or choose a production pattern in
:doc:`barrier-patterns`.

Local Coordination and Remote Completion
========================================

.. figure:: /diagrams/guide-barriers-01.svg
   :alt: Local Coordination and Remote Completion. A send queue reaches a local barrier. The coordinator receives its signal, collects peer completion replies on a separate path, and releases later sends.
   :width: 936px
   :figclass: lwmq-diagram

The channel processes a barrier according to its queue's order and priority.
A wait pauses local message sending from all send queues on that channel
until the wait completes or times out. Other channels and incoming-buffer
forwarding on an n:m channel continue independently. Use application
coordination when several queues or channels must reach the same phase.

Before it executes a barrier, the channel hands the messages it has
already processed to its transports. In the barrier's queue, this covers
the earlier entries that the queue retained and the channel processed.
The barrier signal marks this local boundary. It carries no per-message
transport status. Collect application acknowledgments for remote receipt,
processing, or durable storage.

When the next phase depends on peer replies, give replies and any
additional requests an independent control path. Keep messages that require
approval out of the send queue until the coordinator receives and validates
the replies. See :doc:`barrier-patterns` for a complete phase design.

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
     - Signal an object, then wait for another object or a timeout.
     - Announce a phase boundary and wait for local release.
   * - Auto-increment
     - Add one to a 64-bit counter and continue sending. Optionally wake
       one waiter or all waiters on the address of the counter.
     - Count batches handed to the transports. Count the channels that
       reached a phase boundary.

Create these with ``LmqCreateMessageBarrier()`` and post them with
``LmqPostMessageBarrier()``. Signal barriers require an event handle, no
wait handle, and a zero wait timeout. Wait barriers require a wait handle
and no signal handle. Signal-and-wait barriers require both handles. Use
an event for the signal in new phase gates. The API also accepts semaphore
and mutex signal handles for this form, with the close behavior below.
Waitable timers let the application release sending at a chosen time.
Scheduling and delivery delay depend on the system and the network.

An auto-increment barrier takes the address of a ``UINT64`` and flags from
``LMQ_AUTOINCREMENT_FLAGS``. Create it with
``LmqCreateAutoIncrementMessageBarrier()`` and post it like the other
barriers. It adds one to the counter with a plain increment and a store
fence, or with an interlocked increment. It can then wake one waiter or all
waiters on the address of the counter. An event holds a state, so repeated
signals merge. A counter keeps one count for each executed barrier, and
several channels can add to the same counter. See
:doc:`barrier-autoincrement`.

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
  can make this simpler. Use a distinct event when each batch needs its
  own notification. An event holds a state, so several signals can merge.
* A successful post transfers the barrier to LwMQ and clears the caller's
  handle. After a failed post, the caller still owns it and must retry or
  call ``LmqDestroyUnpostedMessageBarrier()``.

Keep coordination barriers on a nondiscarding queue. A queue's discard or
tag-replacement policy also applies to its barrier entries; removing a
barrier removes that local coordination operation. The queue releases a
barrier that it replaces or discards without executing it: no signal, no
wait, and no callback.

The ``BarrierPhases`` sample runs a finite local phase gate with two send
queues and verifies that both are paused. The ``AutoIncrementBarrier`` sample
counts batches with every flag combination. See :doc:`samples` and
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

.. figure:: /diagrams/guide-barriers-02.svg
   :alt: C2 Maintenance and Configuration Changes. The host coordinator pauses the work channel while independent control channels carry diagnostics, configuration changes, and completion replies.
   :width: 518px
   :figclass: lwmq-diagram

1. Stop producers from adding work to the affected queues. Give every
   outstanding job a correlation identifier before posting the barrier.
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

.. figure:: /diagrams/guide-barriers-03.svg
   :alt: Calibration Followed by Acquisition. A coordinator sends calibration commands and waits at a local barrier. An independent result channel reports the calibration revision, and a separate pipeline carries measurements.
   :width: 1496px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-barriers-04.svg
   :alt: Simulation Steps Across Several Participants. The coordinator collects step K results from both participants before releasing the local gates for step K plus one.
   :width: 1098px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-barriers-05.svg
   :alt: Prepare Content, Then Release Presentation. The coordinator sends preparation messages, collects viewer reports, and releases presentation after the viewers are ready.
   :width: 1029px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-barriers-06.svg
   :alt: Callback-Based Follow-Up Work. At a barrier, the channel can call directly, queue an APC to a designated thread, or queue a thread pool item. The application tracks completion.
   :width: 768px
   :figclass: lwmq-diagram

These forms can notify a local state machine or schedule bookkeeping at a
queue position. Completion of queued APC or thread-pool work needs separate
coordination. Keep the callback context alive until the execution is
complete. Use a distinct completion event or another application-owned
completion record. Keep callbacks independent of work that requires the
channel to continue. Use an event signal when a coordinator already has a
thread that can do the follow-up.

.. seealso::

   * :doc:`barrier-tutorials` for runnable event, timer, and callback exercises.
   * :doc:`barrier-autoincrement` for the progress counter and its flags.
   * :doc:`barrier-patterns` for external dependencies and failure tests.
   * :doc:`messaging-lifecycle`
     for queue ownership and shutdown when work is pending.
   * :doc:`reliability`
     for designing application replies and deadlines around local coordination.
