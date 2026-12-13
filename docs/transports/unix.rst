*********************************
LwMQ Unix Domain Socket Transport
*********************************

The Unix domain socket transport connects processes on the same Windows
machine. It needs Windows 10 version 1803 or later. Standard users can use
it when the socket directory and file permissions permit access.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why Unix Domain Sockets?
========================

A Unix domain socket names its endpoint with a file path. Windows 10
version 1803 and later provide this socket family. The permissions of the
folder that holds the socket file control who can connect, so standard users
can use it without elevation.

**Use it when**

- Processes on one machine, including standard users, must communicate and
  the access policy is a folder permission.
- The application already uses this socket family on other platforms and
  keeps one addressing model.
- An independent client that follows the wire contracts in
  :doc:`transport-protocols` connects through a socket file.

**Strengths**

- No port, certificate, or firewall rule.
- Access control uses the folder ACL that the deployment already manages.
- A server removes its socket file on a normal close and can replace a stale
  file left by a stopped process.

**Limits**

- Same machine only. One server and one client for each endpoint.
- The path must fit in 107 UTF-8 bytes. The Linux abstract socket namespace
  is not supported.
- Use a socket path in an existing directory.

**Compare**

- :doc:`alpc` and :doc:`npipe`: operating system object names with a fixed
  set of permitted accounts.
- :doc:`ipc`: shared memory with the full feature set.
- :doc:`tcp` on the loopback address: the same machine, with a port and the
  Windows network stack.

URI Format
==========

Use ``unix://path``, where ``path`` is the path of the socket file, for
example ``unix://C:\ProgramData\MyProduct\channel.sock``. The transport
gives the path to Windows as it is. Windows accepts or refuses the path
when the socket is bound or connected, and the transport reports that
result. The path must fit in 107 UTF-8 bytes; non-ASCII characters can use
more than one byte each.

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

.. seealso::

   * :doc:`../guide/permissions` for checking access to a local endpoint.
