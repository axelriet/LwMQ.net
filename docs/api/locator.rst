###################
Locator and Routing
###################

Include ``api-lwmq-locator.h`` and link ``api-lwmq-locator-1-0.lib``.
``api-lwmq-routing.h`` defines the shared route records. The client DLL uses
local authenticated Windows RPC. A running ``lwmq-locator.exe`` supplies the
directory. See :doc:`../guide/locator` for deployment and
:doc:`locator-wire` for the interoperable byte layouts.

Lifetime and concurrency
========================

``LMQ_LOCATOR`` owns one client connection and its registrations. Each
connection serializes its calls. Closing the connection or ending its client
process withdraws its services and links. Complete active calls before
closing the connection. Use a separate connection for a concurrent change
wait. Query and route handles own snapshots and can outlive the connection.
Complete all uses of those handles before closing them.

Close functions accept a pointer to the handle, release its resources, and
set it to null. A null handle value is accepted. ``LmqLocatorClose``
releases the connection and sets the handle to null. It then returns the
result of the server notification. Do not close the handle again after a
failed return. Return values are ``HRESULT``: use ``SUCCEEDED`` and
``FAILED``. ``LmqRouteGetNextHop`` returns the success value ``S_FALSE``
for the destination.

Connections
===========

.. code-block:: c

   HRESULT LmqLocatorConnect(PCWSTR Endpoint, UINT32 TimeoutMs, LMQ_LOCATOR* Locator);
   HRESULT LmqLocatorConnectEx(PCWSTR Endpoint, UINT32 TimeoutMs,
                              PSID ExpectedServerSid, LMQ_LOCATOR* Locator);
   HRESULT LmqLocatorConnectNamespace(PCWSTR Endpoint, const GUID* NamespaceId,
                                     UINT32 TimeoutMs, PSID ExpectedServerSid,
                                     LMQ_LOCATOR* Locator);
   HRESULT LmqLocatorClose(LMQ_LOCATOR* Locator);
   HRESULT LmqLocatorGetNodeInfo(LMQ_LOCATOR Locator,
                                LMQ_LOCATOR_NODE_INFO* NodeInfo, GUID* NamespaceId);
   HRESULT LmqLocatorQueryNode(LMQ_LOCATOR Locator, const GUID* NodeId,
                              LMQ_LOCATOR_NODE_INFO* NodeInfo);

``Endpoint`` is a local RPC endpoint name. Null selects ``LwMQ.Locator``.
The host accepts names of up to 53 ASCII letters, digits, dots, underscores,
and hyphens. ``TimeoutMs`` bounds each RPC call; zero selects 30,000 ms.
``Connect`` accepts the calling process's account or LocalSystem as the
server identity. ``ConnectEx`` accepts an explicit expected account or
service SID; the function copies it. Passing a null SID selects the default
policy. Successful calls return an owned connection handle.

A locator serves 4,096 connections, with 256 reserved for accounts with
locator administration rights: the locator account, LocalSystem, and enabled
Administrators. An account without these rights can hold 256 connections,
256 registered service instances across those connections, and 64 active
change-wait calls. Administrative callers use the host-wide limits. A call above a
limit returns ``HRESULT_FROM_WIN32(ERROR_NOT_ENOUGH_QUOTA)``.

A namespace GUID identifies one mesh and its directory of services, nodes,
and links. Each connection uses one namespace. Registrations, queries,
route resolution, links, and change waits on a connection apply to that
namespace. The locator looks up a service GUID in the namespace of the
connection. ``ConnectNamespace`` selects a namespace that the locator
serves. A null ``NamespaceId`` or ``GUID_NULL`` selects the first namespace
of the locator, as ``Connect`` and ``ConnectEx`` do. A namespace that the
locator does not serve returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``. Use
one connection for each namespace.

``GetNodeInfo`` returns the local node GUID, current incarnation GUID, durable
epoch, local revision, silence age, service/link counts, and load factor.
``NamespaceId`` is optional and receives the namespace GUID of the connection.

``LMQ_LOCATOR_NODE_INFO`` is a Size-versioned structure. Set ``Size`` to
``sizeof(LMQ_LOCATOR_NODE_INFO)`` before you call ``GetNodeInfo`` or
``QueryNode``. ``LMQ_LOCATOR_NODE_INFO_V1_SIZE`` (72 bytes) is the size of the
first layout. A call writes no more than ``Size`` bytes and leaves the
structure unchanged on failure. Any other ``Size`` returns ``E_INVALIDARG``.

``QueryNode`` returns the same information for any node that the directory of
the connection's namespace holds: the local node when ``NodeId`` is null, or
another node, for example the ``HostingNodeId`` of a service record.
``LastHeardAgeMs`` is the time since the last heartbeat of that node. A node
without an active record returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``.

``Load`` is the load factor of the node, from 0 to ``LMQ_LOCATOR_MAX_LOAD``
(10,000, hundredths of a percent); zero means that the node published no
load. The load of another node is that of its last heartbeat, about one
second old (up to a quarter of the owner lease in a mesh of more than about
1,200 nodes): an application that spreads work over nodes reads it about
once a second. See :doc:`../guide/locator` for
how a locator measures it. Keep the node identity file across restarts. Use a distinct identity
for each running locator.

Service records
===============

``LMQ_LOCATOR_SERVICE_INFO`` contains:

* ``ServiceId``: nonzero GUID for the service type.
* ``InstanceId``: nonzero GUID for this running instance.
* ``HostingNodeId``: hosting locator node; zero selects the local node on input.
* ``PublisherNodeId``, ``RegistrationId``, and ``Revision``: assigned by the locator.
* ``State``: nonzero bit mask. Supplied bits are ``READY`` (1), ``DRAINING`` (2),
  and ``STOPPED`` (4), each with the ``LMQ_LOCATOR_STATE_`` prefix. Other bits
  are invalid.
* ``Load``: application-reported unsigned load. Lower values have preference
  when route costs are equal.
* ``MaximumPayloadBytes``: positive maximum complete routed payload accepted
  by the instance, including the route envelope and application data. Zero
  on registration or update selects 65,536 bytes.
* ``PublisherFlags``: zero on input. The locator sets
  ``LMQ_LOCATOR_PUBLISHER_TRUSTED`` (0x00000001) for an instance that an
  account with locator administration rights registered. It also sets the
  flag for an account that the publisher policy of the service names. When
  a service has both kinds of instances, route resolution uses the
  instances with the flag.
* ``ApplicationFlags``: application-defined 64-bit value.
* ``Endpoint``: nonempty, terminated UTF-16 application endpoint or connection
  moniker; capacity 512 code units, including the terminator.

.. code-block:: c

   HRESULT LmqLocatorRegisterService(LMQ_LOCATOR Locator,
                                    const LMQ_LOCATOR_SERVICE_INFO* Service,
                                    GUID* RegistrationId);
   HRESULT LmqLocatorUpdateService(LMQ_LOCATOR Locator, const GUID* RegistrationId,
                                  const LMQ_LOCATOR_SERVICE_INFO* Service);
   HRESULT LmqLocatorUnregisterService(LMQ_LOCATOR Locator,
                                      const GUID* RegistrationId);

Register after the application endpoint is ready. The locator copies the
record and returns its registration GUID. The connection owns the
registration. Update identifies an existing registration owned by that
connection; the service and instance GUIDs retain their identities. Publish
changes in endpoint, state, load, payload capacity, or application flags through
this operation. Unregister withdraws the specified registration. Registration
of a service and instance GUID pair that this locator already publishes
returns ``HRESULT_FROM_WIN32(ERROR_ALREADY_EXISTS)``.

An ordinary authenticated caller can publish services on its local node.
Publishing for another hosting node requires the locator's owning account,
LocalSystem, or an enabled administrator token. Proxy registrations follow
the publisher connection's lifetime. A remote hosting node must be live for
its service to appear in an eligible query or route.

Queries and change notification
===============================

.. code-block:: c

   HRESULT LmqLocatorQueryServices(LMQ_LOCATOR Locator, const GUID* ServiceId,
                                  ULONG RequiredState, LMQ_LOCATOR_QUERY* Query);
   HRESULT LmqLocatorGetQueryCount(LMQ_LOCATOR_QUERY Query, ULONG* Count);
   HRESULT LmqLocatorGetQueryService(LMQ_LOCATOR_QUERY Query, ULONG Index,
                                    LMQ_LOCATOR_SERVICE_INFO* Service);
   HRESULT LmqLocatorCloseQuery(LMQ_LOCATOR_QUERY* Query);
   HRESULT LmqLocatorGetGeneration(LMQ_LOCATOR Locator, UINT64* Generation);
   HRESULT LmqLocatorWaitForChange(LMQ_LOCATOR Locator, UINT64 PreviousGeneration,
                                  UINT32 TimeoutMs, UINT64* Generation);

A null ``ServiceId`` selects all services. A nonzero ``RequiredState`` mask
selects records with at least one matching bit; zero accepts every advertised
state. Successful empty queries have zero entries. ``GetQueryService`` copies
one entry by zero-based index; an index at or beyond the count returns
``E_BOUNDS``. Publisher and registration GUIDs identify each advertisement;
applications can group records by service and instance GUID.

The generation identifies changes in the local directory. Capture it before
querying, then wait on that value to avoid losing a change between a query
and a wait. A successful wait returns a changed generation. An unchanged
generation returns ``HRESULT_FROM_WIN32(WAIT_TIMEOUT)``. Zero timeout polls;
``INFINITE`` waits until a change or an RPC/server failure. Compact heartbeat
renewal preserves the directory generation.

Directed links
==============

.. code-block:: c

   HRESULT LmqLocatorRegisterLink(LMQ_LOCATOR Locator,
                                 const LMQ_LOCATOR_LINK_INFO* Link,
                                 GUID* RegistrationId);
   HRESULT LmqLocatorUnregisterLink(LMQ_LOCATOR Locator,
                                   const GUID* RegistrationId);

The locator owner, LocalSystem, and enabled administrator tokens can manage
links. A connection owns its links. ``LinkId`` identifies an egress mapping
at ``SourceNodeId``; a zero source selects the local node. An explicit
source must identify that same local node.
``DestinationNodeId`` identifies a different node. ``Generation`` is positive
and must increase when the link configuration changes. ``Cost`` is in
1..1,000,000. ``MaximumPayloadBytes`` is positive. ``Reserved`` is zero.

``Flags`` combines ``LMQ_LOCATOR_LINK_SEND`` (1), ``RECEIVE`` (2),
``RELIABLE`` (4), and ``AUTHENTICATED`` (8). A forward edge requires ``SEND``.
Advertise a reverse edge to describe reverse reachability, including for a
duplex transport. Applications report capabilities that their configured
data transports and forwarding policy provide.

Route resolution and inspection
===============================

.. code-block:: c

   HRESULT LmqLocatorResolveRoute(LMQ_LOCATOR Locator, const GUID* ServiceId,
                                 const GUID* InstanceId,
                                 const LMQ_LOCATOR_ROUTE_OPTIONS* Options,
                                 LMQ_ROUTE* Route);
   HRESULT LmqRouteGetInfo(LMQ_ROUTE Route, LMQ_ROUTE_INFO* Info);
   HRESULT LmqRouteGetHop(LMQ_ROUTE Route, BOOL ReplyPath, ULONG Index,
                          LMQ_ROUTE_HOP* Hop);
   HRESULT LmqRouteGetNextHop(LMQ_ROUTE Route, const GUID* NodeId, BOOL ReplyPath,
                              LMQ_ROUTE_HOP* Hop, GUID* NextNodeId);
   HRESULT LmqRouteClose(LMQ_ROUTE* Route);

``ServiceId`` identifies the destination service. A null ``InstanceId`` lets
the locator select an instance. Null ``Options`` selects READY instances
and a forward route. Otherwise set ``Options.Size`` to its structure size,
``RequiredState`` to the desired state mask, and ``MinimumPayloadBytes`` to
the required complete routed payload size. A different ``Size`` returns
``E_INVALIDARG``. Zero state mask accepts every advertised state. Supported
option flags are:

* ``LMQ_LOCATOR_ROUTE_REQUIRE_REPLY``: resolve a reverse path to the local
  READY instance named by ``ReplyServiceId`` and ``ReplyInstanceId``. Register
  that instance through this locator with the local node as its host.
* ``LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE``: require the reported reliable
  capability on each selected edge.

The locator considers directed links, live nodes, payload limits, combined
forward/reply cost, reported load, and GUIDs. Each path has up to 32 node
records. A local destination has one terminal record. An unknown service, an
unknown instance, an instance on a node that is not live, or an unavailable
path returns ``HRESULT_FROM_WIN32(ERROR_NETWORK_UNREACHABLE)``. A missing
required local reply service returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``.

``Info`` identifies the endpoints, reply service, flags, hop counts, and
complete payload limits. ``GetHop`` copies a zero-based record from the
forward or reply path; an index at or beyond the hop count returns
``HRESULT_FROM_WIN32(ERROR_NO_MORE_ITEMS)``. Each record includes node
identity, incarnation, epoch, outgoing link GUID, link generation,
capabilities, and payload limit.

``GetNextHop`` locates ``NodeId`` in the selected path and returns that
record plus the next node GUID. At the terminal node it returns ``S_FALSE``
and a null next-node GUID. An absent node returns ``ERROR_NOT_FOUND`` as an
HRESULT. A router checks identity and link generation against its active
configuration before sending. Resolve again after a path becomes unusable.

Monikers, messages, and raw buffers
===================================

.. code-block:: c

   HRESULT LmqRouteFormatMoniker(LMQ_ROUTE Route, PWSTR Buffer,
                                SIZE_T BufferCch, SIZE_T* RequiredCch);
   HRESULT LmqRouteParseMoniker(PCWSTR Moniker, LMQ_ROUTE* Route);
   HRESULT LmqRouteWriteEnvelope(LMQ_ROUTE Route, BOOL ReplyPath,
                                const GUID* MessageId, const GUID* CorrelationId,
                                PVOID Buffer, ULONG Capacity, ULONG* RequiredBytes);
   HRESULT LmqRouteParseEnvelope(PCVOID Buffer, ULONG BufferSize, LMQ_ROUTE* Route,
                                BOOL* ReplyPath, GUID* MessageId,
                                GUID* CorrelationId, ULONG* PayloadOffset);
   HRESULT LmqCreateRoutedMessage(LMQ_ROUTE Route, BOOL ReplyPath,
                                const GUID* CorrelationId, USHORT FrameCountHint,
                                LMQ_MESSAGE* Message);
   HRESULT LmqGetMessageRoute(LMQ_MESSAGE Message, LMQ_ROUTE* Route,
                            BOOL* ReplyPath, GUID* MessageId, GUID* CorrelationId);

Formatting with a null buffer and zero capacity returns the required size
successfully. ``RequiredCch`` includes the string terminator. Envelope sizes
are in bytes. Short supplied buffers return an insufficient-buffer HRESULT.
The caller retains the supplied storage. Parse functions copy validated
routes into owned handles.

An envelope contains a complete route, message GUID, correlation GUID, and
direction. A null ``MessageId`` generates a GUID when the envelope is written.
A null correlation GUID selects zero. Raw payload starts at ``PayloadOffset``
or the size returned by ``WriteEnvelope``. Optional parse outputs can be null;
the route and payload-offset outputs are required.

Initialize messaging before using the message helpers. ``FrameCountHint``
counts application frames. ``CreateRoutedMessage`` adds an owned routing
envelope as frame zero; append application frames and post through a send
queue. Follow the normal message ownership rules. ``GetMessageRoute`` copies
the route from frame zero. Select ``ReplyPath`` and use the request's message
GUID as the correlation GUID when constructing a reply. Reply direction
requires a route with a reply path; ``WriteEnvelope`` and
``CreateRoutedMessage`` return ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` for a
route without one.

An application router maps link GUIDs to data egress transports and forwards
the envelope with its payload. Mesh peer options configure directory
replication. See :doc:`../guide/locator` for router responsibilities and
:doc:`locator-wire` for frame and raw-buffer encoding.

.. seealso::

   * :ref:`locator-operation-access`
     for access to publish services and resolve routes.
   * :ref:`directed-switch-two-hosts`
     for a complete deployment with separate request and reply routes.
