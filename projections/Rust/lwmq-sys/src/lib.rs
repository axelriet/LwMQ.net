//! Raw bindings for the published LwMQ C API.
//!
//! This crate preserves C names, layouts, constants, callbacks, and HRESULTs.
//! Calls are unsafe: follow the native API's ownership, threading, capacity,
//! and handle-lifetime requirements. Prefer the `lwmq` crate for Rust interfaces.
//! Bindings are checked in; consumers do not need Clang or the C headers.

#[cfg(not(all(target_os = "windows", target_arch = "x86_64", target_env = "msvc")))]
compile_error!(
    "LwMQ requires the x86_64-pc-windows-msvc target and matching x64 native libraries."
);

// Generated C spelling and bit-field accessors deliberately retain the SDK API.
#[allow(
    non_camel_case_types,
    non_snake_case,
    non_upper_case_globals,
    unused_unsafe,
    clippy::all
)]
mod bindings;
pub use bindings::*;

#[cfg(feature = "hash")]
pub use LmqAreEqualStringGuidsW as LmqAreEqualStringGuids;
#[cfg(feature = "hash")]
pub use LmqBytesToHexStringW as LmqBytesToHexString;
#[cfg(feature = "hash")]
pub use LmqGuidToBracedStringW as LmqGuidToBracedString;
#[cfg(feature = "hash")]
pub use LmqGuidToStringW as LmqGuidToString;
#[cfg(feature = "hash")]
pub use LmqStringToKeyW as LmqStringToKey;

/// Returns the Base64 output capacity, or `None` if the size overflows.
#[allow(non_snake_case)]
pub const fn LmqInputSizeToBase64BufferSize(input_size: usize) -> Option<usize> {
    match input_size.checked_add(2) {
        Some(size) => (size / 3).checked_mul(4),
        None => None,
    }
}

/// Returns the maximum Base64 decoded size, or `None` on overflow.
#[allow(non_snake_case)]
pub const fn LmqBase64BufferSizeToMaxOutputSize(encoded_size: usize) -> Option<usize> {
    match encoded_size.checked_mul(3) {
        Some(size) => Some(size / 4),
        None => None,
    }
}

/// Casts a pointer to the SDK's compressed-blob handle without reading it.
/// The native decompression functions still require a valid complete blob.
#[allow(non_snake_case)]
pub const fn LmqPointerToCompressedData(pointer: PCVOID) -> LMQ_COMPRESSEDDATA {
    pointer.cast_mut().cast()
}
