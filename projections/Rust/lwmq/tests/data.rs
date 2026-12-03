#![cfg(all(
    feature = "runtime-tests",
    feature = "compression",
    feature = "storage",
    feature = "files",
    feature = "hash"
))]
use lwmq::{Key, Result, compression, files, storage};
use std::{
    path::PathBuf,
    sync::atomic::{AtomicU64, Ordering},
};

struct TemporaryDirectory(PathBuf);
impl TemporaryDirectory {
    fn new() -> std::io::Result<Self> {
        static NEXT: AtomicU64 = AtomicU64::new(0);
        let directory = std::env::temp_dir().join(format!(
            "lwmq-rust-{}-{}",
            std::process::id(),
            NEXT.fetch_add(1, Ordering::Relaxed)
        ));
        std::fs::create_dir(&directory)?;
        Ok(Self(directory))
    }
}
impl Drop for TemporaryDirectory {
    fn drop(&mut self) {
        let _ = std::fs::remove_dir_all(&self.0);
    }
}

#[test]
fn native_blobs_and_reusable_workspaces_round_trip() -> Result<()> {
    let input = vec![b'a'; 4096];
    for algorithm in [
        compression::Compression::Lz4,
        compression::Compression::Deflate,
    ] {
        let blob = compression::CompressedData::compress(&input, algorithm)?;
        assert_eq!(blob.uncompressed_len(), input.len());
        assert!(!blob.as_bytes().is_empty());
        assert_eq!(blob.decompress()?, input);
        assert!(blob.decompress_into(&mut [0_u8; 1]).is_err());
        blob.close()?;
        let mut workspace = compression::Workspace::new(algorithm)?;
        let mut compressed = vec![0_u8; 8192];
        let size = workspace.compress_into(&input, &mut compressed)?;
        compressed.truncate(size);
        let mut restored = vec![0_u8; input.len()];
        let restored_len = compression::decompress_into(&compressed, algorithm, &mut restored)?;
        assert_eq!(restored_len, input.len());
        assert_eq!(restored, input);
        workspace.close()?;
    }
    Ok(())
}

#[test]
fn persistent_store_reopens_and_rejects_another_owner()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let temp = TemporaryDirectory::new()?;
    let path = temp.0.join("store.lwmq");
    let key = Key::random()?;
    let payload = vec![0x45_u8; 512];
    let mut store = storage::Store::open(&path, storage::StoreOptions::default())?;
    store.insert(&key, &payload, storage::Compression::Lz4)?;
    assert_eq!(store.get(&key)?, payload);
    assert!(store.get_into(&key, &mut [0_u8; 2]).is_err());
    assert!(storage::Store::open(&path, storage::StoreOptions::default()).is_err());
    store.close()?;
    let mut reopened = storage::Store::open(&path, storage::StoreOptions::default())?;
    assert_eq!(reopened.get(&key)?, payload);
    reopened.remove(&key)?;
    assert!(reopened.get(&key).is_err());
    reopened.close()?;
    Ok(())
}

#[test]
fn unicode_files_hash_and_cleanup_only_a_temporary_tree()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let temp = TemporaryDirectory::new()?;
    let path = temp.0.join("naïve-\u{1f600}.txt");
    std::fs::write(&path, b"abc")?;
    assert_eq!(files::size(&path)?, 3);
    let (hash, size) = files::hash(&path, files::HashAlgorithm::Sha256)?;
    assert_eq!(size, 3);
    let provider = files::CryptoProvider::new()?;
    assert_eq!(
        provider.hash(&path, files::HashAlgorithm::Sha256)?,
        (hash.clone(), size)
    );
    // SAFETY: provider owns this live handle and remains alive for both calls.
    let borrowed = unsafe {
        files::hash_with_provider(&path, files::HashAlgorithm::Sha256, provider.as_raw())
    }?;
    assert_eq!(borrowed, (hash.clone(), size));
    // The borrowed call did not release the provider.
    assert_eq!(
        provider.hash(&path, files::HashAlgorithm::Sha256)?,
        borrowed
    );
    provider.close()?;
    assert_eq!(
        lwmq::hashing::encode_hex(&hash)?.to_ascii_lowercase(),
        "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad"
    );
    let stats = files::cleanup(
        &temp.0,
        Some(std::ffi::OsStr::new("*.txt")),
        files::CleanupOptions::default(),
    )?;
    assert_eq!(stats.FilesRemoved, 1);
    assert!(!path.exists());
    assert!(temp.0.exists());
    Ok(())
}
