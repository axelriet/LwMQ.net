//! Native tick counts and Windows FILETIME differences.
use crate::sys;
use std::time::Duration;

/// An opaque tick sample in the native nanosecond units.
#[derive(Clone, Copy, Debug, Eq, PartialEq, Ord, PartialOrd)]
pub struct Tick(u64);
impl Tick {
    pub fn now() -> Self {
        // SAFETY: the native clock has no arguments or ownership requirements.
        Self(unsafe { sys::LmqGetTickCountNs() })
    }
    pub const fn from_raw(value: u64) -> Self {
        Self(value)
    }
    pub const fn as_raw(self) -> u64 {
        self.0
    }
    pub fn elapsed(self) -> Duration {
        // SAFETY: tick units match the native clock; reversed values return zero.
        Duration::from_nanos(unsafe { sys::LmqTimeElapsedNsSince(self.0) })
    }
    pub fn duration_since(self, earlier: Self) -> Duration {
        // SAFETY: samples use the native nanosecond units; no pointers are passed.
        Duration::from_nanos(unsafe { sys::LmqTimeElapsedNs(earlier.0, self.0) })
    }
}

#[derive(Clone, Copy, Debug, Default, Eq, PartialEq, Ord, PartialOrd)]
pub struct FileTime(u64);
impl FileTime {
    pub const fn from_ticks(ticks: u64) -> Self {
        Self(ticks)
    }
    pub const fn ticks(self) -> u64 {
        self.0
    }
    pub const fn as_raw(self) -> sys::FILETIME {
        sys::FILETIME {
            dwLowDateTime: self.0 as u32,
            dwHighDateTime: (self.0 >> 32) as u32,
        }
    }
    pub fn duration_since(self, earlier: Self) -> Duration {
        // SAFETY: these native FILETIMEs are initialized and valid for the call.
        let ticks = unsafe { sys::LmqTimeElapsed(&earlier.as_raw(), &self.as_raw()) };
        // The remainder is below 10^7, so multiplying it by 100 fits u32.
        Duration::new(ticks / 10_000_000, ((ticks % 10_000_000) * 100) as u32)
    }
}
