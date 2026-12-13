#####################################
Read-Through and Write-Behind Caching
#####################################

This tutorial builds a small C program that keeps the records of a backing
store in an LwMQ data cache. The cache reads a missing record from the store
through its cache-miss callback (read-through), and writes a cached value to
the store when the value leaves the cache, through its eviction callback
(write-behind). The program also looks up, replaces, and removes entries,
reads the cache metrics, and clears and destroys the cache. It is the
``CacheCallbacks`` sample reduced to its API calls. The ``MiniCache`` sample
shows the same lifecycle without callbacks, and the ``ExpiringCache`` sample
shows an entry with a time-to-live (TTL). See :doc:`samples` for build and
run instructions.

.. tip::

   Run :ref:`the sample instructions <run-cache-callback-sample>` before working through the code.

   Watch the first read miss and load a record. The next read of that key
   hits the cache. Later, the example updates a record and verifies that an
   eviction callback wrote the new value back.

.. contents:: On this page
   :local:
   :depth: 1

Before You Start
================

Include ``api-lwmq-cache.h`` and set the SDK include and library directories
as described in :doc:`getting-started`. The header selects the import library
``api-lwmq-cache-1-0.lib``, and the ``api-lwmq-hash.h`` header that it
includes selects ``api-lwmq-hash-1-0.lib`` for the key functions. At run
time, the program needs ``api-lwmq-cache-1-0.dll`` and the DLLs listed under
Dependencies in :doc:`../api/caching`, which also has the signatures and
return codes of every function used here.

:doc:`caching` describes the regular cache, its keys, its memory options, and
how to size it. This tutorial links to that page. Cache keys are
128-bit ``LMQ_KEY`` values. The program derives each key from a record name
with ``LmqStringToKeyA()``. Hash-derived keys can collide:
``LmqMakeRfc4122Key()`` makes unique keys. See :doc:`../api/hashing` for the
key functions.

The samples check every result with the ``CHECK`` macro of
``api-lwmq-samples-common.h``, which prints a failure and exits. The code on
this page returns the ``HRESULT`` to the caller instead.

A Cache Miss and an Eviction
============================

One callback function of type ``PLMQ_CACHECALLBACK`` serves both cases. Its
``IsCacheEviction`` parameter tells the function which case it handles:

* A cache miss. ``LmqRetrieveCacheEntry()`` does not find the key, or the
  entry expired. With ``LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS``, the cache
  calls the callback with ``IsCacheEviction`` set to FALSE. The callback
  reads the value from its source and fills the entry with
  ``LmqAddCacheEntryFromCallback()``. The retrieval then returns the value
  to its caller. A lookup never calls the cache-miss callback.

* An eviction. A value leaves the cache: a least recently used (LRU)
  eviction when the cache is full, a replacement by an addition with the
  same key, a removal with ``LmqRemoveCacheEntry()``, the removal of an
  expired entry, ``LmqClearCache()``, and ``LmqDestroyCache()``. With
  ``LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION``, the cache calls the callback with
  ``IsCacheEviction`` set to TRUE before it destroys the entry. The callback
  copies the value with ``LmqRetrieveCacheEntryFromCallback()`` and writes
  it to its destination.

The cache calls the callback on the thread that performs the cache
operation, and the operation waits for the callback to return.

The Backing Store
=================

The store stands in for a database or a file. Each record has a key, a
zero-terminated text, and the size of the text with its terminator. The
store also counts the fills and the write-backs, and keeps two values of the
last cache miss that the tutorial examines later. The program uses the cache
from one thread. A concurrent application protects its store with a lock:
the cache can call the callback for different keys at the same time.

.. code:: cpp

    #include <stdio.h>

    #include <api-lwmq-cache.h>

    #define STORE_RECORDS    8
    #define RECORD_CAPACITY  64
    #define CACHE_SLOTS      4

    typedef struct _STORE_RECORD
    {
        LMQ_KEY Key;
        CHAR Text[RECORD_CAPACITY];     // A zero-terminated string.
        SIZE_T TextSize;                // Includes the terminator.
    } STORE_RECORD;

    typedef struct _BACKING_STORE
    {
        STORE_RECORD Records[STORE_RECORDS];
        ULONG Fills;                    // Entries filled on a cache miss.
        ULONG WriteBacks;               // Values written back on an eviction.
        SIZE_T LastMissBufferSize;      // The DataSize of the last cache miss.
        UINT64 LastMissRequest;         // The CacheMissContext of the last cache miss.
    } BACKING_STORE;

``FindRecord()`` compares the two 64-bit halves of a key. ``SetRecordText()``
formats the text of a record with ``strsafe.h`` functions, which the cache
header includes. ``InitializeStore()`` gives each record a key and a text.

.. code:: cpp

    static
    HRESULT
    FindRecord (
        _In_ BACKING_STORE* Store,
        _In_ PCLMQ_KEY Key,
        _Outptr_ STORE_RECORD** Record
        )
    {
        ULONG Index;

        *Record = NULL;

        for (Index = 0; Index < STORE_RECORDS; Index++)
        {
            STORE_RECORD* Candidate = &Store->Records[Index];

            if ((Candidate->Key.QWord0 == Key->QWord0) && (Candidate->Key.QWord1 == Key->QWord1))
            {
                *Record = Candidate;

                return S_OK;
            }
        }

        return HRESULT_FROM_WIN32(ERROR_NOT_FOUND);
    }

    static
    HRESULT
    SetRecordText (
        _Inout_ STORE_RECORD* Record,
        _In_ ULONG Index,
        _In_ ULONG Version
        )
    {
        SIZE_T Length = 0;
        HRESULT hr;

        hr = StringCchPrintfA(&Record->Text[0], ARRAYSIZE(Record->Text), "Record %lu, version %lu", Index, Version);

        if (FAILED(hr))
        {
            return hr;
        }

        hr = StringCchLengthA(&Record->Text[0], ARRAYSIZE(Record->Text), &Length);

        if (FAILED(hr))
        {
            return hr;
        }

        return SizeTAdd(Length, 1, &Record->TextSize);
    }

    static
    HRESULT
    InitializeStore (
        _Inout_ BACKING_STORE* Store
        )
    {
        ULONG Index;

        for (Index = 0; Index < STORE_RECORDS; Index++)
        {
            STORE_RECORD* Record = &Store->Records[Index];
            CHAR Name[32];
            HRESULT hr;

            //
            // The key is derived from the record name. Hash-derived keys can
            // collide: LmqMakeRfc4122Key() makes unique keys.
            //

            hr = StringCchPrintfA(&Name[0], ARRAYSIZE(Name), "record-%lu", Index);

            if (FAILED(hr))
            {
                return hr;
            }

            hr = LmqStringToKeyA(&Name[0], ARRAYSIZE(Name), &Record->Key);

            if (FAILED(hr))
            {
                return hr;
            }

            hr = SetRecordText(Record, Index, 1);

            if (FAILED(hr))
            {
                return hr;
            }
        }

        return S_OK;
    }

The Callback
============

The callback has the prototype of ``PLMQ_CACHECALLBACK``. ``REENTRANT_CALLBACK``
is the calling convention, and ``LMQ_NOEXCEPT`` is empty in C. The function
finds the record of the key in the store, then writes the cached value to
the record on an eviction, or fills the entry from the record on a cache
miss.

.. code:: cpp

    static
    HRESULT
    REENTRANT_CALLBACK
    StoreCallback (
        _In_ LMQ_CACHE Cache,
        _In_ LMQ_CACHECOOKIE Cookie,
        _In_ LMQ_KEY Key,
        _In_ SIZE_T DataSize,
        _In_opt_ PVOID CacheContext,
        _In_opt_ PVOID CacheMissContext,
        _In_ BOOL IsCacheEviction,
        _Out_opt_ PBOOL CacheErrorOnFailure,
        _Out_opt_ PWORD FailureEntryFlags,
        _Out_opt_ PFLOAT FailureTTLSec
        ) LMQ_NOEXCEPT
    {
        BACKING_STORE* Store = (BACKING_STORE*)CacheContext;
        STORE_RECORD* Record = NULL;
        HRESULT hr;

        if (Store == NULL)
        {
            return E_INVALIDARG;
        }

        //
        // The three failure options exist on a cache miss only. FALSE keeps
        // nothing in the cache when this function fails: the next retrieval
        // of the key calls it again.
        //

        if (CacheErrorOnFailure != NULL)
        {
            *CacheErrorOnFailure = FALSE;
        }

        if (FailureEntryFlags != NULL)
        {
            *FailureEntryFlags = LMQ_CACHEENTRY_FLAGS_NONE;
        }

        if (FailureTTLSec != NULL)
        {
            *FailureTTLSec = 0.0f;
        }

        hr = FindRecord(Store, &Key, &Record);

        if (FAILED(hr))
        {
            return hr;
        }

        if (IsCacheEviction)
        {
            //
            // Write-behind. DataSize is the size of the cached value. Pass the
            // same value, with a buffer of at least that size.
            //

            if (DataSize > sizeof(Record->Text))
            {
                return E_NOT_SUFFICIENT_BUFFER;
            }

            hr = LmqRetrieveCacheEntryFromCallback(Cache,
                                                   Cookie,
                                                   &Record->Text[0],
                                                   DataSize,
                                                   LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY);

            if (FAILED(hr))
            {
                return hr;
            }

            Record->TextSize = DataSize;
            Store->WriteBacks++;

            return S_OK;
        }

        //
        // Read-through. DataSize is the size of the buffer of the caller of
        // LmqRetrieveCacheEntry(), not the size of the value. CacheMissContext
        // is the value that the caller passed. The cache copies the data.
        //

        Store->LastMissBufferSize = DataSize;

        if (CacheMissContext != NULL)
        {
            Store->LastMissRequest = *(const UINT64*)CacheMissContext;
        }

        hr = LmqAddCacheEntryFromCallback(Cache,
                                          Cookie,
                                          &Record->Text[0],
                                          Record->TextSize,
                                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                          LMQ_CACHEENTRY_FLAGS_NONE,
                                          0.0f);

        if (FAILED(hr))
        {
            return hr;
        }

        Store->Fills++;

        return S_OK;
    }

The cache passes these values to the callback:

* ``Cache`` and ``Cookie``: pass both back to
  ``LmqAddCacheEntryFromCallback()`` or
  ``LmqRetrieveCacheEntryFromCallback()``. The cookie identifies the entry
  during this call only.
* ``Key``: the key of the entry, by value.
* ``DataSize``: on a cache miss, the size of the buffer that the caller of
  ``LmqRetrieveCacheEntry()`` supplied. It is a hint, not the size of the
  value: the fill supplies the real size. With ``MaxCacheDataSizeGB``, the
  cache uses it as the size estimate of the new entry until the fill
  completes. On an eviction, the size of the cached value, which is the
  buffer size that ``LmqRetrieveCacheEntryFromCallback()`` needs.
* ``CacheContext``: the ``CacheContext`` value of ``LMQ_CACHEPARAMETERS``.
  The program passes the address of its store.
* ``CacheMissContext``: on a cache miss, the ``CacheMissContext`` value of
  the retrieval that caused the call. The program passes the address of a
  request number. On an eviction, the value is null.
* ``IsCacheEviction``: TRUE for an eviction, FALSE for a cache miss.
* ``CacheErrorOnFailure``, ``FailureEntryFlags``, ``FailureTTLSec``: on a
  cache miss, the addresses of three failure options. Their use is described
  under `Cache a failed read`_. On an eviction, the three pointers are null.

Rules Inside the Callback
=========================

* On a cache miss, call only ``LmqAddCacheEntryFromCallback()``. On an
  eviction, call only ``LmqRetrieveCacheEntryFromCallback()``. Call no other
  cache function from the callback.
* Pass the ``Cookie`` of the current call. Use it during the call only, and
  do not keep it. A value that is not the cookie of the current call has
  undefined behavior and can terminate the process. The cookie of the other
  callback type fails with ``E_INVALIDARG`` and stays valid.
* After a failure of either function, the entry is unchanged and the cookie
  stays valid: the callback can call the function again. For example,
  ``LmqRetrieveCacheEntryFromCallback()`` with a ``DataSize`` smaller than
  the value fails with ``E_NOT_SUFFICIENT_BUFFER``
  (``HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)``), and the callback can
  call it again with a larger buffer. Pass the ``DataSize`` that the callback
  received: the cache writes that number of bytes, and a larger value is not
  valid.
* Return ``S_OK`` after a successful fill. If the callback returns a failure
  on a cache miss, the retrieval that caused the miss fails with that code,
  and the threads that wait for the same key get the same code. A failure
  returned after a successful fill discards the fill. If the callback
  returns success without a fill, the retrieval fails with
  ``HRESULT_FROM_WIN32(ERROR_CALLBACK_INVOKE_INLINE)``. On an eviction, the
  cache ignores the return value and evicts the entry in all cases.
* The callback is reentrant: the cache can call it for different keys at
  the same time, from different threads. For one key, the cache calls it
  once: other threads that retrieve the same missing key wait for the
  result, and other operations on that key wait for the fill to complete.
* Return quickly, and do not wait in the callback for work that needs the
  cache. The eviction callbacks of ``LmqClearCache()`` and
  ``LmqDestroyCache()`` run while the cache is locked: other threads that
  use the cache wait until the clear or the destroy completes.
* Do not raise exceptions. An exception that leaves the callback stops the
  process.

Create the Cache
================

``LMQ_CACHEPARAMETERS`` selects the callback and its two flags. The program
also enables the metrics, which `Read the metrics`_ uses. Four slots for
eight records make the LRU evictions visible during the first read.

.. code:: cpp

    int main(void)
    {
        BACKING_STORE Store = { 0 };
        LMQ_CACHEPARAMETERS Parameters = { 0 };
        LMQ_CACHE Cache = NULL;
        HRESULT hr;
        HRESULT Destroyed;

        hr = InitializeStore(&Store);

        if (FAILED(hr))
        {
            printf("The store failed to initialize: 0x%08lx\n", hr);

            return 1;
        }

        //
        // The callback flags require a callback, and a callback requires at
        // least one of the flags. The cache passes CacheContext to every call.
        //

        Parameters.ParametersSize = sizeof(Parameters);
        Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
        Parameters.CacheFlags = LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS |
                                LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION |
                                LMQ_CACHEFLAGS_MAINTAIN_METRICS;
        Parameters.MaxCacheEntries = CACHE_SLOTS;
        Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;
        Parameters.Callback = StoreCallback;
        Parameters.CacheContext = &Store;

        hr = LmqCreateCache(&Parameters, &Cache);

        if (FAILED(hr))
        {
            printf("LmqCreateCache failed: 0x%08lx\n", hr);

            return 1;
        }

The fields have these roles:

* ``ParametersSize`` must be ``sizeof(LMQ_CACHEPARAMETERS)``.
* ``CacheType``: ``LMQ_CACHETYPE_DATA_CACHE`` stores copies of byte buffers.
* ``CacheFlags``: ``LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS`` and
  ``LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION`` can be set together or alone.
  Either flag requires ``Callback``, and ``Callback`` requires at least one
  of them: ``LmqCreateCache()`` returns ``E_INVALIDARG`` otherwise.
  ``LMQ_CACHEFLAGS_MAINTAIN_METRICS`` adds work to each cache operation: set
  it during development and measurements.
* ``MaxCacheEntries``: the number of entries, at least 1. When all entries
  are in use, the next fill or addition evicts the least recently used
  entry.
* ``AdvMemoryDisposition``: with ``LMQ_CACHE_USER_BUFFER``, the cache copies
  the data from the buffers that the program passes, and the buffers stay
  with the program.
* ``Callback`` and ``CacheContext``: the function above and the value that
  the cache passes to it.
* ``MaxCacheDataSizeGB`` stays zero: no limit on the size of the cached
  data. ``ExpectedAvgCompressedSizeFactor`` stays zero: the default value.

On failure, ``Cache`` receives null. Destroy a cache exactly once with
``LmqDestroyCache()``, as shown under `Clear and destroy`_.

Concurrent fills
----------------

Requests for a key with an active fill wait for that fill. Operations on
other keys can proceed. A failed callback reports its error to the callers
waiting for that fill. When the error is not cached, a later request can
start another fill. Keep the backing store and callback context valid until
their active uses have finished. Keep fills short, and avoid waiting for
work that needs the key currently being filled.

Read Through the Cache
======================

.. figure:: /diagrams/guide-tutorial-cache-callbacks-cache-fill.svg
   :alt: Read-through caching tutorial. A hit supplies the cached record. On a miss, the cache callback reads the backing store and adds the value to the cache.
   :width: 306px
   :figclass: lwmq-diagram

The rest of the program is a function that receives the cache handle and the
store. The next sections fill it in, step by step. In the source file, place
it before ``main()``, or declare it first. The first step reads every record
through the cache. Each retrieval is a miss: the cache calls the callback,
the callback fills the entry from the store, and the retrieval returns the
value in the buffer of the caller.

.. code:: cpp

    static
    HRESULT
    UseCache (
        _In_ LMQ_CACHE Cache,
        _Inout_ BACKING_STORE* Store
        )
    {
        STORE_RECORD* Last = &Store->Records[STORE_RECORDS - 1];
        STORE_RECORD Updated;
        LMQ_CACHEMETRICS Metrics = { 0 };
        CHAR Value[RECORD_CAPACITY];
        SIZE_T Size;
        SIZE_T Needed = 0;
        UINT64 Request = 0;
        ULONG Index;
        HRESULT hr;

        //
        // 1. Read every record through the cache. Each retrieval is a miss:
        //    the callback fills the entry, and the retrieval returns the data.
        //    When the cache is full, a fill evicts the least recently used
        //    entry, and the eviction callback writes that value back.
        //

        for (Index = 0; Index < STORE_RECORDS; Index++)
        {
            Size = sizeof(Value);
            Request++;

            hr = LmqRetrieveCacheEntry(Cache,
                                       &Store->Records[Index].Key,
                                       &Value[0],
                                       &Size,
                                       LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                       &Request);

            if (FAILED(hr))
            {
                return hr;
            }

            printf("Request %llu: \"%s\" (%zu bytes). Miss buffer size %zu, context %llu.\n",
                   Request,
                   &Value[0],
                   Size,
                   Store->LastMissBufferSize,
                   Store->LastMissRequest);
        }

        printf("%lu fills, %lu write-backs.\n", Store->Fills, Store->WriteBacks);

``Size`` holds the size of the buffer before the call and the number of bytes
written after it. The callback receives the size of the buffer, 64 bytes
here, as its ``DataSize``, and the address of ``Request`` as its
``CacheMissContext``. The fill supplies the real size of the value, 20 bytes
for the first record.

With eight records and four slots, the fifth fill evicts the first record,
and the eviction callback writes it back to the store. After the loop, the
store counts eight fills and four write-backs. A second retrieval of a cached
record is a hit: the retrieval returns the value, and the callback does not
run.

.. code:: cpp

        //
        // 2. Read the last record again: a hit. The callback does not run.
        //

        Size = sizeof(Value);

        hr = LmqRetrieveCacheEntry(Cache,
                                   &Last->Key,
                                   &Value[0],
                                   &Size,
                                   LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                   NULL);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("Hit: \"%s\". %lu fills.\n", &Value[0], Store->Fills);

A retrieval can fail in these ways:

* The buffer is too small: ``E_NOT_SUFFICIENT_BUFFER``. ``Size`` receives
  the necessary size, the buffer is unchanged, and the entry stays in the
  cache. Call the function again with a larger buffer. With a null buffer
  and ``Size`` set to zero, the function returns this code with the
  necessary size, and the callback fills a missing entry for this size query
  too.
* The callback fails: the retrieval returns the code of the callback. In
  this program, a key that the store does not have fails with
  ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``, the code of ``FindRecord()``.
* The callback returns success without a fill:
  ``HRESULT_FROM_WIN32(ERROR_CALLBACK_INVOKE_INLINE)``.

Look Up Without Filling
=======================

``LmqLookupCacheEntry()`` reports whether an entry is cached, and the size of
the buffer necessary to retrieve it. It never calls the cache-miss callback:
a lookup of a key that is not cached, or whose entry expired, returns
``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` and sets the size to zero. If the
callback is filling the entry for a concurrent retrieval, the lookup waits for
the fill.

.. code:: cpp

        //
        // 3. A lookup gives the size of the buffer necessary to retrieve an
        //    entry. It never calls the cache-miss callback.
        //

        hr = LmqLookupCacheEntry(Cache, &Last->Key, &Needed);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("Lookup: %zu bytes are necessary.\n", Needed);

Another thread can replace or evict the entry after the lookup. Use a buffer
with some reserve, or call the retrieval again when it reports a buffer that
is too small.

Write Behind
============

A value reaches the store only when it leaves the cache. ``LmqAddCacheEntry()``
with the key of a cached entry replaces the value: the old value leaves the
cache through the eviction callback, and the new value stays in the cache.
The store keeps the old value until the new value leaves the cache too.

.. code:: cpp

        //
        // 4. Replace the cached value of the last record. The old value leaves
        //    the cache through the eviction callback. The store receives the
        //    new value when the new entry leaves the cache.
        //

        Updated = *Last;

        hr = SetRecordText(&Updated, STORE_RECORDS - 1, 2);

        if (FAILED(hr))
        {
            return hr;
        }

        hr = LmqAddCacheEntry(Cache,
                              &Last->Key,
                              &Updated.Text[0],
                              Updated.TextSize,
                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                              LMQ_CACHEENTRY_FLAGS_NONE,
                              0.0f);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("Replaced. The store still has \"%s\".\n", &Last->Text[0]);

``LmqRemoveCacheEntry()`` removes an entry. The eviction callback runs during
the call, before the cache destroys the entry, so the removal writes the new
value back to the store. The function returns ``S_OK`` when it removed the
entry, and ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` when the cache does not
have the key.

.. code:: cpp

        //
        // 5. Remove the last record from the cache. The eviction callback
        //    writes the new value back before the cache destroys the entry.
        //

        hr = LmqRemoveCacheEntry(Cache, &Last->Key);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("Removed. The store now has \"%s\".\n", &Last->Text[0]);

The entries of a write-behind cache hold values that the store does not have
yet. A reader that bypasses the cache sees the old values, and a process that
ends without destroying the cache loses the new values. Destroy the cache
before the process exits: the eviction callback then writes every cached
value back.

Read the Metrics
================

With ``LMQ_CACHEFLAGS_MAINTAIN_METRICS``, ``LmqGetCacheMetrics()`` fills an
``LMQ_CACHEMETRICS`` structure. Set ``MetricsSize`` before the call.

.. code:: cpp

        //
        // 6. The metrics.
        //

        Metrics.MetricsSize = sizeof(Metrics);

        hr = LmqGetCacheMetrics(Cache, &Metrics);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("%lld of %lld entries in use, %lld hits, %lld misses, %lld bytes allocated.\n",
               Metrics.EntryCount,
               Metrics.MaxCacheEntries,
               Metrics.CacheHits,
               Metrics.CacheMisses,
               Metrics.AllocatedBytes);

At this point, the program prints ``3 of 4 entries in use, 2 hits, 8 misses,
0 bytes allocated``:

* ``EntryCount`` is the number of entries in use. The eight fills filled the
  four slots, and the removal freed one.
* ``CacheHits`` and ``CacheMisses`` count the lookups and the retrievals. A
  retrieval that the callback fills counts as a miss. The second retrieval
  of the last record and the lookup are the two hits.
* ``AllocatedBytes`` counts the bytes allocated for values that do not fit
  in a cache entry. The cache stores a value of up to
  ``InternalBufferCapacityBytes`` in the entry itself, without an allocation.
  The 20-byte values of this program fit, so the value is zero.
* ``MaxCacheEntries`` is the total number of entries.

The values can change while the function returns them. See
:doc:`caching` for how to use the metrics when sizing a cache.

Clear and Destroy
=================

``LmqClearCache()`` removes every entry and keeps the cache usable. With the
eviction callback, it calls the callback for each entry, so the clear writes
the three remaining values back. The eviction callbacks of a clear run while
the cache is locked. After the clear, the next retrieval of a record is a miss
that the callback fills again. ``RemoveExtents`` set to FALSE keeps the
extents that ``LmqAdvAddCacheExtent()`` added, if any; the clear removes
their entries too.

.. code:: cpp

        //
        // 7. Clear the cache. The eviction callback runs for each entry. The
        //    cache stays usable: the next retrieval is a miss.
        //

        hr = LmqClearCache(Cache, FALSE);

        if (FAILED(hr))
        {
            return hr;
        }

        printf("Cleared. %lu write-backs.\n", Store->WriteBacks);

        return S_OK;
    }

``LmqDestroyCache()`` clears the cache in the same way, then destroys it and
sets the handle to null. Call it exactly once for each cache, and make sure
that no other thread uses the cache during and after the call. The end of
``main()`` destroys the cache in all cases, so that a failure in
``UseCache()`` does not leave cached values unwritten.

.. code:: cpp

        hr = UseCache(Cache, &Store);

        //
        // Destroy the cache in all cases. The eviction callback writes the
        // entries that are still cached back to the store.
        //

        Destroyed = LmqDestroyCache(&Cache);

        if (SUCCEEDED(hr))
        {
            hr = Destroyed;
        }

        if (FAILED(hr))
        {
            printf("Operation failed: 0x%08lx\n", hr);

            return 1;
        }

        printf("%lu fills and 1 addition entered the cache. %lu write-backs left it.\n",
               Store.Fills,
               Store.WriteBacks);

        return 0;
    }

Nine values entered the cache: eight fills and one addition. Nine write-backs
left it: four LRU evictions during the first read, the replacement, the
removal, and the three entries of the clear. Every value that entered the
cache left it through the eviction callback exactly once.

The complete sequence of calls is: ``LmqCreateCache()``,
``LmqRetrieveCacheEntry()`` (with the callback filling the misses),
``LmqLookupCacheEntry()``, ``LmqAddCacheEntry()``, ``LmqRemoveCacheEntry()``,
``LmqGetCacheMetrics()``, ``LmqClearCache()``, and ``LmqDestroyCache()``.

.. _run-cache-callback-sample:

Run the Sample
==============

The ``CacheCallbacks`` sample runs this sequence and checks each result. It
accepts the number of records and the number of slots:

.. code:: text

    CacheCallbacks [-records N] [-slots N]

The defaults are eight records and four slots. A store with more records than
the cache has slots shows the LRU evictions during the first read. The sample
also looks up an unknown key, removes the same entry twice, and reads a record
after the clear. The output of the first five requests with the defaults is:

.. code:: text

    Reading 8 records through the cache.
      Request 1: miss. The callback filled "Record 0, version 1" (20 bytes) from the store.
      Request 2: miss. The callback filled "Record 1, version 1" (20 bytes) from the store.
      Request 3: miss. The callback filled "Record 2, version 1" (20 bytes) from the store.
      Request 4: miss. The callback filled "Record 3, version 1" (20 bytes) from the store.
      Request 5: miss. The callback filled "Record 4, version 1" (20 bytes) from the store.
      The cache was full: it evicted "Record 0, version 1", and the callback wrote it back.

Refresh Values with a TTL
=========================

A read-through cache can refresh its values after a time. Create the cache
with ``LMQ_CACHEFLAGS_USE_TTL_EVICTION`` in ``CacheFlags``, and give each fill
a TTL:

.. code:: cpp

    //
    // The cache was created with LMQ_CACHEFLAGS_USE_TTL_EVICTION.
    //

    hr = LmqAddCacheEntryFromCallback(Cache,
                                      Cookie,
                                      &Record->Text[0],
                                      Record->TextSize,
                                      LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                      LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL,
                                      30.0f); // Read the record again after 30 seconds.

A relative TTL starts when the entry is filled. A sliding TTL
(``LMQ_CACHEENTRY_FLAGS_SLIDING_TTL``) starts again at each hit. The cache
does not return an expired entry. When a retrieval finds the entry expired,
the cache-miss callback fills the entry with a fresh copy, and the retrieval
returns the fresh copy. The eviction callback runs for the stale value when
the cache removes it, before or after the fill. A lookup that finds the entry
expired returns ``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)`` and does not fill it.
The cache removes expired entries during later cache operations.

The TTL flags are valid only on a cache with ``LMQ_CACHEFLAGS_USE_TTL_EVICTION``.
Without a TTL flag, ``TTLSec`` must be ``0.0f``. Other combinations return
``E_INVALIDARG``. The ``ExpiringCache`` sample shows the same expiry on a
cache without callbacks: the retrieval of the expired entry returns
``HRESULT_FROM_WIN32(ERROR_NOT_FOUND)``.

Cache a Failed Read
===================

When the store has no record for a key, every retrieval of that key calls the
callback again. The three failure options of a cache miss keep the failure in
the cache instead:

.. code:: cpp

    hr = FindRecord(Store, &Key, &Record);

    if (FAILED(hr))
    {
        //
        // The store has no such record. Keep the failure in the cache for
        // five seconds: retrievals and lookups of the key during this time
        // return it without a call to this function. The TTL requires
        // LMQ_CACHEFLAGS_USE_TTL_EVICTION on the cache.
        //

        if ((CacheErrorOnFailure != NULL) && (FailureEntryFlags != NULL) && (FailureTTLSec != NULL))
        {
            *CacheErrorOnFailure = TRUE;
            *FailureEntryFlags = LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL;
            *FailureTTLSec = 5.0f;
        }

        return hr;
    }

With ``*CacheErrorOnFailure`` set to TRUE, the cache keeps the return value
of the callback as a cached error. Later retrievals and lookups of the key
return that code, and the cache does not call the callback, until the cached
error leaves the cache. On a cache with ``LMQ_CACHEFLAGS_USE_TTL_EVICTION``,
``FailureEntryFlags`` and ``FailureTTLSec`` give the cached error a TTL, with
the same flag and TTL values as ``LmqAddCacheEntry()`` takes. Without that
flag, the cached error has no TTL and stays until an LRU eviction, a
replacement by an addition with the same key, a removal, a clear, or the
destruction of the cache. A cached error leaves the cache like a value: the
eviction callback runs for it, and ``LmqRetrieveCacheEntryFromCallback()``
returns the cached error, so there is nothing to write back. The next
retrieval of the key calls the cache-miss callback again.

.. seealso::

   * :doc:`tutorial-secure-cache`
     for adding capacity and encryption settings to a cache.
