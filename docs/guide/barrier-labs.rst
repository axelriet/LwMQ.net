Run Advanced Barrier Labs
=========================

Use these labs to connect an LwMQ send queue to a GPU, a file operation,
and a checkpoint across worker processes. Each lab checks what the
receiver can observe and exercises a timeout or error path.

Prerequisites
-------------

Use Windows x64 with the matching LwMQ runtime and the Python environment
from :doc:`getting-started`. Run from the SDK repository root as a standard
desktop user. The GPU lab requires a Direct3D 12 adapter that supports
feature level 11.0. The checkpoint lab runs the coordinator and both
workers under the same Windows account. It uses unique IPC names and
needs no network port or firewall change.

If you run from staged runtime DLLs, set ``LWMQ_DLL_DIR`` to the directory
that contains the matching set. The Python projection loads the LwMQ
libraries from that directory.

.. _barrier-gpu-lab:

Release a Send Queue from a GPU Fence
-------------------------------------

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\Python\barrier_gpu.py

The lab submits a real Direct3D 12 copy from an upload buffer to a
readback buffer. A test fence holds the GPU copy queue at its start.
The GPU queue signals a second fence after the copy. Direct3D sets a
Windows event for that fence value. An LwMQ wait barrier on the frame
channel uses this event.

1. The viewer receives ``fence:42:queued``. The health channel delivers
   ``renderer:active`` while the frame channel waits.
2. The application opens the GPU start gate. The completion event releases
   the frame channel. The viewer receives ``check-frame:42``.
3. The application checks device status, the fence value, and the exact
   readback bytes before posting ``frame-ready:42``. The viewer sends
   ``slot-released:42`` on a separate path.
4. The lab repeats with a 750 ms barrier timeout and keeps the GPU queue
   held. The viewer receives ``check-frame:42`` while the GPU fence is still
   pending. The application opens the GPU gate, verifies the copy, and
   publishes the ready record.

.. code-block:: text

   PASS GPU readback, frame notification, and peer slot release verified.
   PASS timeout released status while the GPU fence was still pending.
   PASS GPU readback, frame notification, and peer slot release verified.

The lab models a shared slot with a message exchange. The GPU readback
stays in the test process. Observe how the neutral status can arrive
before the GPU copy completes. Keep access to the frame behind the
application's readiness check. See :ref:`barrier-gpu-fence`.

.. _barrier-file-io-lab:

Publish a Verified File Write
-----------------------------

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\Python\barrier_file_io.py

The recording channel sends a segment identifier and reaches a
signal-and-wait barrier. The lab calls ``WriteFile`` on a file opened with
``FILE_FLAG_OVERLAPPED``. A separate status channel delivers
``recorder:active`` while the recording channel waits.

1. The lab accepts immediate completion or ``ERROR_IO_PENDING``. Windows
   can complete a cached write during the call.
2. The lab checks the result and byte count with ``GetOverlappedResultEx``
   and flushes the file. It posts the completion record behind the barrier.
3. The receiver checks that the completion record stays queued until the
   lab signals release. The lab verifies the file bytes after close.
4. The lab repeats with a read-only handle. The write returns
   ``ERROR_ACCESS_DENIED``. The status channel carries the error. The
   recording channel resumes without a completion record. The file stays
   empty.

.. code-block:: text

   PASS progress continued and the completion record followed a verified write.
   PASS access denied reached the control path without a completion record.

The lab uses one temporary file and removes it on exit. The I/O event
tracks the write. The release event represents the application's decision
after it checks the result. See :ref:`barrier-io-completion`.

.. _barrier-checkpoint-lab:

Commit an Epoch Across Two Worker Processes
-------------------------------------------

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\Python\barrier_checkpoint.py

Each worker has a work channel and a separate control channel. The
coordinator sends epoch 1, posts a signal-and-wait barrier on each work
channel, and waits for a reached event from each.

1. Worker A records epoch 1 and sends two copies of its reply. The
   coordinator records one reply for A.
2. Worker B records epoch 1 and sends a stale reply for epoch 0. The
   coordinator rejects it. A control probe reaches B while epoch 1 stays
   open. The coordinator sees that the valid reply is missing and keeps
   epoch 2 in application storage.
3. Worker B receives a request for its current reply. The coordinator
   validates both workers' records and writes the checkpoint for epoch 1.
4. The coordinator posts epoch 2 behind each barrier. The workers respond
   to control probes and verify that epoch 2 is still held. The coordinator
   signals release. Both workers receive and record epoch 2 and exit cleanly.

.. code-block:: text

   PASS stale and duplicate replies were rejected while control traffic flowed.
   PASS both worker processes recorded epoch 2 after the checkpoint and release.

The lab verifies record contents in a temporary directory and then
removes that directory. A deployment that has to recover after a crash
also needs a recovery protocol for its checkpoint and its workers'
records. See :ref:`barrier-checkpoint`.

Putting It All Together
-----------------------

Run the three complete programs and check their exit codes and output.

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\verify_tutorials.py -suite barrier-labs

The SDK contains `barrier_gpu.py
<https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/barrier_gpu.py>`_,
`barrier_file_io.py
<https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/barrier_file_io.py>`_,
and `barrier_checkpoint.py
<https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/barrier_checkpoint.py>`_.
They use `barrier_lab_common.py
<https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/barrier_lab_common.py>`_
for the Windows event and LwMQ barrier operations.

.. seealso::

   * :doc:`barrier-tutorials` for the timer, callback, phase, and counter
     exercises.
   * :doc:`barrier-autoincrement` for a counter that the channel advances at a
     queue position and that other threads can wait on.
   * :doc:`barrier-patterns` for deployment decisions and failure handling.
   * :doc:`verify-examples` for the other verification suites.
