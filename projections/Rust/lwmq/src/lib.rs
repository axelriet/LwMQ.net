//! Rust interfaces for the LwMQ native Windows libraries.
//!
//! Raw calls for the covered modules are available through [`sys`]. Native failures retain
//! their HRESULT. Native allocations are released by their matching native APIs.

//! # Owned messages
//!
//! ```no_run
//! # #[cfg(feature = "messaging")]
//! # fn example() -> lwmq::Result<()> {
//! use lwmq::messaging::{Message, Runtime, Timestamp};
//! let runtime = Runtime::initialize()?;
//! let mut message = Message::new(&runtime)?;
//! message.append(b"hello", Timestamp::None)?;
//! assert_eq!(message.frame(0)?.data, b"hello");
//! # Ok(())
//! # }
//! ```
//!
//! Posting consumes a message:
//! ```compile_fail
//! use lwmq::messaging::{Message, Sender, Timeout};
//! fn twice(sender: &Sender<'_>, message: Message) {
//!     sender.post(message, Timeout::Poll).unwrap();
//!     sender.post(message, Timeout::Poll).unwrap();
//! }
//! ```
//!
//! A channel cannot close while a borrowed receiver remains in use:
//! ```compile_fail
//! use lwmq::messaging::{Channel, Timeout};
//! fn close_while_borrowed(channel: &mut Channel) {
//!     let mut receiver = channel.receiver().unwrap();
//!     channel.close(Timeout::Poll).unwrap();
//!     receiver.receive(Timeout::Poll).unwrap();
//! }
//! ```
//!
//! A transport cannot lend two raw buffers through the same token:
//! ```compile_fail
//! use lwmq::messaging::{Transport, Timeout};
//! fn overlap(transport: &mut Transport<'_>) {
//!     let mut first = transport.get_buffer(Timeout::Poll).unwrap();
//!     let second = transport.get_buffer(Timeout::Poll).unwrap();
//!     first.data_mut()[0] = 1;
//! }
//! ```
//!
pub use lwmq_sys as sys;
mod error;
#[cfg(feature = "hash")]
pub mod hashing;
#[cfg(feature = "time")]
pub mod time;
mod values;
#[cfg(any(
    feature = "hash",
    feature = "storage",
    feature = "files",
    feature = "messaging"
))]
mod wide;

pub use error::{Error, Result, Status};
pub use values::{Entropy, Hash, HmacTag, Key};

#[cfg(feature = "compression")]
pub mod compression;
#[cfg(feature = "files")]
pub mod files;
#[cfg(feature = "storage")]
pub mod storage;

#[cfg(feature = "cache")]
pub mod cache;

#[cfg(feature = "messaging")]
pub mod messaging;

#[cfg(feature = "locator")]
pub mod locator;
