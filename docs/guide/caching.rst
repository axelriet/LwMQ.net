#####################
In-Memory LRU Caching
#####################

LwMQ supplies a regular cache and a segmented cache. Both store entries under
128-bit keys and use least-recently-used (LRU) replacement. Larger regular
caches can use approximate recent-use order. Applications must accept the
eviction of any entry when the cache needs capacity. Both caches support
optional TTL policies, read-through callbacks, compression, and encryption.
The regular cache can store byte buffers or reference-counted COM objects.

Why a Cache?
============

A cache stores the result of work that is slow or expensive, so that the
next request for the same result is fast. A cache is smaller than the data
it serves. When it is full, it removes the least recently used entry. The
program must be able to recreate any entry.

**Use it when**

- The same data is requested many times: parsed files, decoded images, query
  results.
- Recreating an entry costs more than keeping it in memory.
- Stale data is acceptable for a limited time. A time limit (TTL) removes old
  entries.

**Limits**

- A cache is not storage. Any entry can disappear. Use :doc:`storage` for
  data that must remain.
- Memory use is bounded by the capacity that you set.

Choosing a Cache
================

Start with a regular cache. Consider a segmented cache for concurrent
workloads. Segmentation divides the available capacity. An uneven key
distribution can make one segment evict entries when another segment has
free capacity. Select the segment count from measurements of the workload.
See :doc:`../api/segmented-cache` for configuration limits.

Keys
====

Supply an ``LMQ_KEY`` directly, generate one with ``LmqMakeRfc4122Key()``,
or derive one with ``LmqStringToKey()`` or ``LmqBytesToKey()``. Hash-derived
keys can collide. If two items have the same key, adding the second replaces
the first. The application must decide whether this collision risk is
acceptable.

For segmented caches, select key bits with a reasonably uniform distribution.
See :doc:`../api/segmented-cache` for key types and partition parameters.

Read-Through Callbacks
======================

.. figure:: /diagrams/guide-caching-read-through.svg
   :alt: Concurrent reads of one missing key. The first request starts a fill callback. Other requests for the same key wait for its result.
   :width: 528px
   :figclass: lwmq-diagram

With read-through enabled, a miss can call an application callback to fill
the entry. Concurrent requests for the same missing key are coordinated.
Operations on that key wait for the active fill. Operations on other keys
can proceed. A failed fill reports its callback error to the callers that
waited for it. A later operation can try a new fill when the error was not
cached. Keep callbacks short and follow their lifetime and error-handling
rules. Avoid waiting in a fill for work that itself needs the pending key.

Memory, Compression, and Encryption
===================================

Set entry capacity and data limits for the application's memory budget.
``MaxCacheDataSizeGB`` is a soft limit on cached data. Account for cache
metadata separately. Observe process memory use as well as
cache metrics when choosing these settings.

Compression options include LZ4, Deflate, and Intel QAT Deflate where the build,
hardware, and drivers support it. Compression can reduce memory use. It uses CPU time. Measure with representative values.

Use process and resource permissions to control access to the cache.
Encryption options and authentication behavior depend on entry size. Some
small entries use encryption without authentication. See :doc:`../api/caching`
for entropy requirements and failure behavior.

TTL measures elapsed time, including sleep and hibernation. Changes to the
system date or time leave the expiry interval unchanged. Expiration is
checked during cache operations. Expired entries can remain allocated until
further cache activity removes them.

Large retrievals can delay concurrent cache modifications. Include value
sizes and mixed reads and writes when measuring a shared cache. See
:doc:`../api/caching` for retrieval and callback concurrency contracts.

Cache Example
=============

The ``MiniCache`` sample creates a byte-buffer cache, adds an entry, retrieves
it, and removes it. It checks operation results and releases the cache on
exit. ``SegCache`` and ``ExpiringCache`` show segmented access and TTL use.
See :doc:`samples` for build and run instructions.

Sizing and Observation
======================

Measure in **Release** builds with representative keys, hit rates, value
sizes, concurrency, and segment counts. Repeatedly retrieving one key does
not represent every workload.

To collect cache metrics, set ``LMQ_CACHEFLAGS_MAINTAIN_METRICS``. Then
query ``LmqGetCacheMetrics()`` or ``LmqGetSegmentedCacheMetrics()``.
Metrics collection has a cost. Use it only when you need the information.

See :doc:`../api/caching` and :doc:`../api/segmented-cache` for the APIs.

.. seealso::

   * :doc:`tutorial-cache-callbacks`
     for working read-through and eviction callbacks.
   * :doc:`tutorial-secure-cache`
     for a cache with encryption, TTL, and capacity limits.
