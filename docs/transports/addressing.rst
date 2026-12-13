#####################################
Network Names and Connection Recovery
#####################################

Network descriptors can use a numeric address or a host name. Choose an
explicit numeric interface address when testing one adapter or fabric.
Use a host name when connection attempts should follow the address currently
published for a service. See :doc:`index` for the available transports.

Names That Follow Address Changes
=================================

TCP, TCP+RIO, TLS, TLS+RIO, QUIC, WS, WSS, UDP, UDP+RIO, XDP, and RDMA retain
supported host names for later connection attempts. Use a decimal port from
1 through 65,535 and an ASCII host name with these properties:

* At most 103 characters.
* Letters, digits, hyphens, periods, and underscores only.
* At least one letter.

These retained names resolve to IPv4 addresses. Numeric IPv4 and supported
numeric IPv6 descriptors keep their usual transport behavior. Other names,
and descriptors that use a service name for the port, must resolve when
the descriptor is parsed. They resolve one time. For WebSockets, the path
of the URI stays the WebSocket request target.

You can configure a client before a retained name resolves. The client
tries again until the peer is available. At each later connection attempt,
it resolves the name again. A successful connection keeps its address for
the life of that connection. When a later lookup fails, the client can try
the last address that resolved. A DNS change has an effect on the next
connection attempts. A live session keeps its address.

.. figure:: /diagrams/transports-addressing-01.svg
   :alt: Names That Follow Address Changes. A connection uses the resolved address until loss. A retry resolves the name again and can use the last address if lookup fails.
   :width: 1623px
   :figclass: lwmq-diagram

Listener and Adapter Constraints
================================

A transport waits for its local address, interface, or adapter, however long
that takes. This holds for a one-to-one server and for a multi-peer listener on
TCP, TCP+RIO, TLS, TLS+RIO, WS, WSS, QUIC, Hyper-V sockets, or Bluetooth, and
for a server or receiver on UDP, UDP+RIO, multicast UDP, XDP, PGM, RDMA, or
LLDP. When the address is not there as the channel opens, because there is no
network adapter, the network is down, no adapter has the local address, the
adapter driver is being updated, or the Bluetooth radio is missing or turned
off, the open succeeds and the transport listens, binds, or opens its adapter
when the address appears. A PGM sender waits for its interface in the same way.
A client waits for the network and connects when it is there.

A transport also recovers when the adapter goes away and comes back while the
channel is open: the server listens again, the datagram transports bind a new
socket (and join the multicast group again), XDP opens its data path again on
the interface that has the address, and a PGM transport creates its socket
again. An RDMA transport whose adapter or NetworkDirect provider is lost, for
example when a driver update stops the provider, releases its queue pair,
completion queue, memory registrations, and adapter, waits for an adapter that
serves its address, and connects again. The RDMA transport releases its
NetworkDirect objects as soon as the system announces the removal or the
disabling of its adapter. A datagram that the datagram transports (UDP, UDP+RIO, MUDP,
MUDP+RIO) or a PGM sender send while their socket is being replaced is
discarded. A call that waits for the connection
keeps waiting, and the buffers that were in flight on the lost connection are
discarded. A transport that a listener created for a connection ends with that
connection. A new destination address must remain reachable through the adapter
and provider that the transport selects. Configure the intended fabric and use
explicit addresses when adapter selection matters.

A port already in use, a missing credential, a missing PGM multicast feature,
or a PGM sender without elevation makes the open fail. A host-name change does
not rebind an open listener. A wildcard bind can serve several local
interfaces where the transport supports it.

XDP sizes its frames for an MTU of 1500 bytes when the interface is not there
at open, and keeps waiting if the MTU of the interface that appears cannot
carry the buffers of the transport. XDP and UDP retain their datagram loss
behavior. See :doc:`rdma` and :doc:`xdp` for their provider and interface
limits.

Certificate Names
=================

Endpoint discovery and certificate validation both need configuration.
For TLS, TLS+RIO, and QUIC, set the expected certificate name with
``LMQ_TRANSPORTCONTROL_SETCLIENTCERTIFICATEVALIDATION`` when the certificate
is issued to a DNS name. With no explicit name, validation uses the resolved
numeric address. Preserve validation when a name resolves to a new address.
WSS uses the host name in its URI for the default certificate name.

Applications authenticate the selected endpoint and authorize its requests.
Protect the DNS and locator configuration appropriate to the deployment.
See :doc:`tls`, :doc:`quic`, and :doc:`wss` for credential requirements.

Application Recovery
====================

Reconnect permits new traffic after peer loss. In-flight data can be lost,
and complete data already received can remain queued. A successful local
post or raw send establishes the API ownership transfer; application replies
establish what a peer processed.

Include request identifiers, sequence numbers, deadlines, and a retry policy
where the application needs recovery. Make repeated commands safe to process,
or detect duplicates. Use the channel failure and transport statistics to
distinguish an absent peer from a permanent local failure.

A locator query or resolved route is a snapshot. Refresh it when the directory
changes, a send fails, or an application reply times out. An immutable route
keeps the path selected when it was resolved. See :doc:`../guide/locator` and
:doc:`../guide/locator-switch-scenarios` for service and alternate-path use.

.. seealso::

   * :doc:`../guide/reliability`
     for handling an unknown result after a connection ends.
