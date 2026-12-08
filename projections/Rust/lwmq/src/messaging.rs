//! Message ownership, channels, send queues, and borrowed raw transport buffers.
//!
//! Configuration is serialized. A receiver lease serializes native message
//! disposal. A raw buffer borrows its transport until it is sent or disposed.
use crate::error::{bytes, check};
use crate::wide::WideCString;
use crate::{Error, Result, Status, sys};
use std::{
    ffi::OsStr,
    fmt,
    marker::PhantomData,
    panic::{AssertUnwindSafe, catch_unwind, resume_unwind},
    ptr,
    rc::Rc,
    sync::{
        Arc, Mutex,
        atomic::{AtomicBool, Ordering},
    },
    time::Duration,
};

static RUNTIME_LOCK: Mutex<()> = Mutex::new(());
#[derive(Clone)]
pub struct Runtime {
    _inner: Arc<RuntimeInner>,
}
struct RuntimeInner;
impl Runtime {
    pub fn initialize() -> Result<Self> {
        let _lock = RUNTIME_LOCK.lock().map_err(|_| Error::UNEXPECTED)?;
        // SAFETY: global initialization/termination is serialized and balanced.
        check(unsafe { sys::LmqInitialize(sys::LMQ_CURRENT_API_VERSION) })?;
        Ok(Self {
            _inner: Arc::new(RuntimeInner),
        })
    }
}
impl Drop for RuntimeInner {
    fn drop(&mut self) {
        let _lock = RUNTIME_LOCK
            .lock()
            .unwrap_or_else(|poison| poison.into_inner());
        // SAFETY: the last runtime reference follows all its channels/messages.
        unsafe {
            sys::LmqTerminate();
        }
    }
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(i32)]
pub enum ChannelType {
    OneToOne = 1,
    OneToMany = 2,
    ManyToOne = 3,
    ManyToMany = 4,
    RawOneToOne = 32769,
    RawOneToMany = 32770,
    RawManyToOne = 32771,
    RawManyToMany = 32772,
    IpcDirectOneToOne = sys::LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(i32)]
pub enum Role {
    Client = 1,
    Server = 2,
}
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(u32)]
pub enum Direction {
    Send = 1,
    Receive = 2,
    Duplex = 3,
}
#[derive(Clone, Copy, Debug)]
pub struct TransportOptions {
    pub buffer_size: usize,
    pub send_buffers: i32,
    pub receive_buffers: i32,
    pub direction: Direction,
    pub role: Option<Role>,
}
impl Default for TransportOptions {
    fn default() -> Self {
        Self {
            buffer_size: 65536,
            send_buffers: 16,
            receive_buffers: 16,
            direction: Direction::Duplex,
            role: None,
        }
    }
}
impl TransportOptions {
    /// The in-process transport has no transport buffer pools.
    pub fn in_process(direction: Direction) -> Self {
        Self {
            buffer_size: 0,
            send_buffers: 0,
            receive_buffers: 0,
            direction,
            role: None,
        }
    }
}
#[derive(Clone, Copy, Debug, Default)]
pub enum Timeout {
    Poll,
    After(Duration),
    #[default]
    Infinite,
}
impl Timeout {
    fn milliseconds(self) -> Result<u32> {
        match self {
            Self::Poll => Ok(0),
            Self::Infinite => Ok(u32::MAX),
            Self::After(duration) => {
                let millis = duration
                    .as_nanos()
                    .checked_add(999999)
                    .ok_or(Error::OVERFLOW)?
                    / 1000000;
                let millis = u32::try_from(millis).map_err(|_| Error::OVERFLOW)?;
                if millis == u32::MAX {
                    return Err(Error::OVERFLOW);
                }
                Ok(millis)
            }
        }
    }
}
/// Receive-queue policy; use `None` for forwarding and raw channels.
#[derive(Clone, Copy, Debug)]
pub enum ReceiveQueue {
    None,
    Unbounded,
    DiscardOldest(i32),
    DiscardNewest(i32),
}
impl ReceiveQueue {
    fn native(self) -> Result<(i32, i32)> {
        match self {
            Self::None => Ok((sys::LMQ_RECEIVEQUEUETYPE_NA, 0)),
            Self::Unbounded => Ok((sys::LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_UNBOUNDED, 0)),
            Self::DiscardOldest(n) if n > 0 => Ok((
                sys::LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_OLDEST,
                n,
            )),
            Self::DiscardNewest(n) if n > 0 => Ok((
                sys::LMQ_RECEIVEQUEUETYPE_MULTICONSUMER_BOUNDED_DISCARD_NEWEST,
                n,
            )),
            _ => Err(Error::INVALID_ARGUMENT),
        }
    }
}
#[derive(Clone, Copy, Debug)]
pub enum SendQueue {
    Unbounded,
    Bounded(i32),
    Tagged,
    TaggedBounded(i32),
    DiscardOldest(i32),
    DiscardNewest(i32),
    TaggedDiscardOldest(i32),
    TaggedDiscardNewest(i32),
}
impl SendQueue {
    fn native(self) -> Result<(i32, i32)> {
        match self {
            Self::Unbounded => Ok((2, 0)),
            Self::Tagged => Ok((3, 0)),
            Self::Bounded(n) if n > 0 => Ok((2, n)),
            Self::TaggedBounded(n) if n > 0 => Ok((3, n)),
            Self::DiscardOldest(n) if n > 0 => Ok((4, n)),
            Self::DiscardNewest(n) if n > 0 => Ok((5, n)),
            Self::TaggedDiscardOldest(n) if n > 0 => Ok((6, n)),
            Self::TaggedDiscardNewest(n) if n > 0 => Ok((7, n)),
            _ => Err(Error::INVALID_ARGUMENT),
        }
    }
}

pub struct Channel {
    handle: sys::LMQ_CHANNEL,
    runtime: Runtime,
    kind: ChannelType,
    configuration: Mutex<()>,
    receiver_taken: AtomicBool,
    opened: AtomicBool,
}
// SAFETY: configuration calls are serialized. Each IPC Direct sender is unique,
// and standard senders use native MPSC queues.
// receive/dispose has one leased consumer, raw transports are unique tokens,
// and close requires exclusive access to Channel. No child outlives Channel.
unsafe impl Send for Channel {}
unsafe impl Sync for Channel {}
impl Channel {
    pub fn new(runtime: &Runtime, kind: ChannelType) -> Result<Self> {
        let mut handle = ptr::null_mut();
        // SAFETY: runtime is live and output is writable.
        check(unsafe { sys::LmqCreateChannel(kind as i32, &mut handle) })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self {
            handle,
            runtime: runtime.clone(),
            kind,
            configuration: Mutex::new(()),
            receiver_taken: AtomicBool::new(false),
            opened: AtomicBool::new(false),
        })
    }
    fn check_open(&self) -> Result<()> {
        if self.opened.load(Ordering::Acquire) {
            Ok(())
        } else {
            Err(Error::UNEXPECTED)
        }
    }
    pub fn as_raw(&self) -> sys::LMQ_CHANNEL {
        self.handle
    }
    pub fn add_transport(
        &self,
        descriptor: impl AsRef<OsStr>,
        options: TransportOptions,
    ) -> Result<Transport<'_>> {
        self.add_transport_with_flags(descriptor.as_ref(), options, 0)
    }
    /// Adds the IPC Direct transport for a trusted peer.
    ///
    /// # Safety
    ///
    /// Every process that can open the endpoint must follow the IPC Direct
    /// protocol, including leaving each published payload unchanged while borrowed.
    pub unsafe fn add_ipc_direct_transport(
        &self,
        descriptor: impl AsRef<OsStr>,
        max_payload: usize,
        direction: Direction,
    ) -> Result<Transport<'_>> {
        if self.kind != ChannelType::IpcDirectOneToOne {
            return Err(Error::INVALID_ARGUMENT);
        }
        self.add_transport_with_flags(
            descriptor.as_ref(),
            TransportOptions {
                buffer_size: max_payload,
                send_buffers: 0,
                receive_buffers: 0,
                direction,
                role: None,
            },
            sys::LMQ_TRANSPORTCREATIONFLAGS_TRUSTED_PEER,
        )
    }
    fn add_transport_with_flags(
        &self,
        descriptor: &OsStr,
        options: TransportOptions,
        flags: u32,
    ) -> Result<Transport<'_>> {
        if options.send_buffers < 0 || options.receive_buffers < 0 {
            return Err(Error::INVALID_ARGUMENT);
        }
        let descriptor = WideCString::new(descriptor)?;
        let _lock = self.configuration.lock().map_err(|_| Error::UNEXPECTED)?;
        let mut handle = ptr::null_mut();
        // SAFETY: configuration is serialized; the string/output stay live.
        check(unsafe {
            sys::LmqAddTransport(
                self.handle,
                descriptor.as_ptr(),
                options.buffer_size,
                options.send_buffers,
                options.receive_buffers,
                options.direction as u32 | flags,
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        if let Some(role) = options.role {
            // SAFETY: this is the newly created transport of a closed channel.
            check(unsafe { sys::LmqSetTransportRole(handle, role as i32) })?;
        }
        Ok(Transport {
            handle,
            channel: self,
            direction: options.direction,
        })
    }
    pub fn add_send_queue(&self, policy: SendQueue, priority: Priority) -> Result<Sender<'_>> {
        let (kind, capacity) = policy.native()?;
        let _lock = self.configuration.lock().map_err(|_| Error::UNEXPECTED)?;
        let mut handle = ptr::null_mut();
        // SAFETY: the policy always selects a multiproducer native queue.
        check(unsafe {
            sys::LmqAddSendQueue(self.handle, kind, priority as i32, capacity, &mut handle)
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Sender {
            handle,
            channel: self,
            policy,
        })
    }
    /// Adds an exclusive IPC Direct send queue. Move one sender into each producer.
    pub fn add_ipc_direct_sender(&self) -> Result<IpcDirectSender<'_>> {
        if self.kind != ChannelType::IpcDirectOneToOne {
            return Err(Error::INVALID_ARGUMENT);
        }
        let _lock = self.configuration.lock().map_err(|_| Error::UNEXPECTED)?;
        let mut handle = ptr::null_mut();
        // SAFETY: configuration is serialized and handle is a writable output.
        check(unsafe {
            sys::LmqAddSendQueue(
                self.handle,
                sys::LMQ_SENDQUEUETYPE_IPC_DIRECT,
                sys::LMQ_SENDQUEUEPRIORITY_NORMAL,
                0,
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(IpcDirectSender {
            handle,
            channel: self,
        })
    }
    pub fn open(&self, role: Role, receive_queue: ReceiveQueue) -> Result<Status> {
        let (kind, capacity) = if self.kind == ChannelType::IpcDirectOneToOne
            && matches!(receive_queue, ReceiveQueue::Unbounded)
        {
            (sys::LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED, 0)
        } else {
            receive_queue.native()?
        };
        let _lock = self.configuration.lock().map_err(|_| Error::UNEXPECTED)?;
        // SAFETY: open/configuration operations are serialized.
        let status =
            check(unsafe { sys::LmqOpenChannel(self.handle, role as i32, kind, capacity) })?;
        self.opened.store(true, Ordering::Release);
        Ok(status)
    }
    pub fn receiver(&self) -> Result<Receiver<'_>> {
        self.receiver_taken
            .compare_exchange(false, true, Ordering::Acquire, Ordering::Relaxed)
            .map_err(|_| Error::INVALID_ARGUMENT)?;
        Ok(Receiver { channel: self })
    }
    pub fn flush(&self, timeout: Timeout) -> Result<Status> {
        self.check_open()?;
        // SAFETY: the live channel is retained throughout the call.
        check(unsafe { sys::LmqFlushChannel(self.handle, timeout.milliseconds()?) })
    }
    pub fn close(&mut self, linger: Timeout) -> Result<Status> {
        // SAFETY: exclusive access excludes every borrowed sender/receiver/buffer.
        let status = check(unsafe { sys::LmqCloseChannel(self.handle, linger.milliseconds()?) });
        self.opened.store(false, Ordering::Release);
        status
    }
    pub fn statistics(&self) -> Result<sys::LMQ_CHANNELSTATISTICS> {
        let mut output = sys::LMQ_CHANNELSTATISTICS::default();
        self.read_control(sys::LMQ_CHANNELCONTROLCODE_GETSTATISTICS, &mut output)?;
        Ok(output)
    }
    pub fn failure_status(&self) -> Result<sys::LMQ_CHANNELFAILURESTATUS> {
        let mut output = sys::LMQ_CHANNELFAILURESTATUS::default();
        self.read_control(sys::LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS, &mut output)?;
        Ok(output)
    }
    fn read_control<T>(&self, code: i32, output: &mut T) -> Result<Status> {
        let length = u32::try_from(size_of::<T>()).map_err(|_| Error::OVERFLOW)?;
        // SAFETY: used privately only for the exact native output type of code.
        check(unsafe {
            sys::LmqChannelControl(
                self.handle,
                code,
                ptr::null_mut(),
                0,
                (output as *mut T).cast(),
                length,
                ptr::null_mut(),
            )
        })
    }
}
impl Drop for Channel {
    fn drop(&mut self) {
        // SAFETY: the unique owner has no remaining borrowed handles.
        unsafe {
            sys::LmqCloseChannel(self.handle, 0);
            sys::LmqDestroyChannel(&mut self.handle);
        }
    }
}
#[derive(Clone, Copy, Debug, Default)]
#[repr(i32)]
pub enum Priority {
    TimeCritical = 0,
    Highest = 1,
    AboveNormal = 2,
    #[default]
    Normal = 3,
    BelowNormal = 4,
    Lowest = 5,
    Idle = 6,
}

/// A shared multiproducer send queue, borrowed from its channel.
#[derive(Clone, Copy)]
pub struct Sender<'channel> {
    handle: sys::LMQ_SENDQUEUE,
    channel: &'channel Channel,
    policy: SendQueue,
}
// SAFETY: only native multiproducer queue policies can construct this type;
// its shared channel borrow prevents close or destruction.
unsafe impl Send for Sender<'_> {}
unsafe impl Sync for Sender<'_> {}
impl Sender<'_> {
    fn timeout(&self, timeout: Timeout) -> Result<u32> {
        let millis = timeout.milliseconds()?;
        if millis != 0
            && !matches!(
                self.policy,
                SendQueue::Bounded(_) | SendQueue::TaggedBounded(_)
            )
        {
            return Err(Error::INVALID_ARGUMENT);
        }
        Ok(millis)
    }
    pub fn as_raw(&self) -> sys::LMQ_SENDQUEUE {
        self.handle
    }
    /// Nonblocking policies require `Timeout::Poll`; bounded policies can wait.
    pub fn post(
        &self,
        mut message: Message,
        timeout: Timeout,
    ) -> std::result::Result<Status, PostError> {
        if let Err(error) = self.channel.check_open() {
            return Err(PostError { error, message });
        }
        let millis = match self.timeout(timeout) {
            Ok(value) => value,
            Err(error) => return Err(PostError { error, message }),
        };
        // SAFETY: the message is uniquely owned. Native nulls it on success.
        let result =
            check(unsafe { sys::LmqPostMessage(self.handle, &mut message.handle, millis) });
        match result {
            Ok(status) => Ok(status),
            Err(error) => Err(PostError { error, message }),
        }
    }
    pub fn post_with_tag(
        &self,
        mut message: Message,
        tag: isize,
        timeout: Timeout,
    ) -> std::result::Result<Status, PostError> {
        if let Err(error) = self.channel.check_open() {
            return Err(PostError { error, message });
        }
        let millis = match self.timeout(timeout) {
            Ok(value) => value,
            Err(error) => return Err(PostError { error, message }),
        };
        // SAFETY: same ownership contract as post; tag is pointer-width sized.
        match check(unsafe {
            sys::LmqPostMessageWithTag(self.handle, &mut message.handle, tag, millis)
        }) {
            Ok(status) => Ok(status),
            Err(error) => Err(PostError { error, message }),
        }
    }
    pub fn channel(&self) -> &Channel {
        self.channel
    }
}
/// Posting failed; the caller keeps ownership and can retry or drop the message.
pub struct PostError {
    pub error: Error,
    pub message: Message,
}
impl fmt::Debug for PostError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        f.debug_struct("PostError")
            .field("error", &self.error)
            .finish_non_exhaustive()
    }
}
impl fmt::Display for PostError {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        self.error.fmt(f)
    }
}
impl std::error::Error for PostError {}

/// A message with owned, copied frames. Posting consumes this value.
pub struct Message {
    handle: sys::LMQ_MESSAGE,
    runtime: Runtime,
}
// SAFETY: these messages contain only native-owned copied frames, and remain
// exclusively owned. Received native lookaside messages use a separate type.
unsafe impl Send for Message {}
impl Message {
    pub fn new(runtime: &Runtime) -> Result<Self> {
        let mut handle = ptr::null_mut();
        // SAFETY: live runtime and writable output.
        check(unsafe { sys::LmqCreateMessage(1, &mut handle) })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self {
            handle,
            runtime: runtime.clone(),
        })
    }
    pub fn append(&mut self, data: &[u8], timestamp: Timestamp) -> Result<Status> {
        let length = u64::try_from(data.len()).map_err(|_| Error::OVERFLOW)?;
        // SAFETY: native copies the live slice; this owns an unposted message.
        check(unsafe {
            sys::LmqAppendFrame(
                self.handle,
                data.as_ptr().cast(),
                length,
                timestamp.native(),
            )
        })
    }
    pub fn frame_count(&self) -> Result<u16> {
        frame_count(self.handle)
    }
    pub fn frame(&self, index: u16) -> Result<Frame<'_>> {
        frame(self.handle, index)
    }
    /// Makes an independent copy, so later appends and posting cannot mutate
    /// storage shared with another Rust message.
    pub fn try_clone(&self) -> Result<Self> {
        let mut copy = Self::new(&self.runtime)?;
        for index in 0..self.frame_count()? {
            let frame = self.frame(index)?;
            copy.append(frame.data, Timestamp::Value(frame.timestamp))?;
        }
        Ok(copy)
    }
    pub fn as_raw(&self) -> sys::LMQ_MESSAGE {
        self.handle
    }
    /// Takes ownership of a native message that was created by a runtime helper.
    #[cfg(feature = "locator")]
    pub(crate) fn from_raw(handle: sys::LMQ_MESSAGE, runtime: &Runtime) -> Self {
        Self {
            handle,
            runtime: runtime.clone(),
        }
    }
}
impl Drop for Message {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            // SAFETY: non-null means ownership has not passed to a send queue.
            unsafe {
                sys::LmqDestroyUnpostedMessage(&mut self.handle);
            }
        }
    }
}
#[derive(Clone, Copy, Debug, Default)]
pub enum Timestamp {
    #[default]
    None,
    Value(u64),
    SystemTime,
    PreciseSystemTime,
}
impl Timestamp {
    fn native(self) -> u64 {
        match self {
            Self::None => 0,
            Self::Value(value) => value,
            Self::SystemTime => u64::MAX,
            Self::PreciseSystemTime => u64::MAX - 1,
        }
    }
}
#[derive(Clone, Copy, Debug)]
pub struct Frame<'message> {
    pub data: &'message [u8],
    pub timestamp: u64,
}
fn frame_count(handle: sys::LMQ_MESSAGE) -> Result<u16> {
    let mut count = 0;
    // SAFETY: called only for a live message.
    check(unsafe { sys::LmqGetFrameCount(handle, &mut count, ptr::null_mut()) })?;
    Ok(count)
}
// The private caller must hold an owning/borrowed message for the result lifetime.
fn frame<'a>(handle: sys::LMQ_MESSAGE, index: u16) -> Result<Frame<'a>> {
    let mut data = ptr::null();
    let mut length = 0;
    let mut timestamp = 0;
    // SAFETY: live message, writable outputs, no shared enumeration hint.
    check(unsafe {
        sys::LmqGetFrameData(
            handle,
            index,
            &mut data,
            &mut length,
            &mut timestamp,
            ptr::null_mut(),
        )
    })?;
    let length = usize::try_from(length).map_err(|_| Error::OVERFLOW)?;
    if length > isize::MAX as usize || (length != 0 && data.is_null()) {
        return Err(Error::UNEXPECTED);
    }
    let data = if length == 0 {
        &[]
    } else {
        // SAFETY: native returns an initialized frame extent, pinned by its owner.
        unsafe { std::slice::from_raw_parts(data.cast::<u8>(), length) }
    };
    Ok(Frame { data, timestamp })
}

/// An exclusive IPC Direct queue borrowing its channel.
pub struct IpcDirectSender<'channel> {
    handle: sys::LMQ_SENDQUEUE,
    channel: &'channel Channel,
}
// SAFETY: moving the unique queue to a producer preserves single-producer access.
unsafe impl Send for IpcDirectSender<'_> {}

impl IpcDirectSender<'_> {
    /// Synchronously copy and publish one frame, preserving its timestamp.
    pub fn write(&mut self, data: &[u8], timestamp: u64, timeout: Timeout) -> Result<Status> {
        self.channel.check_open()?;
        let length = u64::try_from(data.len()).map_err(|_| Error::OVERFLOW)?;
        // SAFETY: this call has exclusive use of the queue. The source stays readable until return.
        check(unsafe {
            sys::LmqWriteIpcDirectMessage(
                self.handle,
                data.as_ptr().cast(),
                length,
                timestamp,
                timeout.milliseconds()?,
            )
        })
    }
}

struct DirectRead<F, T> {
    visit: Option<F>,
    result: Option<std::thread::Result<Result<T>>>,
}

unsafe extern "system" fn visit_direct_frame<F, T>(
    data: sys::PCVOID,
    length: u64,
    timestamp: u64,
    context: sys::PVOID,
) where
    F: for<'frame> FnOnce(Frame<'frame>) -> T,
{
    // SAFETY: read_ipc_direct holds this context until the synchronous callback returns.
    let state = unsafe { &mut *context.cast::<DirectRead<F, T>>() };
    state.result = Some(catch_unwind(AssertUnwindSafe(|| {
        let length = usize::try_from(length).map_err(|_| Error::OVERFLOW)?;
        if length > isize::MAX as usize || (length != 0 && data.is_null()) {
            return Err(Error::UNEXPECTED);
        }
        let data = if length == 0 {
            &[]
        } else {
            // SAFETY: the trusted native peer supplies readable bytes for this callback only.
            unsafe { std::slice::from_raw_parts(data.cast::<u8>(), length) }
        };
        let visit = state.visit.take().ok_or(Error::UNEXPECTED)?;
        Ok(visit(Frame { data, timestamp }))
    })));
}

pub struct Receiver<'channel> {
    channel: &'channel Channel,
}
impl Receiver<'_> {
    /// Invokes a visitor with a read-only frame valid only in the visitor.
    ///
    /// Use this receiver on one thread. The visitor must not call into the same
    /// channel; copy the bytes if they need to outlive the call.
    pub fn read_ipc_direct<F, T>(&mut self, timeout: Timeout, visit: F) -> Result<T>
    where
        F: for<'frame> FnOnce(Frame<'frame>) -> T,
    {
        if self.channel.kind != ChannelType::IpcDirectOneToOne {
            return Err(Error::INVALID_ARGUMENT);
        }
        self.channel.check_open()?;
        let mut state = DirectRead {
            visit: Some(visit),
            result: None,
        };
        // SAFETY: the receiver lease is exclusive and the callback runs synchronously.
        check(unsafe {
            sys::LmqReadIpcDirectMessage(
                self.channel.handle,
                Some(visit_direct_frame::<F, T>),
                (&mut state as *mut DirectRead<F, T>).cast(),
                timeout.milliseconds()?,
            )
        })?;
        match state.result.ok_or(Error::UNEXPECTED)? {
            Ok(result) => result,
            Err(panic) => resume_unwind(panic),
        }
    }

    pub fn receive(&mut self, timeout: Timeout) -> Result<ReceivedMessage<'_>> {
        self.channel.check_open()?;
        let mut handle = ptr::null_mut();
        // SAFETY: the unique receiver lease serializes receive and disposal.
        check(unsafe {
            sys::LmqReceiveMessage(
                self.channel.handle,
                timeout.milliseconds()?,
                ptr::null_mut(),
                ptr::null_mut(),
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(ReceivedMessage {
            handle,
            channel: self.channel,
            lease: PhantomData,
            not_send: PhantomData,
        })
    }
}
impl Drop for Receiver<'_> {
    fn drop(&mut self) {
        self.channel.receiver_taken.store(false, Ordering::Release);
    }
}
pub struct ReceivedMessage<'receiver> {
    handle: sys::LMQ_MESSAGE,
    channel: &'receiver Channel,
    lease: PhantomData<&'receiver mut ()>,
    not_send: PhantomData<Rc<()>>,
}
impl ReceivedMessage<'_> {
    pub fn frame_count(&self) -> Result<u16> {
        frame_count(self.handle)
    }
    pub fn frame(&self, index: u16) -> Result<Frame<'_>> {
        frame(self.handle, index)
    }
    /// Copies received frames into a new independently owned sendable message.
    pub fn to_message(&self) -> Result<Message> {
        let mut message = Message::new(&self.channel.runtime)?;
        for index in 0..self.frame_count()? {
            let frame = self.frame(index)?;
            message.append(frame.data, Timestamp::Value(frame.timestamp))?;
        }
        Ok(message)
    }
    pub fn dispose(mut self) -> Result<Status> {
        // SAFETY: unique ownership and a live receiver/channel lease.
        check(unsafe { sys::LmqDisposeReceivedMessage(&mut self.handle) })
    }
}
impl Drop for ReceivedMessage<'_> {
    fn drop(&mut self) {
        if !self.handle.is_null() {
            // SAFETY: the receiver borrow prevents concurrent disposal/close.
            unsafe {
                sys::LmqDisposeReceivedMessage(&mut self.handle);
            }
        }
    }
}

pub fn buffer_limits(descriptor: impl AsRef<OsStr>) -> Result<sys::LMQ_TRANSPORTBUFFERLIMITS> {
    let descriptor = WideCString::new(descriptor.as_ref())?;
    let mut limits = sys::LMQ_TRANSPORTBUFFERLIMITS::default();
    // SAFETY: terminated descriptor and size-tagged writable output.
    check(unsafe {
        sys::LmqQueryTransportBufferLimits(
            descriptor.as_ptr(),
            &mut limits,
            size_of::<sys::LMQ_TRANSPORTBUFFERLIMITS>() as u32,
        )
    })?;
    Ok(limits)
}
/// Unique access token for a native transport. This does not own the channel.
pub struct Transport<'channel> {
    handle: sys::LMQ_TRANSPORT,
    channel: &'channel Channel,
    direction: Direction,
}
impl Transport<'_> {
    fn check_raw_endpoint(&self, send: bool) -> Result<()> {
        self.channel.check_open()?;
        if (send && self.direction == Direction::Receive)
            || (!send && self.direction == Direction::Send)
        {
            return Err(Error::INVALID_ARGUMENT);
        }
        if matches!(
            self.channel.kind,
            ChannelType::RawOneToOne | ChannelType::RawManyToOne
        ) {
            Ok(())
        } else {
            Err(Error::INVALID_ARGUMENT)
        }
    }
    pub fn as_raw(&self) -> sys::LMQ_TRANSPORT {
        self.handle
    }
    pub fn channel(&self) -> &Channel {
        self.channel
    }
    pub fn get_buffer(&mut self, timeout: Timeout) -> Result<SendBuffer<'_>> {
        self.check_raw_endpoint(true)?;
        let mut buffer = ptr::null_mut();
        // SAFETY: mutable token serializes get/send/dispose on this transport.
        check(unsafe {
            sys::LmqRawChannelGetBuffer(self.handle, timeout.milliseconds()?, &mut buffer)
        })?;
        validate_buffer(buffer)?;
        // SAFETY: descriptor is live after a successful get and validation.
        let capacity = unsafe { (*buffer).BufferSizeBytes };
        // Initialize the entire exposed slice: a recycled native buffer can
        // contain bytes from an earlier use. Rust may not read uninitialized data.
        if capacity != 0 {
            // SAFETY: get-buffer grants exclusive access to the entire capacity.
            unsafe {
                ptr::write_bytes((*buffer).Buffer, 0, capacity);
            }
        }
        Ok(SendBuffer {
            transport: self.handle,
            buffer,
            capacity,
            lease: PhantomData,
        })
    }
    pub fn receive_buffer(&mut self, timeout: Timeout) -> Result<ReceiveBuffer<'_>> {
        self.check_raw_endpoint(false)?;
        let mut buffer = ptr::null_mut();
        // SAFETY: mutable token serializes receive/dispose.
        check(unsafe {
            sys::LmqRawChannelReceiveBuffer(self.handle, timeout.milliseconds()?, &mut buffer)
        })?;
        validate_buffer(buffer)?;
        Ok(ReceiveBuffer {
            transport: self.handle,
            buffer,
            lease: PhantomData,
        })
    }
}
fn validate_buffer(buffer: sys::PLMQ_TRANSPORTBUFFER) -> Result<()> {
    if buffer.is_null() {
        return Err(Error::UNEXPECTED);
    }
    // SAFETY: caller supplies a descriptor returned successfully by native API.
    let descriptor = unsafe { &*buffer };
    if descriptor.BufferSizeBytes > isize::MAX as usize
        || (descriptor.BufferSizeBytes != 0 && descriptor.Buffer.is_null())
    {
        return Err(Error::UNEXPECTED);
    }
    Ok(())
}
pub struct SendBuffer<'transport> {
    transport: sys::LMQ_TRANSPORT,
    buffer: sys::PLMQ_TRANSPORTBUFFER,
    capacity: usize,
    lease: PhantomData<&'transport mut ()>,
}
impl SendBuffer<'_> {
    pub fn data_mut(&mut self) -> &mut [u8] {
        if self.capacity == 0 {
            return &mut [];
        }
        // SAFETY: exclusive initialized get-buffer extent, pinned by the token.
        unsafe { std::slice::from_raw_parts_mut((*self.buffer).Buffer, self.capacity) }
    }
    pub fn send(mut self, length: usize, erase_after_sending: bool) -> Result<Status> {
        if length > self.capacity {
            return Err(Error::INVALID_ARGUMENT);
        }
        // SAFETY: length is within the acquired capacity; native nulls on success.
        unsafe {
            (*self.buffer).BufferSizeBytes = length;
        }
        check(unsafe {
            sys::LmqRawChannelSendBuffer(
                self.transport,
                &mut self.buffer,
                i32::from(erase_after_sending),
            )
        })
    }
    pub fn dispose(mut self, erase: bool) -> Result<Status> {
        // SAFETY: this uniquely owns an unused send buffer.
        check(unsafe {
            sys::LmqRawChannelDisposeBuffer(self.transport, &mut self.buffer, i32::from(erase))
        })
    }
}
impl Drop for SendBuffer<'_> {
    fn drop(&mut self) {
        if !self.buffer.is_null() {
            // SAFETY: the transport is pinned and this buffer has not been sent.
            unsafe {
                (*self.buffer).BufferSizeBytes = self.capacity;
                sys::LmqRawChannelDisposeBuffer(self.transport, &mut self.buffer, 0);
            }
        }
    }
}
pub struct ReceiveBuffer<'transport> {
    transport: sys::LMQ_TRANSPORT,
    buffer: sys::PLMQ_TRANSPORTBUFFER,
    lease: PhantomData<&'transport mut ()>,
}
impl ReceiveBuffer<'_> {
    pub fn data(&self) -> &[u8] {
        // SAFETY: validated native descriptor, held until dispose.
        let descriptor = unsafe { &*self.buffer };
        if descriptor.BufferSizeBytes == 0 {
            return &[];
        }
        // SAFETY: received bytes stay readable until disposal, including peer loss.
        unsafe { std::slice::from_raw_parts(descriptor.Buffer, descriptor.BufferSizeBytes) }
    }
    pub fn dispose(mut self, erase: bool) -> Result<Status> {
        // SAFETY: uniquely owns this received buffer and pins its transport.
        check(unsafe {
            sys::LmqRawChannelDisposeBuffer(self.transport, &mut self.buffer, i32::from(erase))
        })
    }
    /// Returns a copy only after native disposal confirms the buffer is valid.
    pub fn into_vec(self) -> Result<Vec<u8>> {
        let mut output = bytes(self.data().len())?;
        output.copy_from_slice(self.data());
        let status = self.dispose(false)?;
        if status != Status::OK {
            return Err(Error::from_hresult(0x800704d4_u32 as i32));
        }
        Ok(output)
    }
}
impl Drop for ReceiveBuffer<'_> {
    fn drop(&mut self) {
        if !self.buffer.is_null() {
            // SAFETY: this owns the outstanding receive-buffer lease.
            unsafe {
                sys::LmqRawChannelDisposeBuffer(self.transport, &mut self.buffer, 0);
            }
        }
    }
}
