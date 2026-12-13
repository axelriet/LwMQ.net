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

.. figure:: /diagrams/guide-performance-01.svg
   :alt: Data Paths. IPC Direct shares a memory lane. Buffered channels carry encoded messages through transport and receive queues. RDMA transfers data between registered buffers.
   :width: 313px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-performance-02.svg
   :alt: Select a Path. Choose a transport based on process or host scope, queue policy, Hyper-V or multicast use, and RDMA hardware.
   :width: 900px
   :figclass: lwmq-diagram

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

.. figure:: /diagrams/guide-performance-03.svg
   :alt: Measure in Release. Record the configuration, measure in Release, change one setting, and compare rate, tail latency, CPU, memory, and loss.
   :width: 989px
   :figclass: lwmq-diagram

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

.. seealso::

   * :doc:`tutorial-buffers-and-frames`
     for reading channel and transport counters while measuring load.
