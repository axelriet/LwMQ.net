//! Reuses one provider for several files; callers can also borrow their own.
use lwmq::files::{CryptoProvider, HashAlgorithm};
fn main() -> std::result::Result<(), Box<dyn std::error::Error>> {
    println!("\nLwMQ Rust file-hash example\n");
    let paths: Vec<_> = std::env::args_os().skip(1).collect();
    if paths.is_empty() {
        println!("Usage: file_hash <path> [path ...]");
        return Ok(());
    }
    let provider = CryptoProvider::new()?;
    for path in paths {
        let (digest, size) = provider.hash(&path, HashAlgorithm::Sha256)?;
        println!(
            "{}  {} bytes  {}",
            lwmq::hashing::encode_hex(&digest)?,
            size,
            std::path::Path::new(&path).display()
        );
    }
    provider.close()?;
    Ok(())
}
