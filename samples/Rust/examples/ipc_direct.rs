// SPDX-License-Identifier: MIT
use lwmq::messaging::{
    Channel, ChannelType, Direction, IpcDirectSender, ReceiveQueue, Role, Runtime, Timeout,
};
use std::{error::Error, sync::Mutex, thread, time::Duration};

const MESSAGES_PER_PRODUCER: u32 = 128;
const WAIT: Timeout = Timeout::After(Duration::from_secs(15));

fn produce(mut sender: IpcDirectSender<'_>, producer: u32) -> lwmq::Result<()> {
    let mut payload = [0; 8];
    payload[..4].copy_from_slice(&producer.to_le_bytes());
    for sequence in 0..MESSAGES_PER_PRODUCER {
        payload[4..].copy_from_slice(&sequence.to_le_bytes());
        sender.write(&payload, 0, WAIT)?;
    }
    Ok(())
}

fn validate(next: &mut [u32], payload: &[u8]) -> Result<(), &'static str> {
    let payload: &[u8; 8] = payload
        .try_into()
        .map_err(|_| "Unexpected payload length.")?;
    let producer = u32::from_le_bytes(payload[..4].try_into().unwrap());
    let sequence = u32::from_le_bytes(payload[4..].try_into().unwrap());
    let expected = next
        .get_mut(producer as usize)
        .ok_or("Unexpected producer.")?;
    if *expected >= MESSAGES_PER_PRODUCER || sequence != *expected {
        return Err("Unexpected sequence.");
    }
    *expected += 1;
    Ok(())
}

fn main() -> Result<(), Box<dyn Error>> {
    println!("\nLwMQ Rust IPC Direct example\n");
    let args: Vec<_> = std::env::args().skip(1).collect();
    let [mode, endpoint] = args.as_slice() else {
        return Err("Usage: ipc_direct -send|-receive|-send-many|-receive-many endpoint".into());
    };
    let (send, producers) = match mode.as_str() {
        "-send" => (true, 1),
        "-send-many" => (true, 8),
        "-receive" => (false, 1),
        "-receive-many" => (false, 8),
        _ => return Err("Expected -send, -receive, -send-many, or -receive-many.".into()),
    };
    let runtime = Runtime::initialize()?;
    let channel = Channel::new(&runtime, ChannelType::IpcDirectOneToOne)?;
    // SAFETY: run in a trusted session with only the intended peers on this endpoint.
    unsafe {
        channel.add_ipc_direct_transport(
            format!("ipc+direct://{endpoint}"),
            8,
            Direction::Duplex,
        )?;
    }
    let mut senders = (0..if send { producers } else { 1 })
        .map(|_| channel.add_ipc_direct_sender())
        .collect::<lwmq::Result<Vec<_>>>()?;
    channel.open(
        if send { Role::Client } else { Role::Server },
        ReceiveQueue::Unbounded,
    )?;
    let mut receiver = channel.receiver()?;
    let total = producers * MESSAGES_PER_PRODUCER;

    if send {
        if producers == 1 {
            produce(senders.pop().unwrap(), 0)?;
        } else {
            let start = Mutex::new(());
            thread::scope(|scope| -> Result<(), Box<dyn Error>> {
                let start = &start;
                let gate = start.lock().map_err(|_| "IPC Direct start gate failed.")?;
                let threads: Vec<_> = (0..producers)
                    .zip(senders)
                    .map(|(producer, sender)| {
                        scope.spawn(move || {
                            drop(start.lock().map_err(|_| lwmq::Error::UNEXPECTED)?);
                            produce(sender, producer)
                        })
                    })
                    .collect();
                drop(gate);
                for producer in threads {
                    producer
                        .join()
                        .map_err(|_| "An IPC Direct producer panicked.")??;
                }
                Ok(())
            })?;
        }
        let acknowledged =
            receiver.read_ipc_direct(WAIT, |frame| frame.data == total.to_le_bytes())?;
        if !acknowledged {
            return Err("The peer did not acknowledge the expected message count.".into());
        }
        println!("Acknowledged {total} messages from {producers} producer thread(s).");
    } else {
        let mut next = vec![0; producers as usize];
        for _ in 0..total {
            if producers == 1 {
                receiver.read_ipc_direct(WAIT, |frame| validate(&mut next, frame.data))??;
            } else {
                let message = receiver.receive(WAIT)?;
                validate(&mut next, message.frame(0)?.data)?;
                message.dispose()?;
            }
        }
        senders[0].write(&total.to_le_bytes(), 0, WAIT)?;
        println!("Validated {total} messages from {producers} producer thread(s).");
    }
    Ok(())
}
