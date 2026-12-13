*************************
LwMQ In-Process Transport
*************************

The in-process transport connects message channels within one process.
Use it on message channels.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why In-Process?
===============

An in-process channel pair moves messages between two parts of one program,
for example two components, plug-ins, or pipeline stages that run on
different threads. Both ends share the address space of the process, so the
transport has no buffers, no operating system endpoint, and no network.

**Use it when**

- Both endpoints are in the same process and need LwMQ queue behavior:
  priorities, tagged replacement of current state, and bounded or discarding
  backlog.
- A component can later move to another process. The channel and queue code
  stays; the descriptor and the buffer settings change.
- A test runs both endpoints in one process. The test needs no network
  access, no ports, and no machine configuration.

**Strengths**

- No ports, certificates, firewall rules, drivers, or elevation.
- No transport buffers. A message moves according to the ownership rules of
  the message API.

**Limits**

- Both endpoints stop when the process stops, and the process does not
  isolate them from each other.
- Message channels only. There is no raw buffer access.
- Messages pending at peer loss can be lost. The memory use depends on the
  queue capacity and on how fast the receiver disposes of messages.

**Compare**

- :doc:`ipc`: the same channel model across a process boundary.
- A plain in-process queue is enough when one producer and one consumer need
  none of the LwMQ queue policies.

URI and Roles
=============

Use ``inproc://name[:port]``. The name is case sensitive and contains
fewer than 120 characters. The last colon separates the port; a name in
square brackets can contain colons, as an IPv6 address does. An optional
port is a decimal number from 1 to 65,535 within the process, with no sign
and no blanks.

Examples: ``inproc://example`` and ``inproc://example:5000``.

Use the same descriptor at both ends. One endpoint has the server role and
the other has the client role. A name and role can have one endpoint at a
time. The endpoints need not start in a particular order.

Adding an In-Process Transport
==============================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"inproc://example",
                                0,
                                0,
                                0,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Pass zero for the buffer size and both counts. The transport does not use
transport buffers, and ``LmqQueryTransportBufferLimits()`` reports zero for
those limits. Message and queue limits set on the channel still apply.

Message Ownership
=================

A successful post transfers ownership according to the message API. Do not
use or dispose of that posted message afterward. To forward a received
message, create the appropriate message reference with
``LmqCreateMessageRef()``; do not post a received message header directly.

Keep borrowed or static frame data valid for the lifetime required by its
message type. Follow the receive and disposal rules for the channel and
queue. A flush does not mean that the receiving application has consumed
the messages.

Controls and Peer Loss
======================

There are no transport-specific control codes. The transport waits for a
matching endpoint if its peer closes. Messages pending at peer loss can be
lost. Define acknowledgment and recovery in the application when required.
Queue policy and the receiving application's disposal rate affect memory use.

Performance Tips
================

* Set transport buffer size and counts to zero, as required by this adapter.
  Tune message-queue capacities and producer contracts for the actual workload.
* Compare queue priorities and tagged replacement for command, current-state,
  and background traffic. Include all traffic classes in the measurement.
* Reuse immutable frame data through the documented message/reference APIs when
  its ownership and lifetime fit the application. Include allocation and
  disposal costs in end-to-end measurements.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`scenario-inproc-stages`
     for connecting stages running on different threads of one process.
   * :doc:`../guide/messaging-lifecycle`
     for the lifetime of posted and received messages.
