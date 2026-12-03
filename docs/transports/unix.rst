*********************************
LwMQ Unix Domain Socket Transport
*********************************

The Unix domain socket transport connects processes on the same Windows
machine. It needs Windows 10 version 1803 or later. Standard users can use
it when the socket directory and file permissions permit access.

URI Format
==========

Use ``unix://path``, where ``path`` is an absolute path with a drive
letter, for example ``unix://C:/ProgramData/MyProduct/channel.sock``.
Forward slashes and backslashes are accepted. The path must fit in 107
UTF-8 bytes; non-ASCII characters can use more than one byte each.

Relative paths, UNC and device paths, empty components, a trailing
separator, and ``.`` or ``..`` components are not accepted. Control
characters and ``< > : " | ? *`` after the drive are not accepted.
The Linux abstract socket namespace is not supported.

The server creates the socket file; the client connects to that path.
The parent directory must already exist. Use one server and one client
per endpoint.

Adding a Unix Domain Socket Transport
=====================================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"unix://C:/ProgramData/MyProduct/channel.sock",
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

Socket File and Security
========================

The socket file inherits permissions from its directory. A client needs
write access to connect. Use a directory whose ACL permits only the
accounts that need the endpoint. The transport does not add its own ACL.
An access-denied connection error is reported to the application.

A server removes its socket file on normal close. It can replace a stale
socket left by a stopped process. A live endpoint or a different kind of
file at the path prevents the server from opening. Do not use a socket
path for other application data.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. A server can query it after opening; a client must be connected.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

The local-address query returns ``LMQ_ADDRESS_FORMAT_UNIX`` and the socket
path. A connected client returns the path of its server. Statistics report
received buffers, sent buffers, invalid input, rejected connections, receive
errors, send errors, received bytes, and connection attempts.

Peer Loss
=========

The transport waits for a new peer after a connection is lost. A server
accepts another client, and a client retries its connection. Access errors
and other permanent failures are reported to the application.

Data in flight can be lost. Applications use acknowledgments, sequence
checks, and retry policy to establish which earlier sends were processed
and which require recovery after reconnection. Complete data already in a channel's
receive queue can remain available. Check send, receive, and disposal
results, and follow the raw-channel buffer ownership rules when using raw
access.

Performance Tips
================

* Compare buffer sizes and counts for the expected local message sizes.
  Include send/receive CPU use, bursts, and slow consumers.
* Compare application batching and process placement where the latency budget
  permits. Retain the required socket-file access permissions.

See :doc:`performance` for assessment methods and shared tuning guidance.
