use crate::{Error, Result};
use std::{ffi::OsStr, os::windows::ffi::OsStrExt};

pub(crate) struct WideCString(Vec<u16>);
impl WideCString {
    pub(crate) fn new(value: &OsStr) -> Result<Self> {
        let size = value
            .encode_wide()
            .count()
            .checked_add(1)
            .ok_or(Error::OVERFLOW)?;
        let mut units = Vec::new();
        units.try_reserve_exact(size)?;
        for unit in value.encode_wide() {
            if unit == 0 {
                return Err(Error::INVALID_ARGUMENT);
            }
            units.push(unit);
        }
        units.push(0);
        Ok(Self(units))
    }
    pub(crate) fn as_ptr(&self) -> *const u16 {
        self.0.as_ptr()
    }
    #[cfg(feature = "hash")]
    pub(crate) fn len_with_nul(&self) -> usize {
        self.0.len()
    }
}
