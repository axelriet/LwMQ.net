#![cfg(all(feature = "runtime-tests", feature = "cache"))]
use lwmq::{
    Entropy, Key, Result, Status,
    cache::{Cache, Compression, Options, SegmentedCache, Ttl},
    sys,
};
use std::sync::atomic::{AtomicUsize, Ordering};

#[test]
fn byte_cache_copies_lru_eviction_metrics_and_extents() -> Result<()> {
    let cache = Cache::new(Options {
        entries: 2,
        metrics: true,
        ..Options::default()
    })?;
    let keys = [Key::random()?, Key::random()?, Key::random()?];
    cache.insert(&keys[0], b"alpha", None, Ttl::None)?;
    cache.insert(&keys[1], b"beta", None, Ttl::None)?;
    assert_eq!(cache.get(&keys[0], None)?, b"alpha");
    cache.insert(&keys[2], b"gamma", None, Ttl::None)?;
    assert!(cache.get(&keys[1], None).is_err());
    assert_eq!(cache.get(&keys[2], None)?, b"gamma");
    assert!(cache.get_into(&keys[2], &mut [0_u8; 1], None).is_err());
    assert_eq!(cache.metrics()?.EntryCount, 2);
    cache.add_extent(2)?;
    assert_eq!(cache.metrics()?.MaxCacheEntries, 4);
    cache.remove(&keys[0])?;
    cache.clear(true)?;
    assert_eq!(cache.metrics()?.EntryCount, 0);
    cache.close()?;
    Ok(())
}

#[test]
fn segmented_encrypted_compressed_values_use_matching_entropy() -> Result<()> {
    let cache = SegmentedCache::new(
        Options {
            entries: 64,
            encrypted: true,
            compression: Compression::Lz4,
            metrics: true,
            ..Options::default()
        },
        4,
    )?;
    let key = Key::random()?;
    let entropy = Entropy::random()?;
    let wrong = Entropy::random()?;
    let payload = vec![0x59; 4096];
    cache.insert(&key, &payload, Some(&entropy), Ttl::None)?;
    assert_eq!(cache.get(&key, Some(&entropy))?, payload);
    assert!(cache.get(&key, Some(&wrong)).is_err());
    assert_eq!(cache.metrics()?.EntryCount, 1);
    cache.add_extent(4)?;
    cache.clear(false)?;
    cache.close()?;
    Ok(())
}

struct CallbackState {
    expected: Key,
    misses: AtomicUsize,
    evictions: AtomicUsize,
}
unsafe extern "system" fn fill(
    cache: sys::LMQ_CACHE,
    cookie: sys::LMQ_CACHECOOKIE,
    key: sys::LMQ_KEY,
    size: usize,
    context: sys::PVOID,
    _miss: sys::PVOID,
    eviction: i32,
    _error: sys::PBOOL,
    _flags: sys::PWORD,
    _ttl: sys::PFLOAT,
) -> i32 {
    // SAFETY: the test keeps CallbackState live until cache destruction returns.
    let context = unsafe { &*context.cast::<CallbackState>() };
    // SAFETY: both native keys have exactly 16 initialized bytes, including SIMD alignment.
    let received =
        unsafe { std::slice::from_raw_parts((&key as *const sys::LMQ_KEY).cast::<u8>(), 16) };
    if received != context.expected.to_bytes() {
        return 0x8000ffff_u32 as i32;
    }
    if eviction != 0 {
        context.evictions.fetch_add(1, Ordering::Relaxed);
        if size != 4 {
            return 0x8000ffff_u32 as i32;
        }
        let mut value = [0_u8; 4];
        // SAFETY: exact callback cookie/extent; no other cache API is called.
        return unsafe {
            sys::LmqRetrieveCacheEntryFromCallback(
                cache,
                cookie,
                value.as_mut_ptr().cast(),
                value.len(),
                std::ptr::null(),
            )
        };
    }
    context.misses.fetch_add(1, Ordering::Relaxed);
    let mut value = *b"fill";
    // SAFETY: valid one-use callback cookie and synchronous copy-mode cache.
    unsafe {
        sys::LmqAddCacheEntryFromCallback(
            cache,
            cookie,
            value.as_mut_ptr().cast(),
            value.len(),
            std::ptr::null(),
            0,
            0.0,
        )
    }
}
struct NativeCache(sys::LMQ_CACHE);
impl Drop for NativeCache {
    fn drop(&mut self) {
        if !self.0.is_null() {
            // SAFETY: this uniquely owns the test handle; context is still live.
            unsafe {
                sys::LmqDestroyCache(&mut self.0);
            }
        }
    }
}
#[test]
fn native_callback_preserves_aligned_by_value_key_and_cookie() -> Result<()> {
    let state = CallbackState {
        expected: Key::random()?,
        misses: AtomicUsize::new(0),
        evictions: AtomicUsize::new(0),
    };
    let parameters = sys::LMQ_CACHEPARAMETERS {
        ParametersSize: size_of::<sys::LMQ_CACHEPARAMETERS>() as u32,
        CacheType: sys::LMQ_CACHETYPE_DATA_CACHE as u8,
        CacheFlags: (sys::LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS
            | sys::LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION) as u16,
        MaxCacheEntries: 8,
        AdvMemoryDisposition: sys::LMQ_CACHE_USER_BUFFER,
        Callback: Some(fill),
        CacheContext: (&state as *const CallbackState).cast_mut().cast(),
        ExpectedAvgCompressedSizeFactor: 1.0,
        ..Default::default()
    };
    let mut cache = NativeCache(std::ptr::null_mut());
    // SAFETY: exact ABI parameters, matching callback, and retained context.
    Status::from_hresult(unsafe { sys::LmqCreateCache(&parameters, &mut cache.0) })?;
    let mut output = [0_u8; 4];
    let mut length = output.len();
    // SAFETY: initialized key and writable, exactly sized output.
    Status::from_hresult(unsafe {
        sys::LmqRetrieveCacheEntry(
            cache.0,
            state.expected.as_raw(),
            output.as_mut_ptr().cast(),
            &mut length,
            std::ptr::null(),
            std::ptr::null_mut(),
        )
    })?;
    assert_eq!(&output, b"fill");
    assert_eq!(state.misses.load(Ordering::Relaxed), 1);
    drop(cache);
    assert_eq!(state.evictions.load(Ordering::Relaxed), 1);
    Ok(())
}

#[test]
fn byte_cache_can_be_shared_across_threads() -> std::result::Result<(), Box<dyn std::error::Error>>
{
    let cache = std::sync::Arc::new(Cache::new(Options {
        entries: 512,
        ..Options::default()
    })?);
    let mut workers = Vec::new();
    for worker in 0_u8..4 {
        let cache = cache.clone();
        workers.push(std::thread::spawn(move || -> Result<()> {
            for index in 0_u8..32 {
                let mut bytes = [0_u8; 16];
                bytes[0] = worker;
                bytes[1] = index;
                let key = Key::from_bytes(bytes);
                cache.insert(&key, &[worker, index], None, Ttl::None)?;
                assert_eq!(cache.get(&key, None)?, [worker, index]);
                cache.remove(&key)?;
            }
            Ok(())
        }));
    }
    for worker in workers {
        worker.join().expect("cache worker panic")?;
    }
    drop(cache);
    Ok(())
}
