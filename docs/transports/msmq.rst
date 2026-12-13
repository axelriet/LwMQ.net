*******************
LwMQ MSMQ Transport
*******************

The MSMQ transport carries LwMQ transport buffers as Microsoft Message
Queuing (MSMQ) messages. It supports message channels and raw buffer access.
A queue can hold messages after the sender exits and before the receiver
starts.

.. figure:: /diagrams/transports-msmq-01.svg
   :alt: LwMQ MSMQ Transport. A send-only transport puts an LwMQ buffer into MSMQ. A receive-only transport takes it from the queue.
   :width: 654px
   :figclass: lwmq-diagram

The sender hands each message to Message Queuing and continues. The queue
keeps the message until a receiver reads it, or until its time limit ends.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why MSMQ?
=========

Use MSMQ when applications exchange messages on different schedules. A
sender posts to a queue. A receiver can start later and read the queued
messages. Message Queuing stores messages on disk or in memory and can
forward them to a queue on another computer.

**Use it when**

- A message must survive the restart of a process, or of the computer that
  stores the queue. The default *recoverable* delivery writes each message
  to disk before the send completes.
- The receiver is offline for minutes or hours, and the messages wait for
  it. The queue is a buffer that decouples the two sides.
- A sender on one computer posts to a queue on another computer that is
  sometimes unreachable. Message Queuing keeps the message on the sender's
  computer and forwards it when the path is back.
- The deployment already runs Message Queuing and its administration
  tools.

**Strengths**

- Storage on disk (recoverable) or in memory (express). Select it with
  ``LMQ_TRANSPORTCONTROL_SETDELIVERYMODE``.
- Time limits for a message: ``LMQ_TRANSPORTCONTROL_SETTIMETOBERECEIVEDMS``
  and ``LMQ_TRANSPORTCONTROL_SETTIMETOREACHQUEUEMS``.
- A sender does not need a receiver. A receiver that falls behind leaves the
  messages in the queue, up to the quota of the queue.
- Queues are Windows objects: Windows access control applies, and Message
  Queuing tools show them.

**Limits**

- The Windows feature **Message Queuing** must be installed (see
  Requirements). The transport reports
  ``HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)`` when it is not.
- MSMQ limits a message and its properties to 4 MB. LwMQ limits the
  transport buffer to 4,190,208 bytes. Call
  ``LmqQueryTransportBufferLimits()`` for the transport limits. A receiver
  removes and counts a message that exceeds its configured buffer size.
- Latency is higher than a connected transport: every message goes through
  Message Queuing. A recoverable message also waits for the disk.
- A transport is send-only or receive-only.
- Use a nontransactional queue. The transport sends without an MSMQ
  transaction.
- The erase-after-send option clears the buffer of LwMQ. A recoverable
  message stays in the Message Queuing storage until it is received.
- Message Queuing hands off data asynchronously. Monitor the sent-buffer
  and send-error counters. Some send errors update a counter without
  failing the transport. Use an application reply to confirm processing.
- The transport submits unencrypted message bodies. Protect the queue and
  encrypt sensitive data in the application where required.
- The transport retries if the queue disappears or Message Queuing stops.
  An access-denied error stops the transport.

**Compare**

- :doc:`tcp`: both sides must run, and delivery is lower in latency. TCP
  does not keep messages for an absent receiver.
- :doc:`pgm`: one sender and many receivers on a multicast network, with no
  storage. The PGM transport needs the same Windows feature family.
- :doc:`ipc` and :doc:`alpc`: fast on one computer, and both sides must run.
- The key-value store of LwMQ (:doc:`../guide/storage`) keeps data by key. A
  queue keeps messages in arrival order.

Requirements
============

Install the Windows feature **Message Queuing > Microsoft Message Queue
(MSMQ) Server**. From an elevated PowerShell prompt:

.. code:: powershell

   Enable-WindowsOptionalFeature -Online -FeatureName MSMQ-Server -All -NoRestart

On Windows Server, use ``Install-WindowsFeature`` with the name that
``Get-WindowsFeature *MSMQ*`` shows. The Message Queuing service must be
running. The transport loads ``mqrt.dll`` from the Windows system directory
when the first MSMQ transport opens; other transports do not need it.

The transport uses *private* queues, which work on a computer that is not
in a domain. Creating a private queue does not need elevation. Multicast
(below) needs the **Multicasting Support** feature and, for a sender, an
elevated process, as described for :doc:`pgm`.

URI and Roles
=============

.. list-table::
   :header-rows: 1
   :widths: 38 62

   * - URI
     - Queue
   * - ``msmq://orders``
     - The private queue ``orders`` of this computer.
   * - ``msmq://server1/orders``
     - The private queue ``orders`` of the computer ``server1``. For a
       sender only.
   * - ``msmq://239.1.2.3:5000``
     - An IPv4 multicast group and port (224.0.0.0 to 239.255.255.255). A
       sender posts to the group. A receiver reads a local queue that
       Message Queuing associates with the group.

A queue name and a host name use letters, digits, ``-``, ``_`` and ``.``.
A queue name has at most 48 characters, and a host name at most 63.

Set exactly one of ``LMQ_TRANSPORTCREATIONFLAGS_SEND`` and
``LMQ_TRANSPORTCREATIONFLAGS_RECEIVE``. A receiver reads a queue of this
computer. The server and client open modes are equivalent: the roles do
not change the direction of the messages.

Several senders can write to one queue. Several receivers of one queue
share its messages: each message goes to one of them.

Options
=======

Set options before opening. Each input is a ``ULONG``.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Control code
     - Meaning
   * - ``LMQ_TRANSPORTCONTROL_SETDELIVERYMODE``
     - ``LMQ_DELIVERYMODE_RECOVERABLE`` (default): the message is written
       to disk and survives a restart of the computer that stores it.
       ``LMQ_DELIVERYMODE_EXPRESS``: the message stays in memory, which is
       faster, and is lost when that computer fails. Senders only.
   * - ``LMQ_TRANSPORTCONTROL_SETTIMETOBERECEIVEDMS``
     - The longest time, in milliseconds, from the send until a receiver
       reads the message. Message Queuing deletes a message that is older.
       Rounded up to whole seconds. Default: no limit. Senders only.
   * - ``LMQ_TRANSPORTCONTROL_SETTIMETOREACHQUEUEMS``
     - The longest time, in milliseconds, for the message to reach its
       queue. Rounded up to whole seconds. Default: no limit. Senders only.
   * - ``LMQ_TRANSPORTCONTROL_SETQUEUEPOLICY``
     - ``LMQ_QUEUEPOLICY_CREATE`` (default): create the queue if it does not
       exist, and leave it when the transport closes.
       ``LMQ_QUEUEPOLICY_OPEN_EXISTING``: never create it; the transport
       waits until another process creates it.
       ``LMQ_QUEUEPOLICY_CREATE_AND_DELETE``: create it if it does not exist
       and delete it when the transport closes, only if this transport
       created it.
   * - ``LMQ_TRANSPORTCONTROL_SETQUEUEQUOTAKB``
     - The quota, in KB, of a queue that the transport creates (at least 1).
       Default: 65536 (64 MB). When the queue reaches its quota, Message
       Queuing refuses new messages for that queue.
   * - ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS``
     - The wait, in milliseconds, before the transport opens the queue again
       after it was lost. Default 100.

The delivery mode applies to every message on a transport. Use separate
transports for recoverable and express messages.

Queries: ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD``,
``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (the descriptor text in
``Name``) and ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``: received
buffers, sent buffers, messages dropped because they are invalid or larger
than the receive buffer, send errors, receive errors, bytes received, bytes
sent, queue opens).

Queue Access
============

A queue that the transport creates is open to the account of the creating
process, SYSTEM and the Administrators. Senders on other computers, and
other accounts, are refused. Message Queuing accepts a message from another
computer, and a message from a multicast group, only when the queue allows
the anonymous logon to send. A queue that the transport creates does not.
To receive from a group or from other computers, create the queue yourself
with the access that you need (for example with the Message Queuing
administration tools), and use ``LMQ_QUEUEPOLICY_OPEN_EXISTING``. A local send
can succeed before the destination decides whether to accept the message.

The default policy uses a queue that already exists only when its owner and
every account in its access list are the account of the process, SYSTEM or
the Administrators. The transport refuses any other queue with
``E_ACCESSDENIED``. ``LMQ_QUEUEPOLICY_OPEN_EXISTING`` accepts a queue with
any access list: use it when you decided to use such a queue.

Peer Wait and Loss
==================

A sender can post while a receiver is offline. If the queue is deleted or
Message Queuing stops, the transport waits and opens the queue again. It
discards buffers acquired by the sender before the loss.

.. _msmq-queue-tutorial:

Send Before the Receiver Starts
===============================

Use a dedicated local queue to check that a message remains available after
the sending process exits. Install MSMQ and run both programs under the same
Windows account. Choose a new queue name such as ``lwmq-queue-demo``.

1. Create a send-only one-to-one message channel on
   ``msmq://lwmq-queue-demo``. Keep the default recoverable delivery mode
   and create policy. Open the channel and post one message with a short
   text frame. See :doc:`../guide/tutorial-buffers-and-frames` for the API
   sequence.
2. Wait for the transport's sent-buffer counter to increase. Check the
   send-error counter. Close and destroy the sender channel.
3. Start a separate process with a receive-only one-to-one channel on the
   same descriptor. Set ``LMQ_QUEUEPOLICY_OPEN_EXISTING`` before opening it.
   Receive the message with a finite timeout, check the text, and dispose
   of the message.
4. Close and destroy the receiver channel. Delete the dedicated test queue
   in the Message Queuing administration tools, using an account with
   permission to delete it.

See :doc:`transport-protocols` for the MSMQ message body format.

When all receive buffers are in use, the transport leaves the next message in
the queue until a buffer is free.

.. seealso::

   * :doc:`../guide/reliability`
     for using application replies to confirm processing after a queued send.
