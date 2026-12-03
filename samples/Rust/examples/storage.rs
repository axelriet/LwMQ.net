//! Creates or opens the store at the path supplied by the caller.
use lwmq::{
    Key,
    storage::{Compression, Store, StoreOptions},
};
fn main() -> std::result::Result<(), Box<dyn std::error::Error>> {
    println!("\nLwMQ Rust persistent-store example\n");
    let Some(path) = std::env::args_os().nth(1) else {
        println!("Usage: storage <store-path>\nAdds a new entry to the selected store.");
        return Ok(());
    };
    let mut store = Store::open(path, StoreOptions::default())?;
    let key = Key::from_text("Rust example")?;
    store.insert(&key, b"persistent value", Compression::Lz4)?;
    println!("Stored: {}", String::from_utf8_lossy(&store.get(&key)?));
    store.close()?;
    Ok(())
}
