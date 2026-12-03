######################
Locator Wire Contracts
######################

These layouts describe locator mesh replication and immutable routed
payloads. All integers are unsigned little endian. GUIDs use the Windows
``GUID`` byte layout: little-endian ``Data1``, ``Data2``, and ``Data3``, then
eight ``Data4`` bytes in order. UTF-16 strings use little-endian code units.
Offsets and sizes below are in bytes. Reserved fields are zero.

Mesh packets travel as complete raw LwMQ transport buffers. Use each
transport's published connection and raw-buffer contract. Message routing
uses the existing LwMQ message wire contract with an envelope in frame zero.
See :doc:`../guide/locator` for trust, configuration, and deployment.

Mesh packet header
==================

Every mesh buffer starts with this 104-byte header and its payload:

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 4
     - Magic = ``0x4d6c714c``
   * - 4
     - 2
     - Version = 1
   * - 6
     - 2
     - Kind
   * - 8
     - 8
     - SentTime: UTC system time of the sender, in 100 ns units since
       1601-01-01 (Windows ``FILETIME`` value)
   * - 16
     - 4
     - Total: complete logical payload size
   * - 20
     - 4
     - Offset: this fragment's logical payload offset
   * - 24
     - 16
     - MeshId: namespace GUID of the mesh
   * - 40
     - 16
     - SenderId: transmitting locator node GUID
   * - 56
     - 16
     - TransferId
   * - 72
     - 32
     - HMAC-SHA256

The HMAC uses the shared 32-byte binary mesh key. Its input is bytes 0..71
of the header followed by the payload bytes; the MAC field is excluded.
The payload of a packet is the rest of its transport buffer: the payload size
is the buffer size minus 104. Validate the namespace GUID, lengths, and MAC
before accepting a payload. A locator accepts the packets of the namespaces
that it serves. Sender and transfer GUIDs are nonzero. Each fragment has at
most 1,024 payload bytes. A mesh link must support raw buffers of at least
1,128 bytes.

A sender sets ``SentTime`` from its clock for each packet. A receiver discards
an authentic packet whose ``SentTime`` differs from its own clock by more than
120 seconds. Keep the clocks of the mesh members synchronized. A locator
discards packets of any other version; all members of a mesh use the same
version.

Packet kinds
------------

* **1, HELLO**: payload is the sender's positive 64-bit durable epoch.
  ``Total = 8``, ``Offset = 0``, and the payload has 8 bytes. ``TransferId`` is the
  sender's current incarnation GUID. A peer responds with its known owner
  state. Repeated HELLO packets identify the same sender incarnation.
* **2, snapshot**: payload fragments form one complete owner snapshot.
  ``TransferId`` is a fresh GUID for this transmission. ``Total`` is in
  104..2,097,152. Offsets are multiples of 1,024 and are less than ``Total``.
  The payload has ``min(1024, Total - Offset)`` bytes. Fragments with the same sender
  and transfer GUID identify one assembly and must agree on ``Total``.
* **3, heartbeat**: payload is one 104-byte snapshot header.
  ``Total = 104``, ``Offset = 0``, and the payload has 104 bytes. The embedded header's
  ``Size`` describes the full owner snapshot, including its advertised
  record counts. The matching owner revision and counts identify the state
  renewed by this heartbeat.
* **4, snapshot request**: payload is the 16-byte owner node GUID whose full
  snapshot is requested. ``Total = 16``, ``Offset = 0``, and the payload has
  16 bytes.
  A peer with that owner state sends its snapshot.

LmqLocator sends HELLO and local heartbeats at intervals of about one
second. It sends changed owner snapshots, and sends the full state again at
intervals of about 30 seconds. Receivers can request missing revisions.
Applications set owner leases that are longer than the expected delays and
backpressure.

Owner snapshot
==============

The 104-byte header is followed by ``ServiceCount`` service records and then
``LinkCount`` link records, with no padding between records.

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 4
     - Version = 1
   * - 4
     - 4
     - Size = 104 + ServiceCount * 1136 + LinkCount * 72
   * - 8
     - 16
     - MeshId: namespace GUID of the mesh
   * - 24
     - 16
     - NodeId: publisher/owner
   * - 40
     - 16
     - IncarnationId
   * - 56
     - 8
     - Epoch
   * - 64
     - 8
     - Revision
   * - 72
     - 8
     - Sequence
   * - 80
     - 8
     - AgeMs
   * - 88
     - 4
     - LeaseMs
   * - 92
     - 4
     - ServiceCount, maximum 1024
   * - 96
     - 4
     - LinkCount, maximum 512
   * - 100
     - 4
     - Load, 0 to 10,000: the load factor of the owner node, in hundredths of
       a percent, at the time of the packet

Mesh, node, and incarnation GUIDs are nonzero. Epoch, revision, and sequence
are positive. Persist the node GUID and increase its epoch across restarts;
each process incarnation has a fresh GUID. Revision changes when owned
records change. Sequence advances for newly emitted owner state and
heartbeats. Compare the owner epoch first, then its incarnation and sequence.
An equal epoch with a different incarnation is an identity conflict.

The maximum service and link counts produce a 1,200,232-byte owner snapshot.
It is carried in 1,173 fragments with 1,024 payload bytes per full fragment.
Each owner has its own snapshot and transfer GUID.

A newer accepted snapshot replaces that owner's services and links together.
A heartbeat renews a known matching revision and record counts. Unknown or
different state requires a complete snapshot. Relays preserve epoch,
incarnation, revision, and sequence. ``AgeMs`` accumulates owner silence,
including time spent queued and being reassembled. An owner is expired when
its age reaches its lease. Replaying an older sequence retains the existing
freshness decision. An expired empty snapshot represents owner departure.

The receiver accepts wire leases in 100..3,600,000 ms; the executable's
``-lease`` setting accepts 3,000..3,600,000 ms. Limits are per owner and per
received snapshot. A receiver can enforce its documented local capacity.

Service record, 1136 bytes
--------------------------

Fields appear in this order:

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0, 16, 32, 48, 64
     - 16 each
     - ServiceId, InstanceId, HostingNodeId, PublisherNodeId, RegistrationId
   * - 80, 84, 88, 92
     - 4 each
     - State, Load, MaximumPayloadBytes, PublisherFlags
   * - 96, 104
     - 8 each
     - ApplicationFlags, Revision
   * - 112
     - 1024
     - Endpoint: 512 UTF-16 code units

GUIDs are nonzero. ``PublisherNodeId`` equals the snapshot owner.
``PublisherFlags`` is zero or ``LMQ_LOCATOR_PUBLISHER_TRUSTED`` (0x00000001);
a receiver discards a snapshot with any other bit set. The owner sets the
flag for an instance that an account with locator administration rights, or
an account that its publisher policy names, registered.
``Revision`` and ``MaximumPayloadBytes`` are positive. ``State`` is a
nonzero combination of the bits 1 (ready), 2 (draining), and 4 (stopped);
a receiver discards a snapshot with any other bit set. Endpoint is nonempty
and terminated within its array. Emit zero bytes after the terminator. The
record matches ``LMQ_LOCATOR_SERVICE_INFO``.

Link record, 72 bytes
---------------------

Offsets 0, 16, and 32 contain ``LinkId``, ``SourceNodeId``, and
``DestinationNodeId``. Offset 48 contains the 8-byte generation. Offsets 56,
60, 64, and 68 contain 4-byte cost, flags, maximum complete payload size,
and reserved value. The source equals the snapshot owner and differs from
the destination. GUIDs, generation, cost, and payload capacity are positive.
Cost is at most 1,000,000. Flags use SEND=1, RECEIVE=2, RELIABLE=4, and
AUTHENTICATED=8. The record matches ``LMQ_LOCATOR_LINK_INFO``.

Route and moniker
=================

``LMQ_ROUTE_WIRE`` starts with four 4-byte values: magic ``0x52716d4c``,
version 1, total route size, and reserved zero. Its 136-byte
``LMQ_ROUTE_INFO`` follows at offset 16:

.. list-table::
   :header-rows: 1

   * - Offset within Info
     - Size
     - Field
   * - 0, 16, 32, 48, 64, 80, 96
     - 16 each
     - MeshId, ServiceId, InstanceId, SourceNodeId, DestinationNodeId, ReplyServiceId, ReplyInstanceId
   * - 112, 116, 120, 124, 128, 132
     - 4 each
     - Flags, MaximumPayloadBytes, ReplyMaximumPayloadBytes, ForwardHopCount, ReplyHopCount, Reserved

MeshId holds the namespace GUID of the route.
Flags use REQUIRE_REPLY=1 and REQUIRE_RELIABLE=2. Forward count is in 1..32;
reply count is in 0..32. The corresponding 72-byte hop records follow at
offset 152, forward path first, then reply path. Route size is
``152 + 72 * (ForwardHopCount + ReplyHopCount)``, at most 4,760 bytes.

A hop has these fields:

- Offset 0: node GUID.
- Offset 16: incarnation GUID.
- Offset 32: outgoing link GUID.
- Offset 48: 8-byte node epoch.
- Offset 56: 8-byte link generation.
- Offset 64: 4-byte link flags.
- Offset 68: 4-byte maximum complete payload size.

The node GUID, the incarnation GUID, and the epoch are nonzero. Each path
has different node GUIDs. The link GUID, generation, flags, and payload size
of the terminal hop are zero. Each hop before it identifies a SEND link with
a positive generation. A reliable route needs RELIABLE on each such link.
Each route payload limit is positive and not larger than the limit of each
selected link.

The forward path begins at SourceNodeId and ends at DestinationNodeId.
A reply path begins at DestinationNodeId and ends at SourceNodeId. It has
nonzero reply service and instance GUIDs and a positive reply payload limit.
With zero reply hops those three reply fields are zero. REQUIRE_REPLY
requires a reply path. A local route consists of a single terminal hop.

A text moniker is ``lmqroute:1:`` followed by standard Base64 of the complete
route bytes, including ``=`` padding and with no line breaks. Parsers
validate the route after decoding. The C API returns the moniker as a
terminated UTF-16 string; its Base64 characters are ASCII.

.. _locator-routing-envelope:

Routing envelope
================

The 56-byte ``LMQ_ROUTING_ENVELOPE`` header contains 4-byte magic
``0x456c714c`` at offset 0, version 1 at 4, total envelope size at 8, and
flags at 12. Message GUID and correlation GUID follow at offsets 16 and 32.
The hop index is at offset 48 and a reserved zero field at 52. Flags value 1
selects the reply path; zero selects the forward path. Message GUID is
nonzero. A zero correlation GUID starts an exchange.

The hop index is the zero-based position, in the selected path, of the node
that receives the envelope. The source writes 1
(``LMQ_ROUTING_ENVELOPE_FIRST_HOP``), or 0 for a local route, whose single
node is both source and destination. A forwarder that validates its own
position writes its index plus one before it sends the buffer. The
destination receives the index of the last node. A reader rejects an index
past the last node, an index of 0 on a path of more than one node, and a
nonzero reserved field.

One complete route follows at offset 56. Envelope size is
``56 + Route.Size``, at most 4,816 bytes. Raw application bytes start at that
size. For a LwMQ message, frame zero contains exactly the envelope;
application frames follow. A reply can retain the same complete route,
select its reply flag, generate a fresh message GUID, and correlate with
the request's message GUID.

Forwarding preserves the encoded route and envelope. A router finds its
node in the selected path and validates its incarnation, epoch, link GUID,
and link generation against its active forwarding configuration. It then
sends through that egress. The terminal node delivers to the selected
service instance. Applications apply endpoint authorization, payload bounds,
duplicate-handling policy, and transport ownership rules at their boundaries.

.. _directed-switch-envelope:

Directed-switch raw envelope
============================

The ``LmqSwitch -directed`` console mode forwards raw buffers that start
with the :ref:`routing envelope <locator-routing-envelope>` above, version 1,
as ``LmqRouteWriteEnvelope()`` writes it. The application bytes follow the
envelope.

Use a complete raw buffer. The source sends index 1. A switch verifies the
ingress and its own entry, then increments the index once on the outgoing
buffer. The receiver accepts the last index. The reply starts a new traversal
at index 1 of its own path. Each path can contain at most 32 entries,
including endpoints. A path cannot name a node twice. The switch's configured
buffer capacity includes the envelope and payload. See
:ref:`directed-switch-two-hosts` for the deployment sequence.
