******************
LwMQ PGM Transport
******************

The PGM transport uses Windows Reliable Multicast to send LwMQ traffic
to an IPv4 multicast group. It supports message channels and raw buffer
access. PGM can repair packet loss within the sender's repair window;
use an application reply when processing by a receiver must be confirmed.

.. figure:: /diagrams/transports-pgm-01.svg
   :alt: LwMQ PGM Transport. The IPv4 multicast network distributes PGM data to several receivers. Receivers can request repair within the configured window.
   :width: 647px
   :figclass: lwmq-diagram

The network copies each packet to the receivers in the group. A receiver that
misses a packet asks the sender for a repair, within the repair window.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why PGM?
========

PGM (Pragmatic General Multicast, RFC 3208) adds loss repair to multicast.
Each sender numbers its packets. A receiver that finds a gap sends a
repair request to the sender, and the sender sends the missing packets again
from its repair window. Only the missing packets are requested, so the
sender does not process an acknowledgment for each packet from each
receiver. Windows provides PGM through its Reliable Multicast feature.

**Use it when**

- One sender feeds many receivers and a gap in the data costs more than the
  extra repair traffic: for example a price feed, a state distribution, or
  a software update feed.
- Receivers are on a network that supports IPv4 multicast.
- The application can tolerate a repair window: a receiver that falls behind
  by more than the window loses data.

**Strengths**

- Repair of loss without a connection for each receiver.
- The sender sets its rate and repair window with
  ``LMQ_TRANSPORTCONTROL_SETSENDRATE``.
- One feed serves large receiver groups. :doc:`../guide/pub-sub` shows topic
  filtering at each subscriber.

**Limits**

- The Windows **Message Queuing > Multicasting Support** feature must be
  installed (see Requirements for an automated installation), and a sender
  needs an elevated process.
- IPv4 only. A transport is send-only or receive-only.
- A record is at most 65,535 bytes by default, and the usable LwMQ buffer
  is smaller. Query the limit.
- Repair has a limit: the repair window and the network path. A sender reset
  or an exhausted window can lose data. The sender does not report whether
  receivers processed a message; use an application reply for that.
- No encryption and no authentication. A receiver accepts up to 256
  sender sessions.

**Compare**

- :doc:`mudp`: no repair and no optional Windows feature. It also supports
  IPv6 groups.
- :doc:`udp`: one receiver for each transport.
- :doc:`tcp`: delivery is reliable for each receiver, and the sender needs a
  connection for each one. See :doc:`../guide/switch`.

Requirements
============

PGM has two separate prerequisites. Both must be met:

1. **The Windows feature.** Install **Message Queuing > Microsoft Message
   Queue (MSMQ) Server > Multicasting Support**. It adds the ``RMCAST``
   driver and the ``IPPROTO_RM`` protocol. The feature is not available on
   Windows Server Core. From an elevated PowerShell prompt, this command
   installs it, with the features that it depends on:

   .. code:: powershell

      Enable-WindowsOptionalFeature -Online -FeatureName MSMQ-Multicast -All -NoRestart

   On Windows Server, use ``Install-WindowsFeature`` with the name that
   ``Get-WindowsFeature *MSMQ*`` shows. Use
   ``Get-WindowsOptionalFeature -Online | Where-Object FeatureName -like 'MSMQ*'``
   to list the names on a client system. Listing and installing need
   elevation. A restart can be necessary. Without elevation, ``sc query
   rmcast`` shows whether the driver is present and running.

2. **An elevated sender.** Windows refuses to bind a PGM sender in a process
   that is not elevated. The error is ``WSAEACCES``, which LwMQ reports as
   ``0x8007271d``. An installed feature does not change this. Receivers
   usually run without elevation. Start senders, and tests that create
   senders, from an elevated terminal.

The selected interface and network must also support IPv4 multicast.
Neither the feature nor the sender access supplies a multicast path. See
:doc:`../guide/permissions`.

URI and Roles
=============

Use ``pgm://group:port``, for example ``pgm://239.255.42.99:5555``.
The group is IPv4 multicast. Select the interface with
``LMQ_TRANSPORTCONTROL_SETINTERFACE`` before opening, or let routing select
it.

Set exactly one of ``LMQ_TRANSPORTCREATIONFLAGS_SEND`` and
``LMQ_TRANSPORTCREATIONFLAGS_RECEIVE``. Duplex creation is rejected. Client
and server channel roles do not change multicast direction. For traffic
in both directions, use separate transports. Multiple senders and receivers
can use a group. A receiver accepts up to 256 sender sessions at a time and
drops an additional session until one ends. Receiver traffic follows each
sender's sequence; messages from different senders can interleave.

Network multicast is separate from channel fan-out. To post to a group,
use a 1:1 application channel. A PGM receiver or sender can also be an
ingress or egress port of a :doc:`forwarding channel <../guide/switch>`.

Buffer and Message Limits
=========================

Windows RMCAST limits a reassembled PGM record to **65,535 bytes** by
default. The usable LwMQ buffer is smaller because transport metadata also
uses record space. ``LmqQueryTransportBufferLimits()`` reports that usable
capacity. Query it before selecting the buffer size; creation rejects a
larger buffer.

LwMQ reads and caches this setting once per process:

.. code:: text

   HKEY_LOCAL_MACHINE\SYSTEM\CurrentControlSet\Services\RMCAST\Parameters
     MaxpacketSize    REG_DWORD

Values from **1 to 4,194,304 bytes** are valid. A configured record size
must also leave space for transport metadata. The transport writes a
diagnostic and uses the **65,535-byte default** if the value has one of
these problems:

- The key or the value is missing.
- The read fails.
- The type or the data size is incorrect.
- The value is zero or larger than 4,194,304.

**Keep the default.** LwMQ reads this value; it does not write it. If an
administrator changes it, **restart Windows** before using the new limit,
and use the **same value on all peers**. Reading the registry cannot confirm
that the running driver loaded a recent change. Restart LwMQ processes
after changing the configuration and completing the required reboot.

Winsock's advertised maximum message size does not expose the lower RMCAST
record limit. Use the LwMQ query to obtain the configured capacity.

The limit comes from security bulletin **MS08-036: Vulnerabilities in
Pragmatic General Multicast (PGM) Could Allow Denial of Service (950762)**.
**KB961605** describes the effect of that update on Message Queuing 3.0:
it does not deliver messages larger than 64 KB.

Fragmentation and Buffer Delivery
=================================

PGM network fragmentation does not remove the RMCAST record-size limit.
The protocol's ``OPT_FRAG_OFF`` and ``OPT_FRAG_LEN`` fields describe
fragments of a record; they do not permit a larger application record.
LwMQ delivers a complete transport buffer or discards it. A partial record
or one larger than the receiver's capacity is not delivered as a partial
buffer. Give receivers capacity for the records that senders use.

Control Codes
=============

Set options before opening; query an open transport:

- ``LMQ_TRANSPORTCONTROL_SETINTERFACE`` (``IN_ADDR``): local IPv4 interface
  address; zero lets routing select it.
- ``LMQ_TRANSPORTCONTROL_SETSENDRATE``: two ``ULONG`` values, the rate in
  Kbit/s (1 to 10,000,000), then the repair window in milliseconds
  (1 to 3,600,000). The resulting window size must fit a ``ULONG``.
- ``LMQ_TRANSPORTCONTROL_SETTTL`` (``ULONG``): sender TTL, from 1 to 255.
  The default is 1, for the local network.
- ``LMQ_TRANSPORTCONTROL_SETLINGERMS`` (``ULONG``): sender close wait for
  repairs, at most 60,000 milliseconds.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): group
  and port.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): these counters,
  in this order: received buffers, sent buffers, incorrect input, foreign
  input, receive errors, send errors, estimated losses, and sender activity.

Peer Wait and Loss
==================

A sender does not wait for receivers or report whether any listener is
present. Traffic sent before a receiver joins is not replayed to it.
A receiver waits for a sender, honoring receive-operation timeouts, and
returns to waiting when its last active sender is gone.

PGM repair is limited by the sender's retained repair window and network
conditions. A sender reset or exhausted repair window can lose data.
Complete buffers already received can remain queued. Repeated reception
after a restart is not confirmation that earlier traffic was delivered.

Topic-Based Pub/Sub
===================

Applications can use a topic frame followed by payload frames and filter
topics at each subscriber. One multicast feed can serve large subscriber
groups without a separate publisher send or TCP connection per recipient.
See :doc:`../guide/pub-sub` for the convention, scale, repair limits,
timing/skew, and access policy.

Performance Tips
================

* Experiment with ``LMQ_TRANSPORTCONTROL_SETSENDRATE`` to select the rate in
  Kbit/s and repair window in milliseconds. A larger repair window retains more
  data and consumes more sender resources. Assess recovery under the target loss.
* Give receivers enough buffers and processing capacity for bursts and repair
  traffic. Choose sender linger time to permit the required close-time repairs.
* Keep the default ``MaxpacketSize`` setting and query the usable buffer limit.
  Select the interface and TTL for the intended multicast scope. Coordinate the
  multicast network and test the expected receiver population.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the PGM application record and payload limits.
