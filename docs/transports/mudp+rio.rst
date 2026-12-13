***********************
LwMQ MUDP+RIO Transport
***********************

MUDP+RIO is UDP multicast with Windows Registered I/O (RIO). A sender of
this kind can send to :doc:`mudp` receivers, and conversely. This group
traffic is not compatible with the unicast UDP adapters.

.. list-table::
   :widths: 22 78

   * - Implementation
     - Internal: built into ``api-lwmq-messaging-1-0.dll``

Why MUDP+RIO?
=============

MUDP+RIO sends and receives the same multicast traffic as :doc:`mudp`,
through Registered I/O. A MUDP sender can send to MUDP+RIO receivers, and
conversely. :doc:`tcp+rio` describes the I/O model.

**Use it when**

- A multicast feed has a high packet rate, or a receiver host receives many
  feeds, and the cost of each receive operation limits the application.
- The Winsock provider supports RIO.

**Strengths**

- Multicast semantics of :doc:`mudp`, with a lower cost for each operation.
- Senders and receivers select their adapters independently.

**Limits**

- The Winsock provider must support RIO. There is no fallback to
  ``mudp://``.
- The loss, late-join, and security limits of :doc:`mudp` apply.
- The traffic cannot be received by the unicast UDP adapters.
- Holding received raw buffers reduces the receive capacity.

**Compare**

- :doc:`mudp`: no provider requirement.
- :doc:`pgm`: repair of lost packets.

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

.. seealso::

   * :doc:`../guide/pub-sub`
     for configuring topics and subscription filters on a multicast feed.
