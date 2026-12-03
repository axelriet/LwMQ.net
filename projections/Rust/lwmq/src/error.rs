//! HRESULT errors and success statuses returned by LwMQ.
use std::fmt;

/// A native LwMQ HRESULT, retained without translation to an OS error code.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Error(i32);

pub type Result<T> = std::result::Result<T, Error>;

impl Error {
    pub const INVALID_ARGUMENT: Self = Self(0x8007_0057_u32 as i32);
    pub const OUT_OF_MEMORY: Self = Self(0x8007_000e_u32 as i32);
    pub const OVERFLOW: Self = Self(0x8007_0216_u32 as i32);
    pub const UNEXPECTED: Self = Self(0x8000_ffff_u32 as i32);
    pub const fn from_hresult(value: i32) -> Self {
        Self(value)
    }
    pub const fn hresult(self) -> i32 {
        self.0
    }
    pub const fn is_timeout(self) -> bool {
        self.0 as u32 == 0x8007_0102
    }
    pub const fn is_buffer_too_small(self) -> bool {
        matches!(self.0 as u32, 0x8007_007a | 0x8007_00ea | 0xd000_0023)
    }
}
impl fmt::Display for Error {
    fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
        write!(f, "LwMQ error 0x{:08X}", self.0 as u32)
    }
}
impl std::error::Error for Error {}
impl From<std::collections::TryReserveError> for Error {
    fn from(_: std::collections::TryReserveError) -> Self {
        Self::OUT_OF_MEMORY
    }
}

/// A successful native status. `S_FALSE` remains distinguishable from `S_OK`.
#[derive(Clone, Copy, Debug, Eq, PartialEq)]
pub struct Status(i32);
impl Status {
    pub const OK: Self = Self(0);
    pub const FALSE: Self = Self(1);
    pub const fn hresult(self) -> i32 {
        self.0
    }
    pub fn from_hresult(value: i32) -> Result<Self> {
        if value < 0 {
            Err(Error(value))
        } else {
            Ok(Self(value))
        }
    }
}

#[cfg(any(
    feature = "hash",
    feature = "cache",
    feature = "storage",
    feature = "compression",
    feature = "files",
    feature = "messaging"
))]
pub(crate) fn check(value: i32) -> Result<Status> {
    Status::from_hresult(value)
}

#[cfg(any(
    feature = "hash",
    feature = "cache",
    feature = "storage",
    feature = "compression",
    feature = "files",
    feature = "messaging"
))]
pub(crate) fn bytes(size: usize) -> Result<Vec<u8>> {
    let mut result = Vec::new();
    result.try_reserve_exact(size)?;
    result.resize(size, 0);
    Ok(result)
}
