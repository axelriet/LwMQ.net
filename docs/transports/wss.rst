*******************************
LwMQ Secure WebSocket Transport
*******************************

WSS is WebSocket over TLS. It is a compatibility option for secure
WebSocket applications or gateways. Raw buffer compatibility and message
channel requirements are the same as :doc:`ws`. WSS and the native
:doc:`tls` transport cannot be peers.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why Secure WebSocket?
=====================

WSS is WebSocket over TLS. It combines the compatibility of :doc:`ws` with
the encryption and server authentication of :doc:`tls`. Browsers normally
require ``wss://`` for pages that they load over HTTPS.

**Use it when**

- A browser application, a gateway, or a reverse proxy needs a WebSocket
  connection and the data needs protection.
- Port 443 is the only port that the network permits.

**Strengths**

- Encryption and integrity with Windows Schannel.
- Clients validate the server certificate by default.
- The default port is 443.

**Limits**

- The server needs a certificate and private key, and clients need a
  trusted chain with a matching name.
- WSS and the native :doc:`tls` transport cannot be peers. The framing
  differs.
- The limits of :doc:`ws` apply, including the Upgrade deadlines. The
  deadlines include the TLS handshake.
- TLS does not authorize requests. The application defines its access
  policy.

**Compare**

- :doc:`tls`: native framing between LwMQ endpoints.
- :doc:`ws`: no encryption, for trusted networks.

URI and Requirements
====================

Use ``wss://address:port/path?query``. The default port is 443 and the
default path is ``/``. Address, path, query, descriptor length, and role
rules follow :doc:`ws`. The HTTP Upgrade limits, the ``Origin`` policy,
and the Upgrade deadlines also follow :doc:`ws`; for WSS the deadlines
include the TLS handshake. For example:

.. code:: text

   wss://server.example.com:443/lwmq
   wss://[::1]:5555/lwmq

WSS uses Windows Schannel and has the same Windows and TLS version
requirements as :doc:`tls`. WebSocket support uses the Windows WebSocket
Protocol Component.

Certificates and Controls
=========================

The server needs a certificate with its private key before the channel
opens. Certificate hash, PKCS#12, expected server name, and minimum TLS
version controls follow :doc:`tls`. Clients validate server certificates
by default. Use a certificate whose name matches the expected name and
whose chain is trusted by the client. Disabling validation is for
controlled tests only.

A client presents a certificate to a server that requests one when the
application sets ``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEHASH`` or
``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEPKCS12`` before opening. See
"Client Certificate" in :doc:`tls`.

TLS does not supply application authorization. Restrict endpoint access
according to the application's policy. The common controls, statistics,
forwarding constraints, and peer-loss behavior are described on :doc:`ws`.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Reuse connections when suitable. Measure HTTP upgrade, TLS handshake, and
  certificate validation separately from established-connection traffic.
* Compare batch sizes and buffer counts within the queried payload limits.
  Preserve peer validation and assess the actual interoperating client's behavior.
* WSS supplies a compatibility path. Its TCP connection can use the settings in
  :doc:`performance`, including DCTCP/ECN on a configured data-center network.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :ref:`transport-certificates`
     for server credentials and validation of the server name.
   * :ref:`scenario-websocket-console`
     for a browser client connected to a Windows service.
