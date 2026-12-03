//! Two channels in one process. All frames are copied into owned messages.
use lwmq::messaging::*;
use std::time::Duration;
fn main() -> std::result::Result<(), Box<dyn std::error::Error>> {
    println!("\nLwMQ Rust message example\n");
    let runtime = Runtime::initialize()?;
    let server = Channel::new(&runtime, ChannelType::OneToOne)?;
    let client = Channel::new(&runtime, ChannelType::OneToOne)?;
    let uri = format!("inproc://rust-example-{}", std::process::id());
    let _a = server.add_transport(&uri, TransportOptions::in_process(Direction::Receive))?;
    let _b = client.add_transport(&uri, TransportOptions::in_process(Direction::Send))?;
    let sender = client.add_send_queue(SendQueue::Unbounded, Priority::Normal)?;
    let mut receiver = server.receiver()?;
    server.open(Role::Server, ReceiveQueue::Unbounded)?;
    client.open(Role::Client, ReceiveQueue::None)?;
    let mut message = Message::new(&runtime)?;
    message.append(b"image-viewer", Timestamp::None)?;
    message.append(b"show image 42", Timestamp::SystemTime)?;
    sender.post(message, Timeout::Poll)?;
    let message = receiver.receive(Timeout::After(Duration::from_secs(5)))?;
    for index in 0..message.frame_count()? {
        let frame = message.frame(index)?;
        println!("Frame {index}: {}", String::from_utf8_lossy(frame.data));
    }
    message.dispose()?;
    client.flush(Timeout::After(Duration::from_secs(5)))?;
    Ok(())
}
