//! A process-owned persistent key-value store.
use crate::error::{bytes, check};
use crate::wide::WideCString;
use crate::{Error, Key, Result, sys};
use std::{path::Path, ptr::NonNull};

/// Storage compression selection; the native format's limits still apply.
#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
#[repr(u32)]
pub enum Compression {
    #[default]
    None = 0,
    Lz4 = 1,
    Deflate = 2,
}

#[derive(Clone, Copy, Debug)]
pub struct StoreOptions {
    pub maximum_size: usize,
    pub read_only: bool,
    pub sparse_file: bool,
}
impl Default for StoreOptions {
    fn default() -> Self {
        Self {
            maximum_size: 64 * 1024 * 1024,
            read_only: false,
            sparse_file: false,
        }
    }
}

/// The backing file is owned by one open store; native close releases it.
pub struct Store {
    handle: NonNull<sys::_OPAQUE_LMQ_KVSTORE>,
}
impl Store {
    pub fn open(path: impl AsRef<Path>, options: StoreOptions) -> Result<Self> {
        let path = WideCString::new(path.as_ref().as_os_str())?;
        let mut raw = std::ptr::null_mut();
        let flags = if options.sparse_file {
            sys::LMQ_KVSTORE_USE_NTFS_SPARSE_FILE
        } else {
            sys::LMQ_KVSTORE_NORMAL
        };
        // SAFETY: the path is terminated and outputs/options match the native ABI.
        check(unsafe {
            sys::LmqOpenKvStore(
                path.as_ptr(),
                flags,
                options.maximum_size,
                i32::from(options.read_only),
                &mut raw,
            )
        })?;
        Ok(Self {
            handle: NonNull::new(raw).ok_or(Error::UNEXPECTED)?,
        })
    }
    pub fn insert(&mut self, key: &Key, value: &[u8], compression: Compression) -> Result<()> {
        if value.is_empty() {
            return Err(Error::INVALID_ARGUMENT);
        }
        // The C declaration uses PVOID, but the native operation reads/copies data.
        // SAFETY: key is aligned and value is readable for its exact length.
        check(unsafe {
            sys::LmqAddKvStoreEntry(
                self.handle.as_ptr(),
                &key.0,
                value.as_ptr().cast_mut().cast(),
                value.len(),
                compression as u32,
            )
        })?;
        Ok(())
    }
    pub fn value_len(&self, key: &Key) -> Result<usize> {
        let mut size = 0;
        // SAFETY: the store is live and both native value/output pointers are valid.
        check(unsafe { sys::LmqLookupKvStoreEntry(self.handle.as_ptr(), &key.0, &mut size) })?;
        Ok(size)
    }
    pub fn get_into(&self, key: &Key, output: &mut [u8]) -> Result<usize> {
        let mut size = output.len();
        // SAFETY: output is exclusively borrowed and size states its exact capacity.
        check(unsafe {
            sys::LmqRetrieveKvStoreEntry(
                self.handle.as_ptr(),
                &key.0,
                output.as_mut_ptr().cast(),
                &mut size,
            )
        })?;
        if size > output.len() {
            return Err(Error::UNEXPECTED);
        }
        Ok(size)
    }
    pub fn get(&self, key: &Key) -> Result<Vec<u8>> {
        let mut output = bytes(self.value_len(key)?)?;
        let size = self.get_into(key, &mut output)?;
        output.truncate(size);
        Ok(output)
    }
    pub fn remove(&mut self, key: &Key) -> Result<()> {
        // SAFETY: this store is live and key has its native aligned representation.
        check(unsafe { sys::LmqDeleteKvStoreEntry(self.handle.as_ptr(), &key.0) })?;
        Ok(())
    }
    pub fn as_raw(&self) -> sys::LMQ_KVSTORE {
        self.handle.as_ptr()
    }
    pub fn close(self) -> Result<()> {
        let mut this = std::mem::ManuallyDrop::new(self);
        let mut raw = this.handle.as_ptr();
        // SAFETY: the owned handle is closed through its matching native API.
        let result = check(unsafe { sys::LmqCloseKvStore(&mut raw) });
        if result.is_err() {
            // SAFETY: on failure this wrapper retains ownership for cleanup.
            unsafe {
                std::mem::ManuallyDrop::drop(&mut this);
            }
        }
        result.map(|_| ())
    }
}
impl Drop for Store {
    fn drop(&mut self) {
        let mut raw = self.handle.as_ptr();
        // SAFETY: no references to this owned store remain when its destructor runs.
        let _ = unsafe { sys::LmqCloseKvStore(&mut raw) };
    }
}
