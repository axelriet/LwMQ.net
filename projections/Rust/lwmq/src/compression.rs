//! Native compression workspaces and allocator-owned compressed blobs.
use crate::error::{bytes, check};
use crate::{Error, Result, sys};
use std::{marker::PhantomData, ptr::NonNull, rc::Rc};

#[derive(Clone, Copy, Debug, Eq, PartialEq)]
#[repr(u32)]
pub enum Compression {
    None = 0,
    Lz4 = 1,
    Deflate = 2,
}

/// Reusable workspace. A mutable borrow serializes compression operations.
pub struct Workspace {
    handle: NonNull<sys::_OPAQUE_LMQ_COMPRESSION_WORKSPACE>,
    algorithm: Compression,
    _thread: PhantomData<Rc<()>>,
}
impl Workspace {
    pub fn new(algorithm: Compression) -> Result<Self> {
        let mut raw = std::ptr::null_mut();
        // SAFETY: raw is a writable output handle with the native representation.
        check(unsafe { sys::LmqAllocateCompressionWorkspace(algorithm as u32, &mut raw) })?;
        Ok(Self {
            handle: NonNull::new(raw).ok_or(Error::UNEXPECTED)?,
            algorithm,
            _thread: PhantomData,
        })
    }
    pub fn algorithm(&self) -> Compression {
        self.algorithm
    }
    pub fn compress_into(&mut self, input: &[u8], output: &mut [u8]) -> Result<usize> {
        validate_input(input)?;
        if output.is_empty() {
            return Err(Error::INVALID_ARGUMENT);
        }
        let mut written = 0;
        // SAFETY: mutable self grants exclusive workspace access. Both slice
        // bounds are passed exactly and the buffers cannot overlap in safe Rust.
        check(unsafe {
            sys::LmqCompressBuffer(
                input.as_ptr().cast(),
                input.len(),
                output.as_mut_ptr().cast(),
                output.len(),
                self.algorithm as u32,
                &mut written,
                self.handle.as_ptr(),
            )
        })?;
        if written > output.len() {
            return Err(Error::UNEXPECTED);
        }
        Ok(written)
    }
    pub fn close(self) -> Result<()> {
        let mut this = std::mem::ManuallyDrop::new(self);
        let mut raw = this.handle.as_ptr();
        // SAFETY: the workspace is owned and no operation can overlap close.
        let result = check(unsafe { sys::LmqFreeCompressionWorkspace(&mut raw) });
        if result.is_err() {
            // SAFETY: on failure ownership is retained for normal cleanup.
            unsafe {
                std::mem::ManuallyDrop::drop(&mut this);
            }
        }
        result.map(|_| ())
    }
}
impl Drop for Workspace {
    fn drop(&mut self) {
        let mut raw = self.handle.as_ptr();
        // SAFETY: this workspace is owned, quiescent, and freed by its allocator.
        let _ = unsafe { sys::LmqFreeCompressionWorkspace(&mut raw) };
    }
}

fn validate_input(input: &[u8]) -> Result<()> {
    if input.is_empty() || input.len() > sys::LMQ_MAX_UNCOMPRESSED_DATA_SIZE as usize {
        Err(Error::INVALID_ARGUMENT)
    } else {
        Ok(())
    }
}

/// Decompresses a raw compressed buffer using an explicit algorithm and capacity.
pub fn decompress_into(input: &[u8], algorithm: Compression, output: &mut [u8]) -> Result<usize> {
    if input.is_empty() || output.is_empty() {
        return Err(Error::INVALID_ARGUMENT);
    }
    let mut written = 0;
    // SAFETY: slices provide separate input/output storage with exact capacities.
    check(unsafe {
        sys::LmqDecompressBuffer(
            input.as_ptr().cast(),
            input.len(),
            output.as_mut_ptr().cast(),
            output.len(),
            algorithm as u32,
            &mut written,
        )
    })?;
    if written > output.len() {
        return Err(Error::UNEXPECTED);
    }
    Ok(written)
}

/// A compressed blob allocated by LwMQ and freed by LwMQ.
pub struct CompressedData {
    handle: NonNull<sys::_OPAQUE_LMQ_COMPRESSED_DATA>,
    blob_size: usize,
    uncompressed_size: usize,
}
impl CompressedData {
    pub fn compress(input: &[u8], algorithm: Compression) -> Result<Self> {
        validate_input(input)?;
        let mut raw = std::ptr::null_mut();
        let mut blob_size = 0;
        // SAFETY: native allocation receives bounded input and valid output slots.
        check(unsafe {
            sys::LmqCompressData(
                input.as_ptr().cast(),
                input.len(),
                algorithm as u32,
                &mut raw,
                &mut blob_size,
            )
        })?;
        let handle = NonNull::new(raw).ok_or(Error::UNEXPECTED)?;
        let mut result = Self {
            handle,
            blob_size,
            uncompressed_size: 0,
        };
        // SAFETY: the blob was created by LwMQ and is still exclusively owned.
        check(unsafe {
            sys::LmqGetCompressedDataSize(
                handle.as_ptr(),
                &mut result.blob_size,
                &mut result.uncompressed_size,
            )
        })?;
        Ok(result)
    }
    pub fn len(&self) -> usize {
        self.blob_size
    }
    pub fn is_empty(&self) -> bool {
        self.blob_size == 0
    }
    pub fn uncompressed_len(&self) -> usize {
        self.uncompressed_size
    }
    /// Borrows the complete serialized blob. No Rust allocator owns these bytes.
    pub fn as_bytes(&self) -> &[u8] {
        // SAFETY: the native-reported extent belongs to this live immutable blob.
        unsafe { std::slice::from_raw_parts(self.handle.as_ptr().cast(), self.blob_size) }
    }
    pub fn decompress_into(&self, output: &mut [u8]) -> Result<usize> {
        let mut written = output.len();
        // SAFETY: the complete native-created blob is live and output is bounded.
        check(unsafe {
            sys::LmqDecompressData(
                self.handle.as_ptr(),
                output.as_mut_ptr().cast(),
                &mut written,
            )
        })?;
        if written > output.len() {
            return Err(Error::UNEXPECTED);
        }
        Ok(written)
    }
    pub fn decompress(&self) -> Result<Vec<u8>> {
        let mut output = bytes(self.uncompressed_size)?;
        let written = self.decompress_into(&mut output)?;
        output.truncate(written);
        Ok(output)
    }
    pub fn as_raw(&self) -> sys::LMQ_COMPRESSEDDATA {
        self.handle.as_ptr()
    }
    pub fn close(self) -> Result<()> {
        let mut this = std::mem::ManuallyDrop::new(self);
        let mut raw = this.handle.as_ptr();
        // SAFETY: ownership is exclusive and the matching native allocator frees it.
        let result = check(unsafe { sys::LmqFreeCompressedData(&mut raw) });
        if result.is_err() {
            // SAFETY: a failed close retains the handle for cleanup.
            unsafe {
                std::mem::ManuallyDrop::drop(&mut this);
            }
        }
        result.map(|_| ())
    }
}
impl Drop for CompressedData {
    fn drop(&mut self) {
        let mut raw = self.handle.as_ptr();
        // SAFETY: native memory is returned only through the matching native API.
        let _ = unsafe { sys::LmqFreeCompressedData(&mut raw) };
    }
}
