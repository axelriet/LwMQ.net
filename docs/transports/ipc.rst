******************
LwMQ IPC Transport
******************

The IPC transport is regular shared-memory IPC. It connects processes on
the same Windows machine through shared memory. It supports message
channels, raw buffer access, all send queue types, barriers, and
forwarding. For single-frame messages between trusted processes in the same
Windows session, see :doc:`ipc-direct`.

.. mermaid::

   flowchart LR
       A["Process A<br/>channel and send queues"] <-->|"transport buffers"| W["Shared memory<br/>of the endpoint"]
       W <-->|"transport buffers"| B["Process B<br/>channel and receive queue"]

Each peer maps the same shared memory. Message channels encode messages
into the transport buffers. Raw channels use the buffers directly.

Requirements
============

Both processes run under the same Windows account, at medium integrity or
higher. They can communicate across Windows sessions. An ordinary desktop
token can use IPC.

A service and its IPC clients must use the same account. For
communication between different accounts, select ALPC or named pipes and
configure the endpoint permissions. A LocalSystem switch can use IPC only
with LocalSystem clients. See :doc:`../guide/permissions`.

Shared memory gives both peers access to the payload bytes. The peer, and
each process that can open the endpoint, are in the data trust boundary.
Validate received lengths and application fields before you use them.

URI and Roles
=============

Use ``ipc://address[:port]``. The address has fewer than 120 characters,
without the scheme and the optional port. The last colon separates the
port. An address in square brackets can contain colons, as an IPv6 address
does. A colon that comes before a bracket or a percent sign is part of the
address. The optional port is a decimal number from 1 to 65,535, with no
sign and no blanks. Different ports identify different endpoints.

Choose a name that is unique to the application, such as
``ipc://company/product/channel:1234``. This descriptor names the IPC endpoint;
the transport does not create a file.

The server creates the endpoint and the client opens it. A client tries
again until the server is available, so either process can start first.
The creation flags select send, receive, or both. The roles do not change
the directions.

An endpoint serves one client at a time. A second client that opens an
endpoint in use is rejected with ``HRESULT_FROM_NT(STATUS_RESOURCE_IN_USE)``.

Buffer Configuration
====================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"ipc://company/product/channel:1234",
                                65536,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

Use at least two buffers for each enabled direction. Set the count for a
disabled direction to zero. A restarted server must use the same buffer size
and counts as the server it replaces.

The buffer size of the server applies to both endpoints. A client with a
larger buffer size gets buffers of the server's buffer size rounded up to a
multiple of 64 bytes.

Control Codes
=============

Set ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` before
opening the channel. Its input is a ``ULONG`` retry interval of at least
1 millisecond.

Peer Loss
=========

The transport waits for another peer after the connected process closes or
exits. Data in flight can be lost. Complete messages already in the channel's
receive queue can remain available. Reconnection does not replay lost data.

Raw Buffer Ownership
====================

Return an unused send buffer with ``LmqRawChannelDisposeBuffer()``. This
does not send an empty buffer. A received buffer remains readable until it
is disposed of. Follow the raw-channel API's serialization and ownership
requirements.

Check the disposal result before you use data that you copied from a
received buffer. ``S_FALSE`` means that the connection was lost. Discard
the data. For example, copy text when you hold the buffer, dispose of the
buffer, and print the copy only if disposal returns ``S_OK``.

Use matching LwMQ runtime versions at both endpoints.

Performance Tips
================

* Experiment with shared-buffer size and send/receive counts. Account for
  total shared memory across all channels and peers, and measure slow receivers.
* Keep raw-buffer hold times short. Check the disposal result before using
  received contents that the IPC validity contract makes conditional.
* Compare process and worker placement on NUMA systems. Measure bursts and
  idle-to-first-buffer latency as well as sustained traffic.

See :doc:`performance` for assessment methods and shared tuning guidance.
