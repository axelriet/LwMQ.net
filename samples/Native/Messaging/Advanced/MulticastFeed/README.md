# MulticastFeed

MulticastFeed publishes one MUDP multicast feed to three subscribers. The
publisher sends every message once to the group `mudp://239.255.42.99:5602`.
Each subscriber selects messages by topic.

## What the sample does

1. Three subscriber channels join the group and register topic subscriptions:
   - Terminal: exact topic `quotes/1`.
   - Analytics: topic class `quotes`.
   - Audit: no subscription, so it receives every message.
2. The publisher sends 10 messages on each of three topics: `quotes/1`,
   `quotes/2`, and `events/1`.
3. Each subscriber reads until the feed is quiet. It verifies that every
   delivered message matches its selection and counts the messages.

A topic is a 16-byte key. The first 8 bytes hold the class and the last 8
bytes hold the item. The subscriber channel matches the topic before it
allocates the message.

## Concepts

- `LmqSetMessageTopic` stamps a message with a topic.
- `LmqSubscribeTopic` selects messages on the receiving channel with
  `LMQ_TOPICMATCH_EXACT` or `LMQ_TOPICMATCH_CLASS`.
- `LmqGetMessageTopic` reads the topic of a received message.
- Multicast delivery is best effort. The application handles loss recovery.

See the [publish and subscribe guide](../../../../../docs/guide/pub-sub.rst).

## Prerequisites

- LwMQ SDK and WIL headers. See the [sample guide](../../../../../docs/guide/samples.rst).
- A multicast-capable network interface that is up.
- A firewall rule that permits incoming UDP on port 5602.
- No elevation.

## Build and run

Build `MulticastFeed` in `samples\LwMQ.Samples.sln`, then run
`MulticastFeed.exe`. The program takes no arguments and returns 0 when each
subscriber receives the expected count.

## Expected output

```
MulticastFeed 1.0 - LwMQ Multicast Pub/Sub Demo.

Publishing 10 messages on each of three topics.
Terminal (exact topic quotes/1)    received 10 of 10.
Analytics (class quotes)           received 20 of 20.
Audit (every message)              received 30 of 30.

Every subscriber received exactly the messages that match its selection.
```

If a count is lower, check the interface and the firewall rule for UDP port
5602.
