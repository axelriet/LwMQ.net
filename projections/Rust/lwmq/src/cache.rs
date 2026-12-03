//! Owned byte caches. Advanced callbacks, COM entries, and memory transfer are
//! available through [`crate::sys`], with their native safety requirements.
use crate::error::{bytes, check};
use crate::{Entropy, Error, Key, Result, Status, sys};
use std::{ptr, time::Duration};

#[derive(Clone, Copy, Debug, Default, Eq, PartialEq)]
pub enum Compression {
    #[default]
    None,
    Lz4,
    Deflate,
    QatDeflate,
}

#[derive(Clone, Copy, Debug)]
pub struct Options {
    pub entries: u32,
    pub maximum_data_gb: f32,
    pub encrypted: bool,
    pub compression: Compression,
    pub metrics: bool,
    pub ttl_eviction: bool,
}
impl Default for Options {
    fn default() -> Self {
        Self {
            entries: 1024,
            maximum_data_gb: 0.0,
            encrypted: false,
            compression: Compression::None,
            metrics: false,
            ttl_eviction: false,
        }
    }
}
impl Options {
    fn parameters(self) -> Result<sys::LMQ_CACHEPARAMETERS> {
        if self.entries == 0 || !self.maximum_data_gb.is_finite() || self.maximum_data_gb < 0.0 {
            return Err(Error::INVALID_ARGUMENT);
        }
        let compression = match self.compression {
            Compression::None => sys::LMQ_CACHEFLAGS_COMPRESSION_NONE,
            Compression::Lz4 => sys::LMQ_CACHEFLAGS_COMPRESSION_LZ4,
            Compression::Deflate => sys::LMQ_CACHEFLAGS_COMPRESSION_DEFLATE,
            Compression::QatDeflate => sys::LMQ_CACHEFLAGS_COMPRESSION_QAT_DEFLATE,
        };
        let flags = compression
            | if self.encrypted {
                sys::LMQ_CACHEFLAGS_ENCRYPTED
            } else {
                0
            }
            | if self.metrics {
                sys::LMQ_CACHEFLAGS_MAINTAIN_METRICS
            } else {
                0
            }
            | if self.ttl_eviction {
                sys::LMQ_CACHEFLAGS_USE_TTL_EVICTION
            } else {
                0
            };
        Ok(sys::LMQ_CACHEPARAMETERS {
            ParametersSize: size_of::<sys::LMQ_CACHEPARAMETERS>() as u32,
            CacheType: sys::LMQ_CACHETYPE_DATA_CACHE as u8,
            CacheFlags: flags as u16,
            MaxCacheEntries: self.entries,
            AdvMemoryDisposition: sys::LMQ_CACHE_USER_BUFFER,
            MaxCacheDataSizeGB: self.maximum_data_gb,
            ExpectedAvgCompressedSizeFactor: 1.0,
            ..Default::default()
        })
    }
}

/// TTL policy. Absolute native timestamps remain accessible through `sys`.
#[derive(Clone, Copy, Debug, Default)]
pub enum Ttl {
    #[default]
    None,
    Relative(Duration),
    Sliding(Duration),
}
impl Ttl {
    fn native(self) -> Result<(u16, f32)> {
        let (flags, duration) = match self {
            Self::None => return Ok((0, 0.0)),
            Self::Relative(d) => (sys::LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL, d),
            Self::Sliding(d) => (
                sys::LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL | sys::LMQ_CACHEENTRY_FLAGS_SLIDING_TTL,
                d,
            ),
        };
        let seconds = duration.as_secs_f32();
        if !seconds.is_finite() || seconds <= 0.0 {
            return Err(Error::INVALID_ARGUMENT);
        }
        Ok((flags as u16, seconds))
    }
}

macro_rules! byte_cache {
    ($name:ident, $handle:ty, $metrics:ty, $destroy:ident, $clear:ident, $insert:ident, $lookup:ident, $get:ident, $remove:ident, $measure:ident, $extend:ident) => {
        /// A native cache handle. Drop destroys it; `close` reports cleanup errors.
        pub struct $name {
            handle: $handle,
        }
        // SAFETY: native byte caches serialize concurrent operations. This type
        // installs no external callback/COM state; Rust owns all input/output
        // slices, and consuming close cannot overlap another safe borrow.
        unsafe impl Send for $name {}
        unsafe impl Sync for $name {}
        impl $name {
            pub fn as_raw(&self) -> $handle {
                self.handle
            }
            pub fn insert(
                &self,
                key: &Key,
                data: &[u8],
                entropy: Option<&Entropy>,
                ttl: Ttl,
            ) -> Result<Status> {
                let (flags, seconds) = ttl.native()?;
                // SAFETY: the byte-cache configuration copies caller memory, and
                // all inputs remain live for the synchronous call.
                check(unsafe {
                    sys::$insert(
                        self.handle,
                        key.as_raw(),
                        data.as_ptr().cast(),
                        data.len(),
                        entropy.map_or(ptr::null(), |value| value.as_raw() as *const _),
                        flags,
                        seconds,
                    )
                })
            }
            pub fn value_len(&self, key: &Key) -> Result<usize> {
                let mut length = 0;
                // SAFETY: the handle and aligned key are live; output is writable.
                check(unsafe { sys::$lookup(self.handle, key.as_raw(), &mut length) })?;
                Ok(length)
            }
            pub fn get_into(
                &self,
                key: &Key,
                output: &mut [u8],
                entropy: Option<&Entropy>,
            ) -> Result<usize> {
                let mut length = output.len();
                // SAFETY: native receives exactly the writable slice capacity.
                check(unsafe {
                    sys::$get(
                        self.handle,
                        key.as_raw(),
                        output.as_mut_ptr().cast(),
                        &mut length,
                        entropy.map_or(ptr::null(), |value| value.as_raw() as *const _),
                        ptr::null_mut(),
                    )
                })?;
                if length > output.len() {
                    return Err(Error::UNEXPECTED);
                }
                Ok(length)
            }
            pub fn get(&self, key: &Key, entropy: Option<&Entropy>) -> Result<Vec<u8>> {
                let mut output = bytes(self.value_len(key)?)?;
                let length = self.get_into(key, &mut output, entropy)?;
                output.truncate(length);
                Ok(output)
            }
            pub fn remove(&self, key: &Key) -> Result<Status> {
                // SAFETY: both handle and aligned key are live.
                check(unsafe { sys::$remove(self.handle, key.as_raw()) })
            }
            pub fn clear(&self, remove_extents: bool) -> Result<Status> {
                // SAFETY: the native cache serializes this operation.
                check(unsafe { sys::$clear(self.handle, i32::from(remove_extents)) })
            }
            pub fn metrics(&self) -> Result<$metrics> {
                let mut metrics = <$metrics>::default();
                metrics.MetricsSize = size_of::<$metrics>() as u32;
                // SAFETY: the size-tagged metrics output has the native layout.
                check(unsafe { sys::$measure(self.handle, &mut metrics) })?;
                Ok(metrics)
            }
            pub fn add_extent(&self, entries: u32) -> Result<Status> {
                if entries == 0 {
                    return Err(Error::INVALID_ARGUMENT);
                }
                // SAFETY: the native cache serializes this operation; size is nonzero.
                check(unsafe { sys::$extend(self.handle, entries) })
            }
            pub fn close(mut self) -> Result<Status> {
                // SAFETY: this owns the handle; native nulls it on success.
                check(unsafe { sys::$destroy(&mut self.handle) })
            }
        }
        impl Drop for $name {
            fn drop(&mut self) {
                if !self.handle.is_null() {
                    // SAFETY: this is the unique remaining owner.
                    unsafe {
                        sys::$destroy(&mut self.handle);
                    }
                }
            }
        }
    };
}
byte_cache!(
    Cache,
    sys::LMQ_CACHE,
    sys::LMQ_CACHEMETRICS,
    LmqDestroyCache,
    LmqClearCache,
    LmqAddCacheEntry,
    LmqLookupCacheEntry,
    LmqRetrieveCacheEntry,
    LmqRemoveCacheEntry,
    LmqGetCacheMetrics,
    LmqAdvAddCacheExtent
);
byte_cache!(
    SegmentedCache,
    sys::LMQ_SEGMENTEDCACHE,
    sys::LMQ_SEGMENTEDCACHEMETRICS,
    LmqDestroySegmentedCache,
    LmqClearSegmentedCache,
    LmqAddSegmentedCacheEntry,
    LmqLookupSegmentedCacheEntry,
    LmqRetrieveSegmentedCacheEntry,
    LmqRemoveSegmentedCacheEntry,
    LmqGetSegmentedCacheMetrics,
    LmqAdvSegmentedCacheAddExtent
);
impl Cache {
    pub fn new(options: Options) -> Result<Self> {
        let parameters = options.parameters()?;
        let mut handle = ptr::null_mut();
        // SAFETY: parameters select byte-copy mode without external callbacks.
        check(unsafe { sys::LmqCreateCache(&parameters, &mut handle) })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self { handle })
    }
}
impl SegmentedCache {
    /// Creates segments for RFC 4122 keys. `entries` is the total across segments.
    pub fn new(options: Options, segments: u16) -> Result<Self> {
        if segments == 0 {
            return Err(Error::INVALID_ARGUMENT);
        }
        let parameters = options.parameters()?;
        let mut handle = ptr::null_mut();
        // SAFETY: byte-copy mode, RFC 4122 key selection, and writable output.
        check(unsafe {
            sys::LmqCreateSegmentedCache(
                &parameters,
                sys::LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
                0,
                segments,
                &mut handle,
            )
        })?;
        if handle.is_null() {
            return Err(Error::UNEXPECTED);
        }
        Ok(Self { handle })
    }
}
