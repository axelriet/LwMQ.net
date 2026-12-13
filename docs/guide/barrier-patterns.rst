Coordinate Messaging with External Work
=======================================

Use a barrier when a local send queue must coordinate with a clock, a device,
or another part of the application. Define the condition for release and the
evidence for completion before choosing the barrier.

.. contents:: On this page
   :local:

Choose the Completion Point
---------------------------

.. list-table::
   :header-rows: 1
   :widths: 33 33 34

   * - Required condition
     - Queue operation
     - Evidence to record
   * - The release time has arrived
     - Wait on a synchronization timer before a batch.
     - Batch ID and scheduled time. Check receipt separately.
   * - A local batch reached the transports
     - Signal an event after the batch.
     - Batch ID and reached event. Keep transport errors separate.
   * - A dependency finished on another subsystem
     - Wait on its event before messages that can tolerate timeout.
     - Dependency ID and completion result from the subsystem.
   * - The channel reached a phase boundary and needs a release
     - Signal and wait on separate reached and release events.
     - Phase ID, reached event, and coordinator decision.
   * - A count of local batches or channels that reached a position
     - Add one to a shared counter with an auto-increment barrier.
     - Counter value and the target. Keep transport errors separate.
   * - A peer applied or stored a batch
     - Use a peer reply on an independent control path.
     - Peer identity, batch ID, and result.

Each wait pauses the whole channel's send path. Use separate channels
for work that must continue. Put a batch and its barrier on the same
nondiscarding queue. If several producers share that queue, coordinate
their posts or use a dedicated producer so the boundary stays with its
batch. Reserve capacity for records you post while a channel waits.
A blocking post on a full queue can hold the thread that must release
the barrier. Use a nonblocking post with a recovery path, or release the
channel before posting when the workflow permits it.

.. _barrier-gpu-fence:

Connect GPU Completion to a Message Queue
-----------------------------------------

A rendering worker can use its GPU copy queue to pace publication of
frame status. Give frame status its own send channel so a slow GPU does
not delay health reports. Use a fence value to identify each copy batch.

.. figure:: /diagrams/barrier-gpu.svg
   :alt: A GPU queue signals a fence after a copy. Direct3D sets a Windows event for that fence value. The event releases the LwMQ wait before a frame status message can send.
   :width: 760px
   :figclass: lwmq-diagram

1. Submit a GPU copy and queue a signal for fence value N after the copy.
2. Register a Windows event for N with
   ``ID3D12Fence::SetEventOnCompletion``. Check the registration result.
3. On the frame-status channel, put a wait barrier on that event before
   a status message for N. Use a neutral status such as ``CheckFrame(N)``
   when the receiver can query readiness. A barrier timeout also releases
   this message.
4. Keep descriptors that grant access to frame data in application
   storage until the worker confirms the fence and device status. Then
   post ``FrameReady`` with the slot and generation ID.
5. If a peer reads shared storage, wait for its application reply before
   reusing the slot. Record the slot and generation in the reply. If you
   need a local transport milestone, add a signal barrier after
   ``FrameReady`` and record that milestone separately.

Keep each event alive until both the GPU registration and the LwMQ wait
can no longer use it. Use a fresh event for each outstanding fence value,
or recycle events after both users release them. Handle device loss through
the device's error path and stop publishing ready descriptors for the
failed generation.

Run :ref:`barrier-gpu-lab` to verify a GPU copy, an independent health
channel, and a barrier timeout while the GPU is still pending. Exercise
device failure with the adapter and driver you deploy.

See Microsoft's `Direct3D 12 queue synchronization
<https://learn.microsoft.com/en-us/windows/win32/direct3d12/user-mode-heap-synchronization>`_
and `fence completion event
<https://learn.microsoft.com/en-us/windows/win32/api/d3d12/nf-d3d12-id3d12fence-seteventoncompletion>`_.

.. _barrier-io-completion:

Overlap a File Write with Other Sends
-------------------------------------

A recording service can write a segment with overlapped I/O while it sends
progress on another channel. Use a signal-and-wait barrier with a reached
event and a release event on the recording channel. The reached event tells
the coordinator that the channel reached the end of the current send phase.

The I/O completion event wakes the I/O worker. The worker checks
``GetOverlappedResult`` and verifies the byte count. On success, the worker
posts the segment's completion record and sets the release event. For a
durability requirement, complete the storage operation that your application
uses to commit the bytes before posting that record. Leave the completion
record out of the queue on write failure or a short write.

Use one I/O event per outstanding operation. Keep the operation, its event,
and its buffer valid through completion. Keep the barrier's events valid
through channel close. A wait timeout can resume the channel while the write
is still pending. The worker owns the write deadline and error handling.

Run :ref:`barrier-file-io-lab` to verify progress while the recording
channel waits and check what the receiver observes after a failed write.

.. _barrier-capture-windows:

Release Capture Data in Time Windows
------------------------------------

An acquisition service can prepare a batch during a capture window and
release it for transfer when the next window opens. Put a wait barrier
before each batch. Use a separate channel for alarms and status reports.
Assign each batch a capture time, source ID, and sequence number.

For regular transfer windows, use a synchronization timer and post one
barrier for each prepared batch. For a schedule that changes during a run,
use a one-shot timer for the next window. Cap the prepared backlog and
decide whether to send late samples or discard them in application code.
A quiet period or a missed tick can leave the timer signaled when the
next batch arrives. Use a fresh one-shot timer when a batch must wait
for a new deadline.

Start with :ref:`barrier-timer-lab`. Add an independent status stream, then
hold the data gate across a status update. Verify that the status arrives
while the data stays queued. For receivers that coordinate several sources,
carry the target timestamp and check their clock and late-data policy.

.. _barrier-batch-handoff:

Overlap Capture, Send, and Local Bookkeeping
--------------------------------------------

An image tile service can encode batch N+1 while its channel sends batch N.
Post a signal barrier after each retained batch. Associate the event with
the batch ID and let a coordinator advance the local handoff record. Use
a direct callback only for short work that must run at this queue position.
Dispatch bookkeeping to an application worker, APC, or work item when
sending can continue independently.

Tie buffer and slot reuse to the affected resource's ownership rules.
Use a peer reply to recycle a remotely shared slot. For data embedded in
messages, follow the message and frame ownership contract. Keep one
completion record per batch so repeated signals cannot hide milestones.

Run :ref:`barrier-handoff-lab`. Extend the test with a receiver that accepts
a batch and delays application processing. Check that the sender can record
local handoff while the remote completion record is still pending.

.. _barrier-checkpoint:

Close a Distributed Processing Epoch
------------------------------------

A coordinator can use a barrier on each output channel to mark the end
of epoch K. Each worker finishes its assigned records, persists its state
if required, and sends a reply on a separate control channel. The
coordinator accumulates replies by worker and epoch.

1. Post the last records for K and a signal-and-wait barrier on each
   affected channel. Keep K+1 in application storage.
2. Wait for each reached event. Collect and validate the worker replies.
   Require the participant set and persistence policy that the workflow
   needs.
3. Commit the coordinator's record of K if recovery needs it. Post K+1
   only after the required replies arrive. Signal the release events.
4. If a worker misses the deadline, recover or retry that epoch by ID.
   Use the persisted progress records and deduplicate retried records.
   Release or close the local gates during recovery.

Run :ref:`barrier-checkpoint-lab` to exercise duplicate, stale, and
missing replies with two worker processes. The lab validates the next
epoch at each receiver after release.

When the coordinator needs only the number of output channels that reached
the end of epoch K, give each channel an auto-increment barrier on one
interlocked counter instead of one reached event for each channel. The
coordinator waits on the address of the counter for the value K times the
channel count. The counter marks the local boundary. The worker replies stay
the evidence of completion. See :doc:`barrier-autoincrement`.

.. seealso::

   * :doc:`barrier-tutorials` for timer, event, and callback exercises.
   * :doc:`barriers` for queue, timeout, and shutdown semantics.
   * :doc:`barrier-autoincrement` for the progress counter.
   * :doc:`reliability` for acknowledgments, retry, and duplicate handling.
   * :doc:`distributed-systems` for control paths and failure recovery.
