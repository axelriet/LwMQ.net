******************
LwMQ TLS Transport
******************

The TLS transport connects LwMQ endpoints over TCP with Windows Schannel
TLS. The server presents a certificate, and clients validate it by default.
It supports message channels and raw buffer access.

TLS and :doc:`tls+rio` share the LwMQ TLS transport framing and can be peers.
Use :doc:`wss` framing for a WebSocket endpoint. Applications define their
request authorization policy in addition to TLS peer validation.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why TLS?
========

.. figure:: /diagrams/transports-tls-tls-validation.svg
   :alt: Server validation and encrypted transport. The server presents its certificate. The client validates it against the expected identity and trust settings. The connection carries encrypted LwMQ buffer traffic.
   :width: 280px
   :figclass: lwmq-diagram

TLS encrypts the TCP stream and lets the client verify the identity of the
server from its certificate. The transport uses Windows Schannel, so it
uses the certificates and trust settings of the system.

**Use it when**

- Data crosses links that you do not control: office networks, shared data
  centers, or the Internet.
- A policy requires encryption of data in transit.
- A client must verify that it talks to the genuine server. Clients validate
  the server certificate by default.

**Strengths**

- Confidentiality and integrity through authenticated encryption.
- TLS 1.2 by default, and TLS 1.3 on Windows 11 and Windows Server 2022 or
  later.
- Certificates and trust come from the Windows certificate infrastructure.

**Limits**

- The server needs a certificate and private key. Clients need a trust
  configuration, and the certificate name must match the name that the
  client expects.
- Each connection runs a TLS handshake. Encryption adds CPU and memory use.
- A client can present a certificate. A server does not request or validate
  client certificates. The adapter does not support session resumption,
  renegotiation, or TLS versions before 1.2.
- TLS does not decide who may send requests. The application authorizes
  them.
- The TCP limits apply: head-of-line blocking and one peer for each
  transport.

**Compare**

- :doc:`tcp`: a network that is isolated and trusted.
- :doc:`tls+rio`: the same protection through the RIO I/O path.
- :doc:`quic`: TLS 1.3 over UDP, in one handshake.
- :doc:`wss`: TLS with WebSocket framing for browsers and gateways.

Requirements
============

TLS requires Windows 10 version 1809, Windows Server 2019, or later.
TLS 1.3 requires a Schannel version that supports it, such as Windows 11
or Windows Server 2022. A supported Windows 10 system can use TLS 1.2.
The server account needs access to its certificate's private key, and
clients need the appropriate trust configuration.

URI and Roles
=============

Use ``tls://address:port``. Address and port syntax follow :doc:`tcp`,
including IPv4, bracketed IPv6, host names, and wildcard listener addresses.
Examples: ``tls://127.0.0.1:5555``, ``tls://[::1]:5555``, and
``tls://*:5555``.

Each transport accepts one peer at a time. A server listens. A client
connects, and tries again until the endpoint is available. The creation
flags select send, receive, or both.

Configuration
=============

Add the transport with ``LmqAddTransport()``. Set the certificate controls
on its transport handle before you open the channel. Use
``LmqQueryTransportBufferLimits()`` to check the selected size and counts.
TLS needs memory in addition to the payload buffers. Include that memory in
the process memory budget.

TLS Policy
==========

TLS 1.2 is the default minimum. The transport can use TLS 1.3 when the OS
supports it. Set ``LMQ_TRANSPORTCONTROL_SETMINIMUMTLSVERSION`` with a
``ULONG`` value of ``0x0303`` for TLS 1.2 or ``0x0304`` for TLS 1.3.
Other values are rejected. Requiring TLS 1.3 prevents connection to a
TLS 1.2-only endpoint.

Supported connections use authenticated encryption cipher suites. TLS
versions older than 1.2, renegotiation, and session resumption are not
supported by this adapter. A server does not request a client certificate.
Use network and application access controls to restrict clients where
required.

Server Certificate
==================

A server needs a certificate and its private key before the channel opens.
Set one of these controls; the last one set selects the certificate:

- ``LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEHASH`` takes
  ``LMQ_CERTIFICATEHASH``. Supply the certificate's SHA-1 thumbprint.
  An empty ``StoreName`` selects ``MY`` in the current user's store.
  ``LMQ_CERTIFICATEHASH_FLAG_MACHINE_STORE`` selects the machine store.
- ``LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEPKCS12`` takes
  ``LMQ_CERTIFICATEPKCS12``: a PKCS#12/PFX blob, its byte length, and an
  optional UTF-8 password. The call copies the blob and password, so they
  need not remain valid afterward.

The server account needs access to the private key. PKCS#12 credentials
use temporary private-key storage for the server account, which is removed
when the transport closes. Configure certificate trust separately.

The open reports credential errors:

- ``CRYPT_E_NOT_FOUND`` for a missing thumbprint.
- An import error for an incorrect blob or password.
- ``SEC_E_NO_CREDENTIALS`` when no usable certificate and private key are
  available.

Server Validation
=================

Clients validate the server certificate by default: its trust chain,
server-authentication use, name, and validity period. Configure
``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEVALIDATION`` with
``LMQ_CERTIFICATEVALIDATION`` before opening:

- ``ServerName`` is the expected certificate name and the server name
  indication (SNI). If it is empty, validation uses the resolved numeric
  address. Set this field when the certificate is issued to a DNS name.
- ``LMQ_CERTIFICATEVALIDATION_FLAG_REVOCATION_CHECK_END_CERT`` requests a
  revocation check for the server certificate.
- ``LMQ_CERTIFICATEVALIDATION_FLAG_REVOCATION_CHECK_CHAIN`` requests
  revocation checks for the certificate chain.
- ``LMQ_CERTIFICATEVALIDATION_FLAG_NO_VALIDATION`` accepts any certificate.
  Use it only in controlled tests. It removes server authentication and
  must not be used for production connections.

A certificate validation error causes a transport failure. The transport
does not try the connection again. Examples include
``CERT_E_UNTRUSTEDROOT``, ``CERT_E_CN_NO_MATCH``, and ``CERT_E_EXPIRED``.
Connection retries do not repair an incorrect certificate or trust
configuration.

A revocation check can fail because the revocation server is not
available (``CRYPT_E_REVOCATION_OFFLINE``). The client then refuses the
connection and connects again at the connection retry interval. The
retrieval of revocation data stops at the handshake timeout. During the
retrieval, a close of the transport can wait until that timeout.

See :ref:`transport-certificates` for certificate requirements, store
permissions, and test setup.

Client Certificate
==================

A client presents a certificate when its server requests one. Set one of
these controls before opening; the last certificate control set selects the
certificate, for the role of the control:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEHASH`` takes
  ``LMQ_CERTIFICATEHASH``: the SHA-1 thumbprint of a certificate with a
  private key in a system store.
- ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEPKCS12`` takes
  ``LMQ_CERTIFICATEPKCS12``: a PKCS#12/PFX blob and an optional UTF-8
  password. The call copies both.

A client that sets no certificate presents none. A server does not use a
client certificate: it needs a server certificate. The open of a server with
only a client certificate fails with ``SEC_E_NO_CREDENTIALS``. The open of a
client reports the credential errors that are listed for the server
certificate. An LwMQ server does not request a client certificate, so the
control serves connections to servers that do, such as a web server
that requires mutual TLS.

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

TLS also supports:

- ``LMQ_TRANSPORTCONTROL_SETMINIMUMTLSVERSION`` (``ULONG``).
- ``LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEHASH``
  (``LMQ_CERTIFICATEHASH``).
- ``LMQ_TRANSPORTCONTROL_SETSERVERCERTIFICATEPKCS12``
  (``LMQ_CERTIFICATEPKCS12``).
- ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEHASH``
  (``LMQ_CERTIFICATEHASH``).
- ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEPKCS12``
  (``LMQ_CERTIFICATEPKCS12``).
- ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEVALIDATION``
  (``LMQ_CERTIFICATEVALIDATION``).

Statistics report received buffers, sent buffers, invalid input, rejected
connections, receive errors, send errors, received bytes, and connection
attempts. These counters are diagnostics, not delivery acknowledgments.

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

A new connection is subject to certificate validation and the configured
TLS policy. Correct permanent certificate errors before recreating a failed
transport.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Reuse connections when the application permits it. Measure handshake and
  certificate-validation cost separately from steady traffic.
* Compare buffer counts and application batching with the expected encrypted
  payloads. Keep certificate validation and the required security policy enabled.
* The underlying TCP connection can use the DCTCP/ECN and network adapter
  settings described in :doc:`performance`. Coordinate them with the network
  operator and include competing traffic in the assessment.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the framing carried inside the TLS connection.
