use lwmq::{
    Result,
    compression::{CompressedData, Compression},
};

fn main() -> Result<()> {
    println!("\nLwMQ Rust Compression Example\n");
    let input = b"Repeated data. Repeated data. Repeated data. Repeated data.";
    let compressed = CompressedData::compress(input, Compression::Lz4)?;
    let restored = compressed.decompress()?;
    println!("Round trip matches: {}", restored == input);
    compressed.close()?;
    Ok(())
}
