//! Aligned value types shared by the native API components.
use crate::sys;
use std::{
    fmt,
    hash::{Hash as StdHash, Hasher},
};

macro_rules! value128 {
    ($name:ident, $native:ident) => {
        #[repr(transparent)]
        #[derive(Clone, Copy, Default)]
        pub struct $name(pub(crate) sys::$native);
        impl $name {
            pub fn from_bytes(bytes: [u8; 16]) -> Self {
                let mut result = Self::default();
                result.0.__bindgen_anon_1.AsByteArray = bytes;
                result
            }
            pub fn to_bytes(self) -> [u8; 16] {
                // SAFETY: all union views cover the same initialized 16 bytes.
                unsafe { self.0.__bindgen_anon_1.AsByteArray }
            }
            pub fn as_raw(&self) -> &sys::$native {
                &self.0
            }
        }
        impl PartialEq for $name {
            fn eq(&self, other: &Self) -> bool {
                self.to_bytes() == other.to_bytes()
            }
        }
        impl Eq for $name {}
        impl StdHash for $name {
            fn hash<H: Hasher>(&self, state: &mut H) {
                self.to_bytes().hash(state);
            }
        }
        impl fmt::Debug for $name {
            fn fmt(&self, f: &mut fmt::Formatter<'_>) -> fmt::Result {
                write!(f, "{}(", stringify!($name))?;
                for byte in self.to_bytes() {
                    write!(f, "{byte:02x}")?;
                }
                write!(f, ")")
            }
        }
    };
}
value128!(Key, LMQ_KEY);
value128!(Hash, LMQ_HASH);
value128!(Entropy, LMQ_ENTROPY);
value128!(HmacTag, LMQ_HMAC);
