//! Native transport buffers, without a message encoder or decoder.
use lwmq::messaging::*;
use std::{net::TcpListener, time::Duration};
fn main() -> std::result::Result<(), Box<dyn std::error::Error>> {
    println!("\nLwMQ Rust raw-buffer example\n");
    let listener = TcpListener::bind("127.0.0.1:0")?;
    let uri = format!("tcp://{}", listener.local_addr()?);
    drop(listener);
    let runtime = Runtime::initialize()?;
    let server = Channel::new(&runtime, ChannelType::RawOneToOne)?;
    let client = Channel::new(&runtime, ChannelType::RawOneToOne)?;
    let options = TransportOptions {
        buffer_size: 4096,
        ..TransportOptions::default()
    };
    let mut a = server.add_transport(&uri, options)?;
    let mut b = client.add_transport(&uri, options)?;
    server.open(Role::Server, ReceiveQueue::None)?;
    client.open(Role::Client, ReceiveQueue::None)?;
    let timeout = Timeout::After(Duration::from_secs(5));
    let mut buffer = b.get_buffer(timeout)?;
    buffer.data_mut()[..5].copy_from_slice(b"hello");
    buffer.send(5, false)?;
    let bytes = a.receive_buffer(timeout)?.into_vec()?;
    println!(
        "Received {} bytes: {}",
        bytes.len(),
        String::from_utf8_lossy(&bytes)
    );
    Ok(())
}
