###############
Buffer Switches
###############

A switch connects transport endpoints using the same protocol or different
protocols. Use it for host-to-VM commands, shared service buses, acquisition
feeds, and staged distribution across machines. See
:doc:`distributed-systems` for end-to-end examples with service discovery.

A switch forwards buffers between its ports. Each received buffer goes to every
other transport with ``LMQ_TRANSPORTCREATIONFLAGS_SEND`` enabled. The ingress
transport is excluded, even when it can also send. A receive-only port
supplies traffic; a send-only port receives forwarded traffic.

For multiple switches, the operator must ensure connectivity, intended
reachability, and the absence of forwarding cycles. Use a connected tree
for a duplex bus. Local configuration validation checks the current switch
configuration. Operators check the complete deployed graph. See
:doc:`switch-graphs` before adding inter-switch connections.

A 1:n channel uses the same buffer forwarding model with at most one
receive-capable port. It copies that ingress to every other writable port.
Additional receive-capable ports are rejected at open. Ports can use any
compatible buffered transport. A multicast port can serve many network
peers through one local send transport.

The switch copies opaque bytes and preserves the enclosed message frames or
raw application format. Endpoints agree on payload encoding, compression,
authentication, and encryption settings. Transport security, such as TLS,
ends at each transport connection.

``LMQ_CHANNELTYPE_MANY_TO_MANY`` and ``LMQ_CHANNELTYPE_ONE_TO_MANY`` identify
forwarding of encoded LwMQ messages. Their ``RAW_MANY_TO_MANY`` and
``RAW_ONE_TO_MANY`` variants identify raw payloads. All four modes copy the
same opaque bytes. Endpoint applications interpret and validate the enclosed
payload format.

Why a Switch?
=============

Two programs that use different transports cannot talk to each other
directly. A program on shared memory cannot reach a virtual machine that
only offers Hyper-V sockets. A switch is a small program that sits between
them. It receives a buffer on one port and copies it to the other ports. It
does not read the message, so it needs no knowledge of your data.

**Use it when**

- One local program must reach several virtual machines or hosts.
- A shared bus joins several cooperating programs.
- A feed must leave one network and enter another that uses a different
  transport.
- A copy of the traffic must go to an audit listener.

**Limits**

- A switch copies bytes. The endpoints agree on the format of the payload,
  and on any compression or encryption.
- Transport encryption ends at each connection of the switch.
- With several switches, the operator prevents forwarding cycles. See
  :doc:`switch-graphs`.
- Two programs that can use one transport directly need no switch.

Per-Ingress Forwarding
======================

These two views show the same three-port switch for two different buffer
arrivals. All three ports can send and receive. A buffer received from A goes
to B and C; a later buffer from B goes to A and C. Neither is sent back through
its ingress port. The rule is the same for ``MANY_TO_MANY`` and ``RAW_MANY_TO_MANY``.

.. mermaid::

   flowchart LR
      subgraph fromA["Buffer received from A"]
         A1["Port A: ingress"] --> S1["Opaque buffer forwarding"]
         S1 --> B1["Port B: destination"]
         S1 --> C1["Port C: destination"]
      end
      subgraph fromB["Later buffer received from B"]
         B2["Port B: ingress"] --> S2["Opaque buffer forwarding"]
         S2 --> A2["Port A: destination"]
         S2 --> C2["Port C: destination"]
      end

A switch broadcasts to eligible ports. In this example, C receives both
A's traffic and B's replies. Use separate channels or explicit port directions
when different workloads must not receive each other's traffic. See
:doc:`lmqswitch` for command-line topologies, including IPC control of isolated
VM workloads over Hyper-V sockets.

.. _switch-vm-bus:

Shared VM Bus
=============

A switch can form a shared bus between VMs. Give each VM one bidirectional
Hyper-V socket port on a switch on the host. Every VM can send to the bus
and receive buffers from the other VM ports. These links run over Hyper-V
sockets; see :ref:`hvsocket-without-networking`.

The forwarding rule is:

.. code:: text

   destinations(ingress) = every send-enabled port except ingress
   intended copies       = the number of those destinations

For a bus with exactly one duplex port for each of ``n`` VMs, a buffer from
one VM has ``n - 1`` VM destinations. A separate host observer adds one
host destination. The number of VM destinations stays ``n - 1``. These
counts describe eligible destinations. Applications use replies to confirm
receipt or processing. Ingress exclusion applies to the local transport
instance. Another port connected to the same VM stays eligible for a copy.

Host applications can attach to the bus too. The directions below are
from the switch's point of view; the flags abbreviate
``LMQ_TRANSPORTCREATIONFLAGS_*``. Listening or connecting is a separate
choice.

.. list-table::
   :header-rows: 1
   :widths: 25 20 15 40

   * - Host application
     - Switch port flags
     - Tool option
     - Effect
   * - Sends only
     - ``RECEIVE``
     - ``-in``
     - Injects host buffers into all send-enabled bus ports.
   * - Receives only
     - ``SEND``
     - ``-out``
     - Receives copies from every ingress, for observation or audit.
   * - Sends and receives
     - ``SENDRECEIVE``
     - ``-inout``
     - Injects buffers and observes other ingresses. Its own ingress is excluded.

.. mermaid::

   flowchart TB
      subgraph hostbus["Hyper-V host"]
         Injector["Host sender: optional"] -->|"IPC to RECEIVE port"| Bus["MANY_TO_MANY or RAW_MANY_TO_MANY"]
         Bus -->|"IPC from SEND port"| Observer["Host observer: optional"]
      end
      Bus <-->|"Hyper-V socket"| A["VM A: duplex"]
      Bus <-->|"Hyper-V socket"| B["VM B: duplex"]
      Bus <-->|"Hyper-V socket"| C["VM C: duplex"]

The diagram shows link directions. A buffer from A reaches B, C, and the
host observer. No copy goes back through the ingress of A. A host injection
reaches A, B, C, and the separate observer. One duplex host port can replace
the separate sender and observer. Its injections then reach the VM ports,
and no copy goes back through that same host port.

These host applications use transport connections. The ``RAW_MANY_TO_MANY``
switch forwards them from the ingress ports. Every participant, including an
observer, must use the same buffer capacity on the relayed path and agree
on the payload format. The switch forwards the buffers unchanged. Put source
identifiers in the payload.
Include producer identifiers and sequence numbers in the application data
when the observer needs them.

Keep an observer draining its input. A slow or absent observer can block
forwarding and apply backpressure to the bus, as a VM destination can.
Destination copies complete independently. Some peers can receive a buffer
when another destination fails. ``LmqSwitch.exe`` stops when it finds a
permanent port failure, also on an observer port. An application that uses
the channel API can read ``LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS``.

Each source keeps its own order. Put a sequence number in the payload for a
bus-wide order. Each ingress keeps its own order. Traffic
from different ingresses can interleave differently at different
destinations. The records of an observer show the buffers that it
received. To establish workload receipt or processing, use application
acknowledgments. See :doc:`lmqswitch` for shared-bus command lines, and
for separate relays for each VM when workloads need independent channels.

Peer Trust
==========

When you add transports through the channel API, keep
``LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER`` clear. Set it only if all
processes that can open each affected endpoint are trusted to follow the
protocol. The flag permits forwarding optimizations for trusted peers.
Endpoint access policy and application validation still apply. The default
supports deployments whose peers have different levels of trust. Shared
memory stays writable by both peers. See :doc:`../transports/ipc` for IPC
account and validity rules.

Configuration
=============

1. Create a channel with ``LMQ_CHANNELTYPE_MANY_TO_MANY`` or ``LMQ_CHANNELTYPE_RAW_MANY_TO_MANY``.
2. Add transports with the same nonzero ``BufferSizeBytes``. Select the send
   and receive flags for each port. Each transport must support the size and
   buffer counts. ``inproc://`` cannot be used for forwarding.
3. Call ``LmqSetTransportRole()`` for ports whose client/server role differs
   from the default role you will pass to ``LmqOpenChannel()``.
4. Open with ``LMQ_RECEIVEQUEUETYPE_NA`` and ``LMQ_QUEUECAPACITY_NA``.

Opening seals the configuration. A switch must have at least one
receive-enabled transport and at least one send-enabled transport. One
duplex port meets both checks. Forwarding requires a second port because
the switch excludes the ingress port. The one-to-many
variants have the stricter port rules below.

All four forwarding types manage their own transport buffers. The
``LmqRawChannel*Buffer()`` functions return
``HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)`` for their ports. They have no
application receive queue. Use ``RAW_ONE_TO_ONE`` or ``RAW_MANY_TO_ONE`` when application code must
obtain, send, receive, and dispose of raw buffers itself. See
:doc:`channel-types` for standard channel cardinalities and type names.

``MANY_TO_MANY`` also accepts optional send queues for local messages. Add these
queues before opening, then use ``LmqPostMessage()`` as on an ordinary
message channel. A local message is sent toward every writable port.
Transit buffers still bypass message decoding and encoding.

``RAW_MANY_TO_MANY`` forwards raw buffers. Local send queues apply to
message channels. Both one-to-many variants also reject local send queues:
their single designated ingress supplies all traffic.

The ``TransportSwitch`` sample shows channel creation, transport setup, role
selection, and error handling. It accepts port descriptors on its command
line. See :doc:`samples`.

One-to-Many Port Rules
======================

Create ``LMQ_CHANNELTYPE_ONE_TO_MANY`` for encoded messages or
``LMQ_CHANNELTYPE_RAW_ONE_TO_MANY`` for raw payloads. A 1:n forwarder
accepts at most one receive-capable transport and several send-capable
transports. It must have at least one port in each direction. A duplex
ingress counts in both directions and is excluded from its own forwarding.
Every other port must be send-only. The open rejects a second receiver,
also a duplex egress.

Use the same nonzero buffer capacity on every port, no application queues,
and ``LMQ_RECEIVEQUEUETYPE_NA`` with ``LMQ_QUEUECAPACITY_NA`` when opening.
The raw variant uses the same forwarding rules and exposes no application
buffer APIs. Listening or connecting is independent of direction.

.. mermaid::

   flowchart LR
      P["Producer"] --> I["1:n forwarder<br/>one receive-capable ingress"]
      I -->|"send-only"| A["Consumer A"]
      I -->|"send-only"| B["Consumer B"]

Use 1:n for a relatively small number of routing or dispatch destinations.
The forwarder copies each input buffer to every eligible output. Use a
round-robin channel to distribute different buffers among workers. For large
multicast groups with no receiver count fixed in channel configuration,
use ``mudp://``, ``mudp+rio://``, or ``pgm://``. Network multicast serves
many receivers through one local send transport. See :doc:`channel-types`
for same-protocol and mixed-protocol examples of every cardinality.

Listener Ports
==============

A forwarding channel can have a listener
(``LMQ_TRANSPORTCREATIONFLAGS_LISTENER``). The listener admits the peers
that connect to it, as on a round-robin or broadcast channel: the channel
requires a peer callback, which decides on each peer (deny by default), and
each admitted peer is a port with the buffer capacity and the directions of
the listener.

- On ``MANY_TO_MANY``, the buffers of each admitted peer go to every other
  port and every other admitted peer, never back to the peer that sent
  them: a bus. The listener can send and receive.
- On ``ONE_TO_MANY``, the listener sends only: its peers are consumers that
  the one ingress feeds, a hub that consumers join and leave without a new
  configuration.

.. mermaid::

   flowchart LR
      P["Producer"] --> I["1:n forwarder<br/>static ingress"]
      I --> L["Listener"]
      L -->|"admitted"| A["Consumer A"]
      L -->|"admitted"| B["Consumer B"]

The ports that the application added wait for a buffer of their peer, as
on a forwarding channel without a listener. The admitted peers follow
``LMQ_CHANNELCONTROLCODE_BROADCASTPOLICY``: with ``LMQ_BROADCASTPOLICY_DROP``,
the default, a peer that has no free buffer misses the buffer, which is
counted (``MessagesDroppedNoBuffer``), so that one slow consumer cannot
stall the others; with ``LMQ_BROADCASTPOLICY_BLOCK``, the forwarder waits for
it. The peer controls apply as on a broadcast channel: the gate
(``LMQ_PEERADMISSION_ALLOW_GATED``, ``LMQ_CHANNELCONTROLCODE_SETPEERGATE``)
keeps an admitted peer out of the forwarded traffic until the application
opens it, ``LMQ_CHANNELCONTROLCODE_DISCONNECTPEER`` drops a peer, and the
enumeration codes list the peers.

Local Message Broadcast
=======================

A local message has no ingress port, so it is sent toward every
send-enabled port. Only ``MANY_TO_MANY`` accepts optional local message
queues. Both n:m variants also forward incoming buffers and have no
application receive queue.

.. mermaid::

   flowchart LR
      App["Application: local post"] --> S["MANY_TO_MANY channel"]
      S --> A["Peer A: writable port"]
      S --> B["Peer B: writable port"]
      In["Remote sender: receive-only port"] --> S

``RAW_MANY_TO_MANY`` has no message API or local buffer broadcast API. Use its
transport ports for transit traffic. For example, the message switch can
originate one text frame. In separate terminals:

.. code:: text

   SwitchMessages -receive tcp://127.0.0.1:5556
   TransportSwitch -post "Hello from the switch" 256 listen rx tcp://127.0.0.1:5555 connect tx tcp://127.0.0.1:5556

The sample adds an optional send queue to ``MANY_TO_MANY`` and posts one UTF-16
text frame. The receiver checks the frame and prints its text. Wait for the
receiver to finish before pressing Enter in the switch terminal. The
receive-only port satisfies the switch topology rule; it does not need an
active sender for the local broadcast. Raw switches have no message API.

Ordering, Backpressure, and Shutdown
====================================

Forwarding preserves the arrival order of buffers from each ingress.
Traffic from different ingresses can interleave differently at different
destinations. Each port keeps its own order. Put a sequence number in the
payload for an order across ports. The selected transports
can also impose their own loss and ordering limits.

A slow or absent static destination can block forwarding and apply
backpressure to sources. Configure the ports that you expect to take part.
A peer that a listener port admitted follows the peer policy of the switch:
with ``drop``, the default, a peer that has no free buffer misses the buffer
and does not slow the other destinations; with ``block``, the switch waits
for it. See :doc:`lmqswitch`, Listener Ports. A destination
can negotiate smaller buffers with its peer. An input that does not fit is
then dropped whole for that destination, and the error is logged. Configure
matching capacities at the endpoints and at the switch.

Each destination receives complete transport buffers. Destination copies
complete independently. A
failure can occur after another destination accepted a copy. The switch
cannot undo that delivery. Normal transport loss and reconnection rules
still apply. Design the topology without loops between switches. The operator
prevents forwarding cycles. See :doc:`switch-graphs`.

``LmqFlushChannel()`` waits for locally posted messages on ``MANY_TO_MANY`` to be
handed to its transports. With no local queues it returns immediately. It
returns when the local queues are empty.
``LmqCloseChannel()`` cancels forwarding and closes the transports. Pending
traffic can be lost. A closed forwarding channel can be opened again with
the same configuration.

Try the Samples on One Machine
==============================

Start these programs in separate terminals. The switch listens on TCP and
connects to the named-pipe endpoint:

.. code:: text

   SwitchMessages server npipe://SwitchPeer
   TransportSwitch 256 listen both tcp://127.0.0.1:5555 connect both npipe://SwitchPeer
   SwitchMessages client tcp://127.0.0.1:5555

The endpoint programs check request/reply exchanges, including frames and
timestamps. The switch forwards the buffers without decoding messages. Press Enter in the
switch terminal to stop it.

For raw buffers, replace both ``SwitchMessages`` commands with
``RawPingPong`` commands and add ``-raw`` before the relay's buffer size.
Keep the same URIs, roles, and 256-byte buffers. To add a third destination,
add another role, direction, and URI triple to ``TransportSwitch``. A ``tx``
port receives forwarded buffers. In switch mode, an ``rx`` port supplies
ingress only.

One-Way Fan-Out Sample
======================

``TransportSwitch -one-to-many`` selects the one-to-many channel type.
Add ``-raw`` to select its raw variant. The same program has finite
``-send`` and ``-receive`` endpoint modes that use
``LMQ_CHANNELTYPE_RAW_ONE_TO_ONE`` with 256-byte buffers. They exchange
numbered buffers without a reply protocol.

Start two receivers, then the relay, then the sender, in separate terminals:

.. code:: text

   TransportSwitch -receive tcp://127.0.0.1:5556
   TransportSwitch -receive tcp://127.0.0.1:5557
   TransportSwitch -one-to-many -raw 256 listen rx tcp://127.0.0.1:5555 connect tx tcp://127.0.0.1:5556 connect tx tcp://127.0.0.1:5557
   TransportSwitch -send tcp://127.0.0.1:5555

Each receiver verifies the buffers and exits. After both receivers
finish, press Enter in the sender, then press Enter in the relay. Keep the
sender open until then: a flush only hands data to its transport and does
not acknowledge receiver completion.

Both egress ports are send-only, so this topology carries traffic in one
direction. A
duplex egress would add a second receiver and fail the 1:n limit. The
``SwitchMessages``, ``RawPingPong``, and SDK performance tool pairs expect
application replies, so use the one-way endpoint modes for this example.
Use n:m for multiple duplex peers.

TCP to Hyper-V Sockets
======================

Register a Hyper-V socket service as described in :doc:`../transports/hvsocket`.
Use the same service GUID on the host and guest. Substitute the guest VM GUID
and the registered service GUID below.

The host-side switch terminates the TCP connection and forwards its LwMQ
transport buffers through Hyper-V sockets. Responses follow the reverse path.
The guest reaches the host over the Hyper-V socket on VMBus. Hyper-V sockets
use VMBus. The host application's TCP endpoint is independent of that link.

.. mermaid::

   flowchart TB
      A["Host application"] <-->|"TCP on host"| S["MANY_TO_MANY or RAW_MANY_TO_MANY on host"]
      S <-->|"Hyper-V socket over VM bus"| G["LwMQ endpoint in guest"]
      subgraph vm["Running VM: no guest networking required"]
         G
      end

In the guest:

.. code:: text

   SwitchMessages server hvsocket://*:{service-guid}

On the host:

.. code:: text

   TransportSwitch 256 listen both tcp://127.0.0.1:5555 connect both hvsocket://{vm-guid}:{service-guid}
   SwitchMessages client tcp://127.0.0.1:5555

Traffic flows in both directions: TCP ingress goes to the Hyper-V port, and
Hyper-V ingress goes to TCP. The same setup carries raw buffers with
``RawPingPong`` endpoints and the relay's ``-raw`` option. The VM must be
running, and its LwMQ endpoint must listen on the matching Hyper-V socket
service. Hyper-V socket support, host service registration, and access
permissions still apply even when the VM has no networking.
