##############################
Pub/Sub with Network Multicast
##############################

Use one multicast publication feed and filter topics in each subscriber.
This pattern fits market data, simulation state, telemetry, and other data
that many applications consume. Choose ``mudp://`` or ``mudp+rio://`` for
lossy UDP multicast, or ``pgm://`` for Windows Reliable Multicast with
packet repair within its configured window.

Build this application pattern from LwMQ message frames and multicast
transports. The application defines topic names, matching rules, and payloads.

Why Publish and Subscribe?
==========================

In publish and subscribe, a publisher sends information without knowing who
receives it. Subscribers choose what they need. The publisher stays simple,
and subscribers can join and leave at any time. This pattern fits data that
many programs consume: prices, telemetry, simulation state.

Multicast delivers one send to every subscriber in a group. A topic in each
message lets every subscriber skip the messages it does not need.

**Use it when**

- Many receivers need the same data, and the publisher must not do work for
  each receiver.
- Receivers differ in what they need.

**Choose the transport**

- :doc:`../transports/mudp`: no repair. A lost packet stays lost.
- :doc:`../transports/pgm`: repair within a window, on IPv4.
- A broadcast channel over TCP connections: reliable for each receiver, and
  the sender work grows with the number of receivers. See
  :doc:`channel-types`.

One Feed, Many Subscribers
==========================

.. figure:: /diagrams/guide-pub-sub-01.svg
   :alt: One Feed, Many Subscribers. A publisher sends one multicast feed. The network replicates the feed, and each subscriber filters for its own topics.
   :width: 992px
   :figclass: lwmq-diagram

The publisher posts a message once to its multicast transport. The network
replicates traffic along the multicast distribution tree. One multicast send
reaches every subscriber in the group. A subscriber joins the IP multicast
group and then applies its
topic filter to received messages.

The group size depends on network multicast support, traffic rate, and
receiver resources. The model can
serve groups with thousands of recipients where network and endpoint
capacity permit. Size the deployment for its traffic rate, multicast
support, bandwidth, receiver resources, and recovery requirements.

Use a **1:1 application channel** at a publisher or subscriber with one
multicast transport. The channel cardinality counts local transport handles.
One such handle can serve many network recipients. A **1:n channel** copies
buffers to its individual sending transports and suits smaller dispatch groups.
See :doc:`channel-types` and :doc:`switch`.

Message Convention
==================

A simple application convention is:

.. list-table::
   :header-rows: 1
   :widths: 15 40 45

   * - Frame
     - Content
     - Application rule
   * - 0
     - Topic bytes, for example ``quotes/ABC``
     - Agree on encoding, case, and exact/prefix matching.
   * - 1..n
     - Payload bytes
     - Agree on schema, version, and required fields.

The publisher and its subscribers agree to use frame zero as their topic
field. A topic frame can be UTF-8 or an
application-defined binary identifier. For several publishers, include
publisher identity and sequence information where the application needs
them. A topic can use its own sequence if gaps must be detected after
unwanted topics have been filtered out.

The native API carries a 16-byte topic outside the frames. Set it with
``LmqSetMessageTopic()``. A subscriber calls ``LmqSubscribeTopic()`` for an
exact topic or a topic class, and its channel skips the other messages
before it allocates them. See the topics section of :doc:`channel-types`.

Keep every complete encoded message, including its frame metadata, within
the selected transport buffer capacity. Query
``LmqQueryTransportBufferLimits()``. Size buffers for the UDP path MTU and
the Windows PGM record limit. See
:doc:`../transports/mudp` and :doc:`../transports/pgm`.

Last Pending Value per Topic
============================

For an absolute current-price feed, a publisher can use a tagged send queue
and a topic ID as the local tag. A new value replaces a matching update
that is still pending in that queue. Include topic and revision in the
message frames for subscribers. The queue tag stays local to the send queue. Keep trades, orders, and
other must-preserve events on a separate policy.

Late joiners obtain their initial snapshot through an application exchange.
Include freshness checks and recovery logic for the feed.
See :ref:`queue-tags` for capacity behavior, concurrency, and a runnable
``TaggedTopics`` example. The ``MulticastFeed`` sample publishes one MUDP
feed to three subscribers that select by exact topic, topic class, and every
message.

Python Publisher
================

The following MUDP example uses the Python projection from :doc:`python`.
Install the matching native runtime and configure its DLL location as
described there. The group and port are illustrative; choose an address,
interface, and scope suitable for the deployment.

.. code-block:: python

   from lwmq.messaging import (
       Channel, Direction, Message, Role, Runtime, TransportOptions,
   )

   with Runtime() as runtime, Channel(runtime) as publisher:
       publisher.add_transport(
           "mudp://239.255.42.99:5555",
           TransportOptions(
               buffer_size=1400,
               send_buffers=8,
               receive_buffers=0,
               direction=Direction.SEND,
           ),
       )
       sender = publisher.add_sender()
       publisher.open(Role.CLIENT, receive=False)

       with Message(runtime) as message:
           message.append(b"quotes/ABC")
           message.append(b'{"sequence": 1, "value": 123}')
           sender.post(message)

       publisher.flush(5)

The sender continues at its own pace and does not depend on subscriber
progress. Start receivers before the
publisher when they must receive this publication. Include receiver replies
when the application must confirm receipt. Run a continuing publication loop
in an actual feed; this small example sends one message.

Python Subscriber and Client Filtering
======================================

.. code-block:: python

   from lwmq.messaging import (
       Channel, Direction, Role, Runtime, TransportOptions,
   )

   wanted_topic = b"quotes/ABC"

   with Runtime() as runtime, Channel(runtime) as subscriber:
       subscriber.add_transport(
           "mudp://239.255.42.99:5555",
           TransportOptions(
               buffer_size=1400,
               send_buffers=0,
               receive_buffers=8,
               direction=Direction.RECEIVE,
           ),
       )
       subscriber.open(Role.SERVER)

       message = subscriber.receive(5)
       if len(message.frames) >= 2:
           if message.frames[0].data == wanted_topic:
               print(message.frames[1].data)

Run the subscriber first. To keep receiving, repeat receive/filter in the
application's service loop and handle timeout and shutdown errors. The
wrapper returns Python-owned frame bytes and disposes the native received
message. The raw C API requires explicit received-message disposal.

This example uses the default receive-queue policy. In a long-running
application, choose queue capacity and overflow behavior deliberately.
A discard policy can discard complete messages even when the network
transport uses PGM repair. Receiver processing, queue limits, and recovery
are part of end-to-end delivery design. The Python wrapper copies frames;
its call overhead is part of the application workload.

MUDP, MUDP+RIO, or PGM
======================

.. list-table::
   :header-rows: 1
   :widths: 20 40 40

   * - Transport
     - Delivery behavior
     - Setup
   * - MUDP
     - UDP multicast; lost data is not retransmitted.
     - Multicast-capable interface/network and firewall access.
   * - MUDP+RIO
     - The same multicast behavior, using Winsock Registered I/O.
     - MUDP requirements plus a RIO-capable Winsock provider.
   * - PGM
     - Reliable multicast protocol with repair bounded by the sender's window.
     - Windows MSMQ Multicasting Support and sender access rights; senders
       can require elevation.

MUDP and MUDP+RIO can share a group. PGM is a different protocol. Use the same
scheme on both endpoints. Create send-only or receive-only transports
explicitly. The multicast role alone does not set the direction. For replies,
use a separate application path.

Select the interface, group scope, TTL/hop limit, and firewall rules before
deployment. Verify that a routed network or a cloud virtual network carries IP
multicast before you depend on it. Verify the path and its multicast
configuration.

See :doc:`../transports/mudp`, :doc:`../transports/mudp+rio`,
:doc:`../transports/pgm`, and :doc:`permissions` for controls, buffer limits,
privileges, and feature installation.

Timing and Skew
===============

A multicast publisher sends once for all subscribers.
The send order stays the same when the receiver count increases. The network
distributes the publication through
its multicast tree and makes the copies.

Path length, switches, congestion, adapter queues, interrupt moderation,
Windows scheduling, application queues, and receiver work can still produce
different arrival and processing times. PGM repair can delay a receiver
further. If execution must align to an application time, distribute that
time explicitly and supply the required clock synchronization separately.

Measure publisher-to-receiver latency and inter-receiver skew with the
intended recipient count and traffic. Use clocks with a known relationship;
one-way latency needs timestamps from synchronized machines.
Include bursts, slow receivers, loss, and receiver restarts in the assessment.
See :doc:`samples` for the SDK tests and workload tools.

Recovery and Access Policy
==========================

Late joiners receive the live feed after joining. Provide sequence checks,
snapshots, replay, or acknowledgments when the application requires history
or processing confirmation. Separate replaceable
state updates from events that must all be processed.

Client topic filtering selects what a subscriber processes. A participant
with access to the multicast group
can receive traffic for other topics. Use separate groups, network policy,
and application authentication/encryption for restricted data.

See :doc:`scenarios` for distribution architectures and
`Microsoft's multicast programming guide`_ for Windows group management.

.. _Microsoft's multicast programming guide: https://learn.microsoft.com/en-us/windows/win32/winsock/multicast-programming

.. seealso::

   * :c:func:`LmqSubscribeTopics`
     for matching a list of native topics by exact value or class.
   * :doc:`reliability`
     for planning loss detection, recovery, and application acknowledgment.
