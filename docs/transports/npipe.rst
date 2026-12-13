*************************
LwMQ Named Pipe Transport
*************************

The named pipe transport connects Windows processes locally or through
Windows remote named pipe access. It supports message channels and raw
buffer access.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why Named Pipes?
================

A named pipe is the Windows facility for stream communication between
processes. It works on one machine and, through Windows file sharing (SMB),
between machines. It uses Windows accounts and Windows authentication.

**Use it when**

- Both ends are Windows systems in a domain or workgroup that an
  administrator manages, and the deployment already permits the Windows
  remote access that named pipes use.
- One transport must serve local and remote clients. A server accepts only
  local clients by default; ``npipe://*/name`` opens it to remote clients.
- A service and a management tool run under different accounts. The endpoint
  permits the creating user, LocalSystem, and Administrators.

**Strengths**

- One address form for local and remote use.
- Remote access follows Windows authentication and endpoint permissions.
- The server does not impersonate clients. It can identify a client and
  cannot act as that client.

**Limits**

- Windows peers only.
- Remote use depends on SMB reachability, the firewall, authentication, and
  the load of the server.
- Low-integrity processes cannot write to the endpoint.
- One peer at a time.

**Compare**

- :doc:`alpc`: local only, with no remote path to configure.
- :doc:`tcp` and :doc:`tls`: peers on other platforms, and links that do not
  use SMB. Use TLS where the data needs encryption.
- :doc:`ipc`: shared memory for processes under the same account.

URI and Roles
=============

Use ``npipe://name`` for a local endpoint or ``npipe://host/name`` for a
remote client. ``.`` names the local host. The endpoint name has at most
100 characters, and the host has at most 63. Backslashes and additional
slashes are not accepted.

By default, a server accepts only local clients. To accept remote clients,
use ``npipe://*/name``. Remote access also depends on Windows networking,
authentication, firewall configuration, and endpoint permissions.

A server owns the name and accepts one peer at a time. A client tries
again until that server is available and free. The creation flags select
the directions.

Adding a Named Pipe Transport
=============================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"npipe://example",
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

Security
========

The endpoint permits its creating user, LocalSystem, and Administrators.
Low-integrity processes cannot write to it. The transport does not
impersonate clients. A client connects at identification level
(``SECURITY_IDENTIFICATION``): the server can identify the client, and
cannot impersonate it. Access-denied errors are reported to the caller.

Use remote access only when it is necessary. Limit access through the
Windows security configuration of the deployment.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. Available as soon as the transport is open, for both roles.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

The local-address query identifies the named pipe endpoint. Statistics
report received buffers, sent buffers, invalid input, rejected connections,
receive errors, send errors, received bytes, and connection attempts.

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

* Compare local and remote named-pipe paths separately. A remote path also
  depends on the network, SMB configuration, and the server's load.
* Experiment with buffer counts and application batching for the expected
  message sizes. Include slow consumers and connection restart.
* Preserve the deployment's pipe permissions and SMB security settings during
  performance assessment.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`scenario-service-desktop`
     for connecting a service in Session 0 to applications in desktop sessions.
