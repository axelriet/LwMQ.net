//! Checksums, noncryptographic hashes, key helpers, and keyed authentication.
//!
//! The HMAC-named native APIs use LwMQ's own authentication construction;
//! they are not a standard HMAC implementation. Hashes and CRCs do not
//! authenticate data. The application manages keys and its protocol.
use crate::error::{bytes, check};
use crate::wide::WideCString;
use crate::{Entropy, Error, Hash, HmacTag, Key, Result, sys};
use std::{ffi::OsStr, marker::PhantomData, rc::Rc};

fn nonempty(data: &[u8]) -> Result<()> {
    if data.is_empty() {
        Err(Error::INVALID_ARGUMENT)
    } else {
        Ok(())
    }
}
macro_rules! digest {
    ($name:ident, $native:ident, $type:ty) => {
        pub fn $name(data: &[u8]) -> Result<$type> {
            nonempty(data)?;
            let mut output: $type = 0;
            // SAFETY: data is nonempty and output has the exact native type.
            check(unsafe { sys::$native(data.as_ptr().cast(), data.len(), &mut output) })?;
            Ok(output)
        }
    };
}
digest!(crc16, LmqBytesToCrc16, u16);
digest!(crc32, LmqBytesToCrc32, u32);
digest!(crc64, LmqBytesToCrc64, u64);
digest!(hash64, LmqBytesToHash64, u64);

pub fn hash(data: &[u8]) -> Result<Hash> {
    nonempty(data)?;
    let mut output = Hash::default();
    // SAFETY: both pointers cover initialized input and aligned output storage.
    check(unsafe { sys::LmqBytesToHash(data.as_ptr().cast(), data.len(), &mut output.0) })?;
    Ok(output)
}
impl Key {
    /// Generates an RFC 4122 random key using the native API.
    pub fn random() -> Result<Self> {
        let mut result = Self::default();
        // SAFETY: result is an aligned writable native key.
        check(unsafe { sys::LmqMakeRfc4122Key(&mut result.0) })?;
        Ok(result)
    }
    /// Derives a noncryptographic key. Hash-derived keys can collide.
    pub fn from_data(data: &[u8]) -> Result<Self> {
        nonempty(data)?;
        let mut result = Self::default();
        // SAFETY: input bounds and aligned output match the native declaration.
        check(unsafe { sys::LmqBytesToKey(data.as_ptr().cast(), data.len(), &mut result.0) })?;
        Ok(result)
    }
    /// Hashes the UTF-16 representation, matching `LmqStringToKeyW`.
    pub fn from_text(text: &str) -> Result<Self> {
        let wide = WideCString::new(OsStr::new(text))?;
        if wide.len_with_nul() == 1 {
            return Err(Error::INVALID_ARGUMENT);
        }
        let mut result = Self::default();
        // SAFETY: the bound includes the terminator; output is aligned and writable.
        check(unsafe { sys::LmqStringToKeyW(wide.as_ptr(), wide.len_with_nul(), &mut result.0) })?;
        Ok(result)
    }
    /// Formats the key's GUID view. Formatting does not generate or validate a key.
    pub fn to_guid_string(&self, braced: bool) -> String {
        let mut output = [0_u8; 39];
        // SAFETY: the union's GUID view is at offset zero and output is large
        // enough for the braced representation plus its null terminator.
        unsafe {
            let guid = (&self.0 as *const sys::LMQ_KEY).cast::<sys::GUID>();
            if braced {
                sys::LmqGuidToBracedStringA(guid, output.as_mut_ptr().cast());
            } else {
                sys::LmqGuidToStringA(guid, output.as_mut_ptr().cast());
            }
        }
        String::from_utf8_lossy(&output[..if braced { 38 } else { 36 }]).into_owned()
    }
}
impl Entropy {
    pub fn random() -> Result<Self> {
        let mut result = Self::default();
        // SAFETY: result has the native alignment and size.
        check(unsafe { sys::LmqMakeEntropy(&mut result.0) })?;
        Ok(result)
    }
}

/// A process-protected key. Debug output omits its bytes.
pub struct ProtectedKey(Key);
impl ProtectedKey {
    pub fn new(key: &Key) -> Result<Self> {
        let mut protected = *key;
        // SAFETY: key storage is aligned, initialized, and exclusively owned.
        check(unsafe { sys::LmqProtectKey(&mut protected.0) })?;
        Ok(Self(protected))
    }
    pub fn unprotect(&self) -> Result<Key> {
        let mut key = Key::default();
        // SAFETY: the input came from ProtectKey; output is separate native storage.
        check(unsafe { sys::LmqUnprotectKey(&self.0.0, &mut key.0) })?;
        Ok(key)
    }
}
impl std::fmt::Debug for ProtectedKey {
    fn fmt(&self, f: &mut std::fmt::Formatter<'_>) -> std::fmt::Result {
        f.write_str("ProtectedKey(..)")
    }
}
impl Drop for ProtectedKey {
    fn drop(&mut self) {
        // SAFETY: this key is owned and no borrowed access outlives self.
        let _ = unsafe { sys::LmqEraseKey(&mut self.0.0) };
    }
}

pub fn compute_hmac(data: &[u8], key: &Key) -> Result<HmacTag> {
    nonempty(data)?;
    let mut output = HmacTag::default();
    // SAFETY: pointers are bounded, key is unprotected, output is aligned.
    check(unsafe {
        sys::LmqComputeHMAC(data.as_ptr().cast(), data.len(), &key.0, 0, &mut output.0)
    })?;
    Ok(output)
}
pub fn verify_hmac(data: &[u8], key: &Key, expected: &HmacTag) -> Result<()> {
    nonempty(data)?;
    // SAFETY: all arguments are initialized native values and input is bounded.
    check(unsafe { sys::LmqVerifyHMAC(data.as_ptr().cast(), data.len(), &key.0, 0, &expected.0) })?;
    Ok(())
}
pub fn compute_hmac_protected(data: &[u8], key: &ProtectedKey) -> Result<HmacTag> {
    nonempty(data)?;
    let mut output = HmacTag::default();
    // SAFETY: this key was protected by the native API, and all buffers are valid.
    check(unsafe {
        sys::LmqComputeHMAC(data.as_ptr().cast(), data.len(), &key.0.0, 1, &mut output.0)
    })?;
    Ok(output)
}
pub fn verify_hmac_protected(data: &[u8], key: &ProtectedKey, expected: &HmacTag) -> Result<()> {
    nonempty(data)?;
    // SAFETY: the protected key and expected tag have their native layouts.
    check(unsafe {
        sys::LmqVerifyHMAC(data.as_ptr().cast(), data.len(), &key.0.0, 1, &expected.0)
    })?;
    Ok(())
}

/// A reusable native authentication context; calls stay on its owning thread.
pub struct HmacContext {
    inner: sys::LMQ_HMAC_CONTEXT,
    active: bool,
    _thread: PhantomData<Rc<()>>,
}
impl HmacContext {
    pub fn new(key: &Key) -> Result<Self> {
        Self::initialize(&key.0, false)
    }
    pub fn from_protected_key(key: &ProtectedKey) -> Result<Self> {
        Self::initialize(&key.0.0, true)
    }
    fn initialize(key: &sys::LMQ_KEY, protected: bool) -> Result<Self> {
        let mut inner = sys::LMQ_HMAC_CONTEXT::default();
        // SAFETY: context is aligned writable storage; key state matches the flag.
        check(unsafe { sys::LmqInitHMACEx(key, i32::from(protected), &mut inner) })?;
        Ok(Self {
            inner,
            active: true,
            _thread: PhantomData,
        })
    }
    pub fn compute(&self, data: &[u8]) -> Result<HmacTag> {
        nonempty(data)?;
        let mut tag = HmacTag::default();
        // SAFETY: context is live and input/output have their documented bounds.
        check(unsafe {
            sys::LmqComputeHMACEx(data.as_ptr().cast(), data.len(), &self.inner, &mut tag.0)
        })?;
        Ok(tag)
    }
    pub fn verify(&self, data: &[u8], expected: &HmacTag) -> Result<()> {
        nonempty(data)?;
        // SAFETY: context and tag are live native values; data is nonempty.
        check(unsafe {
            sys::LmqVerifyHMACEx(data.as_ptr().cast(), data.len(), &self.inner, &expected.0)
        })?;
        Ok(())
    }
    pub fn close(mut self) -> Result<()> {
        // SAFETY: ownership is exclusive and the native close erases the context.
        check(unsafe { sys::LmqDestroyHMACEx(&mut self.inner) })?;
        self.active = false;
        Ok(())
    }
}
impl Drop for HmacContext {
    fn drop(&mut self) {
        // SAFETY: the context is owned by this wrapper and is not shared.
        if self.active {
            let _ = unsafe { sys::LmqDestroyHMACEx(&mut self.inner) };
        }
    }
}

pub fn encode_hex(data: &[u8]) -> Result<String> {
    if data.is_empty() {
        return Ok(String::new());
    }
    let characters = data.len().checked_mul(2).ok_or(Error::OVERFLOW)?;
    let mut output = bytes(characters.checked_add(1).ok_or(Error::OVERFLOW)?)?;
    // SAFETY: output includes exactly two characters per byte and a terminator.
    unsafe {
        sys::LmqBytesToHexStringA(data.as_ptr().cast(), data.len(), output.as_mut_ptr().cast());
    }
    output.truncate(characters);
    String::from_utf8(output).map_err(|_| Error::UNEXPECTED)
}
pub fn encode_base64(data: &[u8]) -> Result<String> {
    if data.is_empty() {
        return Ok(String::new());
    }
    let capacity = sys::LmqInputSizeToBase64BufferSize(data.len()).ok_or(Error::OVERFLOW)?;
    let mut output = bytes(capacity)?;
    let mut written = output.len();
    // SAFETY: checked capacity is sufficient for this input's Base64 encoding.
    check(unsafe {
        sys::LmqBytesToBase64(
            data.as_ptr().cast(),
            data.len(),
            output.as_mut_ptr().cast(),
            &mut written,
        )
    })?;
    if written > output.len() {
        return Err(Error::UNEXPECTED);
    }
    output.truncate(written);
    String::from_utf8(output).map_err(|_| Error::UNEXPECTED)
}
pub fn decode_base64(encoded: &str) -> Result<Vec<u8>> {
    if encoded.is_empty() {
        return Ok(Vec::new());
    }
    let capacity = sys::LmqBase64BufferSizeToMaxOutputSize(encoded.len()).ok_or(Error::OVERFLOW)?;
    let mut output = bytes(capacity)?;
    let mut written = output.len();
    // SAFETY: checked capacity covers the maximum decoded size, including padding cases.
    check(unsafe {
        sys::LmqBase64ToBytes(
            encoded.as_ptr().cast(),
            encoded.len(),
            output.as_mut_ptr().cast(),
            &mut written,
        )
    })?;
    if written > output.len() {
        return Err(Error::UNEXPECTED);
    }
    output.truncate(written);
    Ok(output)
}
