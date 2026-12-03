use lwmq::{Key, Result, hashing};

fn main() -> Result<()> {
    println!("\nLwMQ Rust Hashing Example\n");
    let key = Key::random()?;
    let payload = b"A message from Rust";
    let context = hashing::HmacContext::new(&key)?;
    let tag = context.compute(payload)?;
    context.verify(payload, &tag)?;
    let encoded = hashing::encode_base64(payload)?;
    let decoded = hashing::decode_base64(&encoded)?;
    println!("Base64: {encoded}");
    println!("Decoded bytes match: {}", decoded == payload);
    println!("CRC-32: {:08X}", hashing::crc32(payload)?);
    context.close()?;
    Ok(())
}
