# PeerRecovery

PeerRecovery shows how a channel behaves when its peer leaves and returns. One
process runs a sender and a receiver over `tcp://127.0.0.1:5601`.

## What the sample does

1. Phase 1: the sender posts 20 messages. The receiver reads them in order.
2. Phase 2: the receiver channel closes and is destroyed. The sender channel
   stays open and posts 20 more messages. Every post succeeds.
3. Phase 3: a new receiver opens on the same endpoint. The sender posts probe
   messages until the flow resumes. The sample reports the time to resume and
   counts the messages from phase 2 that arrive.
4. Phase 4: the sender posts 20 messages. The receiver reads them in order.

The sample then reads the channel failure status and confirms that the sender
reports no failure.

## Concepts

- A channel stays open when its peer leaves. The channel waits and reconnects
  to the same endpoint.
- Delivery is atomic per message and best effort. Messages in flight when a
  connection closes can be lost. Use sequence numbers and acknowledgments for
  messages that must arrive.
- `LmqReceiveMessage` returns a timeout while no peer is connected.

See the [reliability guide](../../../../../docs/guide/reliability.rst).

## Prerequisites

- LwMQ SDK and WIL headers. See the [sample guide](../../../../../docs/guide/samples.rst).
- Free TCP port 5601 on the loopback interface.
- No elevation.

## Build and run

Build `PeerRecovery` in `samples\LwMQ.Samples.sln`, then run
`PeerRecovery.exe`. The program takes no arguments and returns 0 when all
phases pass.

## Expected output

```
PeerRecovery 1.0 - LwMQ Peer Loss and Recovery Demo.

Phase 1: 20 of 20 messages received in order. Both peers connected.
Phase 2: receiver closed. Sender channel stays open.
Phase 2: 20 posts succeeded while no peer was connected.
Phase 3: new receiver opened on the same endpoint.
Phase 3: flow resumed 32 ms after the receiver opened.
Phase 4: 20 of 20 messages received in order after recovery.

20 of 20 messages posted while the peer was away arrived after it returned.
```

The resume time and the count of phase 2 messages that arrive vary between
runs.
