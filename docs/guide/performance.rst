#######################################
Performance: Data Paths and Measurement
#######################################

LwMQ is native code with short data paths. Throughput and latency depend on
the payload size, transport, topology, CPU, memory, network, and receiver
behavior. This guide shows how each path moves data, how to select a path,
and how to measure the result on the target hardware. See
:doc:`../transports/performance` for buffer, adapter, and fabric settings.

.. contents:: On this page
   :local:
   :depth: 1

Data Paths
==========

.. mermaid::

   flowchart LR
       subgraph D["IPC Direct"]
           S1["Sender thread"] -->|"one copy"| L["Shared-memory lane"]
           L -->|"read in place"| R1["Receiver callback"]
       end
       subgraph B["Buffered transports"]
           SQ["Send queue"] --> TB["Transport buffer<br/>messages share a buffer"]
           TB --> RQ["Receive queue"]
           RQ --> C["Consumer owns the message"]
       end
       subgraph M["RDMA"]
           PA["Peer A registered buffers"] -->|"adapter transfer"| PB["Peer B registered buffers"]
       end

* **IPC Direct** copies a single-frame message once into the lane of the
  sender thread. The receiver reads it in place, in a callback. Use it between
  two trusted processes in one Windows session. See :doc:`../transports/ipc-direct`.
* **Buffered transports** encode each message into a transport buffer. Several
  small messages can share a buffer. The receiver gets whole messages in a
  receive queue. Queue policies, priorities, and barriers apply.
* **RDMA** moves data between registered buffers with the network adapters.
  See :doc:`../transports/rdma`.
* **Registered I/O** variants of TCP, TLS, and UDP use pre-registered buffers
  on Winsock. See :doc:`../transports/tcp+rio`.
* **Multicast** replicates one feed in the network. See :doc:`pub-sub`.

Select a Path
=============

.. mermaid::

   flowchart TD
       Start["Where is the peer?"] --> Q1{"Same process?"}
       Q1 -->|"Yes"| INP["inproc://"]
       Q1 -->|"No"| Q2{"Same machine?"}
       Q2 -->|"Yes"| Q3{"Need queue policies,<br/>priorities, or forwarding?"}
       Q3 -->|"Yes"| IPC["ipc://"]
       Q3 -->|"No"| DIR["ipc+direct://"]
       Q2 -->|"No"| Q4{"Hyper-V guest?"}
       Q4 -->|"Yes"| HV["hvsocket://"]
       Q4 -->|"No"| Q5{"One feed to many receivers?"}
       Q5 -->|"Yes"| MC["mudp:// or pgm://"]
       Q5 -->|"No"| Q6{"RDMA adapters available?"}
       Q6 -->|"Yes"| RD["rdma://"]
       Q6 -->|"No"| NET["tcp://, tcp+rio://, tls://, quic://"]

Model the Workload
==================

A realistic test has a sender that posts at its natural rate and a receiver
that does its normal work. Under bursts the receiver falls behind, and the
queues, buffers, and discard policies decide the outcome. Test these cases:

* Steady traffic at the expected rate.
* Bursts above the expected rate.
* Idle periods followed by traffic.
* A slow receiver.
* A peer restart.

Measure in Release
==================

1. Build the application and the tools in Release.
2. Record the machine, OS version, adapter, driver, and transport descriptor.
3. Run the SDK tool for the transport with the application's payload sizes.
4. Change one setting. Run again.
5. Compare throughput, latency distribution, CPU use, memory, errors, and loss.

.. mermaid::

   flowchart LR
       A["Record configuration"] --> B["Measure in Release"]
       B --> C["Change one setting"]
       C --> D["Compare rate, latency tail,<br/>CPU, memory, loss"]
       D --> B

The throughput tools ``server_thr`` and ``client_thr`` report the message rate
for a payload size. The latency tools ``server_lat`` and ``client_lat`` report
the round-trip time distribution and half the round trip as an estimate of
one-way latency. ``raw_lat`` measures raw-buffer round trips. ``inproc_thr``
and ``inproc_lat`` measure two threads in one process. See :doc:`tools`.

Compare Like with Like
======================

* A receiver that copies each payload into its own buffer matches a copy-out
  receive. A receiver that reads the payload in place matches an in-place read.
  Compare each LwMQ receive style with the same style in the other system.
* Use the same payload size, message count, and number of producers.
* Include the time of the application's own work in end-to-end results.
* Report the latency tail with the average.

Tuning Levers
=============

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Lever
     - Action
   * - Transport buffers
     - Query ``LmqQueryTransportBufferLimits()``. Compare buffer counts. More
       buffers absorb bursts and use more memory.
   * - Send queues
     - Give each traffic class its own queue, capacity, and priority.
   * - Batching
     - Compare small messages with application-level batches where latency
       permits.
   * - Thread placement
     - Set the service-thread ideal processor and group affinity with
       ``LmqChannelControl()``.
   * - Receivers
     - Return raw buffers promptly. Size receive queues for the burst length.
   * - Network
     - Tune RSS, interrupt moderation, MTU, DCTCP and ECN, and DCB. See
       :doc:`../transports/performance`.
