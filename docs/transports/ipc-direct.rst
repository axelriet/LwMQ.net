*************************
LwMQ IPC Direct Transport
*************************

IPC Direct exchanges single-frame messages between two trusted processes in
the same Windows session. Each sending thread publishes directly to shared
memory. The receiver can read the payload in place.

Regular shared-memory IPC (:doc:`ipc`) supplies the full channel feature
set. Use this chart to select one of the two transports:

.. mermaid::

   flowchart LR
       Q1{"Barriers, priorities,<br/>tags, discard policies,<br/>or forwarding?"} -->|"No"| Q2{"Several frames,<br/>raw buffers, or<br/>several sessions?"}
       Q2 -->|"No"| Q3{"Every process that<br/>can open the endpoint<br/>is trusted?"}
       Q3 -->|"Yes"| Direct["IPC Direct<br/>ipc+direct://"]
       Q1 -->|"Yes"| IPC["Regular shared-memory IPC<br/>ipc://"]
       Q2 -->|"Yes"| IPC
       Q3 -->|"No"| IPC

.. list-table::
   :header-rows: 1
   :widths: 30 35 35

   * - Feature
     - Regular shared-memory IPC (``ipc://``)
     - IPC Direct (``ipc+direct://``)
   * - Frames in a message
     - One or more
     - One
   * - Raw buffers
     - Yes, on a raw channel
     - No
   * - Send queues
     - All send queue types
     - One ``LMQ_SENDQUEUETYPE_IPC_DIRECT`` queue for each producer
       thread, up to eight
   * - Barriers, priorities, tags, and discard policies
     - Yes
     - No
   * - Forwarding and ``LmqSwitch``
     - Yes
     - No
   * - Windows sessions
     - Same account, one or more sessions
     - Same account, one session
   * - Receive
     - Receive queue
     - Read in place in a callback, or retain the message
   * - Maximum payload
     - Transport buffer size
     - 524,288 bytes

Why IPC Direct?
===============

IPC Direct serves two trusted processes in one Windows session that
exchange single-frame messages at a high rate or with low latency. Each
sending thread publishes directly into shared memory, and the receiver can
read the payload in place. The feature set is smaller than that of regular
IPC; the table above lists the differences.

**Use it when**

- Both processes run under the same account in the same Windows session, and
  every process that can open the endpoint is trusted.
- Each message is one frame of at most 524,288 bytes.
- The application needs none of barriers, priorities, tags, discard policies,
  or forwarding.
- Latency or per-message overhead matters: for example image tiles, input
  events, or sensor samples handed from one process to another.

**Strengths**

- Short path between the sender and the receiver.
- The receiver reads the payload in place in a callback, or retains the
  message.
- Up to eight producer threads, each with its own queue.

**Limits**

- One channel type: ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE``.
- No raw buffers, no forwarding, and no ``LmqSwitch``.
- A peer that does not follow the protocol can disturb the shared memory, so
  use it only between trusted processes.

**Compare**

- :doc:`ipc`: the full feature set, several sessions, larger messages, and
  forwarding.

Endpoint Configuration
======================

Run both processes under the same Windows account. Use matching LwMQ runtimes
and the same descriptor, such as ``ipc+direct://image-tiles``. Use 1 to 80
characters after the scheme. Use lowercase ASCII letters, digits, and hyphens.

Use IPC Direct only if every process that can open the endpoint is trusted
to follow the protocol. Windows object permissions control access to the
shared memory and endpoint. See :doc:`../guide/permissions`.

1. Create each channel with ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE``.
2. Add one ``ipc+direct://`` transport. Set
   ``LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER`` and complementary
   directions on the peers. For duplex, set send and receive on both. To
   select the low-latency wait of a receiving endpoint, also set
   ``LMQ_TRANSPORTCREATIONFLAGS_LOW_LATENCY`` (see Receive Waits).
3. Set ``BufferSizeBytes`` to the maximum payload, from 1 through 524,288
   bytes. Each receiver's maximum must accommodate its peer's configured
   send maximum. Pass zero for both pending-buffer arguments. The API also
   accepts 64 for either argument.
4. On each sending endpoint, add one ``LMQ_SENDQUEUETYPE_IPC_DIRECT`` queue
   per producer thread, up to eight queues. Use
   ``LMQ_SENDQUEUEPRIORITY_NORMAL`` and ``LMQ_QUEUECAPACITY_NA``.
5. Open one endpoint as server and the other as client. Either can start
   first. Use ``LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED`` on a
   receiving endpoint and ``LMQ_RECEIVEQUEUETYPE_NA`` on a send-only
   endpoint. Use ``LMQ_QUEUECAPACITY_NA`` in both cases.

The transport supplies bounded shared storage. The receive queue type
selects one consumer. Configure the transport when you add it.
:c:func:`LmqTransportControl` returns
``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)`` for IPC Direct. For barriers,
queue priorities, tag replacement, or several transports, use regular
shared-memory IPC (:doc:`ipc`) on a standard message channel. For raw
buffers, use a raw channel.

Run the Public Sample
=====================

Build ``IpcDirect`` in the :doc:`../guide/samples` solution. Run the peers
in separate terminals under the same Windows account and session. Start
the second peer within 15 seconds. Use an unused endpoint name for each run.

.. list-table::
   :header-rows: 1

   * - Run
     - Receiver terminal
     - Sender terminal
   * - One producer and a borrowed read
     - ``IpcDirect.exe -receive direct-one``
     - ``IpcDirect.exe -send direct-one``
   * - Eight producers and a retained read
     - ``IpcDirect.exe -receive-many direct-eight``
     - ``IpcDirect.exe -send-many direct-eight``

Each producer sends 128 messages. The receiver verifies each producer's
sequence and releases each payload. It acknowledges the total to the
sender. The diagrams below show both receive paths.

Run the Language Samples
========================

Run from Visual Studio
----------------------

Install the LwMQ SDK and open ``samples/LwMQ.Samples.sln`` in Visual Studio.
The SDK installs the runtime used by both projects.

.. list-table::
   :header-rows: 1

   * - Startup project
     - One sender
     - Eight senders
   * - ``LwMQ.Examples``
     - Launch profile ``IPC Direct - 1 Sender``
     - Launch profile ``IPC Direct - 8 Senders``
   * - ``LwMQ.Python.Samples``
     - Startup item ``ipc_direct_one_sender.py``
     - Startup item ``ipc_direct_eight_senders.py``

Press F5. The sender starts the receiver in a separate process on a new
endpoint. Both peers report the message total. Use the two-terminal
commands below to start a specific peer on an endpoint you choose.

.. mermaid::

   flowchart LR
       Select["Select a profile or startup item"] --> Start["Press F5"]
       Start --> Sender["Start sender under the debugger"]
       Sender --> Receiver["Start receiver on a new endpoint"]
       Receiver --> Check["Validate and acknowledge the message total"]

Run from Two Terminals
----------------------

The C++20, C#, Rust, and Python samples accept the same mode and endpoint arguments
as the native sample. Use matching runtime DLLs in both processes. Run the
Rust and Python commands from the repository root.

.. list-table::
   :header-rows: 1

   * - Projection
     - Command prefix
   * - :doc:`C++20 <../guide/cpp>`
     - ``CppProjection.exe``
   * - :doc:`C# <../guide/csharp>`
     - ``LwMQ.Examples.exe ipc_direct``
   * - :doc:`Rust <../guide/rust>`
     - ``cargo run --manifest-path samples/Rust/Cargo.toml --release --example ipc_direct --``
   * - :doc:`Python <../guide/python>`
     - ``python samples/Python/ipc_direct.py``

Append ``-receive direct-one`` and ``-send direct-one`` in two terminals
for the one-producer run. Use ``-receive-many direct-eight`` and
``-send-many direct-eight`` for the eight-producer run. C++20, C#, and Python use
borrowed callbacks in both runs. Rust uses a borrowed visitor for one
producer and a retained receive for eight. The C# and Python projections
also provide owned-copy reads.

One Producer and a Borrowed Read
================================

Call :c:func:`LmqWriteIpcDirectMessage` with the payload and its timestamp.
Keep the source readable and unchanged until the call returns. On
``S_OK``, the transport has copied and published the message. The source
can then be reused.

Call :c:func:`LmqReadIpcDirectMessage` on the receiving thread. It calls the
callback once with read-only data. Use those bytes before the callback
returns. Copy them in the callback if they must outlive it. The callback
must return normally and must not call into the same channel.

To receive the bytes in a buffer of your own, call
:c:func:`LmqCopyOutIpcDirectMessage`. It copies the next message into the
buffer, returns its storage to the sender, and returns the size and the
timestamp. When the message is larger than the buffer, it fails with
``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)``, leaves the message for
the next read, and returns the size that the buffer needs.

.. mermaid::

   sequenceDiagram
       participant P as Producer thread
       participant M as Shared memory
       participant R as Receiver thread
       P->>M: Copy and publish one message
       M-->>P: Write returns S_OK
       R->>M: Read next message
       M-->>R: LwMQ passes a read-only view to the callback
       R->>M: Callback returns and releases the payload

A send waits for both a peer and free storage. A receive waits for a message.
For both operations, zero polls and ``INFINITE`` waits until completion,
channel close, or failure. A finite wait returns
``HRESULT_FROM_WIN32(WAIT_TIMEOUT)`` if it cannot complete in time.

Several Producers and a Retained Read
=====================================

Give each producer its own send queue. Messages keep their order within
a queue. Supply application sequence information if ordering across
producers matters.

Use :c:func:`LmqReceiveMessage` when the application must retain the payload.
Use the same receiving thread for retained and borrowed reads. Dispose of
each retained message with :c:func:`LmqDisposeReceivedMessage`. You can
dispose of messages on another thread and in any order. Each message
holds shared storage until its last reference is released.

.. mermaid::

   flowchart LR
       P1["Producer A"] --> Q1["Send queue A"]
       P2["Producer B"] --> Q2["Send queue B"]
       Q1 --> M["Shared messages"]
       Q2 --> M
       M --> R["One receiving thread"]
       R --> H["Retained message"]
       H --> D["Dispose after use"]

You can also build a single-frame ``LMQ_MESSAGE`` and use
:c:func:`LmqPostMessage`. The call copies and publishes the payload before
consuming the handle on success. On failure, the caller still owns the
handle.

The frame can be copied (:c:func:`LmqAppendFrame`), static
(:c:func:`LmqAppendStaticFrame`) or external
(:c:func:`LmqAppendExternalFrame`). Because the post copies the payload, the
callback of an external frame receives ``RELEASE_DATA`` on the posting thread
before :c:func:`LmqPostMessage` returns. The application can then reuse or free
the data. A message with more than one frame fails with
``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)``, and the caller still owns it.

Peer Restart with a Retained Message
====================================

Leave the surviving channel open. It can resume communication when a
replacement peer opens the same endpoint with compatible settings. Messages
already retained by the application remain valid across peer loss, local
close, and channel destruction. Release each retained message after use.
Holding messages through repeated restarts can exhaust the storage available
for new connections.

.. mermaid::

   sequenceDiagram
       participant A as Original sender
       participant R as Surviving receiver
       participant B as Replacement sender
       A->>R: Publish a message
       R->>R: Retain the received message
       Note over A,R: Original sender exits
       B->>R: Open the same endpoint and publish
       R->>R: Read the new message
       R->>R: Dispose of the retained message

A successful write confirms local publication. For delivery confirmation,
send a reply in the application protocol. If an acknowledgment is missing
after peer loss, use application request IDs to decide what to retry.

Close the channel from a thread outside its send and receive calls. Close
wakes blocked calls and waits for active calls to return. Flush reports
local publication. IPC Direct ignores the close linger interval.

Receive Waits
=============

A receiver that has no message waits for the next one. By default, the
receiver forecasts the next message from the recent gap between messages,
sleeps until shortly before that time, and then waits on the processor. A
message that arrives earlier wakes the receiver from its sleep. The
receiving thread uses little processor time between messages.

Set ``LMQ_TRANSPORTCREATIONFLAGS_LOW_LATENCY`` on the transport of the
receiving endpoint to make the receiver wait on the processor right away,
for up to 125 ms per wait. The receiver sleeps only when the messages
arrive more than 125 ms apart. It picks up each message as soon as it is
published, also at irregular rates. The receiving thread keeps one
processor busy while messages arrive at least every 125 ms. Other
transports return ``E_INVALIDARG`` for this flag.

Performance Tips
================

* Set ``BufferSizeBytes`` to the largest payload that you send. A smaller
  maximum gives each lane more message slots.
* Give each producer thread its own send queue. Each queue is a separate
  lane in shared memory.
* Use :c:func:`LmqReadIpcDirectMessage` to read the payload in place. Keep
  the callback short: the payload slot and the receive thread stay in use
  until the callback returns.
* Dispose of retained messages soon. Each retained message holds a payload
  slot.
* A send or receive that must wait polls for a short time before it blocks.
  For the lowest request/reply latency, keep both threads ready to run, for
  example on separate processor cores, and set
  ``LMQ_TRANSPORTCREATIONFLAGS_LOW_LATENCY`` on the receiving endpoints
  (see Receive Waits).
* Measure with your own payload sizes and thread placement.

See :doc:`performance` for assessment methods and shared tuning guidance.
