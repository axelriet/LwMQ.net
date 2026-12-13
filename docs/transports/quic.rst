*******************
LwMQ QUIC Transport
*******************

The QUIC transport connects LwMQ endpoints over UDP with QUIC and TLS 1.3.
It uses MsQuic with Windows Schannel. The server presents a certificate,
and clients validate it by default. Message channels and raw buffer access
are supported.

This adapter requires a LwMQ QUIC peer. It interoperates with LwMQ QUIC
endpoints. Encryption does not supply
an application's authorization policy.

.. list-table::
   :widths: 22 78

   * - Implementation
     - External transport adapter (:ref:`external-transport-adapters`)
   * - Adapter file
     - ``lwmq-transport-adapter-1-0-QUIC.dll``
   * - Location
     - ``%SystemRoot%\System32\LwMQ``

Why QUIC?
=========

QUIC (RFC 9000) is a transport protocol that runs over UDP and includes
TLS 1.3 in its connection handshake. Windows applications use it through
MsQuic. The adapter delivers LwMQ buffers reliably and in order, encrypted,
as :doc:`tls` does, with UDP underneath.

**Use it when**

- The link needs encryption and the application runs on Windows 11, Windows
  Server 2022, or later.
- Connection setup time matters. QUIC combines the transport handshake and
  the TLS 1.3 handshake, which takes fewer round trips than a TCP handshake
  followed by a TLS handshake.
- The network permits UDP on the chosen port.

**Strengths**

- TLS 1.3 on every connection. Clients validate the server certificate by
  default.
- The QUIC implementation runs in user mode in ``msquic.dll``.

**Limits**

- Windows 11 and Windows Server 2022 or later. The adapter is unavailable on
  Windows 10.
- Both ends use the LwMQ QUIC adapter, with ``msquic.dll`` installed.
- The network and firewall must pass the UDP endpoint. Some networks limit
  UDP.
- A server does not request a client certificate. No QUIC DATAGRAM delivery.
  One peer for each transport.

**Compare**

- :doc:`tls`: runs on Windows 10, uses TCP, and its adapter pairs with
  :doc:`tls+rio`.
- :doc:`tcp`: no encryption.
- :doc:`udp`: no retransmission and no encryption.

Requirements
============

The bundled Schannel build requires Windows 11 or Windows Server 2022,
or later, for TLS 1.3. This QUIC adapter is unavailable on Windows 10.
TLS, TLS+RIO, and WSS can use TLS 1.2 on supported Windows 10 versions.

QUIC requires ``msquic.dll``. The runtime installer places it at:

.. code:: text

   %SystemRoot%\System32\LwMQ\msquic.dll

For application-local deployment, place it in an ``LwMQ`` subdirectory next
to ``api-lwmq-messaging-1-0.dll``, or beside that DLL. Do not copy a generic
``msquic.dll`` directly into System32. Other products can use a different
version.

A missing DLL makes QUIC creation or a buffer-limit query fail with
``HRESULT_FROM_WIN32(ERROR_MOD_NOT_FOUND)``. An unsupported TLS stack also
prevents QUIC opening; these requirements do not apply to unrelated
transports.

URI and Roles
=============

Use ``quic://address:port``. Address syntax follows :doc:`tcp`: IPv4,
bracketed IPv6, or a host name. A server can use a wildcard address and
request an assigned port. A client needs a destination port. The network
and firewall must permit the selected UDP endpoint.

Examples: ``quic://127.0.0.1:5555``, ``quic://[::1]:5555``, and
``quic://*:5555``.

Each transport has one peer at a time. A server listens and a client
connects. The creation flags select send, receive, or both. Configure the
certificate before opening the channel.

Buffer Configuration
====================

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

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

A certificate validation error is reported as a transport failure. Examples include ``CERT_E_UNTRUSTEDROOT``,
``CERT_E_CN_NO_MATCH``, and ``CERT_E_EXPIRED``. Connection retries do not
repair an invalid certificate or trust configuration.

.. _transport-certificates:

Getting a Certificate
=====================

A server certificate needs:

- A chain to a root that clients trust, such as the organization's PKI or
  a public certificate authority.
- A Subject Alternative Name that matches the client's ``ServerName``,
  or the numeric address if the client leaves that field empty.
- Server Authentication enhanced key usage (``1.3.6.1.5.5.7.3.1``) and
  a validity period that includes the current date.
- A supported RSA or ECDSA private key that the server account can use.

For a store certificate, use ``Cert:\CurrentUser\My`` for the server
account, or ``Cert:\LocalMachine\My`` with
``LMQ_CERTIFICATEHASH_FLAG_MACHINE_STORE``. To grant access to a machine
certificate's key, use **All Tasks > Manage Private Keys** in
``certlm.msc``. Changing machine key permissions requires administrative
rights. Grant the server account access to the private key it uses.

List user certificates and thumbprints with:

.. code:: powershell

   Get-ChildItem Cert:\CurrentUser\My | Format-List Subject, Thumbprint, NotAfter, HasPrivateKey

For controlled tests, create a self-signed certificate in the current user's
store. This does not require elevation:

.. code:: powershell

   New-SelfSignedCertificate -DnsName server.example.com `
                             -CertStoreLocation Cert:\CurrentUser\My `
                             -KeyAlgorithm ECDSA_nistP256 `
                             -NotAfter (Get-Date).AddYears(1) `
                             -TextExtension @("2.5.29.37={text}1.3.6.1.5.5.7.3.1")

The certificate is not trusted by default. In a test environment, export
the public certificate and import it into the test client's trusted roots:

.. code:: powershell

   Export-Certificate -Cert Cert:\CurrentUser\My\<thumbprint> -FilePath server.cer
   Import-Certificate -FilePath server.cer -CertStoreLocation Cert:\CurrentUser\Root

Trusting a root changes the client's security policy. Limit this setup to
the intended test accounts and remove the test certificate afterward.
Use ``Export-PfxCertificate`` to produce a PKCS#12 file when its key is
exportable. Protect that file and its password as private-key material.

The performance tools accept certificate options. These examples select
endpoints and test parameters; they are not performance recommendations:

.. code:: text

   server_lat quic://*:5555 64 100000 -cert <thumbprint> [-machine]
   client_lat quic://server.example.com:5555 64 100000 -servername server.example.com

``SEC_E_NO_CREDENTIALS`` means that usable credentials are unavailable.
``E_ACCESSDENIED`` can indicate private-key access failure.
``CERT_E_UNTRUSTEDROOT`` identifies a trust-chain problem,
``CERT_E_CN_NO_MATCH`` a name mismatch, and ``CERT_E_EXPIRED`` a validity
period error. Correct the certificate or trust configuration.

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

QUIC also supports these controls before opening:

- ``LMQ_TRANSPORTCONTROL_SETHEARTBEATINTERVALMS`` (``ULONG``): keep-alive
  interval in milliseconds.
- ``LMQ_TRANSPORTCONTROL_SETPEERTIMEOUTMS`` (``ULONG``): peer idle timeout
  in milliseconds.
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

Heartbeat and peer-timeout values range from 1 to 86,400,000 milliseconds.
The heartbeat interval must be smaller than the peer timeout. If it is not,
``LmqOpenChannel()`` fails with ``E_INVALIDARG``. Make the timeout longer
than several heartbeat intervals and the pauses that you expect in the
deployment. A short timeout can disconnect a busy or paused peer.

Statistics report received buffers, sent buffers, invalid input, rejected
connections, lost connections, failed or canceled sends, received bytes,
and connection attempts, in that order.

Peer Loss
=========

The transport waits for a new peer after a connection is lost. A server
serves one connection at a time: it refuses other connection attempts until
its peer is lost, and a refused client keeps retrying. After a loss, a server
accepts another client, and a client retries its connection. Access errors
and other permanent failures are reported to the application.

Data in flight can be lost. Applications use acknowledgments, sequence
checks, and retry policy to establish which earlier sends were processed
and which require recovery after reconnection. Complete data already in a channel's
receive queue can remain available. Check send, receive, and disposal
results, and follow the raw-channel buffer ownership rules when using raw
access.

A new connection uses TLS 1.3 and certificate validation. A server does not
request a client certificate. QUIC DATAGRAM delivery is not supported by this
adapter.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Reuse connections when suitable. Measure connection setup and TLS handshake
  separately from established-connection traffic.
* Compare buffer counts and payload sizes with the actual loss, RTT, and CPU
  load. Assess the UDP path and NIC settings in :doc:`performance`.
* Select keepalive and idle-timeout controls for the required liveness policy.
  Include their traffic and reconnect costs in the assessment. Preserve peer
  certificate validation.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the LwMQ stream preamble and frame layout over QUIC.
