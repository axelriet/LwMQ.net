**********************
LwMQ UDP+RIO Transport
**********************

UDP+RIO uses Windows Registered I/O (RIO) for UDP unicast. It can be a peer
of :doc:`udp` or :doc:`xdp` within their configuration limits. Message
channels and raw buffer access are supported.

URI and Requirements
====================

Use ``udp+rio://address:port``. Address syntax and roles follow :doc:`udp`.
The Winsock provider must support Registered I/O. There is no fallback to
the UDP adapter; select ``udp://`` if RIO is unavailable.

Adding a UDP+RIO Transport
==========================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"udp+rio://127.0.0.1:5555",
                                1400,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

The path-MTU and fragmentation considerations are those of :doc:`udp`.
Use application protocols for the required loss handling and data protection.

Control Codes
=============

Controls and the statistics layout are the same as :doc:`udp`.

Peer Loss and Delivery
======================

The transport waits for a peer at startup and after peer loss. A timeout
can indicate a stopped peer, interrupted network, or delayed traffic.
Receive and raw-buffer waits honor the caller's timeout.

A server accepts the most recent client handshake: a new client replaces
the current peer, and the previous session ends. The handshake is not
authenticated; restrict the server port to trusted senders with firewall
policy.

UDP does not provide flow control or retransmission. Input can be lost when
the network drops it or receive resources are unavailable. Complete buffers
already received can remain queued. Delivery follows receive-queue order;
late or duplicate datagrams are not reordered or suppressed. Loss counters
are estimates, not confirmation that all other data arrived. Reconnection does not
replay lost data.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Compare ``udp://`` and ``udp+rio://`` with the same datagram sizes, send
  rate, buffer counts, and loss measurement. Account for registered-buffer memory.
* Keep datagrams within the path MTU when possible. Before you increase
  receive capacity, monitor memory use, loss, and receiver processing delays.
* Assess application pacing, RSS, interrupt moderation, and CPU placement. RIO
  resource limits and available receive capacity still constrain sustained load.

See :doc:`performance` for assessment methods and shared tuning guidance.
