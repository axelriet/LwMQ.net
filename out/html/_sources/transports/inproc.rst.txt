*************************
LwMQ In-Process Transport
*************************

The in-process transport connects message channels within one process.
Use it on message channels.

URI and Roles
=============

Use ``inproc://name[:port]``. The name is case sensitive and contains
fewer than 120 characters. The last colon separates the port; a name in
square brackets can contain colons, as an IPv6 address does. An optional
port is a decimal number from 1 to 65,535 within the process, with no sign
and no blanks.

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
