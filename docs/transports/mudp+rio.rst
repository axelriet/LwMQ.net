***********************
LwMQ MUDP+RIO Transport
***********************

MUDP+RIO is UDP multicast with Windows Registered I/O (RIO). A sender of
this kind can send to :doc:`mudp` receivers, and conversely. This group
traffic is not compatible with the unicast UDP adapters.

URI and Requirements
====================

Use ``mudp+rio://group:port``. Group syntax, interface selection, and
send-only or receive-only roles follow :doc:`mudp`. For example:

.. code:: text

   mudp+rio://239.255.42.99:5555
   mudp+rio://[ff02::42%7]:5555

The Winsock provider must support Registered I/O. There is no fallback to
the MUDP adapter; select ``mudp://`` if RIO is unavailable. The multicast
network and firewall requirements are the same as MUDP.

Buffers and Controls
====================

Use ``LmqQueryTransportBufferLimits()`` to get the limits for the
descriptor before creating the transport. The selected size and counts must
also fit the memory and provider resources available at runtime. Each
encoded message must fit in a transport buffer, including its metadata.
See :doc:`index` for buffer configuration.

The controls and the statistics layout are the same as for :doc:`mudp`.
They include interface selection, TTL or hop limit, multicast loopback,
heartbeat interval, peer timeout, service thread, group address, and
statistics. Set options before you open the channel. For receivers on the
same host, keep multicast loopback on for the receiving socket.

Delivery
========

Sender waiting, receiver waiting, per-sender ordering, duplicate handling,
the limit of 256 senders per receiver, and loss behavior follow
:doc:`mudp`. A sender does not wait for listeners; traffic sent before a
receiver joins is not replayed. Holding received raw buffers reduces receive
capacity.

Performance Tips
================

* Compare ``mudp://`` and ``mudp+rio://`` with the same multicast group,
  interface, payloads, receiver set, send rate, and memory budget.
* Experiment with registered receive-buffer counts and application pacing.
  Keep payloads within the path MTU where practical and check loss/drop counters.
* Set multicast TTL and local loopback for the intended scope. Coordinate
  membership and switch configuration with the network operator. Include
  receiver lag and competing traffic in the assessment.

See :doc:`performance` for assessment methods and shared tuning guidance.
