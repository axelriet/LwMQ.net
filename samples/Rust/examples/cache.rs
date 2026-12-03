//! In-memory byte caching, with the same interface for segmented caches.
use lwmq::{
    Key, Result,
    cache::{Cache, Options, SegmentedCache, Ttl},
};
fn main() -> Result<()> {
    println!("\nLwMQ Rust cache example\n");
    let key = Key::random()?;
    let cache = Cache::new(Options::default())?;
    cache.insert(&key, b"rendered image", None, Ttl::None)?;
    println!(
        "Cached: {}",
        String::from_utf8_lossy(&cache.get(&key, None)?)
    );
    let segmented = SegmentedCache::new(
        Options {
            entries: 64,
            ..Options::default()
        },
        4,
    )?;
    segmented.insert(&key, b"segmented value", None, Ttl::None)?;
    println!("Segmented: {} bytes", segmented.get(&key, None)?.len());
    segmented.close()?;
    cache.close()?;
    Ok(())
}
