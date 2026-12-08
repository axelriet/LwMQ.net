# SPDX-License-Identifier: MIT
"""Locator connections, service registrations and queries, and routes.

A Locator owns one connection and the registrations made through it: closing
the connection, or losing the process, withdraws them. A ServiceQuery and a
Route own their native snapshot and stay valid after the connection closes.
Each connection serializes its own calls. A waiting call occupies its
connection: use a separate connection for simultaneous registration or query
operations.
"""

from __future__ import annotations

import ctypes as C
import os
from dataclasses import dataclass, field

from . import raw
from ._core import FALSE, OK, LwMQError, Status, _Owned, _OwnedState, check, timeout_ms, wide
from .messaging import Message, Runtime

ERROR_NO_MORE_ITEMS = 0x80070103
ERROR_NOT_FOUND = 0x80070490

STATE_READY = raw.LMQ_LOCATOR_STATE_READY
STATE_DRAINING = raw.LMQ_LOCATOR_STATE_DRAINING
STATE_STOPPED = raw.LMQ_LOCATOR_STATE_STOPPED
STATE_ALL = raw.LMQ_LOCATOR_STATE_ALL

LINK_SEND = raw.LMQ_LOCATOR_LINK_SEND
LINK_RECEIVE = raw.LMQ_LOCATOR_LINK_RECEIVE
LINK_RELIABLE = raw.LMQ_LOCATOR_LINK_RELIABLE
LINK_AUTHENTICATED = raw.LMQ_LOCATOR_LINK_AUTHENTICATED

ROUTE_REQUIRE_REPLY = raw.LMQ_LOCATOR_ROUTE_REQUIRE_REPLY
ROUTE_REQUIRE_RELIABLE = raw.LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE

#: The load of a node is a number from 0 to this value, in hundredths of a percent.
MAX_LOAD = raw.LMQ_LOCATOR_MAX_LOAD
#: The largest number of nodes in one path of a route.
MAX_ROUTE_HOPS = raw.LMQ_LOCATOR_MAX_ROUTE_HOPS
#: The service endpoint holds fewer characters than this.
SERVICE_ENDPOINT_MAX_CCH = raw.LMQ_LOCATOR_SERVICE_ENDPOINT_MAX_CCH


@dataclass(frozen=True, slots=True)
class Guid:
    """A GUID in the Windows byte layout: the first three fields are little endian."""

    data: bytes = bytes(16)

    def __post_init__(self):
        object.__setattr__(
            self,
            "data",
            self.data
            if isinstance(self.data, bytes)
            else memoryview(self.data).tobytes(),
        )
        if len(self.data) != 16:
            raise ValueError("a GUID contains exactly 16 bytes")

    @property
    def is_null(self) -> bool:
        return self.data == bytes(16)

    def native(self):
        value = raw.GUID()
        C.memmove(C.addressof(value), self.data, 16)
        return value

    @classmethod
    def _from_native(cls, value):
        return cls(C.string_at(C.addressof(value), 16))

    def __bytes__(self):
        return self.data

    def __str__(self):
        b = self.data
        return (
            "{%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-%02x%02x%02x%02x%02x%02x}"
            % (b[3], b[2], b[1], b[0], b[5], b[4], b[7], b[6], *b[8:16])
        )


Guid.NULL = Guid()


def _guid(value):
    return None if value is None else C.byref(value.native())


def _text(array) -> str:
    return bytes(array).decode("utf-16-le", errors="surrogatepass").split("\0", 1)[0]


def _connect_timeout(seconds):
    return 0 if seconds is None else timeout_ms(seconds)


def _checked_sid(sid):
    sid = bytes(sid)
    # Revision 1, at most 15 subauthorities, a 6-byte identifier authority, and
    # four bytes for each subauthority.
    if len(sid) < 8 or sid[0] != 1 or sid[1] > 15 or len(sid) != 8 + 4 * sid[1]:
        raise ValueError("a valid binary security identifier is required")
    return C.create_string_buffer(sid, len(sid))


@dataclass(slots=True)
class ServiceInfo:
    """The record of one service instance.

    publisher_node_id, registration_id, publisher_flags and revision belong to
    the locator: they are ignored when registering and updating.
    """

    service_id: Guid = Guid.NULL
    instance_id: Guid = Guid.NULL
    #: Guid.NULL selects the node of the connection when registering.
    hosting_node_id: Guid = Guid.NULL
    publisher_node_id: Guid = Guid.NULL
    registration_id: Guid = Guid.NULL
    state: int = STATE_READY
    load: int = 0
    #: Zero selects 65,536 bytes when registering.
    maximum_payload_bytes: int = 0
    publisher_flags: int = 0
    application_flags: int = 0
    revision: int = 0
    #: An application or LwMQ connection moniker of fewer than 512 characters.
    endpoint: str = ""

    def _native(self):
        native = raw.LMQ_LOCATOR_SERVICE_INFO()
        native.ServiceId = self.service_id.native()
        native.InstanceId = self.instance_id.native()
        native.HostingNodeId = self.hosting_node_id.native()
        native.State = self.state
        native.Load = self.load
        native.MaximumPayloadBytes = self.maximum_payload_bytes
        native.ApplicationFlags = self.application_flags
        if "\0" in self.endpoint:
            raise ValueError("an endpoint without embedded nulls is required")
        data = self.endpoint.encode("utf-16-le", errors="surrogatepass")
        units = len(data) // 2
        if units + 1 > len(native.Endpoint):
            raise ValueError("the endpoint must have fewer than 512 characters")
        C.memmove(C.addressof(native.Endpoint), data, len(data))
        return native

    @classmethod
    def _from_native(cls, native):
        return cls(
            Guid._from_native(native.ServiceId),
            Guid._from_native(native.InstanceId),
            Guid._from_native(native.HostingNodeId),
            Guid._from_native(native.PublisherNodeId),
            Guid._from_native(native.RegistrationId),
            native.State,
            native.Load,
            native.MaximumPayloadBytes,
            native.PublisherFlags,
            native.ApplicationFlags,
            native.Revision,
            _text(native.Endpoint),
        )


@dataclass(frozen=True, slots=True)
class NodeInfo:
    """The identity and state of a node."""

    #: Hundredths of a percent, from 0 to MAX_LOAD. Zero means no published load.
    load: int
    node_id: Guid
    incarnation_id: Guid
    epoch: int
    revision: int
    last_heard_age_ms: int
    service_count: int
    link_count: int

    @classmethod
    def _from_native(cls, native):
        return cls(
            native.Load,
            Guid._from_native(native.NodeId),
            Guid._from_native(native.IncarnationId),
            native.Epoch,
            native.Revision,
            native.LastHeardAgeMs,
            native.ServiceCount,
            native.LinkCount,
        )


def _node_info():
    native = raw.LMQ_LOCATOR_NODE_INFO()
    native.Size = C.sizeof(native)
    return native


@dataclass(frozen=True, slots=True)
class LinkInfo:
    """A directed link of the node of the connection."""

    link_id: Guid
    #: Guid.NULL selects the node of the connection.
    source_node_id: Guid
    destination_node_id: Guid
    #: Increase it for each configuration change.
    generation: int
    #: From 1 to 1,000,000.
    cost: int
    #: Bits of the LINK_* flags. LINK_SEND marks a forward edge.
    flags: int
    maximum_payload_bytes: int

    def _native(self):
        native = raw.LMQ_LOCATOR_LINK_INFO()
        native.LinkId = self.link_id.native()
        native.SourceNodeId = self.source_node_id.native()
        native.DestinationNodeId = self.destination_node_id.native()
        native.Generation = self.generation
        native.Cost = self.cost
        native.Flags = self.flags
        native.MaximumPayloadBytes = self.maximum_payload_bytes
        return native


@dataclass(frozen=True, slots=True)
class RouteOptions:
    """Options of Locator.resolve_route. The default selects a forward route to a ready instance."""

    #: Bits of the ROUTE_* flags.
    flags: int = 0
    minimum_payload_bytes: int = 0
    #: A mask of STATE_* bits. Zero selects ready instances.
    required_state: int = 0
    #: A ready service of this node, for a route with a reply path.
    reply_service_id: Guid = Guid.NULL
    reply_instance_id: Guid = Guid.NULL

    def _native(self):
        native = raw.LMQ_LOCATOR_ROUTE_OPTIONS()
        native.Size = C.sizeof(native)
        native.Flags = self.flags
        native.MinimumPayloadBytes = self.minimum_payload_bytes
        native.RequiredState = self.required_state
        native.ReplyServiceId = self.reply_service_id.native()
        native.ReplyInstanceId = self.reply_instance_id.native()
        return native


@dataclass(frozen=True, slots=True)
class RouteHop:
    """A node record of the forward or reply path of a route."""

    node_id: Guid
    incarnation_id: Guid
    outgoing_link_id: Guid
    node_epoch: int
    link_generation: int
    link_flags: int
    maximum_payload_bytes: int

    @classmethod
    def _from_native(cls, native):
        return cls(
            Guid._from_native(native.NodeId),
            Guid._from_native(native.IncarnationId),
            Guid._from_native(native.OutgoingLinkId),
            native.NodeEpoch,
            native.LinkGeneration,
            native.LinkFlags,
            native.MaximumPayloadBytes,
        )


@dataclass(frozen=True, slots=True)
class RouteInfo:
    """The description of a route. mesh_id is the namespace GUID."""

    mesh_id: Guid
    service_id: Guid
    instance_id: Guid
    source_node_id: Guid
    destination_node_id: Guid
    reply_service_id: Guid
    reply_instance_id: Guid
    flags: int
    maximum_payload_bytes: int
    reply_maximum_payload_bytes: int
    forward_hop_count: int
    reply_hop_count: int


@dataclass(frozen=True, slots=True)
class NextHop:
    """The node after another in a path of a route."""

    #: The record of the node that was searched.
    hop: RouteHop
    #: Guid.NULL at the destination.
    next_node_id: Guid
    #: The searched node is the destination of the path.
    destination: bool


@dataclass(frozen=True, slots=True)
class MessageRoute:
    """A route with the direction and identifiers of a routing envelope or routed message."""

    route: Route
    reply_path: bool
    message_id: Guid
    correlation_id: Guid
    #: The offset of the payload after the envelope, in bytes. Zero for a message.
    payload_offset: int = field(default=0)


class Route(_Owned):
    """A complete, immutable route. It stays valid after the connection that resolved it closes."""

    def __init__(self, runtime: Runtime, handle):
        # Adopts a native route handle; use parse_moniker or Locator.resolve_route.
        pin = runtime._pin()
        if not handle:
            pin.release()
            raise LwMQError(0x8000FFFF)
        self._own(
            _OwnedState(pin.library, handle, pin.library.LmqRouteClose, pin.release)
        )

    @classmethod
    def parse_moniker(cls, runtime: Runtime, moniker: str):
        """Makes a route from a moniker, which holds the complete route."""
        state = runtime._pin()
        try:
            handle = raw.LMQ_ROUTE()
            check(state.library.LmqRouteParseMoniker(wide(moniker), C.byref(handle)))
        finally:
            state.release()
        return cls(runtime, handle)

    @classmethod
    def parse_envelope(cls, runtime: Runtime, buffer) -> MessageRoute:
        """Reads a routing envelope, with an optional raw payload after it."""
        data = bytes(buffer)
        if len(data) > 0xFFFFFFFF:
            raise OverflowError("the buffer is larger than the native size limit")
        state = runtime._pin()
        try:
            source = C.create_string_buffer(data, max(1, len(data)))
            handle, reply = raw.LMQ_ROUTE(), raw.BOOL()
            message_id, correlation_id, offset = raw.GUID(), raw.GUID(), raw.ULONG()
            check(
                state.library.LmqRouteParseEnvelope(
                    source,
                    len(data),
                    C.byref(handle),
                    C.byref(reply),
                    C.byref(message_id),
                    C.byref(correlation_id),
                    C.byref(offset),
                )
            )
        finally:
            state.release()
        return MessageRoute(
            cls(runtime, handle),
            bool(reply.value),
            Guid._from_native(message_id),
            Guid._from_native(correlation_id),
            offset.value,
        )

    @classmethod
    def from_message(cls, runtime: Runtime, message: Message) -> MessageRoute:
        """Copies the route from frame zero of a routed message."""
        state = runtime._pin()
        try:
            handle, reply = raw.LMQ_ROUTE(), raw.BOOL()
            message_id, correlation_id = raw.GUID(), raw.GUID()
            with message._state.lock, message._state.operation() as native:
                check(
                    state.library.LmqGetMessageRoute(
                        native,
                        C.byref(handle),
                        C.byref(reply),
                        C.byref(message_id),
                        C.byref(correlation_id),
                    )
                )
        finally:
            state.release()
        return MessageRoute(
            cls(runtime, handle),
            bool(reply.value),
            Guid._from_native(message_id),
            Guid._from_native(correlation_id),
        )

    def info(self) -> RouteInfo:
        native = raw.LMQ_ROUTE_INFO()
        with self._state.operation() as handle:
            check(self._state.library.LmqRouteGetInfo(handle, C.byref(native)))
        return RouteInfo(
            Guid._from_native(native.MeshId),
            Guid._from_native(native.ServiceId),
            Guid._from_native(native.InstanceId),
            Guid._from_native(native.SourceNodeId),
            Guid._from_native(native.DestinationNodeId),
            Guid._from_native(native.ReplyServiceId),
            Guid._from_native(native.ReplyInstanceId),
            native.Flags,
            native.MaximumPayloadBytes,
            native.ReplyMaximumPayloadBytes,
            native.ForwardHopCount,
            native.ReplyHopCount,
        )

    def hop(self, index: int, *, reply_path: bool = False) -> RouteHop:
        """A node record of the forward or reply path. An index outside the
        path raises LwMQError for ERROR_NO_MORE_ITEMS."""
        if not isinstance(index, int) or not 0 <= index <= 0xFFFFFFFF:
            raise ValueError("index must be between 0 and 4294967295")
        native = raw.LMQ_ROUTE_HOP()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqRouteGetHop(
                    handle, int(bool(reply_path)), index, C.byref(native)
                )
            )
        return RouteHop._from_native(native)

    def next_hop(self, node_id: Guid, *, reply_path: bool = False) -> NextHop:
        """Finds a node in a path, and gets its record and the next node."""
        node, native, following = node_id.native(), raw.LMQ_ROUTE_HOP(), raw.GUID()
        with self._state.operation() as handle:
            status = check(
                self._state.library.LmqRouteGetNextHop(
                    handle,
                    C.byref(node),
                    int(bool(reply_path)),
                    C.byref(native),
                    C.byref(following),
                )
            )
        return NextHop(
            RouteHop._from_native(native),
            Guid._from_native(following),
            status == FALSE,
        )

    def moniker(self) -> str:
        """The route as a moniker string."""
        required = raw.SIZE_T()
        with self._state.operation() as handle:
            library = self._state.library
            check(library.LmqRouteFormatMoniker(handle, None, 0, C.byref(required)))
            units = (raw.WCHAR * required.value)()
            written = raw.SIZE_T()
            check(
                library.LmqRouteFormatMoniker(
                    handle, units, required.value, C.byref(written)
                )
            )
        return _text(units)

    def write_envelope(
        self,
        *,
        reply_path: bool = False,
        message_id: Guid | None = None,
        correlation_id: Guid | None = None,
    ) -> bytes:
        """Writes the routing envelope of the route. The raw payload follows
        the returned bytes. None for message_id creates a new GUID; None for
        correlation_id selects GUID_NULL. A reply path that the route lacks
        raises LwMQError for ERROR_NOT_FOUND."""
        with self._state.operation() as handle:
            library = self._state.library
            arguments = (
                handle,
                int(bool(reply_path)),
                _guid(message_id),
                _guid(correlation_id),
            )
            required = raw.ULONG()
            check(
                library.LmqRouteWriteEnvelope(
                    *arguments, None, 0, C.byref(required)
                )
            )
            buffer = C.create_string_buffer(max(1, required.value))
            written = raw.ULONG()
            check(
                library.LmqRouteWriteEnvelope(
                    *arguments, buffer, required.value, C.byref(written)
                )
            )
        return buffer.raw[: written.value]

    def create_message(
        self,
        runtime: Runtime,
        *,
        reply_path: bool = False,
        correlation_id: Guid | None = None,
        frame_count_hint: int = 1,
    ) -> Message:
        """Creates a message that holds a copy of the route in frame zero.
        Append the application frames, then post it."""
        if not isinstance(frame_count_hint, int) or not 0 <= frame_count_hint <= 0xFFFF:
            raise ValueError("frame_count_hint must be between 0 and 65535")
        state = runtime._pin()
        try:
            message = raw.LMQ_MESSAGE()
            with self._state.operation() as handle:
                check(
                    state.library.LmqCreateRoutedMessage(
                        handle,
                        int(bool(reply_path)),
                        _guid(correlation_id),
                        frame_count_hint,
                        C.byref(message),
                    )
                )
        except BaseException:
            state.release()
            raise
        return Message._adopt(state, message)


class ServiceQuery(_Owned):
    """A snapshot of service records. It stays valid after the connection closes."""

    def __init__(self, runtime: Runtime, handle):
        pin = runtime._pin()
        if not handle:
            pin.release()
            raise LwMQError(0x8000FFFF)
        self._own(
            _OwnedState(
                pin.library, handle, pin.library.LmqLocatorCloseQuery, pin.release
            )
        )

    def __len__(self) -> int:
        count = raw.ULONG()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorGetQueryCount(handle, C.byref(count))
            )
        return count.value

    def __getitem__(self, index: int) -> ServiceInfo:
        """A copy of one record. An index that is not less than the count
        raises IndexError."""
        count = len(self)
        if not isinstance(index, int):
            raise TypeError("a record index is an integer")
        if index < 0:
            index += count
        if not 0 <= index < count:
            raise IndexError("record index out of range")
        native = raw.LMQ_LOCATOR_SERVICE_INFO()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorGetQueryService(
                    handle, index, C.byref(native)
                )
            )
        return ServiceInfo._from_native(native)

    def __iter__(self):
        for index in range(len(self)):
            yield self[index]

    def to_list(self) -> list[ServiceInfo]:
        return list(self)


class Locator(_Owned):
    """A connection to a locator. It owns the registrations that it makes."""

    def __init__(
        self,
        runtime: Runtime,
        endpoint: str | os.PathLike | None = None,
        *,
        timeout: float | None = None,
        namespace_id: Guid | None = None,
        expected_server_sid: bytes | None = None,
    ):
        """Connects to a locator. None for endpoint selects the default
        endpoint; None for timeout selects 30,000 ms for each call.
        expected_server_sid (binary SID) requires a locator that runs as that
        account or service; None accepts SYSTEM or the user of the calling
        process. A namespace_id that the locator does not serve raises
        LwMQError for ERROR_NOT_FOUND; None or Guid.NULL selects the first
        namespace."""
        sid = None if expected_server_sid is None else _checked_sid(expected_server_sid)
        limit = _connect_timeout(timeout)
        pin = runtime._pin()
        try:
            handle = raw.LMQ_LOCATOR()
            check(
                pin.library.LmqLocatorConnectNamespace(
                    None if endpoint is None else wide(endpoint),
                    _guid(namespace_id),
                    limit,
                    sid,
                    C.byref(handle),
                )
            )
            if not handle:
                raise LwMQError(0x8000FFFF)
        except BaseException:
            pin.release()
            raise
        self._runtime = runtime
        self._own(
            _OwnedState(pin.library, handle, pin.library.LmqLocatorClose, pin.release)
        )

    def node_info(self) -> tuple[NodeInfo, Guid]:
        """The identity and state of the local node, and the namespace of the connection."""
        native, namespace = _node_info(), raw.GUID()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorGetNodeInfo(
                    handle, C.byref(native), C.byref(namespace)
                )
            )
        return NodeInfo._from_native(native), Guid._from_native(namespace)

    def query_node(self, node_id: Guid | None = None) -> NodeInfo:
        """The state of a node of the namespace. None selects the local node;
        a node that the directory does not hold raises LwMQError for
        ERROR_NOT_FOUND."""
        native = _node_info()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorQueryNode(
                    handle, _guid(node_id), C.byref(native)
                )
            )
        return NodeInfo._from_native(native)

    def register_service(self, service: ServiceInfo) -> Guid:
        """Registers a service instance. The connection owns the registration."""
        native, registration = service._native(), raw.GUID()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorRegisterService(
                    handle, C.byref(native), C.byref(registration)
                )
            )
        return Guid._from_native(registration)

    def update_service(self, registration_id: Guid, service: ServiceInfo) -> Status:
        """Updates a registration of this connection."""
        native, registration = service._native(), registration_id.native()
        with self._state.operation() as handle:
            return check(
                self._state.library.LmqLocatorUpdateService(
                    handle, C.byref(registration), C.byref(native)
                )
            )

    def unregister_service(self, registration_id: Guid) -> Status:
        """Withdraws a registration of this connection."""
        registration = registration_id.native()
        with self._state.operation() as handle:
            return check(
                self._state.library.LmqLocatorUnregisterService(
                    handle, C.byref(registration)
                )
            )

    def query_services(
        self, service_id: Guid | None = None, required_state: int = 0
    ) -> ServiceQuery:
        """A snapshot of the service records that agree with the filter. None
        selects all services; a zero required_state selects all states."""
        if not isinstance(required_state, int) or not 0 <= required_state <= 0xFFFFFFFF:
            raise ValueError("required_state must be a 32-bit mask")
        query = raw.LMQ_LOCATOR_QUERY()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorQueryServices(
                    handle, _guid(service_id), required_state, C.byref(query)
                )
            )
        return ServiceQuery(self._runtime, query)

    def resolve_route(
        self,
        service_id: Guid,
        instance_id: Guid | None = None,
        options: RouteOptions | None = None,
    ) -> Route:
        """Selects a reachable instance of a service and returns its route."""
        service = service_id.native()
        native = None if options is None else options._native()
        route = raw.LMQ_ROUTE()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorResolveRoute(
                    handle,
                    C.byref(service),
                    _guid(instance_id),
                    None if native is None else C.byref(native),
                    C.byref(route),
                )
            )
        return Route(self._runtime, route)

    def register_link(self, link: LinkInfo) -> Guid:
        """Registers a directed link from the local node. It needs locator
        administration rights."""
        native, registration = link._native(), raw.GUID()
        with self._state.operation() as handle:
            check(
                self._state.library.LmqLocatorRegisterLink(
                    handle, C.byref(native), C.byref(registration)
                )
            )
        return Guid._from_native(registration)

    def unregister_link(self, registration_id: Guid) -> Status:
        """Withdraws a link registration of this connection."""
        registration = registration_id.native()
        with self._state.operation() as handle:
            return check(
                self._state.library.LmqLocatorUnregisterLink(
                    handle, C.byref(registration)
                )
            )

    @property
    def generation(self) -> int:
        """The current generation of the local directory."""
        value = raw.UINT64()
        with self._state.operation() as handle:
            check(self._state.library.LmqLocatorGetGeneration(handle, C.byref(value)))
        return value.value

    def wait_for_change(
        self, previous: int, timeout: float | None = None
    ) -> int | None:
        """Waits until the generation differs from previous, and returns the
        new one. None for timeout waits for a change or a failure; zero polls.
        Returns None when the generation stayed unchanged. The call occupies
        the connection."""
        if not isinstance(previous, int) or not 0 <= previous <= 0xFFFFFFFFFFFFFFFF:
            raise ValueError("previous must be a 64-bit generation")
        limit = timeout_ms(timeout)
        value = raw.UINT64()
        with self._state.operation() as handle:
            result = self._state.library.LmqLocatorWaitForChange(
                handle, previous, limit, C.byref(value)
            )
        if (result & 0xFFFFFFFF) == 0x80070102:
            return None
        check(result)
        return value.value


__all__ = [
    "ERROR_NOT_FOUND",
    "ERROR_NO_MORE_ITEMS",
    "FALSE",
    "Guid",
    "LinkInfo",
    "Locator",
    "MAX_LOAD",
    "MAX_ROUTE_HOPS",
    "MessageRoute",
    "NextHop",
    "NodeInfo",
    "OK",
    "Route",
    "RouteHop",
    "RouteInfo",
    "RouteOptions",
    "SERVICE_ENDPOINT_MAX_CCH",
    "ServiceInfo",
    "ServiceQuery",
]
