#########################
LwMQ Concepts: Start Here
#########################

LwMQ gives Windows applications APIs for messaging, in-memory caching, and
persistent key-value storage. This page follows a measurement from a sender
to a receiver, then shows how to find peers, connect systems, and keep data.

.. contents:: On this page
   :local:
   :depth: 1

What LwMQ Is
============

Messaging moves commands, results, and data between parts of an application
or between applications. A cache keeps values available in memory for reuse.
A key-value store keeps values on disk for later runs. Applications choose
the components that match their needs. See :doc:`why-lwmq` and :doc:`platform`.

.. figure:: /diagrams/guide-concepts-01.svg
   :alt: Windows application uses LwMQ messaging, caching, and storage.
   :width: 498px
   :figclass: lwmq-diagram

Applications use C APIs or language bindings. The :doc:`sdk` includes the
headers and import libraries for native development. Install the
:doc:`runtime <installation>` on target machines. See :doc:`requirements`
for Windows and hardware prerequisites.

Messaging
=========

Messages and Frames
-------------------

A message is one unit of application data. It contains zero or more :term:`frames <Frame>`.
Each frame holds application-defined bytes and can have a timestamp. For
example, one frame can carry a sensor identifier and the next its reading.

.. figure:: /diagrams/guide-concepts-02.svg
   :alt: One measurement message contains a sensor identifier frame and a reading frame.
   :width: 291px
   :figclass: lwmq-diagram

The receiver gets a complete message. A complete encoded message, including
its headers, must fit in one transport buffer. Several small messages can
share a buffer. See :doc:`tutorial-buffers-and-frames` for the size rules and
examples.

Channels, Peers, and Ports
--------------------------

Your application creates and opens a :term:`channel`. A :term:`peer` is another
endpoint that exchanges data with it. A :term:`port` is a transport instance on a channel.
Each port has send and receive directions. A port that does both is duplex.
A listener waits for connections. A connector initiates them. Either role
can send or receive when the transport supports that direction.

.. figure:: /diagrams/guide-concepts-03.svg
   :alt: A send-only sensor channel connects to a receive-only collector channel.
   :width: 226px
   :figclass: lwmq-diagram

Channel Types and Topologies
----------------------------

Channel types describe local ports and how the channel uses them. A 1:1
channel allows one send-capable port and one receive-capable port. One duplex
port counts in both directions. A 1:n forwarder sends one input to several
outputs. An n:1 endpoint receives from several inputs. An n:m forwarder
connects multiple inputs and outputs. Round-robin channels distribute work.
Broadcast channels send the same data to several peers.

.. figure:: /diagrams/guide-concepts-04.svg
   :alt: One sensor feed passes through a forwarder to a recorder and a display.
   :width: 281px
   :figclass: lwmq-diagram

Fan-in brings data from several senders to one receiver. Cardinality counts
local transport instances. One multicast port can serve many remote
receivers. See :doc:`channel-types` for valid port layouts and peer selection.

Transports and Raw Buffers
--------------------------

A transport carries data within a process, between processes, across a
Hyper-V boundary, or over a network. A :term:`descriptor` names the transport
and its endpoint. In ``tcp://127.0.0.1:5555``, ``tcp`` selects TCP and the rest
identifies the address and port. See :doc:`../transports/index` to choose
a path by scope, permissions, and delivery behavior.

.. figure:: /diagrams/guide-concepts-05.svg
   :alt: A message channel encodes frames. A raw channel uses application bytes. Each path uses transport buffers.
   :width: 407px
   :figclass: lwmq-diagram

Transports that carry bytes use buffers. Their size limits the data in one
transfer. Their count bounds buffer memory and the number of pending
transfers. A raw channel lets the application define the buffer format and
work with transport-owned memory. Follow the transport's acquire, send,
and dispose rules. In-process message channels exchange messages within
one process. See :doc:`tutorial-buffers-and-frames`.

Queues and Backpressure
-----------------------

A send queue holds messages until the channel can send them. A receive queue
holds arrived messages until the application reads them. Set queue limits
and choose how to handle a full queue. Depending on the queue type, the
options include waiting and discarding. A tagged queue can replace a
pending update with a later update for the same object. Priorities let the
channel serve urgent work before background work.

.. figure:: /diagrams/guide-concepts-06.svg
   :alt: A sender posts to a send queue, the channel transfers data, and a receiver reads from a receive queue.
   :width: 186px
   :figclass: lwmq-diagram

Backpressure occurs when the next stage has less capacity than the current
stage needs. See :doc:`queues` for capacities, producer rules, and policies.

Topics and Subscriptions
------------------------

A topic identifies a class of messages, such as readings or alarms.
A subscription selects the topics that a receiver wants. A native LwMQ topic
is a 16-byte value. An application can also use an agreed frame as its own
topic field. With network multicast, each subscriber can filter the shared
feed locally.

.. figure:: /diagrams/guide-concepts-07.svg
   :alt: Two subscribers take readings or alarms from a shared feed.
   :width: 434px
   :figclass: lwmq-diagram

See :doc:`pub-sub` for multicast and :doc:`channel-types` for native topics
and multi-peer channels.

Barriers and Local Coordination
-------------------------------

A message barrier controls a point in a local send queue. A barrier can
signal the application, wait for an event or time limit, and let sending
continue. Use it to coordinate phases. To confirm work at a peer, use an
application reply and release the barrier when your application receives it.

.. figure:: /diagrams/guide-concepts-08.svg
   :alt: The sender reaches a barrier after phase one and resumes phase two when the application releases the wait.
   :width: 240px
   :figclass: lwmq-diagram

A wait pauses local message sending on that channel. Run
:doc:`barrier-tutorials` to release batches with a timer and mark transport
handoff with an event. See :doc:`barriers`
for ordering and timeout behavior.

Ownership and Shutdown
----------------------

An application creates and opens its channel, exchanges data, then closes
and destroys it. A successful post transfers the supplied message reference
to the channel. A failed post leaves it with the application. The application
disposes of a received message after use. If a frame borrows application
memory, keep the bytes valid and unchanged for the documented lifetime.

.. figure:: /diagrams/guide-concepts-09.svg
   :alt: Message ownership starts with the caller. On post success it transfers to the channel. On failure it stays with the caller.
   :width: 532px
   :figclass: lwmq-diagram

Check every API result. Some operations use ``S_FALSE`` for a distinct
result. Check the function contract before taking action on copied raw
data or releasing resources. See :doc:`messaging-lifecycle` and
:doc:`../api/index`.

Delivery and Recovery
---------------------

LwMQ delivers whole messages on a best-effort basis. A successful post
accepts the message for sending. Connection loss, process exit, and queue
policy can affect delivery. A transport can reconnect and carry new traffic
after a peer returns. Set deadlines and use an application reply when the
sender needs to know that the receiver processed a message.

.. figure:: /diagrams/guide-concepts-10.svg
   :alt: The sender sends request 17, the receiver processes it, and the receiver acknowledges request 17.
   :width: 513px
   :figclass: lwmq-diagram

If a reply times out, the result can be unknown. Make retries safe by
recognizing repeated request IDs or by designing operations that can run
more than once. MSMQ can keep accepted data in a queue while the receiver
is offline. See :doc:`reliability` and :doc:`../transports/msmq`.

Access and Security
-------------------

Choose access controls for the transport and authorize each operation in the
application. Local transports can use Windows permissions. Secure network
transports such as TLS require credentials and peer validation. Confirm the
identity that the application expects before exchanging sensitive data.

.. figure:: /diagrams/guide-concepts-11.svg
   :alt: The client validates the endpoint, then the service checks permission before processing a request.
   :width: 267px
   :figclass: lwmq-diagram

See :doc:`permissions`, :doc:`../transports/tls`, and
:doc:`tutorial-keys-and-authentication`.

Connecting Systems
==================

Finding Services: LmqLocator
----------------------------

LmqLocator keeps a directory of service instances. A service registers its
endpoint under an identifier, called a service GUID. The client queries a
locator for that GUID and opens a channel to an eligible instance. A
namespace scopes the lookup. For deployments with configured links, the
locator can also resolve directed routes.

.. figure:: /diagrams/guide-concepts-12.svg
   :alt: A service registers with its locator. A client looks up the endpoint and then connects to the service.
   :width: 637px
   :figclass: lwmq-diagram

Discovery tells the client where to connect. The client and service exchange
their payload on a data path. See :doc:`locator` and
:doc:`locator-switch-scenarios`.

Forwarding: LmqSwitch
---------------------

LmqSwitch forwards received buffers to eligible send-enabled ports. It can
connect ports that use different LwMQ transports. For example, a host can
receive over shared memory IPC and send over Hyper-V sockets to virtual
machines. The applications on both sides use the same payload format.

.. figure:: /diagrams/guide-concepts-13.svg
   :alt: A host application sends buffers over IPC to LmqSwitch, which forwards them over Hyper-V sockets to a VM worker.
   :width: 200px
   :figclass: lwmq-diagram

See :doc:`switch` for fan-out, shared buses, and directed forwarding.
See :doc:`switch-graphs` for safe layouts and :doc:`lmqswitch` for commands.

Bridging Protocols: LmqGateway
------------------------------

LmqGateway uses a signed adapter to map LwMQ messages to an external
protocol. Each gateway process serves one route with one adapter. The
adapter determines the directions and delivery outcomes available to that
route. The MQTT publisher sends selected frame bytes to a configured
broker topic over TCP. Use that publisher with an isolated test broker.

.. figure:: /diagrams/guide-concepts-14.svg
   :alt: An LwMQ application sends frames to a gateway. The MQTT adapter publishes the selected bytes to the broker.
   :width: 212px
   :figclass: lwmq-diagram

See :doc:`lmqgateway` for signing, configuration, and the MQTT tutorial.

Keeping and Preparing Data
==========================

Caching
-------

A cache stores values in memory under 128-bit keys. A hit returns a stored
value. A miss can call an application function to fetch or calculate the
value. Time-to-live (TTL) can expire an entry. Cache replacement can remove
entries to free capacity. Keep a way to recreate any value.

.. figure:: /diagrams/guide-concepts-15.svg
   :alt: The application looks up a key. A hit returns the value. A miss loads a value from the source and can refill the cache.
   :width: 460px
   :figclass: lwmq-diagram

A segmented cache divides capacity among segments using key bits. Choose
bits that spread keys across segments. Cache options include compression
and encryption. Read the security limits before using cache encryption.
See :doc:`caching`, :doc:`../api/segmented-cache`, and
:doc:`tutorial-cache-callbacks`.

Persistent Storage
------------------

A key-value store keeps byte values on disk under 128-bit keys. Open the
same file after restarting the application to read a stored value by key.
Threads in the owning process can share one open handle for a backing file.
See :doc:`storage` and :doc:`tutorial-compressed-storage`.

.. figure:: /diagrams/guide-concepts-16.svg
   :alt: The application writes a value by key and opens the same file after restarting to read it.
   :width: 255px
   :figclass: lwmq-diagram

Hashes, Keys, and Authentication
--------------------------------

A hash produces a compact value from bytes. A checksum can detect accidental
changes. A keyed authentication code can verify data from a sender that
holds the expected secret. Generate or derive 128-bit keys as the application
requires. Derived keys can collide, so plan for that risk.

.. figure:: /diagrams/guide-concepts-17.svg
   :alt: A sender computes a tag from data and a shared secret. A receiver verifies the tag with the same secret.
   :width: 231px
   :figclass: lwmq-diagram

Use the matching LwMQ format at both endpoints. See :doc:`../api/hashing`
and :doc:`tutorial-keys-and-authentication`.

Compression
-----------

Compression can reduce the size of data that repeats. It uses CPU time.
Compress and decompress bytes with matching settings. When you add compressed
data to a message, define the format and decompressed-size limit in your
application protocol. See :doc:`../api/compression` and
:doc:`tutorial-compressed-storage`.

.. figure:: /diagrams/guide-concepts-18.svg
   :alt: Original bytes are compressed, carried or stored, and decompressed back to the original bytes.
   :width: 199px
   :figclass: lwmq-diagram

File and Time Utilities
-----------------------

File utilities find files, calculate file hashes, and clean up files that
match configured rules. Consider the files, age, and directory scope when
you set a cleanup policy. Time functions calculate elapsed time between two
specified times. See :doc:`tutorial-files` and :doc:`../api/utilities/time`.

.. figure:: /diagrams/guide-concepts-19.svg
   :alt: File rules select files for an operation. Start and end times provide a duration.
   :width: 394px
   :figclass: lwmq-diagram

Operating an Application
========================

Diagnostics
-----------

Use statistics to check queue and transport behavior. Use status codes to
find the result of a particular operation. Use TraceLogging to investigate
events over time. See :doc:`telemetry`, :doc:`tracelogging`, and
:doc:`debugging`.

.. figure:: /diagrams/guide-concepts-20.svg
   :alt: An application reports operation results, traffic counts, and events over time.
   :width: 518px
   :figclass: lwmq-diagram

Performance and Capacity
------------------------

Latency measures how long a transfer takes. Throughput measures work per unit
of time, such as messages per second. Measure both in Release builds with
representative payloads and traffic. Include bursts and slow receivers.
Check how queue depth and discard counts change under load.

.. figure:: /diagrams/guide-concepts-21.svg
   :alt: Measure latency from post to receive and count deliveries over an interval for throughput.
   :width: 408px
   :figclass: lwmq-diagram

See :doc:`performance` for measurement guidance and :doc:`tools` for
diagnostic and test commands.

How the Parts Fit
-----------------

A collector can look up a running service, connect to it, and read its
measurements. It can keep recent results in a cache and save selected
records to a disk store. Add a switch when buffers must cross LwMQ
transport boundaries. Use a gateway when a supported adapter can carry
the data to an external protocol.

.. figure:: /diagrams/guide-concepts-22.svg
   :alt: A collector looks up a service, receives messages, caches recent values, and saves selected records.
   :width: 393px
   :figclass: lwmq-diagram

   The locator provides the address. The service channel carries the measurements.

See :doc:`distributed-systems` for combinations of these components.
Follow :doc:`getting-started` to build a first program. Use :doc:`samples`
and :doc:`coding-assistants` to find complete examples by task.

Glossary
========

.. glossary::
   :sorted:

   Barrier
      A local send-queue entry that can signal or pause sending.

   Buffer
      Transport memory for one transfer. It can hold one or more encoded
      messages or application-defined raw bytes.

   Cache
      Memory that keeps values for reuse.

   Channel
      The application-owned communication endpoint.

   Descriptor
      The text that selects a transport and identifies its endpoint.

   Fan-in
      Several senders reach one receiver.

   Fan-out
      One input reaches several destinations.

   Frame
      An application-defined block of bytes in a message.

   Gateway
      A process that maps LwMQ messages to an external protocol through an
      adapter.

   Key-value store
      Persistent storage that retrieves values by key.

   Locator
      A directory of service instances and their endpoints.

   Message
      One unit of application data, with zero or more frames.

   Peer
      An endpoint that exchanges data with a channel.

   Port
      A transport instance attached to a channel.

   Raw channel
      A channel that gives the application direct access to transport buffers.

   Receive queue
      A queue of arrived messages that the application can read.

   Send queue
      A queue of messages waiting for the channel to send.

   Switch
      A process that forwards buffers between eligible ports.

   Topic
      A label that classifies a message for subscription.

   Transport
      The path that carries data, such as TCP or shared memory.

   TTL
      Time-to-live. The time limit for retaining a value.

.. seealso::

   * :doc:`tutorial-secure-cache`
     for applying capacity, TTL, and encryption settings to a cache.
