//! Unicode file utilities. Cleanup is an explicit, potentially destructive call.
use crate::error::check;
use crate::wide::WideCString;
use crate::{Error, Result, sys};
use std::{ffi::OsStr, path::Path, time::Duration};

pub type CleanupStats = sys::LMQ_CLEANUPFILES_STATS;

/// Native cleanup options. Default flags are zero: select deletion policies explicitly.
#[derive(Clone, Copy, Debug, Default)]
pub struct CleanupOptions {
    pub flags: u32,
    pub minimum_age: Duration,
    pub timeout: Option<Duration>,
}

pub fn size(path: impl AsRef<Path>) -> Result<u64> {
    let path = WideCString::new(path.as_ref().as_os_str())?;
    let mut size = 0;
    // SAFETY: the path is terminated and size is writable native output storage.
    check(unsafe { sys::LmqGetFileSizeBytes(path.as_ptr(), &mut size) })?;
    Ok(size)
}

pub fn cleanup(
    path: impl AsRef<Path>,
    patterns: Option<&OsStr>,
    options: CleanupOptions,
) -> Result<CleanupStats> {
    let path = WideCString::new(path.as_ref().as_os_str())?;
    let patterns = patterns.map(WideCString::new).transpose()?;
    let age = u64::try_from(options.minimum_age.as_nanos() / 100).map_err(|_| Error::OVERFLOW)?;
    let timeout = match options.timeout {
        Some(duration) => u32::try_from(duration.as_millis()).map_err(|_| Error::OVERFLOW)?,
        None => u32::MAX,
    };
    let mut stats = CleanupStats::default();
    // SAFETY: strings and output remain alive throughout this synchronous operation.
    check(unsafe {
        sys::LmqCleanupFiles(
            path.as_ptr(),
            patterns
                .as_ref()
                .map_or(std::ptr::null(), WideCString::as_ptr),
            age,
            options.flags,
            timeout,
            &mut stats,
        )
    })?;
    Ok(stats)
}

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(u32)]
pub enum HashAlgorithm {
    Sha1 = 0x8004,
    Sha256 = 0x800c,
    Sha384 = 0x800d,
    Sha512 = 0x800e,
}

/// Hashes a file with a temporary RSA/AES CryptoAPI provider.
pub fn hash(path: impl AsRef<Path>, algorithm: HashAlgorithm) -> Result<(Vec<u8>, u64)> {
    let provider = CryptoProvider::new()?;
    let result = provider.hash(path, algorithm);
    provider.close()?;
    result
}

/// Hashes a file using a caller-owned CryptoAPI provider. The provider is borrowed
/// for this call and is never released by this function.
///
/// # Safety
/// `provider` must be a live HCRYPTPROV in this process, support `algorithm`, and
/// remain acquired for the entire call. Concurrent use must obey its contract.
pub unsafe fn hash_with_provider(
    path: impl AsRef<Path>,
    algorithm: HashAlgorithm,
    provider: usize,
) -> Result<(Vec<u8>, u64)> {
    if provider == 0 {
        return Err(Error::INVALID_ARGUMENT);
    }
    let path = WideCString::new(path.as_ref().as_os_str())?;
    let mut output = [0_u8; 64];
    let mut length = output.len() as u32;
    let mut file_size = 0;
    // SAFETY: caller supplies a live provider; terminated path and exact output
    // capacity cover every selected algorithm.
    check(unsafe {
        sys::LmqHashFile(
            path.as_ptr(),
            provider,
            algorithm as u32,
            output.as_mut_ptr(),
            &mut length,
            &mut file_size,
        )
    })?;
    let length = usize::try_from(length).map_err(|_| Error::OVERFLOW)?;
    if length > output.len() {
        return Err(Error::UNEXPECTED);
    }
    Ok((output[..length].to_vec(), file_size))
}

// CryptoAPI can return NTE_* HRESULT values through GetLastError. Preserve
// their high bits, as HRESULT_FROM_WIN32 does for negative status values.
fn provider_error(code: u32) -> Error {
    match code {
        0 => Error::UNEXPECTED,
        code if (code as i32) < 0 => Error::from_hresult(code as i32),
        code => Error::from_hresult((0x80070000 | (code & 0xffff)) as i32),
    }
}

// CryptoAPI hash algorithms require an acquired provider; zero is not a request
// for provider selection. This context owns no persisted key container.
/// An owned, ephemeral RSA/AES CryptoAPI provider, reusable across file hashes.
pub struct CryptoProvider(usize);
impl CryptoProvider {
    pub fn new() -> Result<Self> {
        let mut handle = 0;
        // SAFETY: output is writable; null names select the default RSA/AES
        // provider. CRYPT_VERIFYCONTEXT avoids creating a key container.
        if unsafe {
            CryptAcquireContextW(
                &mut handle,
                std::ptr::null(),
                std::ptr::null(),
                24,
                0xf0000000,
            )
        } == 0
        {
            // SAFETY: GetLastError has no preconditions and is read immediately.
            let code = unsafe { GetLastError() };
            return Err(provider_error(code));
        }
        Ok(Self(handle))
    }
    pub fn as_raw(&self) -> usize {
        self.0
    }
    pub fn hash(&self, path: impl AsRef<Path>, algorithm: HashAlgorithm) -> Result<(Vec<u8>, u64)> {
        // SAFETY: this object owns the live provider throughout the call.
        unsafe { hash_with_provider(path, algorithm, self.0) }
    }
    pub fn close(mut self) -> Result<()> {
        // SAFETY: this object uniquely owns the acquired context.
        if unsafe { CryptReleaseContext(self.0, 0) } == 0 {
            // SAFETY: read the failure code immediately.
            let code = unsafe { GetLastError() };
            return Err(provider_error(code));
        }
        self.0 = 0;
        Ok(())
    }
}
impl Drop for CryptoProvider {
    fn drop(&mut self) {
        // SAFETY: this object uniquely owns a successful acquired context.
        if self.0 != 0 {
            unsafe {
                CryptReleaseContext(self.0, 0);
            }
        }
    }
}
#[link(name = "advapi32")]
unsafe extern "system" {
    fn CryptAcquireContextW(
        provider: *mut usize,
        container: *const u16,
        name: *const u16,
        kind: u32,
        flags: u32,
    ) -> i32;
    fn CryptReleaseContext(provider: usize, flags: u32) -> i32;
}
#[link(name = "kernel32")]
unsafe extern "system" {
    fn GetLastError() -> u32;
}
