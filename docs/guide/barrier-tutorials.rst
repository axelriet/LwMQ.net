Schedule Message Batches with Barriers
======================================

Use the exercises to observe a local handoff, control a timed
release, coordinate a channel with another thread, and count the batches
that a channel handed off. The examples use
in-process message channels on Windows and run under a standard user account.

.. contents:: On this page
   :local:

.. _barrier-timer-lab:

Release Batches with a Windows Timer
------------------------------------

Prepare a batch and release it at a selected time. In the periodic
exercise, each batch starts at a separate wait barrier on the same timer.

.. figure:: /diagrams/barrier-timer.svg
   :alt: A queue holds a ready message followed by two wait barriers and their batches. A periodic Windows timer releases each wait in turn.
   :width: 760px
   :figclass: lwmq-diagram

From the SDK repository root, use the Python environment in
:doc:`getting-started`. The sample uses the raw projection for barrier
creation and the high-level projection for messages.

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\Python\barrier_timer.py

1. The producer posts a ready message, a wait barrier, and two payloads.
   It keeps the timer unarmed.
2. The receiver verifies the ready message and gets a receive timeout when
   it tries to read the first payload.
3. The sample arms a one-shot timer for 250 ms and verifies both payloads.
4. The sample repeats with two barriers on a periodic timer. The receiver
   verifies two batches in order.

.. code-block:: text

   One-shot timer: two messages verified after release.
   Periodic timer: two batches verified in order.

Use a synchronization timer. A successful wait consumes its signaled
state. A manual-reset timer stays signaled until you set a new due time.
The timer stores a signaled state, so elapsed periods do not accumulate
as credits. If the scheduler reaches a barrier after a tick, an already
signaled timer can release it immediately. Use one barrier per batch and
let the barrier be the only consumer of the timer. Use a fresh one-shot
timer for a distinct deadline. Include an execution timestamp in the
message when the receiver needs to schedule its own action. For an
absolute release time on the sending host, pass a positive UTC file time
to ``SetWaitableTimer``. The sample passes a negative value for a relative
delay.

The sample uses a 15-second barrier timeout and a 5-second receive
timeout. To exercise the failure path, omit the call that arms the
timer in a copy of the sample. The receive fails with ``0x80070102``.
Then set the barrier timeout to 750 ms and run again. The one-shot
case receives both payloads when the wait times out. Keep mandatory
time-window checks in the application before posting the batch and at
the receiver before acting.

See the Windows `waitable timer contract
<https://learn.microsoft.com/en-us/windows/win32/sync/waitable-timer-objects>`_.

.. _barrier-handoff-lab:

Mark a Batch at the Transport Boundary
--------------------------------------

Build the x64 Release native samples as described in :doc:`samples`.
From the SDK repository root, run the callback sample.

.. code-block:: powershell

   .\samples\bin\CallbackBarriers\x64\Release\CallbackBarriers.exe

Start with the signal case. The producer posts messages 1 through 3,
a signal barrier with an event, then messages 4 through 6. The event
signals after the channel hands the first batch to the local transport.
The receiver checks the sequence. The second batch can progress as soon
as the channel signals the event.

For an application that records progress, assign a batch ID before posting
and associate it with the reached event. The coordinator can record local
handoff and return to other work. Keep a separate record of any peer replies.
Use the receiver's commit reply if the record must represent durable storage.
A reached event alone has no per-message result.

Read the other cases in the same sample. The wait case holds later
messages on an event. The direct callback case holds later sending until
the callback returns. The APC case lets the designated thread enter an
alertable wait after later messages arrive. The thread-pool case waits for
an independent completion event. The sample also checks that replacing a
pending tagged barrier removes its callback.

.. _barrier-phase-lab:

Announce a Phase and Wait for Release
-------------------------------------

Run the phase sample from the same repository root.

.. code-block:: powershell

   .\samples\bin\BarrierPhases\x64\Release\BarrierPhases.exe

The producer posts a signal-and-wait barrier. The sample observes the
reached event and posts to two queues on the same channel. Neither queue
delivers while the release event is unsignaled. The sample supplies
approval, signals the release event, and verifies both messages.

.. code-block:: text

   Local phase gate reached. Sending is paused for the channel.
   Approved work is queued. Neither queue has sent through the gate.
   Both queues resumed; both approved messages received and verified.

Use this pattern for work that another thread must release. Put traffic
that must continue on a separate channel. For a mandatory approval, keep
dependent messages in application storage until approval. The sample uses
a finite wait, and a timeout resumes the channel.

.. _barrier-counter-lab:

Count Batches with a Progress Counter
-------------------------------------

Run the counter sample from the same repository root.

.. code-block:: powershell

   .\samples\bin\AutoIncrementBarrier\x64\Release\AutoIncrementBarrier.exe

The producer pauses the channel with a signal-and-wait barrier and queues
three batches of two messages. An auto-increment barrier follows each batch.
The barriers use an interlocked increment and wake all waiters on the
counter. The sample verifies that the counter holds zero while the channel is
paused. It releases the channel and waits on the address of the counter with
``RtlWaitOnAddress()`` until the counter reaches three. Then it receives the
six messages and verifies their order.

.. code-block:: text

   Three batches queued behind the paused gate. Progress counter: 0.
   Gate released. Progress counter: 3.

The second part posts one message and one barrier for each of the six flag
combinations: a plain increment with a store fence or an interlocked
increment, each without a wake, with a single wake, and with a wake of all
waiters. The sample verifies the counter and the message after each barrier.
It polls the counter when the barrier has no wake flag, because nothing wakes
the wait.

.. code-block:: text

   Flag combinations:
     plain                      counter = 4
     plain, wake single         counter = 5
     plain, wake all            counter = 6
     interlocked                counter = 7
     interlocked, wake single   counter = 8
     interlocked, wake all      counter = 9

The counter marks the local handoff of a batch to the transports. A peer
reply is the record of remote receipt. To change the exercise, post the
barriers of two channels to one counter and wait for the value two. See
:doc:`barrier-autoincrement`.

Putting It All Together
-----------------------

The complete timer program below is the file that the workstation
verification runs. The C++ sources for the other exercises are
`CallbackBarriers <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/CallbackBarriers/CallbackBarriers.cpp>`_,
`BarrierPhases <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BarrierPhases/BarrierPhases.cpp>`_,
and `AutoIncrementBarrier <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/AutoIncrementBarrier/AutoIncrementBarrier.cpp>`_.

.. literalinclude:: ../../samples/Python/barrier_timer.py
   :language: python

.. seealso::

   * :doc:`barriers` for timeout, handle ownership, and queue rules.
   * :doc:`barrier-autoincrement` for the progress counter and its flags.
   * :doc:`barrier-patterns` for GPU fences, capture, and phase changes.
   * :doc:`barrier-labs` for a GPU copy, a file write, and a multi-process checkpoint.
   * :doc:`verify-examples` for the workstation checks.
