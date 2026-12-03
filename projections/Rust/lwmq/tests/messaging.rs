#![cfg(all(feature = "runtime-tests", feature = "messaging"))]
use lwmq::{Result, messaging::*};
use std::{
    net::TcpListener,
    sync::atomic::{AtomicU64, Ordering},
    time::Duration,
};
fn wait() -> Timeout {
    Timeout::After(Duration::from_secs(5))
}
fn unique() -> String {
    static NEXT: AtomicU64 = AtomicU64::new(0);
    format!(
        "inproc://rust-{}-{}",
        std::process::id(),
        NEXT.fetch_add(1, Ordering::Relaxed)
    )
}
#[test]
fn ipc_direct_borrow_returns_slot_after_panic() -> Result<()> {
    let descriptor = unique().replace("inproc://", "ipc+direct://");
    let runtime = Runtime::initialize()?;
    let receiver_channel = Channel::new(&runtime, ChannelType::IpcDirectOneToOne)?;
    let sender_channel = Channel::new(&runtime, ChannelType::IpcDirectOneToOne)?;
    // SAFETY: the fresh test endpoint is used only by these two trusted peers.
    unsafe {
        receiver_channel.add_ipc_direct_transport(&descriptor, 8, Direction::Receive)?;
        sender_channel.add_ipc_direct_transport(&descriptor, 8, Direction::Send)?;
    }
    let mut sender = sender_channel.add_ipc_direct_sender()?;
    receiver_channel.open(Role::Server, ReceiveQueue::Unbounded)?;
    sender_channel.open(Role::Client, ReceiveQueue::None)?;
    let mut receiver = receiver_channel.receiver()?;

    sender.write(&[], 42, wait())?;
    let panic = std::panic::catch_unwind(std::panic::AssertUnwindSafe(|| {
        receiver.read_ipc_direct(wait(), |frame| {
            assert!(frame.data.is_empty());
            assert_eq!(frame.timestamp, 42);
            panic!("visitor panic");
        })
    }));
    let payload = panic.expect_err("visitor panic must resume after native read");
    assert_eq!(payload.downcast_ref::<&str>(), Some(&"visitor panic"));

    sender.write(b"next", 43, wait())?;
    let message = receiver.receive(wait())?;
    let frame = message.frame(0)?;
    assert_eq!(frame.data, b"next");
    assert_eq!(frame.timestamp, 43);
    message.dispose()?;
    assert!(
        receiver
            .read_ipc_direct(Timeout::Poll, |_| ())
            .unwrap_err()
            .is_timeout()
    );
    Ok(())
}

fn tcp() -> std::io::Result<String> {
    let listener = TcpListener::bind("127.0.0.1:0")?;
    Ok(format!("tcp://{}", listener.local_addr()?))
}
fn round_trip(
    uri: &str,
    options: TransportOptions,
) -> std::result::Result<(), Box<dyn std::error::Error>> {
    let runtime = Runtime::initialize()?;
    let mut server = Channel::new(&runtime, ChannelType::OneToOne)?;
    let mut client = Channel::new(&runtime, ChannelType::OneToOne)?;
    {
        let _server_transport = server.add_transport(uri, options)?;
        let _client_transport = client.add_transport(uri, options)?;
        let sender = client
            .add_send_queue(SendQueue::Unbounded, Priority::Normal)
            .expect("send queue");
        let reply = server.add_send_queue(SendQueue::Unbounded, Priority::Normal)?;
        let mut input = server.receiver()?;
        let mut output = client.receiver()?;
        assert!(server.receiver().is_err());
        let mut message = Message::new(&runtime)?;
        message.append(b"header", Timestamp::Value(42))?;
        message.append(&vec![0x37; 2048], Timestamp::None)?;
        let failure = sender
            .post(message, Timeout::Poll)
            .expect_err("closed channel must reject posting");
        assert_eq!(failure.message.frame(0)?.data, b"header");
        server
            .open(Role::Server, ReceiveQueue::Unbounded)
            .expect("open server");
        client
            .open(Role::Client, ReceiveQueue::Unbounded)
            .expect("open client");
        sender.post(failure.message, Timeout::Poll)?;
        client.flush(wait())?;
        {
            let received = input.receive(wait())?;
            assert_eq!(received.frame_count()?, 2);
            assert_eq!(received.frame(0)?.timestamp, 42);
            assert_eq!(received.frame(1)?.data, vec![0x37; 2048]);
            reply.post(received.to_message()?, Timeout::Poll)?;
            received.dispose()?;
        }
        {
            let received = output.receive(wait())?;
            assert_eq!(received.frame(0)?.data, b"header");
            received.dispose()?;
        }
        assert!(
            input
                .receive(Timeout::Poll)
                .err()
                .expect("empty queue")
                .is_timeout()
        );
        let _ = client.statistics()?;
        assert_eq!(client.failure_status()?.SendFailure, 0);
    }
    client.close(wait())?;
    server.close(wait())?;
    Ok(())
}
#[test]
fn multipart_inproc_retry_and_reply_ownership()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    round_trip(&unique(), TransportOptions::in_process(Direction::Duplex))
}
#[test]
fn multipart_tcp_retry_and_reply_ownership() -> std::result::Result<(), Box<dyn std::error::Error>>
{
    round_trip(&tcp()?, TransportOptions::default())
}

#[test]
fn cloned_messages_have_independent_mutation() -> Result<()> {
    let runtime = Runtime::initialize()?;
    let mut original = Message::new(&runtime)?;
    original.append(b"first", Timestamp::None)?;
    let mut copy = original.try_clone()?;
    copy.append(b"second", Timestamp::None)?;
    assert_eq!(original.frame_count()?, 1);
    assert_eq!(copy.frame_count()?, 2);
    Ok(())
}
#[test]
fn mpsc_senders_can_be_shared_between_scoped_threads()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let runtime = Runtime::initialize()?;
    let server = Channel::new(&runtime, ChannelType::OneToOne)?;
    let client = Channel::new(&runtime, ChannelType::OneToOne)?;
    let uri = unique();
    let _a = server
        .add_transport(&uri, TransportOptions::in_process(Direction::Receive))
        .expect("server transport");
    let _b = client
        .add_transport(&uri, TransportOptions::in_process(Direction::Send))
        .expect("client transport");
    let sender = client
        .add_send_queue(SendQueue::Unbounded, Priority::Normal)
        .expect("send queue");
    let mut receiver = server.receiver()?;
    server
        .open(Role::Server, ReceiveQueue::Unbounded)
        .expect("open server");
    client
        .open(Role::Client, ReceiveQueue::None)
        .expect("open client");
    std::thread::scope(
        |scope| -> std::result::Result<(), Box<dyn std::error::Error>> {
            let mut workers = Vec::new();
            for index in 0_u8..4 {
                let runtime = &runtime;
                workers.push(scope.spawn(move || -> std::result::Result<(), PostError> {
                    for _ in 0..32 {
                        let mut message = Message::new(runtime).expect("message allocation");
                        message.append(&[index], Timestamp::None).expect("append");
                        sender.post(message, Timeout::Poll)?;
                    }
                    Ok(())
                }));
            }
            let mut counts = [0; 4];
            for _ in 0..128 {
                let message = receiver.receive(wait())?;
                counts[usize::from(message.frame(0)?.data[0])] += 1;
            }
            for worker in workers {
                worker.join().expect("worker panic")?;
            }
            assert_eq!(counts, [32; 4]);
            Ok(())
        },
    )?;
    Ok(())
}
#[test]
fn raw_tcp_buffers_release_unused_buffers_and_round_trip()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let runtime = Runtime::initialize()?;
    let server = Channel::new(&runtime, ChannelType::RawOneToOne)?;
    let client = Channel::new(&runtime, ChannelType::RawOneToOne)?;
    let uri = tcp()?;
    let options = TransportOptions {
        buffer_size: 4096,
        send_buffers: 2,
        receive_buffers: 2,
        ..TransportOptions::default()
    };
    let mut a = server.add_transport(&uri, options)?;
    let mut b = client.add_transport(&uri, options)?;
    assert!(b.get_buffer(Timeout::Poll).is_err());
    assert!(a.receive_buffer(Timeout::Poll).is_err());
    server.open(Role::Server, ReceiveQueue::None)?;
    client.open(Role::Client, ReceiveQueue::None)?;
    for _ in 0..8 {
        drop(b.get_buffer(wait())?);
    }
    let mut buffer = b.get_buffer(wait())?;
    buffer.data_mut()[..4].copy_from_slice(b"ping");
    buffer.send(4, false)?;
    let received = a.receive_buffer(wait())?;
    assert_eq!(received.into_vec()?, b"ping");
    let mut buffer = a.get_buffer(wait())?;
    buffer.data_mut()[..4].copy_from_slice(b"pong");
    buffer.send(4, true)?;
    assert_eq!(b.receive_buffer(wait())?.into_vec()?, b"pong");
    Ok(())
}

#[test]
fn mixed_protocol_many_to_many_excludes_ingress_and_broadcasts_local_messages()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let runtime = Runtime::initialize()?;
    let switch = Channel::new(&runtime, ChannelType::ManyToMany)?;
    let peers = [
        Channel::new(&runtime, ChannelType::OneToOne)?,
        Channel::new(&runtime, ChannelType::OneToOne)?,
        Channel::new(&runtime, ChannelType::OneToOne)?,
    ];
    let uris = [
        tcp()?,
        format!("npipe://rust-switch-{}", unique().replace("inproc://", "")),
        tcp()?,
    ];
    let options = TransportOptions {
        buffer_size: 4096,
        send_buffers: 4,
        receive_buffers: 4,
        ..TransportOptions::default()
    };
    let mut transports = Vec::new();
    let mut senders = Vec::new();
    let mut receivers = Vec::new();
    for (peer, uri) in peers.iter().zip(&uris) {
        transports.push(switch.add_transport(uri, options)?);
        transports.push(peer.add_transport(uri, options)?);
        senders.push(peer.add_send_queue(SendQueue::Unbounded, Priority::Normal)?);
        receivers.push(peer.receiver()?);
    }
    let broadcast = switch.add_send_queue(SendQueue::Unbounded, Priority::Normal)?;
    switch.open(Role::Server, ReceiveQueue::None)?;
    for peer in &peers {
        peer.open(Role::Client, ReceiveQueue::Unbounded)?;
    }
    for source in 0..2 {
        let payload = [source as u8];
        let mut message = Message::new(&runtime)?;
        message.append(&payload, Timestamp::None)?;
        senders[source].post(message, Timeout::Poll)?;
        for (destination, receiver) in receivers.iter_mut().enumerate() {
            if source == destination {
                continue;
            }
            let message = receiver.receive(wait())?;
            assert_eq!(message.frame(0)?.data, payload);
        }
        assert!(
            receivers[source]
                .receive(Timeout::Poll)
                .err()
                .expect("no reflection to ingress")
                .is_timeout()
        );
    }
    let mut message = Message::new(&runtime)?;
    message.append(b"broadcast", Timestamp::None)?;
    broadcast.post(message, Timeout::Poll)?;
    for receiver in &mut receivers {
        assert_eq!(receiver.receive(wait())?.frame(0)?.data, b"broadcast");
    }
    Ok(())
}

#[test]
fn raw_one_to_many_forwards_identical_buffers_across_protocols()
-> std::result::Result<(), Box<dyn std::error::Error>> {
    let runtime = Runtime::initialize()?;
    let switch = Channel::new(&runtime, ChannelType::RawOneToMany)?;
    let source = Channel::new(&runtime, ChannelType::RawOneToOne)?;
    let outputs = [
        Channel::new(&runtime, ChannelType::RawOneToOne)?,
        Channel::new(&runtime, ChannelType::RawOneToOne)?,
    ];
    let input_uri = tcp()?;
    let output_uris = [
        tcp()?,
        format!("npipe://rust-raw-{}", unique().replace("inproc://", "")),
    ];
    let send = TransportOptions {
        buffer_size: 4096,
        send_buffers: 4,
        receive_buffers: 0,
        direction: Direction::Send,
        role: None,
    };
    let receive = TransportOptions {
        buffer_size: 4096,
        send_buffers: 0,
        receive_buffers: 4,
        direction: Direction::Receive,
        role: None,
    };
    let mut input = source.add_transport(&input_uri, send)?;
    let mut switch_ports = vec![switch.add_transport(&input_uri, receive)?];
    let mut readers = Vec::new();
    for (output, uri) in outputs.iter().zip(&output_uris) {
        switch_ports.push(switch.add_transport(uri, send)?);
        readers.push(output.add_transport(uri, receive)?);
    }
    switch.open(Role::Server, ReceiveQueue::None)?;
    source.open(Role::Client, ReceiveQueue::None)?;
    for output in &outputs {
        output.open(Role::Client, ReceiveQueue::None)?;
    }
    assert!(input.receive_buffer(Timeout::Poll).is_err());
    assert!(readers[0].get_buffer(Timeout::Poll).is_err());
    let payload = vec![0x93; 1024];
    let mut buffer = input.get_buffer(wait())?;
    buffer.data_mut()[..payload.len()].copy_from_slice(&payload);
    buffer.send(payload.len(), false)?;
    for reader in &mut readers {
        assert_eq!(reader.receive_buffer(wait())?.into_vec()?, payload);
    }
    Ok(())
}
