//! Locator connections, service registrations and queries, and routes.
//!
//! A [`Locator`] owns one connection and the registrations made through it:
//! closing the connection, or losing the process, withdraws them. A
//! [`ServiceQuery`] and a [`Route`] own their native snapshot and stay valid
//! after the connection closes. Each connection serializes its own calls. A
//! waiting call occupies its connection: use a separate connection for
//! simultaneous registration or query operations.
use crate::error::{bytes, check};
use crate::messaging::{Message, Runtime};
use crate::wide::WideCString;
use crate::{Error, Result, Status, sys};
use std::{
    ffi::{OsStr, OsString},
    fmt,
    os::windows::ffi::OsStringExt,
    ptr,
    time::Duration,
};

/// Bits of the service state mask (`LMQ_LOCATOR_STATE_*`).
pub mod state {
    use crate::sys;
    pub const READY: u32 = sys::LMQ_LOCATOR_STATE_READY;
    pub const DRAINING: u32 = sys::LMQ_LOCATOR_STATE_DRAINING;
    pub const STOPPED: u32 = sys::LMQ_LOCATOR_STATE_STOPPED;
    /// Selects every state.
    pub const ALL: u32 = sys::LMQ_LOCATOR_STATE_ALL;
}

/// Bits of the link flags (`LMQ_LOCATOR_LINK_*`).
pub mod link {
    use crate::sys;
    pub const SEND: u32 = sys::LMQ_LOCATOR_LINK_SEND;
    pub const RECEIVE: u32 = sys::LMQ_LOCATOR_LINK_RECEIVE;
    pub const RELIABLE: u32 = sys::LMQ_LOCATOR_LINK_RELIABLE;
    pub const AUTHENTICATED: u32 = sys::LMQ_LOCATOR_LINK_AUTHENTICATED;
}

/// Bits of the route option flags (`LMQ_LOCATOR_ROUTE_*`).
pub mod route_flags {
    use crate::sys;
    pub const REQUIRE_REPLY: u32 = sys::LMQ_LOCATOR_ROUTE_REQUIRE_REPLY;
    pub const REQUIRE_RELIABLE: u32 = sys::LMQ_LOCATOR_ROUTE_REQUIRE_RELIABLE;
}

/// The load of a node is a number from 0 to this value, in hundredths of a percent.
pub const MAX_LOAD: u32 = sys::LMQ_LOCATOR_MAX_LOAD;
/// The largest number of nodes in one path of a route.
pub const MAX_ROUTE_HOPS: u32 = sys::LMQ_LOCATOR_MAX_ROUTE_HOPS;
/// The `PublisherFlags` bit that a locator sets for a trusted publisher.
pub const PUBLISHER_TRUSTED: u32 = sys::LMQ_LOCATOR_PUBLISHER_TRUSTED;

/// A GUID in the Windows byte layout: the first three fields are little endian.
#[derive(Clone, Copy, Default, Eq, Hash, PartialEq)]
pub struct Guid([u8; 16]);
impl Guid {
    /// The all-zero GUID, `GUID_NULL`.
    pub const NULL: Self = Self([0; 16]);
    pub const fn from_bytes(bytes: [u8; 16]) -> Self {
        Self(bytes)
    }
    pub const fn to_bytes(self) -> [u8; 16] {
        self.0
    }
    pub fn is_null(self) -> bool {
        self == Self::NULL
    }
    pub(crate) fn to_native(self) -> sys::GUID {
        let b = self.0;
        sys::GUID {
            Data1: u32::from_le_bytes([b[0], b[1], b[2], b[3]]),
            Data2: u16::from_le_bytes([b[4], b[5]]),
            Data3: u16::from_le_bytes([b[6], b[7]]),
            Data4: [b[8], b[9], b[10], b[11], b[12], b[13], b[14], b[15]],
        }
    }
    pub(crate) fn from_native(value: &sys::GUID) -> Self {
        let mut b = [0u8; 16];
        b[0..4].copy_from_slice(&value.Data1.to_le_bytes());
        b[4..6].copy_from_slice(&value.Data2.to_le_bytes());
        b[6..8].copy_from_slice(&value.Data3.to_le_bytes());
        b[8..16].copy_from_slice(&value.Data4);
        Self(b)
    }
}
impl fmt::Display for Guid {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        let b = &self.0;
        write!(
            f,
            "{{{:02x}{:02x}{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}-{:02x}{:02x}{:02x}{:02x}{:02x}{:02x}}}",
            b[3],
            b[2],
            b[1],
            b[0],
            b[5],
            b[4],
            b[7],
            b[6],
            b[8],
            b[9],
            b[10],
            b[11],
            b[12],
            b[13],
            b[14],
            b[15]
        )
    }
}
impl fmt::Debug for Guid {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "Guid{self}")
    }
}

fn timeout_ms(timeout: Option<Duration>) -> Result<u32> {
    match timeout {
        None => Ok(0),
        Some(duration) => {
            let millis = u32::try_from(duration.as_millis()).map_err(|_| Error::OVERFLOW)?;
            if millis == u32::MAX {
                return Err(Error::INVALID_ARGUMENT);
            }
            Ok(millis)
        }
    }
}

fn wide_to_os(units: &[u16]) -> OsString {
    let end = units
        .iter()
        .position(|&unit| unit == 0)
        .unwrap_or(units.len());
    OsString::from_wide(&units[..end])
}

/// The record of one service instance. `publisher_node_id`, `registration_id`,
/// and `revision` belong to the locator; `publisher_flags` is set by it.
#[derive(Clone, Debug, Default, Eq, PartialEq)]
pub struct ServiceInfo {
    pub service_id: Guid,
    pub instance_id: Guid,
    /// `Guid::NULL` selects the node of the connection when registering.
    pub hosting_node_id: Guid,
    pub publisher_node_id: Guid,
    pub registration_id: Guid,
    pub state: u32,
    pub load: u32,
    /// Zero selects 65,536 bytes when registering.
    pub maximum_payload_bytes: u32,
    pub publisher_flags: u32,
    pub application_flags: u64,
    pub revision: u64,
    /// An application or LwMQ connection moniker, of fewer than 512 characters.
    pub endpoint: OsString,
}
impl ServiceInfo {
    /// A record for [`Locator::register_service`] and [`Locator::update_service`]:
    /// the fields that the locator assigns are zero.
    pub fn new(
        service_id: Guid,
        instance_id: Guid,
        state: u32,
        endpoint: impl AsRef<OsStr>,
    ) -> Self {
        Self {
            service_id,
            instance_id,
            state,
            endpoint: endpoint.as_ref().to_os_string(),
            ..Self::default()
        }
    }
    fn to_native(&self) -> Result<sys::LMQ_LOCATOR_SERVICE_INFO> {
        use std::os::windows::ffi::OsStrExt;
        // The locator assigns the publisher node, the registration, the
        // publisher flags and the revision, and an application passes zero.
        let mut native = sys::LMQ_LOCATOR_SERVICE_INFO {
            ServiceId: self.service_id.to_native(),
            InstanceId: self.instance_id.to_native(),
            HostingNodeId: self.hosting_node_id.to_native(),
            State: self.state,
            Load: self.load,
            MaximumPayloadBytes: self.maximum_payload_bytes,
            ApplicationFlags: self.application_flags,
            ..Default::default()
        };
        let capacity = native.Endpoint.len();
        for (count, unit) in self.endpoint.encode_wide().enumerate() {
            if unit == 0 || count + 1 >= capacity {
                return Err(Error::INVALID_ARGUMENT);
            }
            native.Endpoint[count] = unit;
        }
        Ok(native)
    }
    fn from_native(native: &sys::LMQ_LOCATOR_SERVICE_INFO) -> Self {
        Self {
            service_id: Guid::from_native(&native.ServiceId),
            instance_id: Guid::from_native(&native.InstanceId),
            hosting_node_id: Guid::from_native(&native.HostingNodeId),
            publisher_node_id: Guid::from_native(&native.PublisherNodeId),
            registration_id: Guid::from_native(&native.RegistrationId),
            state: native.State,
            load: native.Load,
            maximum_payload_bytes: native.MaximumPayloadBytes,
            publisher_flags: native.PublisherFlags,
            application_flags: native.ApplicationFlags,
            revision: native.Revision,
            endpoint: wide_to_os(&native.Endpoint),
        }
    }
}

/// The identity and state of a node.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct NodeInfo {
    /// Hundredths of a percent, from 0 to [`MAX_LOAD`]. Zero means no published load.
    pub load: u32,
    pub node_id: Guid,
    pub incarnation_id: Guid,
    pub epoch: u64,
    pub revision: u64,
    pub last_heard_age_ms: u64,
    pub service_count: u32,
    pub link_count: u32,
}
impl NodeInfo {
    fn native() -> Result<sys::LMQ_LOCATOR_NODE_INFO> {
        Ok(sys::LMQ_LOCATOR_NODE_INFO {
            Size: u32::try_from(size_of::<sys::LMQ_LOCATOR_NODE_INFO>())
                .map_err(|_| Error::OVERFLOW)?,
            ..Default::default()
        })
    }
    fn from_native(native: &sys::LMQ_LOCATOR_NODE_INFO) -> Self {
        Self {
            load: native.Load,
            node_id: Guid::from_native(&native.NodeId),
            incarnation_id: Guid::from_native(&native.IncarnationId),
            epoch: native.Epoch,
            revision: native.Revision,
            last_heard_age_ms: native.LastHeardAgeMs,
            service_count: native.ServiceCount,
            link_count: native.LinkCount,
        }
    }
}

/// A directed link of the node of the connection.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct LinkInfo {
    pub link_id: Guid,
    /// `Guid::NULL` selects the node of the connection.
    pub source_node_id: Guid,
    pub destination_node_id: Guid,
    /// Increase it for each configuration change.
    pub generation: u64,
    /// From 1 to 1,000,000.
    pub cost: u32,
    /// Bits of [`link`]. `link::SEND` marks a forward edge.
    pub flags: u32,
    pub maximum_payload_bytes: u32,
}
impl LinkInfo {
    fn to_native(self) -> sys::LMQ_LOCATOR_LINK_INFO {
        sys::LMQ_LOCATOR_LINK_INFO {
            LinkId: self.link_id.to_native(),
            SourceNodeId: self.source_node_id.to_native(),
            DestinationNodeId: self.destination_node_id.to_native(),
            Generation: self.generation,
            Cost: self.cost,
            Flags: self.flags,
            MaximumPayloadBytes: self.maximum_payload_bytes,
            Reserved: 0,
        }
    }
}

/// Options of [`Locator::resolve_route`]. The default selects a forward route
/// to a ready instance.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct RouteOptions {
    /// Bits of [`route_flags`].
    pub flags: u32,
    pub minimum_payload_bytes: u32,
    /// A mask of [`state`] bits. Zero selects ready instances.
    pub required_state: u32,
    /// A ready service of this node, for a route with a reply path.
    pub reply_service_id: Guid,
    pub reply_instance_id: Guid,
}
impl RouteOptions {
    fn to_native(self) -> Result<sys::LMQ_LOCATOR_ROUTE_OPTIONS> {
        Ok(sys::LMQ_LOCATOR_ROUTE_OPTIONS {
            Size: u32::try_from(size_of::<sys::LMQ_LOCATOR_ROUTE_OPTIONS>())
                .map_err(|_| Error::OVERFLOW)?,
            Flags: self.flags,
            MinimumPayloadBytes: self.minimum_payload_bytes,
            RequiredState: self.required_state,
            ReplyServiceId: self.reply_service_id.to_native(),
            ReplyInstanceId: self.reply_instance_id.to_native(),
        })
    }
}

/// A node record of the forward or reply path of a route.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct RouteHop {
    pub node_id: Guid,
    pub incarnation_id: Guid,
    pub outgoing_link_id: Guid,
    pub node_epoch: u64,
    pub link_generation: u64,
    pub link_flags: u32,
    pub maximum_payload_bytes: u32,
}
impl RouteHop {
    fn from_native(native: &sys::LMQ_ROUTE_HOP) -> Self {
        Self {
            node_id: Guid::from_native(&native.NodeId),
            incarnation_id: Guid::from_native(&native.IncarnationId),
            outgoing_link_id: Guid::from_native(&native.OutgoingLinkId),
            node_epoch: native.NodeEpoch,
            link_generation: native.LinkGeneration,
            link_flags: native.LinkFlags,
            maximum_payload_bytes: native.MaximumPayloadBytes,
        }
    }
}

/// The description of a route. `mesh_id` is the namespace GUID.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub struct RouteInfo {
    pub mesh_id: Guid,
    pub service_id: Guid,
    pub instance_id: Guid,
    pub source_node_id: Guid,
    pub destination_node_id: Guid,
    pub reply_service_id: Guid,
    pub reply_instance_id: Guid,
    pub flags: u32,
    pub maximum_payload_bytes: u32,
    pub reply_maximum_payload_bytes: u32,
    pub forward_hop_count: u32,
    pub reply_hop_count: u32,
}

/// The node after another in a path of a route.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct NextHop {
    /// The record of the node that was searched.
    pub hop: RouteHop,
    /// `Guid::NULL` at the destination.
    pub next_node_id: Guid,
    /// The searched node is the destination of the path.
    pub destination: bool,
}

/// A routing envelope read from a buffer.
#[derive(Debug)]
pub struct ParsedEnvelope {
    pub route: Route,
    pub reply_path: bool,
    pub message_id: Guid,
    pub correlation_id: Guid,
    /// The offset of the payload after the envelope, in bytes.
    pub payload_offset: usize,
}

/// The route of a routed message, with its direction and identifiers.
#[derive(Debug)]
pub struct MessageRoute {
    pub route: Route,
    pub reply_path: bool,
    pub message_id: Guid,
    pub correlation_id: Guid,
}

/// A complete, immutable route. It stays valid after the connection that
/// resolved it closes.
pub struct Route {
    handle: sys::LMQ_ROUTE,
}
// SAFETY: a route is an immutable native snapshot that is owned by this value.
unsafe impl Send for Route {}
unsafe impl Sync for Route {}
impl Route {
    fn from_handle(handle: sys::LMQ_ROUTE) -> Result<Self> {
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self { handle })
    }
    pub fn as_raw(&self) -> sys::LMQ_ROUTE {
        self.handle
    }
    /// Makes a route from a moniker, which holds the complete route.
    pub fn parse_moniker(moniker: impl AsRef<OsStr>) -> Result<Self> {
        let moniker = WideCString::new(moniker.as_ref())?;
        let mut handle = ptr::null_mut();
        // SAFETY: a terminated string and a writable output.
        check(unsafe { sys::LmqRouteParseMoniker(moniker.as_ptr(), &mut handle) })?;
        Self::from_handle(handle)
    }
    /// Reads a routing envelope, with an optional raw payload after it.
    pub fn parse_envelope(buffer: &[u8]) -> Result<ParsedEnvelope> {
        let size = u32::try_from(buffer.len()).map_err(|_| Error::OVERFLOW)?;
        let mut handle = ptr::null_mut();
        let mut reply = 0;
        let mut message_id = sys::GUID::default();
        let mut correlation_id = sys::GUID::default();
        let mut offset = 0;
        // SAFETY: the slice is live for the call, and the outputs are writable.
        check(unsafe {
            sys::LmqRouteParseEnvelope(
                buffer.as_ptr().cast(),
                size,
                &mut handle,
                &mut reply,
                &mut message_id,
                &mut correlation_id,
                &mut offset,
            )
        })?;
        Ok(ParsedEnvelope {
            route: Self::from_handle(handle)?,
            reply_path: reply != 0,
            message_id: Guid::from_native(&message_id),
            correlation_id: Guid::from_native(&correlation_id),
            payload_offset: usize::try_from(offset).map_err(|_| Error::OVERFLOW)?,
        })
    }
    /// The description of the route.
    pub fn info(&self) -> Result<RouteInfo> {
        let mut native = sys::LMQ_ROUTE_INFO::default();
        // SAFETY: a live route and a writable output.
        check(unsafe { sys::LmqRouteGetInfo(self.handle, &mut native) })?;
        Ok(RouteInfo {
            mesh_id: Guid::from_native(&native.MeshId),
            service_id: Guid::from_native(&native.ServiceId),
            instance_id: Guid::from_native(&native.InstanceId),
            source_node_id: Guid::from_native(&native.SourceNodeId),
            destination_node_id: Guid::from_native(&native.DestinationNodeId),
            reply_service_id: Guid::from_native(&native.ReplyServiceId),
            reply_instance_id: Guid::from_native(&native.ReplyInstanceId),
            flags: native.Flags,
            maximum_payload_bytes: native.MaximumPayloadBytes,
            reply_maximum_payload_bytes: native.ReplyMaximumPayloadBytes,
            forward_hop_count: native.ForwardHopCount,
            reply_hop_count: native.ReplyHopCount,
        })
    }
    /// A node record of the forward or reply path. An index outside the path
    /// fails with `ERROR_NO_MORE_ITEMS`.
    pub fn hop(&self, reply_path: bool, index: u32) -> Result<RouteHop> {
        let mut native = sys::LMQ_ROUTE_HOP::default();
        // SAFETY: a live route and a writable output.
        check(unsafe {
            sys::LmqRouteGetHop(self.handle, i32::from(reply_path), index, &mut native)
        })?;
        Ok(RouteHop::from_native(&native))
    }
    /// Finds a node in a path, and gets its record and the next node.
    pub fn next_hop(&self, node_id: Guid, reply_path: bool) -> Result<NextHop> {
        let node = node_id.to_native();
        let mut hop = sys::LMQ_ROUTE_HOP::default();
        let mut next = sys::GUID::default();
        // SAFETY: a live route, and live inputs and outputs.
        let status = check(unsafe {
            sys::LmqRouteGetNextHop(
                self.handle,
                &node,
                i32::from(reply_path),
                &mut hop,
                &mut next,
            )
        })?;
        Ok(NextHop {
            hop: RouteHop::from_native(&hop),
            next_node_id: Guid::from_native(&next),
            destination: status == Status::FALSE,
        })
    }
    /// The route as a moniker string.
    pub fn moniker(&self) -> Result<OsString> {
        let mut required = 0usize;
        // SAFETY: a null buffer with zero capacity asks for the size.
        check(unsafe {
            sys::LmqRouteFormatMoniker(self.handle, ptr::null_mut(), 0, &mut required)
        })?;
        let mut units = Vec::new();
        units.try_reserve_exact(required)?;
        units.resize(required, 0u16);
        let mut written = 0usize;
        // SAFETY: the buffer holds `required` characters.
        check(unsafe {
            sys::LmqRouteFormatMoniker(self.handle, units.as_mut_ptr(), required, &mut written)
        })?;
        Ok(wide_to_os(&units))
    }
    /// Writes the routing envelope of the route. The raw payload follows the
    /// returned bytes. `None` for `message_id` creates a new GUID; `None` for
    /// `correlation_id` selects `GUID_NULL`. A reply path that the route lacks
    /// fails with `ERROR_NOT_FOUND`.
    pub fn write_envelope(
        &self,
        reply_path: bool,
        message_id: Option<Guid>,
        correlation_id: Option<Guid>,
    ) -> Result<Vec<u8>> {
        let message = message_id.map(Guid::to_native);
        let correlation = correlation_id.map(Guid::to_native);
        let message_ptr = message.as_ref().map_or(ptr::null(), ptr::from_ref);
        let correlation_ptr = correlation.as_ref().map_or(ptr::null(), ptr::from_ref);
        let mut required = 0;
        // SAFETY: a null buffer with zero capacity asks for the size.
        check(unsafe {
            sys::LmqRouteWriteEnvelope(
                self.handle,
                i32::from(reply_path),
                message_ptr,
                correlation_ptr,
                ptr::null_mut(),
                0,
                &mut required,
            )
        })?;
        let mut buffer = bytes(usize::try_from(required).map_err(|_| Error::OVERFLOW)?)?;
        let capacity = u32::try_from(buffer.len()).map_err(|_| Error::OVERFLOW)?;
        let mut written = 0;
        // SAFETY: the buffer holds `capacity` bytes.
        check(unsafe {
            sys::LmqRouteWriteEnvelope(
                self.handle,
                i32::from(reply_path),
                message_ptr,
                correlation_ptr,
                buffer.as_mut_ptr().cast(),
                capacity,
                &mut written,
            )
        })?;
        buffer.truncate(usize::try_from(written).map_err(|_| Error::OVERFLOW)?);
        Ok(buffer)
    }
    /// Creates a message that holds a copy of the route in frame zero. Append
    /// the application frames, then post it.
    pub fn create_message(
        &self,
        runtime: &Runtime,
        reply_path: bool,
        correlation_id: Option<Guid>,
        frame_count_hint: u16,
    ) -> Result<Message> {
        let correlation = correlation_id.map(Guid::to_native);
        let correlation_ptr = correlation.as_ref().map_or(ptr::null(), ptr::from_ref);
        let mut handle = ptr::null_mut();
        // SAFETY: a live route, a live runtime, and a writable output.
        check(unsafe {
            sys::LmqCreateRoutedMessage(
                self.handle,
                i32::from(reply_path),
                correlation_ptr,
                frame_count_hint,
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Message::from_raw(handle, runtime))
    }
    /// Copies the route from frame zero of a routed message.
    pub fn from_message(message: &Message) -> Result<MessageRoute> {
        let mut handle = ptr::null_mut();
        let mut reply = 0;
        let mut message_id = sys::GUID::default();
        let mut correlation_id = sys::GUID::default();
        // SAFETY: a live message and writable outputs.
        check(unsafe {
            sys::LmqGetMessageRoute(
                message.as_raw(),
                &mut handle,
                &mut reply,
                &mut message_id,
                &mut correlation_id,
            )
        })?;
        Ok(MessageRoute {
            route: Self::from_handle(handle)?,
            reply_path: reply != 0,
            message_id: Guid::from_native(&message_id),
            correlation_id: Guid::from_native(&correlation_id),
        })
    }
    /// Closes the route and returns the native result.
    pub fn close(mut self) -> Result<Status> {
        let mut handle = std::mem::replace(&mut self.handle, ptr::null_mut());
        // SAFETY: this value owns the handle, which the native call clears.
        check(unsafe { sys::LmqRouteClose(&mut handle) })
    }
}
impl Drop for Route {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            // SAFETY: this value owns the handle.
            unsafe {
                sys::LmqRouteClose(&mut self.handle);
            }
        }
    }
}
impl fmt::Debug for Route {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Route")
            .field("handle", &self.handle)
            .finish()
    }
}

/// A snapshot of service records. It stays valid after the connection closes.
pub struct ServiceQuery {
    handle: sys::LMQ_LOCATOR_QUERY,
}
// SAFETY: a query is an immutable native snapshot that is owned by this value.
unsafe impl Send for ServiceQuery {}
unsafe impl Sync for ServiceQuery {}
impl ServiceQuery {
    pub fn as_raw(&self) -> sys::LMQ_LOCATOR_QUERY {
        self.handle
    }
    /// The number of records.
    pub fn len(&self) -> Result<usize> {
        let mut count = 0;
        // SAFETY: a live query and a writable output.
        check(unsafe { sys::LmqLocatorGetQueryCount(self.handle, &mut count) })?;
        usize::try_from(count).map_err(|_| Error::OVERFLOW)
    }
    pub fn is_empty(&self) -> Result<bool> {
        Ok(self.len()? == 0)
    }
    /// A copy of one record. An index that is not less than the count fails
    /// with `E_BOUNDS`.
    pub fn get(&self, index: usize) -> Result<ServiceInfo> {
        let index = u32::try_from(index).map_err(|_| Error::OVERFLOW)?;
        let mut native = sys::LMQ_LOCATOR_SERVICE_INFO::default();
        // SAFETY: a live query and a writable output.
        check(unsafe { sys::LmqLocatorGetQueryService(self.handle, index, &mut native) })?;
        Ok(ServiceInfo::from_native(&native))
    }
    /// Copies all records.
    pub fn to_vec(&self) -> Result<Vec<ServiceInfo>> {
        let count = self.len()?;
        let mut records = Vec::new();
        records.try_reserve_exact(count)?;
        for index in 0..count {
            records.push(self.get(index)?);
        }
        Ok(records)
    }
    /// Closes the snapshot and returns the native result.
    pub fn close(mut self) -> Result<Status> {
        let mut handle = std::mem::replace(&mut self.handle, ptr::null_mut());
        // SAFETY: this value owns the handle, which the native call clears.
        check(unsafe { sys::LmqLocatorCloseQuery(&mut handle) })
    }
}
impl Drop for ServiceQuery {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            // SAFETY: this value owns the handle.
            unsafe {
                sys::LmqLocatorCloseQuery(&mut self.handle);
            }
        }
    }
}
impl fmt::Debug for ServiceQuery {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("ServiceQuery")
            .field("handle", &self.handle)
            .finish()
    }
}

/// Checks a security identifier before it is passed to the native API.
fn checked_sid(sid: &[u8]) -> Result<*mut core::ffi::c_void> {
    // Revision 1, a count of at most 15 subauthorities, a 6-byte identifier
    // authority, and four bytes for each subauthority.
    if sid.len() < 8 || sid[0] != 1 || sid[1] > 15 || sid.len() != 8 + 4 * usize::from(sid[1]) {
        return Err(Error::INVALID_ARGUMENT);
    }
    Ok(sid.as_ptr().cast_mut().cast())
}

/// A connection to a locator. It owns the registrations that it makes.
///
/// Complete all calls that use a connection before closing it: `close`
/// consumes the value, so a borrow cannot outlive it.
pub struct Locator {
    handle: sys::LMQ_LOCATOR,
}
// SAFETY: each native connection serializes its own calls, and close
// requires ownership of the value.
unsafe impl Send for Locator {}
unsafe impl Sync for Locator {}
impl Locator {
    /// Connects to a locator that runs as SYSTEM or as the user of the calling
    /// process. `None` for `endpoint` selects `LMQ_LOCATOR_ENDPOINT_DEFAULT`;
    /// `None` for `timeout` selects 30,000 ms for each call.
    pub fn connect(endpoint: Option<&OsStr>, timeout: Option<Duration>) -> Result<Self> {
        Self::connect_namespace(endpoint, None, timeout, None)
    }
    /// Connects to a locator that runs as the account or service with the given
    /// security identifier (`SID` bytes, copied during the call).
    pub fn connect_as(
        endpoint: Option<&OsStr>,
        timeout: Option<Duration>,
        expected_server_sid: &[u8],
    ) -> Result<Self> {
        Self::connect_namespace(endpoint, None, timeout, Some(expected_server_sid))
    }
    /// Connects to one namespace of a locator. `None` or `Guid::NULL` selects
    /// its first namespace; a namespace that the locator does not serve fails
    /// with `ERROR_NOT_FOUND`.
    pub fn connect_namespace(
        endpoint: Option<&OsStr>,
        namespace_id: Option<Guid>,
        timeout: Option<Duration>,
        expected_server_sid: Option<&[u8]>,
    ) -> Result<Self> {
        let endpoint = endpoint.map(WideCString::new).transpose()?;
        let namespace = namespace_id.map(Guid::to_native);
        let sid = expected_server_sid.map(checked_sid).transpose()?;
        let mut handle = ptr::null_mut();
        // SAFETY: the inputs are live for the call, and the output is writable.
        check(unsafe {
            sys::LmqLocatorConnectNamespace(
                endpoint.as_ref().map_or(ptr::null(), WideCString::as_ptr),
                namespace.as_ref().map_or(ptr::null(), ptr::from_ref),
                timeout_ms(timeout)?,
                sid.unwrap_or(ptr::null_mut()),
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self { handle })
    }
    pub fn as_raw(&self) -> sys::LMQ_LOCATOR {
        self.handle
    }
    /// The identity and state of the local node, and the namespace of the connection.
    pub fn node_info(&self) -> Result<(NodeInfo, Guid)> {
        let mut native = NodeInfo::native()?;
        let mut namespace = sys::GUID::default();
        // SAFETY: a live connection and writable outputs.
        check(unsafe { sys::LmqLocatorGetNodeInfo(self.handle, &mut native, &mut namespace) })?;
        Ok((
            NodeInfo::from_native(&native),
            Guid::from_native(&namespace),
        ))
    }
    /// The state of a node of the namespace. `None` selects the local node; a
    /// node that the directory does not hold fails with `ERROR_NOT_FOUND`.
    pub fn query_node(&self, node_id: Option<Guid>) -> Result<NodeInfo> {
        let node = node_id.map(Guid::to_native);
        let mut native = NodeInfo::native()?;
        // SAFETY: a live connection, a live input, and a writable output.
        check(unsafe {
            sys::LmqLocatorQueryNode(
                self.handle,
                node.as_ref().map_or(ptr::null(), ptr::from_ref),
                &mut native,
            )
        })?;
        Ok(NodeInfo::from_native(&native))
    }
    /// Registers a service instance. The connection owns the registration.
    pub fn register_service(&self, service: &ServiceInfo) -> Result<Guid> {
        let native = service.to_native()?;
        let mut registration = sys::GUID::default();
        // SAFETY: a live connection, a live record, and a writable output.
        check(unsafe { sys::LmqLocatorRegisterService(self.handle, &native, &mut registration) })?;
        Ok(Guid::from_native(&registration))
    }
    /// Updates a registration of this connection.
    pub fn update_service(&self, registration_id: Guid, service: &ServiceInfo) -> Result<Status> {
        let native = service.to_native()?;
        let registration = registration_id.to_native();
        // SAFETY: a live connection and live inputs.
        check(unsafe { sys::LmqLocatorUpdateService(self.handle, &registration, &native) })
    }
    /// Withdraws a registration of this connection.
    pub fn unregister_service(&self, registration_id: Guid) -> Result<Status> {
        let registration = registration_id.to_native();
        // SAFETY: a live connection and a live input.
        check(unsafe { sys::LmqLocatorUnregisterService(self.handle, &registration) })
    }
    /// A snapshot of the service records that agree with the filter. `None`
    /// selects all services; a zero `required_state` selects all states.
    pub fn query_services(
        &self,
        service_id: Option<Guid>,
        required_state: u32,
    ) -> Result<ServiceQuery> {
        let service = service_id.map(Guid::to_native);
        let mut handle = ptr::null_mut();
        // SAFETY: a live connection, a live input, and a writable output.
        check(unsafe {
            sys::LmqLocatorQueryServices(
                self.handle,
                service.as_ref().map_or(ptr::null(), ptr::from_ref),
                required_state,
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(ServiceQuery { handle })
    }
    /// Selects a reachable instance of a service and returns its route.
    pub fn resolve_route(
        &self,
        service_id: Guid,
        instance_id: Option<Guid>,
        options: Option<&RouteOptions>,
    ) -> Result<Route> {
        let service = service_id.to_native();
        let instance = instance_id.map(Guid::to_native);
        let options = options.map(|options| options.to_native()).transpose()?;
        let mut handle = ptr::null_mut();
        // SAFETY: a live connection, live inputs, and a writable output.
        check(unsafe {
            sys::LmqLocatorResolveRoute(
                self.handle,
                &service,
                instance.as_ref().map_or(ptr::null(), ptr::from_ref),
                options.as_ref().map_or(ptr::null(), ptr::from_ref),
                &mut handle,
            )
        })?;
        Route::from_handle(handle)
    }
    /// Registers a directed link from the local node. It needs locator
    /// administration rights.
    pub fn register_link(&self, link: &LinkInfo) -> Result<Guid> {
        let native = link.to_native();
        let mut registration = sys::GUID::default();
        // SAFETY: a live connection, a live record, and a writable output.
        check(unsafe { sys::LmqLocatorRegisterLink(self.handle, &native, &mut registration) })?;
        Ok(Guid::from_native(&registration))
    }
    /// Withdraws a link registration of this connection.
    pub fn unregister_link(&self, registration_id: Guid) -> Result<Status> {
        let registration = registration_id.to_native();
        // SAFETY: a live connection and a live input.
        check(unsafe { sys::LmqLocatorUnregisterLink(self.handle, &registration) })
    }
    /// The current generation of the local directory.
    pub fn generation(&self) -> Result<u64> {
        let mut generation = 0;
        // SAFETY: a live connection and a writable output.
        check(unsafe { sys::LmqLocatorGetGeneration(self.handle, &mut generation) })?;
        Ok(generation)
    }
    /// Waits until the generation differs from `previous`, and returns the new
    /// one. `None` for `timeout` waits for a change or a failure; zero polls.
    /// `Ok(None)` means that the generation stayed unchanged. The call occupies
    /// the connection.
    pub fn wait_for_change(&self, previous: u64, timeout: Option<Duration>) -> Result<Option<u64>> {
        let timeout = match timeout {
            None => u32::MAX,
            Some(duration) => {
                let millis = u32::try_from(duration.as_millis()).map_err(|_| Error::OVERFLOW)?;
                if millis == u32::MAX {
                    return Err(Error::INVALID_ARGUMENT);
                }
                millis
            }
        };
        let mut generation = 0;
        // SAFETY: a live connection and a writable output.
        let result = unsafe {
            sys::LmqLocatorWaitForChange(self.handle, previous, timeout, &mut generation)
        };
        if Error::from_hresult(result).is_timeout() {
            return Ok(None);
        }
        check(result)?;
        Ok(Some(generation))
    }
    /// Closes the connection and withdraws its registrations. The value is
    /// consumed also when the notification to the locator fails.
    pub fn close(mut self) -> Result<Status> {
        let mut handle = std::mem::replace(&mut self.handle, ptr::null_mut());
        // SAFETY: this value owns the handle, which the native call clears.
        check(unsafe { sys::LmqLocatorClose(&mut handle) })
    }
}
impl Drop for Locator {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            // SAFETY: this value owns the handle.
            unsafe {
                sys::LmqLocatorClose(&mut self.handle);
            }
        }
    }
}
impl fmt::Debug for Locator {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("Locator")
            .field("handle", &self.handle)
            .finish()
    }
}
