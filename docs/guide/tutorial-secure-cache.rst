###############################################
Encrypted, Compressed and Bounded Cache Entries
###############################################

This tutorial builds a small C program around the LwMQ data cache. The
program creates a cache that encrypts and compresses its entries, adds and
retrieves an entry with per-entry additional entropy, observes the two
storage tiers of an encrypted cache, bounds the cached data with a quota,
adds an extent while the cache is in use, and lets entries expire with a
relative or a sliding time-to-live (TTL). The ``Caching/SecureCache`` and
``Caching/ExpiringCache`` samples of the samples repository are the complete
programs that the snippets are adapted from.

.. tip::

   Run :ref:`the sample instructions <run-secure-cache-samples>` before working through the code.

   Start with ``ExpiringCache`` to observe a cache miss after expiry. Then run
   ``SecureCache``. It verifies its allocation limits and shows how repeated
   reads extend a sliding TTL. The reported times vary with the system.

:doc:`caching` introduces the regular and the segmented cache, the key
choices, read-through callbacks, and metrics. :doc:`../api/caching` is the
reference for the functions, structures, flags, and return codes used here.
This page links to them.

.. contents:: On this page
   :local:
   :depth: 1

Before You Start
================

Install the SDK and add its include and library directories to the project,
as described in :doc:`getting-started`. The program includes
``api-lwmq-cache.h``. The header declares the cache API and includes
``api-lwmq-hash.h`` for the key and entropy functions. The two headers
reference their import libraries, ``api-lwmq-cache-1-0.lib`` and
``api-lwmq-hash-1-0.lib``, with ``#pragma comment(lib)`` directives. At run
time, the program loads ``api-lwmq-cache-1-0.dll`` and its dependencies
``api-lwmq-hash-1-0.dll``, ``api-lwmq-heap-1-0.dll``, and
``api-lwmq-storage-1-0.dll``.

The snippets are plain C. They check every ``HRESULT`` and jump to a
``Cleanup`` label that destroys the cache; the complete program at the end
of the page shows the label. The samples use the Windows Implementation
Libraries (WIL) for the same checks. See :doc:`samples` for their build
instructions.

Every entry has a 128-bit ``LMQ_KEY``. The snippets generate keys with
``LmqMakeRfc4122Key()``. :doc:`caching` describes the other key choices and
their collision risk.

Create the Cache
================

``LmqCreateCache()`` takes a pointer to an ``LMQ_CACHEPARAMETERS`` structure.
Set ``ParametersSize`` to ``sizeof(LMQ_CACHEPARAMETERS)``; another value
returns ``E_INVALIDARG``. The cache of this tutorial is a data cache, which
stores copies of byte buffers, with encryption, LZ4 compression, and metrics:

.. code:: cpp

    #include <api-lwmq-cache.h>

    LMQ_CACHEPARAMETERS Parameters = { 0 };
    LMQ_CACHE Cache = NULL;
    HRESULT hr;

    Parameters.ParametersSize = sizeof(Parameters);
    Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
    Parameters.CacheFlags = LMQ_CACHEFLAGS_ENCRYPTED |
                            LMQ_CACHEFLAGS_COMPRESSION_LZ4 |
                            LMQ_CACHEFLAGS_MAINTAIN_METRICS;
    Parameters.MaxCacheEntries = 16;
    Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;
    Parameters.MaxCacheDataSizeGB = 0.0f; // No quota yet.

    hr = LmqCreateCache(&Parameters, &Cache);

    if (FAILED(hr))
    {
        goto Cleanup; // Cache is NULL.
    }

The fields have these roles:

* ``LMQ_CACHEFLAGS_ENCRYPTED`` encrypts each entry. The section on the two
  storage tiers, below, describes what the encryption guarantees for an
  entry of a given size.
* ``LMQ_CACHEFLAGS_COMPRESSION_LZ4`` selects LZ4 compression, and
  ``LMQ_CACHEFLAGS_COMPRESSION_DEFLATE`` selects DEFLATE. The compression
  values are one field of the flags: combine at most one of them with the
  other flags. ``LMQ_CACHEFLAGS_COMPRESSION_QAT_DEFLATE``
  returns ``E_UNSUPPORTEDCOMPRESSION`` when the build has no Intel
  QuickAssist Technology (QAT) support, or when the computer has no QAT
  hardware or ``qatzip.dll``.
* ``LMQ_CACHEFLAGS_MAINTAIN_METRICS`` keeps the entry, hit, and miss counters
  that later sections and the samples read. Metrics collection adds work to
  each cache operation; enable it while the information is necessary.
* ``MaxCacheEntries`` is the number of entries of the initial extent, at
  least 1. Allow memory for entry metadata in addition to cached values.
* ``LMQ_CACHE_USER_BUFFER`` means that the caller owns the buffers it passes
  to the cache and that the cache copies the data. The other dispositions
  are for buffers from ``LmqAdvCacheMemAlloc()``; see :doc:`../api/caching`.
* ``MaxCacheDataSizeGB`` is zero: the cached data has no size limit. A later
  section sets one.

On failure, ``Cache`` is null. The same parameters and flags apply to a
segmented cache; see :doc:`../api/segmented-cache`.

Two values of ``LMQ_CACHEMETRICS`` decide how the cache stores an entry.
Query them once after creation, with ``MetricsSize`` set:

.. code:: cpp

    LMQ_CACHEMETRICS Metrics = { 0 };

    Metrics.MetricsSize = sizeof(Metrics);

    hr = LmqGetCacheMetrics(Cache, &Metrics);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    printf("Entries up to %zu bytes are stored inline.\n",
           Metrics.InternalBufferCapacityBytes);
    printf("The cache tries to compress entries of %zu bytes or more.\n",
           Metrics.MinimumSizeForCompression);

``InternalBufferCapacityBytes`` is the largest entry that the cache stores
in the cache entry itself, without a memory allocation.
``MinimumSizeForCompression`` is the smallest entry that the cache tries to
compress. Both are properties of the runtime: read them from the metrics. The
two values do not require
``LMQ_CACHEFLAGS_MAINTAIN_METRICS``.

Add and Retrieve an Entry with Additional Entropy
=================================================

.. figure:: /diagrams/guide-tutorial-secure-cache-matching-entropy.svg
   :alt: Use matching entropy for a cache entry. Add the record with its key and additional entropy. For retrieval, pass the same key and entropy to the cache.
   :width: 273px
   :figclass: lwmq-diagram

An encrypted data cache accepts 16 bytes of additional entropy for each
entry, as an ``LMQ_ENTROPY``. The cache mixes the entropy into the key that
encrypts the entry, and does not keep it: the application supplies the same
value to retrieve the entry. All other key material is in the memory of the
process. The entropy is the part of the key that code with access to the
process memory cannot read from the cache, so keep it where the application
keeps its secrets, for example with the session or the tenant that owns the
entry. Pass ``LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY`` for an entry without
additional entropy.

``LmqMakeEntropy()`` fills an ``LMQ_ENTROPY`` with random bytes from the
system cryptographic random number generator; see :doc:`../api/hashing`. It
returns ``E_FAIL`` if the generator fails. Any 16 bytes that the application
controls are also valid entropy.

The program adds a record that is larger than the inline capacity, then
retrieves it with the same entropy:

.. code:: cpp

    LMQ_KEY Key;
    LMQ_ENTROPY Entropy;
    SIZE_T DataSize;

    hr = LmqMakeRfc4122Key(&Key);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqMakeEntropy(&Entropy);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    //
    // Record holds RecordSize bytes of application data, more than the
    // inline capacity. The SecureCache sample uses a 131,072-byte text.
    //

    hr = LmqAddCacheEntry(Cache,
                          &Key,
                          Record,
                          RecordSize,
                          &Entropy,
                          LMQ_CACHEENTRY_FLAGS_NONE,
                          0.0f); // No TTL.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    DataSize = RecordSize; // The size of Buffer.

    hr = LmqRetrieveCacheEntry(Cache,
                               &Key,
                               Buffer,
                               &DataSize,
                               &Entropy,
                               NULL); // No cache-miss context.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    //
    // DataSize is the number of bytes written: RecordSize.
    //

``LmqAddCacheEntry()`` copies the data into the cache. The new entry
replaces an entry with the same key, and when the cache is full, the cache
evicts the least recently used entry to make room.
``LmqRetrieveCacheEntry()`` takes the size of the buffer in ``DataSize`` and
returns the number of bytes written in it. A buffer that is too small
returns ``E_NOT_SUFFICIENT_BUFFER`` with the necessary size in ``DataSize``,
writes nothing, and keeps the entry in the cache. ``LmqLookupCacheEntry()``
returns the necessary size without a copy. The last parameter is the context
of a read-through callback; see :doc:`caching`.

A retrieval with another entropy uses another key. For this record, which is
stored outside of the cache entry, the authentication fails: the function
returns ``HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH)`` and no data, and keeps
the entry in the cache. The output buffer then holds zeros or its previous
content, not the entry. ``STATUS_AUTH_TAG_MISMATCH`` is defined in
``ntstatus.h``; the ``NTSTATUS`` type comes with the Windows headers that
``api-lwmq-cache.h`` includes. A program that does not include
``ntstatus.h`` can define the value after its includes, as the sample does:

.. code:: cpp

    #ifndef STATUS_AUTH_TAG_MISMATCH
    #define STATUS_AUTH_TAG_MISMATCH ((NTSTATUS)0xC000A002L)
    #endif

The program then retrieves the record with a second entropy:

.. code:: cpp

    LMQ_ENTROPY OtherEntropy;

    hr = LmqMakeEntropy(&OtherEntropy);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    DataSize = RecordSize;

    hr = LmqRetrieveCacheEntry(Cache,
                               &Key,
                               Buffer,
                               &DataSize,
                               &OtherEntropy,
                               NULL);

    if (hr != HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH))
    {
        hr = E_UNEXPECTED;
        goto Cleanup;
    }

    hr = LmqLookupCacheEntry(Cache, &Key, NULL); // S_OK: the entry stays.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

The Two Storage Tiers
=====================

An encrypted data cache stores an entry in one of two ways, selected by the
size of the entry:

* An entry of up to ``InternalBufferCapacityBytes`` is stored inline, in the
  cache entry. Encryption is specific to the cache instance. Repeated values
  under the same key and entropy can produce the same stored content. These
  small entries have no authentication check: a retrieval with another
  entropy, or after a modification
  of the cache memory, returns ``S_OK`` with incorrect data.
* A larger entry uses authenticated encryption. A retrieval
  with another entropy, or after a modification of the stored data, returns
  ``HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH)`` and no data. The
  encryption overhead contributes to its stored size. After 2^64 - 1
  encryptions in one cache, additions fail with
  ``HRESULT_FROM_NT(STATUS_INTEGER_OVERFLOW)``; create the cache again to
  continue.

The program shows the first case with a note that fits inline. The
retrieval with the other entropy succeeds and returns other bytes:

.. code:: cpp

    const CHAR Note[] = "Inline entries are not authenticated.";
    CHAR Retrieved[sizeof(Note)];
    LMQ_KEY NoteKey;

    hr = LmqMakeRfc4122Key(&NoteKey);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqAddCacheEntry(Cache,
                          &NoteKey,
                          Note,
                          sizeof(Note),
                          &Entropy,
                          LMQ_CACHEENTRY_FLAGS_NONE,
                          0.0f);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    DataSize = sizeof(Retrieved);

    hr = LmqRetrieveCacheEntry(Cache,
                               &NoteKey,
                               Retrieved,
                               &DataSize,
                               &OtherEntropy,
                               NULL);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    //
    // hr is S_OK, and Retrieved differs from Note.
    //

Do not use the success of a retrieval alone as an integrity check. When the
application must detect a small entry that was retrieved with another
entropy or modified in memory, verify the data itself, for example with an
HMAC from :doc:`../api/hashing` that is stored as part of the value.

The inline capacity depends on the cache flags. Query
``InternalBufferCapacityBytes`` for the configured cache. The quota and the
``AllocatedBytes`` metric count the data stored outside of the cache
entries: inline entries count zero bytes.

For tenant separation, use one cache for each tenant, and a different
additional entropy for each entry.

Compression
===========

With ``LMQ_CACHEFLAGS_COMPRESSION_LZ4`` or
``LMQ_CACHEFLAGS_COMPRESSION_DEFLATE``, the cache compresses an entry of at
least ``MinimumSizeForCompression`` bytes before it encrypts it. The cache
keeps the compressed data only when the result is smaller than the input;
otherwise it stores the input as given. A retrieval returns the original
bytes in both cases, and ``LmqLookupCacheEntry()`` reports the original size
as the buffer size necessary to retrieve the entry. Data that does not
shrink, such as already compressed or random data, costs the compression
attempt and saves no space. Smaller entries are stored as given.

LZ4 favors speed, and DEFLATE favors the compression ratio. Measure both
with representative values, as :doc:`caching` recommends. The
``SecureCache`` sample uses LZ4; its ``-deflate`` option selects DEFLATE.

With a quota, ``MaxCacheDataSizeGB`` applies to the compressed size. The
``AvgCompressedSizeFactor`` metric is an indication of the ratio of the
compressed size to the original size. A cache that collects metrics computes
it from the additions, starting from ``ExpectedAvgCompressedSizeFactor``,
which is 0.5 when the parameter is zero. A size-limited compressed cache
with a cache-miss callback uses the factor to estimate the size of an entry
before the callback fills it, because the eviction decision comes first.
See :doc:`../api/caching` for ``ExpectedAvgCompressedSizeFactor``.

Relative and Sliding TTL
========================

Entries can expire by time when the cache is created with
``LMQ_CACHEFLAGS_USE_TTL_EVICTION``. Without the flag, a TTL entry flag
returns ``E_INVALIDARG``. The flag also takes eight bytes of the inline
capacity. Each entry selects its policy and its duration when it is added:

* ``LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL``: the entry expires ``TTLSec``
  seconds after it is added. Hits do not change the expiry.
* ``LMQ_CACHEENTRY_FLAGS_SLIDING_TTL``: each hit, a successful lookup or
  retrieval, starts the ``TTLSec`` seconds again. An entry that is hit more
  often than its TTL does not expire by time.
* ``LMQ_CACHEENTRY_FLAGS_NONE`` with a ``TTLSec`` of zero: the entry does
  not expire by time, also in a cache with
  ``LMQ_CACHEFLAGS_USE_TTL_EVICTION``.

``TTLSec`` is a finite value of zero or more. With a TTL flag, a ``TTLSec``
of zero makes an entry that the first lookup or retrieval finds expired.
``LmqAddCacheEntry()`` returns ``E_INVALIDARG`` for a nonzero ``TTLSec``
without a TTL flag, for both TTL flags on one entry, and for a negative,
NaN, or infinite value. An addition with an existing key replaces the
entry, with the flags and the TTL of the new addition.

The cache checks the expiry when an entry is accessed.
``LmqLookupCacheEntry()`` and ``LmqRetrieveCacheEntry()`` return
``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` for an expired entry, as for a
missing one, and the cache removes the entry during that operation or a
later one. There is no timer: an expired entry that no operation touches
stays allocated until cache activity removes it. LRU eviction applies to all
entries, also to entries with a TTL that has not expired. With a cache-miss
callback, the cache calls the callback for an expired entry as for a missing
one; see :doc:`caching`.

The ``ExpiringCache`` sample adds one entry with a relative TTL of 0.1
seconds, then retrieves it every 10 ms until the cache reports a miss:

.. code:: cpp

    LMQ_CACHEPARAMETERS Parameters = { 0 };
    LMQ_CACHE Cache = NULL;
    LMQ_KEY Key;
    const CHAR Value[] = "This value expires.";
    HRESULT hr;

    Parameters.ParametersSize = sizeof(Parameters);
    Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
    Parameters.CacheFlags = LMQ_CACHEFLAGS_USE_TTL_EVICTION;
    Parameters.MaxCacheEntries = 16;
    Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;

    hr = LmqCreateCache(&Parameters, &Cache);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqMakeRfc4122Key(&Key);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqAddCacheEntry(Cache,
                          &Key,
                          Value,
                          sizeof(Value),
                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                          LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL,
                          0.1f); // Expires 100 ms after the addition.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    for (;;)
    {
        CHAR Retrieved[sizeof(Value)];
        SIZE_T Size = sizeof(Retrieved);

        hr = LmqRetrieveCacheEntry(Cache,
                                   &Key,
                                   Retrieved,
                                   &Size,
                                   LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                   NULL);

        if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            hr = S_OK; // The entry expired: the expected result.
            break;
        }

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        Sleep(10);
    }

The sample bounds the loop to five seconds and reports a failure when the
entry has not expired by then.

The ``SecureCache`` sample compares the two policies in one cache. It adds
an entry with a sliding TTL of 1.0 second and an entry with a relative TTL
of 0.5 second, then retrieves both every 200 ms for two seconds:

.. code:: cpp

    hr = LmqAddCacheEntry(Cache,
                          &SlidingKey,
                          Value,
                          sizeof(Value),
                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                          LMQ_CACHEENTRY_FLAGS_SLIDING_TTL,
                          1.0f); // Expires 1 s after the last hit.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqAddCacheEntry(Cache,
                          &RelativeKey,
                          Value,
                          sizeof(Value),
                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                          LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL,
                          0.5f); // Expires 0.5 s after the addition.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

The sliding entry is found at every retrieval, because each hit starts its
second again. The relative entry is missing from the first retrieval after
its 0.5 second; the sample prints the measured time. After the loop, the
sample waits 1.5 seconds without a hit, and ``LmqLookupCacheEntry()`` then
returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` for the sliding entry too.

Bound the Cached Data with a Quota
==================================

``MaxCacheEntries`` bounds the number of entries. ``MaxCacheDataSizeGB``
bounds the size of the cached data, in GB, as a soft limit:

* The limit counts the data stored outside of the cache entries, as the
  ``AllocatedBytes`` metric reports it: for a compressed cache the
  compressed size, and for an encrypted cache the stored size including
  encryption overhead. Inline values and cache metadata are outside that
  metric. Allow for metadata and other process memory separately.
* Capacity pressure can evict entries during an addition, including when
  entry slots remain available. Larger regular caches can use approximate
  recent-use order. The resulting allocation can exceed the soft limit;
  monitor process memory and metrics with representative values.
* Zero means no limit. A negative, NaN, or infinite value returns
  ``E_INVALIDARG``.

The cache maintains ``AllocatedBytes`` with
``LMQ_CACHEFLAGS_MAINTAIN_METRICS`` or with a nonzero ``MaxCacheDataSizeGB``;
``EntryCount`` requires the flag.

The program creates a cache with 16 slots and a quota of 32 KB, then adds
eight blocks of 8 KB:

.. code:: cpp

    LMQ_CACHEPARAMETERS Parameters = { 0 };
    LMQ_CACHE Cache = NULL;
    BYTE Block[8 * 1024] = { 0 };
    LMQ_KEY Key;
    DWORD Index;
    HRESULT hr;

    Parameters.ParametersSize = sizeof(Parameters);
    Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
    Parameters.CacheFlags = LMQ_CACHEFLAGS_MAINTAIN_METRICS;
    Parameters.MaxCacheEntries = 16;
    Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;
    Parameters.MaxCacheDataSizeGB = 32768.0f / (1024.0f * 1024.0f * 1024.0f);

    hr = LmqCreateCache(&Parameters, &Cache);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    hr = LmqMakeRfc4122Key(&Key);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    for (Index = 1; Index <= 8; Index++)
    {
        Key.DWord0 = Index; // One key for each block.

        hr = LmqAddCacheEntry(Cache,
                              &Key,
                              Block,
                              sizeof(Block),
                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                              LMQ_CACHEENTRY_FLAGS_NONE,
                              0.0f);

        if (FAILED(hr))
        {
            goto Cleanup;
        }
    }

The first four blocks fill the quota exactly. From the fifth block on, each
addition evicts the least recently used block. After the loop,
``LmqLookupCacheEntry()`` returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` for
blocks 1 to 4 and ``S_OK`` for blocks 5 to 8, and 12 of the 16 slots are
free. ``Key.DWord0`` is the first 32-bit word of the key; the other bits
come from the generated key.

With a cache-miss callback, the size of a new entry is not known when the
cache decides on the eviction. The cache then uses the buffer size of the
retrieval as the estimate; on a compressed cache, it scales a size of at
least ``MinimumSizeForCompression`` by ``AvgCompressedSizeFactor``. See
:doc:`../api/caching` for the callback contract.

Add an Extent
=============

``LmqAdvAddCacheExtent()`` adds entries to a cache that is in use and keeps
the existing entries. Use it when the memory available to the cache grows,
for example with Hyper-V Dynamic Memory. Each call adds one extent of
``NewExtentSizeEntries`` entries, from 1 to ``ULONG_MAX``; zero returns
``E_INVALIDARG``, and the function can return an out-of-memory error. The
extent also needs metadata memory. Choose its size from the expected
growth and memory budget, and observe process memory with representative values.

The program creates a cache with 4 slots, adds five entries, adds an
extent, and adds 30 more entries:

.. code:: cpp

    //
    // Parameters: a data cache with LMQ_CACHEFLAGS_MAINTAIN_METRICS and
    // a MaxCacheEntries of 4. Value is a short string, stored inline.
    //

    for (Index = 1; Index <= 5; Index++)
    {
        Key.DWord0 = Index;

        hr = LmqAddCacheEntry(Cache,
                              &Key,
                              Value,
                              sizeof(Value),
                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                              LMQ_CACHEENTRY_FLAGS_NONE,
                              0.0f);

        if (FAILED(hr))
        {
            goto Cleanup;
        }
    }

    //
    // The fifth addition evicted entry 1, the least recently used.
    //

    hr = LmqAdvAddCacheExtent(Cache, 31); // 35 slots now.

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    for (Index = 6; Index <= 35; Index++)
    {
        Key.DWord0 = Index;

        hr = LmqAddCacheEntry(Cache,
                              &Key,
                              Value,
                              sizeof(Value),
                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                              LMQ_CACHEENTRY_FLAGS_NONE,
                              0.0f);

        if (FAILED(hr))
        {
            goto Cleanup;
        }
    }

    hr = LmqGetCacheMetrics(Cache, &Metrics);

    if (FAILED(hr))
    {
        goto Cleanup;
    }

    //
    // EntryCount is 34, MaxCacheEntries is 35, and CacheExtentCount is 2.
    //

After the fifth addition, ``LmqLookupCacheEntry()`` reports entry 1 as
missing. The 30 additions after the extent evict nothing: entry 2 is still
present. ``MaxCacheEntries`` in the metrics is the total number of entries
of all extents, and ``CacheExtentCount`` counts the initial extent.

``LmqClearCache()`` removes all entries and keeps the cache available. With
``RemoveExtents`` set to ``TRUE``, it also removes the added extents, and
the cache has the 4 entries of its initial extent again; ``FALSE`` keeps the
extents. Call ``LmqClearCache()`` only to continue to use the cache. To end
the use of a cache, call ``LmqDestroyCache()`` directly.

Destroy the Cache
=================

``LmqDestroyCache()`` removes all entries, destroys the cache, and sets the
handle to null. Call it exactly once for each cache, when no other thread
uses the cache. In an encrypted cache, the function overwrites the data
before it releases the memory. With ``LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION``,
``LmqClearCache()`` and ``LmqDestroyCache()`` call the eviction callback for
each entry while the cache is locked; see :doc:`../api/caching`.

The ``Cleanup`` label of the snippets destroys the cache and keeps the first
failure:

.. code:: cpp

    Cleanup:

        if (Cache != NULL)
        {
            HRESULT Destroyed = LmqDestroyCache(&Cache);

            if (SUCCEEDED(hr))
            {
                hr = Destroyed;
            }
        }

        return hr;

The Complete Program
====================

The program below creates an encrypted, LZ4-compressed cache with TTL
policies and a quota of 256 MB, adds a 4,096-byte record with additional
entropy and a sliding TTL of 60 seconds, looks it up, retrieves it, removes
it, and destroys the cache:

.. code:: cpp

    #include <api-lwmq-cache.h>
    #include <stdio.h>

    static BYTE Record[4096];
    static BYTE Buffer[sizeof(Record)];

    int main(void)
    {
        LMQ_CACHEPARAMETERS Parameters = { 0 };
        LMQ_CACHE Cache = NULL;
        LMQ_KEY Key;
        LMQ_ENTROPY Entropy;
        SIZE_T DataSize = 0;
        SIZE_T Index;
        HRESULT hr;

        //
        // A compressible record. An application stores its own data.
        //

        for (Index = 0; Index < sizeof(Record); Index++)
        {
            Record[Index] = (BYTE)('A' + (Index % 26));
        }

        Parameters.ParametersSize = sizeof(Parameters);
        Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
        Parameters.CacheFlags = LMQ_CACHEFLAGS_ENCRYPTED |
                                LMQ_CACHEFLAGS_COMPRESSION_LZ4 |
                                LMQ_CACHEFLAGS_USE_TTL_EVICTION;
        Parameters.MaxCacheEntries = 1024;
        Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;
        Parameters.MaxCacheDataSizeGB = 0.25f;

        hr = LmqCreateCache(&Parameters, &Cache);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        hr = LmqMakeRfc4122Key(&Key);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        hr = LmqMakeEntropy(&Entropy);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        hr = LmqAddCacheEntry(Cache,
                              &Key,
                              Record,
                              sizeof(Record),
                              &Entropy,
                              LMQ_CACHEENTRY_FLAGS_SLIDING_TTL,
                              60.0f); // Expires 60 s after the last hit.

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        //
        // The lookup reports the buffer size necessary to retrieve the
        // entry: the original size, also for a compressed entry.
        //

        hr = LmqLookupCacheEntry(Cache, &Key, &DataSize);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        if (DataSize > sizeof(Buffer))
        {
            hr = E_NOT_SUFFICIENT_BUFFER;
            goto Cleanup;
        }

        DataSize = sizeof(Buffer);

        hr = LmqRetrieveCacheEntry(Cache,
                                   &Key,
                                   Buffer,
                                   &DataSize,
                                   &Entropy,
                                   NULL);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

        printf("Retrieved %zu bytes.\n", DataSize);

        hr = LmqRemoveCacheEntry(Cache, &Key);

        if (FAILED(hr))
        {
            goto Cleanup;
        }

    Cleanup:

        if (Cache != NULL)
        {
            HRESULT Destroyed = LmqDestroyCache(&Cache);

            if (SUCCEEDED(hr))
            {
                hr = Destroyed;
            }
        }

        if (FAILED(hr))
        {
            printf("Operation failed: 0x%08lx\n", hr);
            return 1;
        }

        return 0;
    }

.. _run-secure-cache-samples:

Run the Samples
===============

Build the samples solution as described in :doc:`samples`. Each of the two
programs of this tutorial runs in one process, verifies its results, returns
a nonzero exit code on a failure, and needs no elevation:

.. code:: text

    SecureCache
    SecureCache -deflate
    ExpiringCache

``SecureCache`` runs four parts in sequence: the encrypted and compressed
cache with its two storage tiers, the 32 KB quota, the extent, and the two
TTL policies. It prints the inline capacity and the compression threshold of
the runtime, the metrics after the additions, and the measured expiry times.
``ExpiringCache`` runs the relative TTL loop and prints that the entry
expired.

.. seealso::

   * :doc:`tutorial-cache-callbacks`
     for filling or writing back entries through application callbacks.
