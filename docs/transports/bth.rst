*********************************
LwMQ Bluetooth RFCOMM Transport
*********************************

The Bluetooth RFCOMM transport connects two computers through their
Bluetooth radios. It carries message channels and raw buffer access over
one RFCOMM stream, with the same buffer framing as the :doc:`tcp` transport.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why Bluetooth RFCOMM?
=====================

RFCOMM is the Bluetooth serial-port protocol. Windows exposes it through
Windows Sockets (``AF_BTH``, ``BTHPROTO_RFCOMM``). The link is a reliable,
ordered byte stream between two paired radios. It needs no IP network, access
point, or cable.

**Use it when**

- Two Windows computers are close to each other and share no network.
- A computer reaches another computer through a link that an administrator
  controls with a Bluetooth pairing.
- A service must be found by a service identifier and not by a fixed port.

**Strengths**

- Authentication and encryption of the link are always on. The transport
  does not open an unauthenticated or unencrypted connection.
- A server publishes its service in the Service Discovery Protocol (SDP)
  database of its radio. A client names the service by its identifier, and
  Windows resolves the RFCOMM channel.
- No elevation. See :doc:`../guide/permissions`.
- The same message and raw channel API as the other transports, including
  listeners that serve several peers.

**Limits**

- A Bluetooth radio on each computer, and a pairing between the two radios
  that is made in Windows before the connection.
- Classic Bluetooth (BR/EDR) RFCOMM. Bluetooth LE devices that offer only GATT
  services are not reachable.
- A computer has at most 30 RFCOMM server channels. Every service that
  listens shares them.
- The throughput and the range are those of the radio and the environment.
  The transport does not repair a lost link: see `Peer Loss`_.
- An RFCOMM link carries one stream. A listener that serves several peers
  uses one link for each peer.

**Compare**

- :doc:`tcp` and :doc:`tls`: need an IP network.
- :doc:`hvsocket`: needs a Hyper-V host and guests.
- :doc:`lldp`: needs one Ethernet link.

Requirements
============

Each computer needs a Bluetooth radio with a Windows driver that supports
RFCOMM through Windows Sockets, and the radios must be paired. Pair them in
**Settings > Bluetooth & devices**. The transport does not start a pairing
itself. Windows can ask the user to pair a device that connects and is not
paired yet; the connection succeeds only when the pairing is accepted. Peers
must implement the framing in :doc:`transport-protocols` and agree on their buffer
contents. They can use the LwMQ API or an independent client implementation.

URI Format
==========

Use ``bth://radio/service``.

The *radio* part is:

- ``*``: for a server, any radio. Windows selects the radio. A client cannot
  use ``*``.
- Twelve hexadecimal digits without separators, for example
  ``5CF3707F3F17``: the address of a radio. For a server, the radio that
  has the address. For a client, the radio of the server. Upper and lower
  case digits are accepted.

The *service* part is the service class identifier, a GUID in the
hyphenated format. Braces are optional. The all-zero GUID is not accepted.
Both peers use the same GUID. Create a GUID for each application service.

Examples:

.. code-block:: text

   bth://*/7b5f459d-0a47-4c24-9c1e-3e2a5a68de71
   bth://5CF3707F3F17/7b5f459d-0a47-4c24-9c1e-3e2a5a68de71
   bth://5CF3707F3F17/{7b5f459d-0a47-4c24-9c1e-3e2a5a68de71}

The scheme is lowercase. A descriptor with another form of the radio part,
for example a name or an address with colons, or with data after the
service, is rejected. A server receives its RFCOMM channel from Windows. A
descriptor does not carry a channel number.

Server and Client Roles
=======================

A server opens an RFCOMM listening socket on the radio, and Windows assigns
a free channel. The transport registers the service identifier and the
channel in the SDP database of the radio, and it removes the registration when
the transport closes or when the open fails. A client asks the radio of the
server for the channel of the service identifier, connects, and exchanges the
preamble that :doc:`transport-protocols` describes.

Each transport has one peer at a time. A listener, created with the
multi-peer channel types, accepts a link for each peer. See
:doc:`../guide/channel-types`. Send, receive, and duplex directions are
independent of the listening and connecting roles.

Adding a Bluetooth Transport
============================

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"bth://*/7b5f459d-0a47-4c24-9c1e-3e2a5a68de71",
                                65536,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. Each encoded message must fit in a
transport buffer, including its metadata. A message is sent as one unit; the
transport does not split a message over several buffers. See :doc:`index` for
buffer configuration.

Security
========

Before it binds, listens, or connects, the transport sets the RFCOMM
authentication and encryption options on the socket (``SO_BTH_AUTHENTICATE``
and ``SO_BTH_ENCRYPT``). When the options are not available, the transport does
not open. The link key that the pairing created protects the traffic. The
buffer contents are not otherwise authenticated: the pairing is the access
control. Pair only the radios that are allowed to take part, and remove the
pairing of a radio that is no longer allowed.

Every device that is paired with the computer is a valid peer, whatever it was
paired for. The transport does not filter peers by device. A one-to-one server
accepts the first valid peer. An application that must restrict the peers uses
a listener channel, which reports the radio address of each peer, or
authenticates its peer in its own messages.

A service id is not exclusive. Windows gives every listening socket its own
RFCOMM channel, and any process on the computer can publish the same service
id on another channel. A client connects to the first valid service that the
radio publishes for the id. The pairing authenticates the device, not the
process on it, so the application authenticates the process that it talks to.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1. The default is
  1000 ms, a longer interval than the other stream transports use, because a
  Bluetooth connection attempt takes several seconds.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. A server can query it after opening; a client must be connected.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

The local-address query returns an ``LMQ_ADDRESS_FORMAT_BLUETOOTH`` address.
The address is a ``SOCKADDR_BTH`` structure (30 bytes): the radio address, the
service identifier, and the RFCOMM channel. For a server, the channel is the
one that Windows assigned. The ``Port`` field of ``LMQ_ADDRESSINFO`` holds the
same channel number. Statistics report received buffers, sent buffers, invalid
input, rejected connections, receive errors, send errors, received bytes, and
connection attempts.

Peer Loss
=========

The transport waits for a new peer after a connection is lost. A server
accepts another client, and a client retries its connection. A radio that goes
out of range, a radio that is turned off, and a link that the other computer
closes are peer losses. Failures that retries cannot correct, such as a
descriptor that no radio can serve, are reported to the application. A client
also retries when the authentication of the link does not succeed, and when the
peer ends the link while it is set up. A client or a server whose radio is
turned off retries until the radio is on.

A Bluetooth link has no half-close. The transport does not shut down one
direction of a link before it closes it. It closes the socket, and Windows sends
the bytes that it accepted before it ends the link. A write that completes does
not tell that the peer received the bytes.

Data in flight can be lost. Applications use acknowledgments, sequence
checks, and retry policy to establish which earlier sends were processed
and which require recovery after reconnection. Complete data already in a
channel's receive queue can remain available. Check send, receive, and
disposal results, and follow the raw-channel buffer ownership rules when using
raw access.

Performance Tips
================

* Keep the radios close, and keep the radio away from sources of
  interference. The link rate falls with the signal quality.
* Choose transport buffer sizes that match the message sizes of the
  application. Large buffers increase the memory that each link holds.
* Connect once and keep the link. A connection attempt takes much longer than a
  message exchange.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols`
     for the preamble and the buffer framing.
   * :doc:`wireshark`
     for the capture of Bluetooth RFCOMM traffic.
