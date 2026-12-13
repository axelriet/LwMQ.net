Count Queue Progress with an Auto-Increment Barrier
===================================================

An auto-increment barrier adds one to a 64-bit counter at a position in a
send queue. It performs no other operation. Post it after a batch to count the
batches that the channel handed to its transports. Post one on each of several
channels to count the channels that reached a phase boundary. Any thread can
read the counter or wait on its address.

.. contents:: On this page
   :local:
   :depth: 1

How the Barrier Works
---------------------

Create the barrier with ``LmqCreateAutoIncrementMessageBarrier()`` and post it
with ``LmqPostMessageBarrier()`` or ``LmqPostMessageBarrierWithTag()``. The
function takes the address of a ``UINT64`` and a set of flags.

.. code-block:: cpp

   alignas(8) UINT64 Progress{};

   LMQ_MESSAGEBARRIER Barrier{};

   RETURN_IF_FAILED(LmqCreateAutoIncrementMessageBarrier(&Progress,
                                                         LMQ_AUTOINCREMENT_INTERLOCKED | LMQ_AUTOINCREMENT_WAKE_ALL,
                                                         &Barrier));

   const HRESULT hr{ LmqPostMessageBarrier(Queue,
                                           &Barrier,
                                           0) };

   if (FAILED(hr))
   {
       LOG_IF_FAILED(LmqDestroyUnpostedMessageBarrier(&Barrier));
       RETURN_HR(hr);
   }

When the channel gets to the barrier, it hands the messages that it already
processed to its transports. Then it adds one to the counter and continues
with the next entry. The barrier does not pause message sending. The counter
starts from the value that it holds when the barrier executes, and it wraps
from ``MAXUINT64`` to zero.

The increment reports a local event: the channel reached this position in
the queue. It carries no per-message transport status and no peer
acknowledgment. Collect application replies for remote receipt, processing,
or durable storage. See :doc:`barriers`.

Choose the Flags
----------------

The flags select how the channel increments the counter and which wake it
issues afterward.

.. list-table::
   :header-rows: 1
   :widths: 34 66

   * - Flag
     - Effect
   * - ``LMQ_AUTOINCREMENT_NONE``
     - A plain increment followed by a store fence. The fence makes the
       barrier a sequence point: the new value is visible to other processors
       no later than any store that the channel makes after the barrier. Use
       it when the barrier is the only writer of the counter.
   * - ``LMQ_AUTOINCREMENT_INTERLOCKED``
     - An interlocked increment, which is a full barrier. Use it when other
       threads or other barriers also modify the counter.
   * - ``LMQ_AUTOINCREMENT_WAKE_SINGLE``
     - After the increment, wake one thread that waits on the address of the
       counter, as ``WakeByAddressSingle()`` does.
   * - ``LMQ_AUTOINCREMENT_WAKE_ALL``
     - After the increment, wake every thread that waits on the address of the
       counter, as ``WakeByAddressAll()`` does.

Combine at most one wake flag with either increment form. Setting both wake
flags, or a flag that the API does not define, makes the create call fail with
``E_INVALIDARG``. A null counter address, or an address that is not aligned
on 8 bytes, fails the same way.

Without a wake flag, the barrier wakes no thread. A thread that waits on the
address sleeps until its timeout, or until another thread wakes it. Use a wake
flag when a thread blocks on the counter, and poll the counter when no thread
blocks.

Select the wake by the use of the counter:

* Use ``LMQ_AUTOINCREMENT_WAKE_ALL`` for a progress counter that several
  threads observe. Every waiter reads the new value and decides whether it
  has to wait again.
* Use ``LMQ_AUTOINCREMENT_WAKE_SINGLE`` when each increment releases one unit
  of work for one waiting thread. The system selects the thread that wakes.

Wait for a Value
----------------

A waiter reads the counter, compares it with the value that it needs, and
waits on the address while the counter holds the value that it read.
``WaitOnAddress()`` can return without a change of the counter. Read the
counter again after each return.

.. code-block:: cpp

   UINT64 Current{ static_cast<UINT64>(ReadAcquire64(reinterpret_cast<volatile LONG64*>(&Progress))) };

   while (Current < Target)
   {
       if (WaitOnAddress(&Progress,
                         &Current,
                         sizeof(Current),
                         5'000) == FALSE)
       {
           RETURN_LAST_ERROR();
       }

       Current = static_cast<UINT64>(ReadAcquire64(reinterpret_cast<volatile LONG64*>(&Progress)));
   }

Use finite waits and a release path during shutdown. ``RtlWaitOnAddress()``
is the native form of ``WaitOnAddress()``. Both use the address that the
barrier wakes.

Counter or Event
----------------

A signal barrier sets an event. An event holds a state: several signals can
merge into one. A counter keeps one count for each executed barrier.

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * - Need
     - Signal barrier
     - Auto-increment barrier
   * - Know that a position was reached
     - Yes. Wait on the event handle.
     - Yes. Compare the counter with the position number.
   * - Count positions reached, without losing any
     - No. Repeated signals merge.
     - Yes. One increment for each barrier.
   * - Several channels contribute to one total
     - Needs one event for each channel.
     - One counter with interlocked increments.
   * - Wait with a kernel handle, or combine with other handles
     - Yes.
     - No. The wait is on an address.

Count Arrivals from Several Channels
------------------------------------

A coordinator can count the channels that reached a phase boundary. Give each
channel a barrier at the end of its phase, all with
``LMQ_AUTOINCREMENT_INTERLOCKED | LMQ_AUTOINCREMENT_WAKE_ALL`` on one
counter. The coordinator waits until the counter equals the number of
channels, and then starts the next phase.

1. Set the counter to zero before any channel posts its barrier. The
   coordinator owns it.
2. Post the last messages of the phase, then the barrier, on each channel.
3. Wait on the address of the counter until it reaches the number of channels.
   Use a finite wait.
4. Reset the counter for the next phase only after every barrier executed and
   no waiter uses the old value. A counter that is never reset, with a target
   that grows by the channel count, avoids the reset.

The counter shows that every channel handed its earlier messages to its
transports. Use application replies when the next phase depends on what the
peers did. Closing a channel releases its pending barriers without executing
them, so a counter that waits for a closed channel never reaches its target.
Use a timeout.

Ownership and Lifetime
----------------------

* The application owns the counter. Keep the address valid and aligned on
  8 bytes until the barrier can no longer use it. The channel reads and
  writes the counter only when it executes the barrier.
* A successful post transfers the barrier to LwMQ and clears the caller's
  handle. After a failed post, the caller still owns the barrier and must
  retry or call ``LmqDestroyUnpostedMessageBarrier()``.
* A queue that discards or replaces a barrier, and a channel that closes
  before it gets to the barrier, release it without executing it. The counter
  does not change, and no thread wakes.
* The increment cannot fail after the barrier is posted. The channel runs it
  on its message-sending thread.

Run the Sample
--------------

Build the x64 Release native samples as described in :doc:`samples`. From the
SDK repository root, run the sample.

.. code-block:: powershell

   .\samples\bin\AutoIncrementBarrier\x64\Release\AutoIncrementBarrier.exe

The sample pauses the channel, queues three batches of two messages with one
auto-increment barrier after each, and verifies that the counter holds zero.
It releases the channel, waits on the address of the counter until it reaches
three, and verifies the six messages in order. It then runs every combination
of the flags with one message and one barrier each, and verifies the counter
and the message after each barrier.

.. code-block:: text

   Three batches queued behind the paused gate. Progress counter: 0.
   Gate released. Progress counter: 3.

   Flag combinations:
     plain                      counter = 4
     plain, wake single         counter = 5
     plain, wake all            counter = 6
     interlocked                counter = 7
     interlocked, wake single   counter = 8
     interlocked, wake all      counter = 9

   All barriers executed in queue order; the counter and the messages verified.

The source is
`AutoIncrementBarrier <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/AutoIncrementBarrier/AutoIncrementBarrier.cpp>`_.

.. seealso::

   * :doc:`barriers` for the signal, wait, and callback operations.
   * :doc:`barrier-tutorials` for the progress-counter exercise.
   * :doc:`barrier-patterns` for external dependencies and phase changes.
   * :doc:`../api/messaging` for the signatures and flags.
