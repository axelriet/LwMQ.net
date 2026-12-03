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

.. mermaid::

   flowchart LR
       C["Configure client: worker.example:5555"] --> W["Wait for address and peer"]
       W --> A["Connected session at address A"]
       A -->|"Connection lost"| R["Resolve name for retry"]
       R --> B["Connect at current address B"]
       R -->|"Lookup fails; prior address exists"| P["Retry prior address"]

Listener and Adapter Constraints
================================

A listener needs a usable local address when its channel opens. An unavailable
local address, a port already in use, or a missing credential can make open
fail. A wildcard bind can serve several local interfaces where the transport
supports it. A host-name change does not rebind an open listener.

RDMA selects its adapter when the transport opens. A new destination address
must remain reachable through that selected adapter and provider. Configure
the intended fabric and use explicit addresses when adapter selection matters.

XDP needs a resolved destination and a usable route and interface at the first
open. Later retries keep that selected interface. Choose an address whose
changes remain reachable through it. XDP and UDP retain their datagram loss
behavior. See :doc:`rdma` and :doc:`xdp` for their provider and interface limits.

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
