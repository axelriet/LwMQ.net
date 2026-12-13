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
     - Version = 4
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

* **1, HELLO**: payload is the 48-byte HELLO payload (see `HELLO payload`_).
  ``Total = 48``, ``Offset = 0``, and the payload has 48 bytes. ``TransferId`` is the
  sender's current incarnation GUID. A peer responds with its known owner
  state. Repeated HELLO packets identify the same sender incarnation.
* **2, snapshot**: payload fragments form one complete owner snapshot.
  ``TransferId`` is a fresh GUID for this transmission. ``Total`` is in
  112..2,097,152. Offsets are multiples of 1,024 and are less than ``Total``.
  The payload has ``min(1024, Total - Offset)`` bytes. Fragments with the same sender
  and transfer GUID identify one assembly and must agree on ``Total``.
* **3, heartbeat**: payload is the 16-byte directory digest of the sender
  (see `Directory digest`_) followed by 1 to 21 owner heartbeats of 48 bytes
  each (see `Owner heartbeat`_). ``Total`` is the payload size,
  ``Offset = 0``, and the payload has ``16 + 48 * n`` bytes for ``n``
  heartbeats.
* **4, snapshot request**: payload is the 16-byte owner node GUID whose full
  snapshot is requested. ``Total = 16``, ``Offset = 0``, and the payload has
  16 bytes.
  A peer with that owner state sends its snapshot.
* **5, change**: payload fragments form one owner change (see
  `Owner change`_). ``TransferId`` is a fresh GUID for this transmission.
  ``Total`` is in 136..2,097,152. Fragments follow the rules of snapshot
  fragments.
* **6, digest request**: payload is the 16-byte node GUID of the neighbor
  that is asked. ``Total = 16``, ``Offset = 0``, and the payload has 16
  bytes. The node with that GUID sends its digest buckets to the peer that
  sent the request. Other nodes ignore the request.
* **7, buckets**: payload is the 256 digest buckets of the sender, 4 bytes
  each, bucket 0 first (see `Digest buckets`_). ``Total = 1024``,
  ``Offset = 0``, and the payload has 1,024 bytes.
* **8, bucket request**: payload is the 16-byte node GUID of the neighbor
  that is asked, followed by a 32-byte bucket set. ``Total = 48``,
  ``Offset = 0``, and the payload has 48 bytes. The node with that GUID
  sends heartbeat packets with the heartbeats of its active owners in the
  buckets of the set to the peer that sent the request. Other nodes ignore
  the request.
* **9, probe**: payload is 1 to 64 owner node GUIDs of 16 bytes each.
  ``Total`` is the payload size, ``Offset = 0``, and the payload has
  ``16 * n`` bytes for ``n`` owners (see `Probes`_).
* **10, neighbors**: payload is a 16-byte header followed by 0 to 42
  neighbor items of 24 bytes each (see `Relay selection`_). ``Total`` is the
  payload size, ``Offset = 0``, and the payload has ``16 + 24 * n`` bytes
  for ``n`` neighbors.

LmqLocator sends HELLO at intervals of about one second. It sends the
heartbeat of its own owner every second while the heartbeats of all the
active owners that it knows fit in 65,536 bytes per second of a link, with
21 heartbeats in each 1,128-byte buffer (about 1,200 owners). With more
active owners it sends the heartbeat less often, so that they fit, and at
least once in a quarter of its lease. A node relays each heartbeat that it
accepts once, together with others in the same packet, when the neighbor
that sent it selected the node as a relay (see `Relay selection`_). It sends the changes
of its own records as owner changes, at most one every 100 ms. It sends
owner snapshots to a peer that sends HELLO and to a peer that requests one.
A receiver requests the snapshot of an owner whose heartbeat shows an owner
checksum, or whose change shows a revision or a records checksum, that it
does not have.
On a multicast link, a locator waits a random time of less than 300 ms
before it answers a HELLO or a snapshot request, and omits each owner whose
complete snapshot it receives on that link in that time, when that snapshot
has the revision of its own state of the owner or a later one.
Applications set owner leases that are longer than the expected delays and
backpressure.

HELLO payload
=============

.. list-table::
   :header-rows: 1

   * - Offset
     - Bytes
     - Field
   * - 0
     - 8
     - Epoch: the sender's positive 64-bit durable epoch
   * - 8
     - 4
     - Role: 0 on a multicast link, 1 for the listen side of a peer link,
       2 for the connect side of a peer link
   * - 12
     - 4
     - Reserved: zero. A receiver ignores it.
   * - 16
     - 16
     - Nonce
   * - 32
     - 16
     - Echo

A receiver discards a HELLO whose epoch is zero.

On a multicast link, ``Role``, ``Nonce`` and ``Echo`` are zero.

The listen side of a peer link sends ``Role = 1``, a random nonzero ``Nonce``
GUID, and ``Echo = 0``. It uses one nonce for each connection, and makes a new
nonce when the confirmation of the connection lapses.

The connect side of a peer link sends ``Role = 2`` and ``Nonce = 0``. Its
``Echo`` is the ``Nonce`` of a HELLO with ``Role = 1`` that arrived on the
connection in the last five seconds. It keeps at most four such nonces, and
sends one HELLO for each of them. When it holds none, it sends one HELLO
with ``Echo = 0``.

A HELLO confirms the mesh key to the listen side when it has ``Role = 2`` and
its ``Echo`` is the nonce of the listener for that connection. Any authentic
packet of another node confirms the mesh key to the connect side.

Owner snapshot
==============

The 112-byte header is followed by ``ServiceCount`` service records and then
``LinkCount`` link records, with no padding between records.

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 4
     - Version = 2
   * - 4
     - 4
     - Size = 112 + ServiceCount * 1136 + LinkCount * 72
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
   * - 104
     - 4
     - RecordsCrc: the records checksum of the owner
   * - 108
     - 4
     - Reserved: zero. A receiver ignores it.

Mesh, node, and incarnation GUIDs are nonzero. Epoch, revision, and sequence
are positive. Persist the node GUID and increase its epoch across restarts;
each process incarnation has a fresh GUID. Revision changes when owned
records change. Sequence advances for newly emitted owner state and
heartbeats. Compare the owner epoch first, then its incarnation and sequence.
An equal epoch with a different incarnation is an identity conflict.

The maximum service and link counts produce a 1,200,240-byte owner snapshot.
It is carried in 1,173 fragments with 1,024 payload bytes per full fragment.
Each owner has its own snapshot and transfer GUID.

A newer accepted snapshot replaces that owner's services and links together.
A heartbeat renews an owner whose owner checksum matches (see
`Owner heartbeat`_). Unknown or different state requires a complete snapshot. Relays preserve epoch,
incarnation, revision, and sequence. ``AgeMs`` accumulates owner silence,
including time spent queued and being reassembled. An owner is expired when
its age reaches its lease. Replaying an older sequence retains the existing
freshness decision. An expired empty snapshot represents owner departure.

Records checksum
----------------

``RecordsCrc`` is the sum, modulo 2\ :sup:`32`, of the CRC-32C of each
service record (1,136 bytes) and each link record (72 bytes) of the owner, as
the records appear on the wire. It is zero for an owner without records.
CRC-32C is CRC-32/ISCSI: polynomial ``0x1EDC6F41`` (reflected
``0x82F63B78``), initial value ``0xFFFFFFFF``, reflected input and output,
final XOR ``0xFFFFFFFF``; the CRC-32C of the ASCII string ``123456789`` is
``0xE3069283``. ``LmqBytesToCrc32C`` computes it.

The owner computes the value over its records. A relay sends the value that
it received with the records. A receiver computes the value over the records
that a snapshot carries, and discards the snapshot when the value differs
from ``RecordsCrc``. A receiver computes the value of its records of the owner
for the proposed change. If the checksum differs from ``RecordsCrc``, the
receiver discards the change and requests the owner snapshot. Emit records in their
normalized form (zero bytes after the endpoint terminator and in reserved
fields), because receivers compute the value over the records that they
store.

Owner checksum
--------------

The owner checksum of an owner is the CRC-32C of 60 bytes of its snapshot
header, in this order: bytes 24 to 71 (``NodeId``, ``IncarnationId``,
``Epoch``, ``Revision``), bytes 92 to 99 (``ServiceCount``, ``LinkCount``),
and bytes 104 to 107 (``RecordsCrc``). An active owner is an owner whose age
is below its lease.

Owner heartbeat
---------------

A heartbeat packet carries the 48-byte heartbeats of active owners. The
sender is the owner or a relay of the owner.

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 16
     - NodeId: owner node GUID
   * - 16
     - 8
     - Epoch: owner epoch
   * - 24
     - 8
     - Sequence: owner sequence
   * - 32
     - 4
     - AgeMs: owner silence, below ``LeaseMs``
   * - 36
     - 4
     - LeaseMs: 100 to 3,600,000
   * - 40
     - 4
     - Load: node load, 0 to 10,000
   * - 44
     - 4
     - OwnerCrc: the owner checksum of the owner as the sender has it

The node GUID is nonzero, and the epoch and the sequence are positive. A
receiver ignores a heartbeat whose age reached its lease, whose epoch is
older than its own state of the owner, or whose sequence is not greater for
the same epoch. It renews the lease of an active owner that it has with the
same epoch and owner checksum, and takes ``AgeMs``, ``LeaseMs``, ``Load`` and
``Sequence`` from the heartbeat. It requests the owner snapshot when it does
not have the owner active, or has it with another epoch or owner checksum,
at most once in 2 seconds for each owner, and not while it receives a
snapshot or a change of that owner. A heartbeat with the receiver's own node
GUID and an older epoch is ignored; one with a later epoch is an identity
conflict. A heartbeat that fails these checks is ignored, and the other
heartbeats of its packet still count.

A receiver takes heartbeat packets only from a peer that has confirmed the
mesh key (any peer of a multicast link).

Probes
------

An active owner is a suspect when its silence (its heartbeat age at receipt
plus the time since the receiver accepted that heartbeat) reaches half its
lease. Every second, LmqLocator sends a probe packet with its suspects, up
to 64, to all its peers. A node that receives a probe:

* sends the heartbeat of its own owner to all its peers at once when the
  probe names its own node GUID, at most once a second;
* sends the probe of an owner that it has active to its other peers;
* ignores the probe of an owner that it does not have active.

A node sends or relays at most one probe of an owner in a second, probes at
most 64 of its own suspects in a second, and relays the probes of at most 64
owners in a second. It takes probes only from a peer that has
confirmed the mesh key (any peer of a multicast link). A probe asks for a
heartbeat and does not change the directory: an owner leaves the directory
only when its lease expires.

Relay selection
---------------

A neighbor of a node is a node whose authentic packet the node received on
a confirmed connection (any peer of a multicast link) in the last 4 seconds,
on a connection that is still open. A packet counts only when its packet
time is later than that of every packet already taken from the same sender.
LmqLocator sends a neighbors packet to all its peers every second, and
within 250 ms after a neighbor comes or leaves or the list of a neighbor
changes.

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 4
     - Count: number of neighbor items, 0 to 42
   * - 4
     - 4
     - Flags: bit 0, relay all (the sender has more neighbors than a packet
       holds; Count is 0)
   * - 8
     - 8
     - Reserved: zero, and the receiver ignores it

Each neighbor item:

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 16
     - NodeId: the node GUID of the neighbor
   * - 16
     - 4
     - Flags: bit 0, symmetric (the last neighbors packet of the neighbor
       names the sender); bit 1, relay (the sender selected the neighbor as
       a relay)
   * - 20
     - 4
     - Reserved: zero, and the receiver ignores it

A node selects its relays among its symmetric neighbors, so that their
lists together name every node two hops away: each node that a symmetric
neighbor lists and that is not itself a symmetric neighbor. A node relays
the heartbeats that it receives from a neighbor when the last neighbors
packet of that neighbor marks it relay, and also when that neighbor sent no
neighbors packet in the last 4 seconds, sent one that does not name the
node or names it without the symmetric flag, or sent one with the
relay-all flag. A node that sends the relay-all flag relays every heartbeat
until 6 seconds after its last neighbors packet with that flag. A node
relays the heartbeat that it has for an owner of another node once: when it accepts it, or
when a copy arrives later from a neighbor that selected the node. A
receiver takes neighbors packets only from a peer that has confirmed the
mesh key (any peer of a multicast link), and only when the packet time is
later than that of the last neighbors packet of the same sender. Owner
changes, snapshots and probes go to every peer.

Directory digest
----------------

A heartbeat packet starts with the directory digest of the node that sends
the packet.

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 4
     - Digest: the sum, modulo 2\ :sup:`32`, of the owner checksums of the
       active owners of the sender, the sender included
   * - 4
     - 4
     - OwnerCount: active owners of the sender
   * - 8
     - 4
     - ServiceCount: service records of those owners
   * - 12
     - 4
     - LinkCount: link records of those owners

Digest buckets
--------------

Bucket ``B``, for ``B`` from 0 to 255, is the sum, modulo 2\ :sup:`32`, of
the owner checksums of the active owners whose node GUID starts with byte
``B`` (the low byte of ``Data1``). The 256 buckets add up to the digest. A
bucket set has one bit for each bucket: bucket ``B`` is bit ``B % 8`` of byte
``B / 8``.

A node compares the digest of each neighbor with its own. When the two
differ for 15 seconds while neither changes, the node sends a digest request
to that neighbor, at most one request every 60 seconds. The neighbor answers
with its buckets. Within 10 seconds of its request, the node compares those
buckets with its own, sends a bucket request for the buckets that differ,
and sends the heartbeats of its own active owners in those buckets to that
neighbor. The heartbeats in both directions go through the ordinary
heartbeat checks: each side requests the snapshot of each owner that it does
not have, or has with another owner checksum. Digests differ for a short
time after every change, expiry, and departure; a node acts on a difference
only after it stays the same.

A node compares digests only with neighbors on links that confirmed the mesh
key, and keeps the digests of at most 64 neighbors. It takes buckets only
from the peer that it sent its digest request to, on the same connection.
The neighbor answers at most one digest request from a peer in 15 seconds,
and takes one bucket request after each buckets packet, within 10 seconds of
it, from the node that sent the digest request. It sends the heartbeats of the requested buckets in packets of up to 21
heartbeats, at most 16 packets at a time.

Owner change
============

An owner change carries the records that an owner added, changed, or removed
between two of its revisions. It starts with a 136-byte header:

.. list-table::
   :header-rows: 1

   * - Offset
     - Size
     - Field
   * - 0
     - 112
     - Owner snapshot header after the change. ``Size``, ``ServiceCount``,
       ``LinkCount``, and ``RecordsCrc`` describe the full owner snapshot at
       ``Revision``.
   * - 112
     - 8
     - BaseRevision: the owner revision before the change, positive and less
       than ``Revision``
   * - 120
     - 4
     - ServiceCount: added or changed service records, at most the header's
       ``ServiceCount``
   * - 124
     - 4
     - RemovedServiceCount, maximum 256
   * - 128
     - 4
     - LinkCount: added or changed link records, at most the header's
       ``LinkCount``
   * - 132
     - 4
     - RemovedLinkCount, maximum 256

The header is followed, with no padding, by the service records, the 16-byte
registration GUIDs of the removed service records, the link records, and the
16-byte link GUIDs of the removed link records. The total size is
``136 + ServiceCount * 1136 + RemovedServiceCount * 16 + LinkCount * 72 +
RemovedLinkCount * 16``. Removed GUIDs are nonzero.

A receiver applies a change when it has the owner with the same epoch and
incarnation at a revision from ``BaseRevision`` up to, and not including,
``Revision``. A record whose registration GUID or link
GUID it has replaces that record; any other record is added. The record
counts after the change must equal the counts of the embedded header. All
records of one change become visible together, and the owner then has the
revision, sequence, lease, load, and records checksum of the embedded
header. A relay sends an
applied change to its other peers unchanged. A receiver that has the owner at
a revision before ``BaseRevision``, or does not have the owner, requests the
owner snapshot from the sending peer. A receiver that has the owner at
``Revision`` or later discards the change. An owner sends a change before
a heartbeat that carries the revision of that change. An owner
sends its snapshot in place of a change that it cannot describe within
these limits.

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

.. seealso::

   * :doc:`../transports/transport-protocols`
     for the transport framing used to carry application data.
