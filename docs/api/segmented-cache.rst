************************
LwMQ Segmented Cache API
************************

The segmented cache stores keyed values in memory. It supports TTL,
cache-miss callbacks, compression, and encryption, as described in
:doc:`caching`.

The application selects the key bits that select a segment. Use bits with
an approximately uniform distribution. An uneven distribution can fill
some segments when other segments have unused capacity.

The segment count must be a power of two from 2 to 1,024. The API also
supports additional extents at runtime, subject to available memory and
configured capacity.

The encryption limitations in :doc:`caching` also apply here. In particular,
successful retrieval does not establish the integrity of every encrypted
entry.

Header File
===========

.. code:: cpp

    #include <api-lwmq-segmented-cache.h>

Binaries
========

.. code:: cpp

    api-lwmq-cache-1-0.dll

Dependencies
============

.. code:: cpp

    api-lwmq-heap-1-0.dll
    api-lwmq-hash-1-0.dll
    api-lwmq-storage-1-0.dll

Overview
========

Types
-----

.. code:: cpp

    LMQ_SEGMENTEDCACHE
    LMQ_SEGMENTEDCACHEMETRICS
    LMQ_SEGMENTEDCACHE_KEYTYPE

Segmented Cache Functions
-------------------------

Core Segmented Cache Functions
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqCreateSegmentedCache (
        PCLMQ_CACHEPARAMETERS Parameters,
        LMQ_SEGMENTEDCACHE_KEYTYPE KeyType,
        BYTE KeyWordOffset, // Must be 0 for RFC4122 keys
        WORD Segments, // Power of 2 >= 2 i.e. 2, 4, 8, 16, ... 1024
        PLMQ_SEGMENTEDCACHE Cache
        );

    LMQAPI
    LmqClearSegmentedCache (
        LMQ_SEGMENTEDCACHE Cache,
        BOOL RemoveExtents
        );

    LMQAPI
    LmqDestroySegmentedCache (
        PLMQ_SEGMENTEDCACHE Cache
        );

    LMQAPI
    LmqGetSegmentedCacheMetrics (
        LMQ_SEGMENTEDCACHE Cache,
        PLMQ_SEGMENTEDCACHEMETRICS Metrics
        );

    LMQAPI
    LmqAddSegmentedCacheEntry (
        LMQ_SEGMENTEDCACHE Cache,
        PCLMQ_KEY Key,
        PCVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        WORD EntryFlags,
        FLOAT TTLSec
        );

    LMQAPI
    LmqAddSegmentedCacheEntryFromCallback (
        LMQ_CACHE Cache,
        LMQ_CACHECOOKIE Cookie,
        PCVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        WORD EntryFlags,
        FLOAT TTLSec
        );

    LMQAPI
    LmqRemoveSegmentedCacheEntry (
        LMQ_SEGMENTEDCACHE Cache,
        PCLMQ_KEY Key
        );

    LMQAPI
    LmqLookupSegmentedCacheEntry (
        LMQ_SEGMENTEDCACHE Cache,
        PCLMQ_KEY Key,
        PSIZE_T DataSize
        );

    LMQAPI
    LmqRetrieveSegmentedCacheEntry (
        LMQ_SEGMENTEDCACHE Cache,
        PCLMQ_KEY Key,
        PVOID Data,
        PSIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        PVOID CacheMissContext
        );

    LMQAPI
    LmqRetrieveSegmentedCacheEntryFromCallback (
        LMQ_CACHE Cache,
        LMQ_CACHECOOKIE Cookie,
        PVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy
        );

Segmented Cache Memory Allocation (Advanced)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqAdvSegmentedCacheMemAlloc (
        LMQ_SEGMENTEDCACHE Cache,
        PVOID* DataPointerAddress,
        SIZE_T DataSize
        );

    LMQAPI
    LmqAdvSegmentedCacheMemFree (
        LMQ_SEGMENTEDCACHE Cache,
        PVOID* DataPointerAddress
        );

Cache Extents Functions (Advanced)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqAdvSegmentedCacheAddExtent (
        LMQ_SEGMENTEDCACHE Cache,
        ULONG NewExtentSizeEntries
        );

Constants
=========

.. code:: cpp

    #define LMQ_SEGMENTEDCACHE_MAX_SEGMENTS               1024

The cache types, cache flags, entry flags, and LMQ_CACHEPARAMETERS of
:doc:`caching` also apply to segmented caches.

Types
=====

.. c:type:: LMQ_SEGMENTEDCACHE

    An opaque segmented cache handle. Pass only handles returned by
    LmqCreateSegmentedCache(). Do not pass it to the functions of
    :doc:`caching`, and do not pass an LMQ_CACHE handle to the segmented
    cache functions. An invalid handle can terminate the calling process.

.. c:type:: LMQ_SEGMENTEDCACHE_KEYTYPE

    The way the cache selects the segment of a key.

.. code:: cpp

    typedef enum _LMQ_SEGMENTEDCACHE_KEYTYPE
    {
        LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
        LMQ_SEGMENTEDCACHE_KEYTYPE_USER_DEFINED,
    }
    LMQ_SEGMENTEDCACHE_KEYTYPE;

* ``LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122``: the keys are RFC 4122 GUIDs, for
  example from ``LmqMakeRfc4122Key()``, or hashes of the data.
* ``LMQ_SEGMENTEDCACHE_KEYTYPE_USER_DEFINED``: the application selects the
  16-bit word of the key that selects the segment.

.. c:struct:: LMQ_SEGMENTEDCACHEMETRICS

    The metrics of a segmented cache, from LmqGetSegmentedCacheMetrics().
    The fields up to ``CacheExtentCount`` are the fields of LMQ_CACHEMETRICS,
    for the whole cache. ``CacheExtentCount`` is the number of extents of
    each segment, and ``AvgCompressedSizeFactor`` is the average of the
    segment values.

.. code:: cpp

    typedef struct _LMQ_SEGMENTEDCACHEMETRICS
    {
        DWORD MetricsSize;
        WORD CacheType;
        WORD CacheFlags;
        SIZE_T InternalBufferCapacityBytes;
        SIZE_T MinimumSizeForCompression;
        FLOAT AvgCompressedSizeFactor;
        FLOAT MaxCacheDataSizeGB;
        LONG64 EntryCount;
        LONG64 AllocatedBytes;
        LONG64 CacheHits;
        LONG64 CacheMisses;
        LONG64 MaxCacheEntries;
        DWORD CacheExtentCount;
        DWORD CacheSegmentCount;
        LONG64 PerSegmentEntryCount[LMQ_SEGMENTEDCACHE_MAX_SEGMENTS];

    } LMQ_SEGMENTEDCACHEMETRICS;

``CacheSegmentCount`` is the number of segments. ``PerSegmentEntryCount``
holds the number of entries in each segment, from index 0 to
``CacheSegmentCount - 1``. The other elements are zero. Use these counts to
check the key distribution across the segments. The cache fills
``EntryCount`` and ``PerSegmentEntryCount`` only with
``LMQ_CACHEFLAGS_MAINTAIN_METRICS``.

Functions
=========

.. c:function:: LMQAPI LmqCreateSegmentedCache(PCLMQ_CACHEPARAMETERS Parameters, LMQ_SEGMENTEDCACHE_KEYTYPE KeyType, BYTE KeyWordOffset, WORD Segments, PLMQ_SEGMENTEDCACHE Cache)

    Creates a segmented cache. Each segment has its own capacity and
    replacement policy. The selected key bits distribute entries across
    those capacities, as specified by KeyWordOffset and Segments below.

    :param Parameters: An optional pointer to an LMQ_CACHEPARAMETERS structure. MaxCacheEntries must be at least Segments. The cache divides MaxCacheEntries and MaxCacheDataSizeGB equally among the segments; the last segment also receives the remainder of the entries. If null, each segment uses the default values of LmqCreateCache(), with 1,024 entries for each segment.

    :param KeyType: LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122 or LMQ_SEGMENTEDCACHE_KEYTYPE_USER_DEFINED.

    :param KeyWordOffset: The index of the 16-bit word of the key that selects the segment, from 0 to 7. With LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122, it must be 0.

    :param Segments: The number of segments, a power of two from 2 to LMQ_SEGMENTEDCACHE_MAX_SEGMENTS (1,024). A value that is not a power of two, or that is above the maximum, returns E_INVALIDARG. The cache uses log2(Segments) low bits of the selected word.

    :param Cache: A pointer to a variable that receives the cache handle. On failure, the variable receives null. Destroy the cache with LmqDestroySegmentedCache().

    The function returns S_OK on success. It returns E_INVALIDARG in these conditions:

    - The KeyType, KeyWordOffset, or Segments value is incorrect.
    - The MaxCacheEntries value is smaller than Segments.
    - A parameter has one of the incorrect values listed for LmqCreateCache().

    It can also return the other errors of LmqCreateCache().

    .. note:: The selected bits must have a uniform distribution. If they do not, some segments evict entries when other segments have free entries. Bytes 7 and 8 of an RFC 4122 key contain fixed bits.

.. code:: cpp

    LMQ_CACHEPARAMETERS Parameters = { 0 };

    Parameters.ParametersSize = sizeof(Parameters);
    Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
    Parameters.MaxCacheEntries = 1024 * 1024;
    Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;

    LMQ_SEGMENTEDCACHE Cache;

    HRESULT hr = LmqCreateSegmentedCache(&Parameters,
                                         LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
                                         0,  // Must be 0 for RFC 4122 keys.
                                         16, // Segments.
                                         &Cache);

.. c:function:: LMQAPI LmqClearSegmentedCache(LMQ_SEGMENTEDCACHE Cache, BOOL RemoveExtents)

    Removes all entries from all segments. The cache stays available.

    :param Cache: The cache to clear. The function releases the data as LmqClearCache() does.

    :param RemoveExtents: TRUE to remove the extents added with LmqAdvSegmentedCacheAddExtent(). FALSE keeps all extents.

    .. note:: The eviction callback rules of LmqClearCache() apply.

.. code:: cpp

    HRESULT hr = LmqClearSegmentedCache(Cache,
                                        FALSE); // Keep the extents.

.. c:function:: LMQAPI LmqDestroySegmentedCache(PLMQ_SEGMENTEDCACHE Cache)

    Removes all entries from all segments, then destroys the cache.

    :param Cache: A pointer to the cache handle. The function sets the handle to null.

    .. note:: Call this function exactly once for each cache. Make sure that no other thread uses the cache during and after the call.

.. code:: cpp

    HRESULT hr = LmqDestroySegmentedCache(&Cache);

.. c:function:: LMQAPI LmqGetSegmentedCacheMetrics(LMQ_SEGMENTEDCACHE Cache, PLMQ_SEGMENTEDCACHEMETRICS Metrics)

    Gets the metrics of a segmented cache.

    :param Cache: The cache to query.

    :param Metrics: A pointer to an LMQ_SEGMENTEDCACHEMETRICS structure that receives the metrics. Set MetricsSize to sizeof(LMQ_SEGMENTEDCACHEMETRICS) before the call. Another value returns E_INVALIDARG.

.. code:: cpp

    LMQ_SEGMENTEDCACHEMETRICS Metrics = { 0 };

    Metrics.MetricsSize = sizeof(Metrics);

    HRESULT hr = LmqGetSegmentedCacheMetrics(Cache,
                                             &Metrics);

.. c:function:: LMQAPI LmqAddSegmentedCacheEntry(LMQ_SEGMENTEDCACHE Cache, PCLMQ_KEY Key, PCVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, WORD EntryFlags, FLOAT TTLSec)

    Adds an entry to the segment of its key. The new entry replaces an entry
    with the same key. If the segment is full, the cache evicts the least
    recently used entry of that segment.

    :param Cache: The cache to add the entry to.

    :param Key: A pointer to the 16-byte key of the entry.

    :param Data: The data or object pointer, as for LmqAddCacheEntry().

    :param DataSize: The size of the data, as for LmqAddCacheEntry(). In an IUnknown cache, sizeof(IUnknown*).

    :param AdditionalEntropy: An optional pointer to 16 bytes of entropy for an encrypted data cache.

    :param EntryFlags: LMQ_CACHEENTRY_FLAGS_NONE, LMQ_CACHEENTRY_FLAGS_SLIDING_TTL, or LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL. The TTL flags require LMQ_CACHEFLAGS_USE_TTL_EVICTION.

    :param TTLSec: The time-to-live of the entry in seconds, as for LmqAddCacheEntry().

    The function returns the codes of LmqAddCacheEntry().

.. code:: cpp

    HRESULT hr = LmqAddSegmentedCacheEntry(Cache,
                                           &Key,
                                           Data,
                                           DataSize,
                                           LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                           LMQ_CACHEENTRY_FLAGS_NONE,
                                           0.0f);

.. c:function:: LMQAPI LmqAddSegmentedCacheEntryFromCallback(LMQ_CACHE Cache, LMQ_CACHECOOKIE Cookie, PCVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, WORD EntryFlags, FLOAT TTLSec)

    Fills the missing entry from a cache-miss callback of a segmented cache.
    Call this function only from the callback, and only when IsCacheEviction
    is FALSE.

    :param Cache: The Cache value that the callback received. It is the LMQ_CACHE handle of the segment, not the LMQ_SEGMENTEDCACHE handle.

    :param Cookie: The Cookie value that the callback received.

    :param Data: The data of the entry, as for LmqAddCacheEntry().

    :param DataSize: The size of the data, as for LmqAddCacheEntry().

    :param AdditionalEntropy: An optional pointer to 16 bytes of entropy for an encrypted data cache.

    :param EntryFlags: The entry flags, as for LmqAddCacheEntry(). The TTL flags require LMQ_CACHEFLAGS_USE_TTL_EVICTION.

    :param TTLSec: The time-to-live of the entry in seconds.

    The function returns the codes of LmqAddCacheEntryFromCallback(). If the function fails, the cookie stays valid.

.. code:: cpp

    //
    // In the callback, when IsCacheEviction is FALSE.
    //

    HRESULT hr = LmqAddSegmentedCacheEntryFromCallback(Cache, // From the callback.
                                                       Cookie,
                                                       Record,
                                                       RecordSize,
                                                       LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                                       LMQ_CACHEENTRY_FLAGS_NONE,
                                                       0.0f);

.. c:function:: LMQAPI LmqRemoveSegmentedCacheEntry(LMQ_SEGMENTEDCACHE Cache, PCLMQ_KEY Key)

    Removes an entry from a segmented cache.

    :param Cache: The cache to remove the entry from.

    :param Key: A pointer to the 16-byte key of the entry.

    The function returns S_OK if it removed the entry, and HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if the cache does not have the key.

.. code:: cpp

    HRESULT hr = LmqRemoveSegmentedCacheEntry(Cache,
                                              &Key);

.. c:function:: LMQAPI LmqLookupSegmentedCacheEntry(LMQ_SEGMENTEDCACHE Cache, PCLMQ_KEY Key, PSIZE_T DataSize)

    Finds an entry and gets the buffer size necessary to retrieve it.

    :param Cache: The cache to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param DataSize: An optional pointer to a variable that receives the necessary buffer size, as for LmqLookupCacheEntry().

    The function returns the codes of LmqLookupCacheEntry().

.. code:: cpp

    SIZE_T DataSize;

    HRESULT hr = LmqLookupSegmentedCacheEntry(Cache,
                                              &Key,
                                              &DataSize);

.. c:function:: LMQAPI LmqRetrieveSegmentedCacheEntry(LMQ_SEGMENTEDCACHE Cache, PCLMQ_KEY Key, PVOID Data, PSIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, PVOID CacheMissContext)

    Finds an entry and copies its data. With
    LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS, the cache calls the callback to
    fill a missing or expired entry.

    :param Cache: The cache to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param Data: A pointer to the output buffer, or null to get the necessary size, as for LmqRetrieveCacheEntry().

    :param DataSize: A pointer to the size variable, as for LmqRetrieveCacheEntry(). On a miss, it holds zero.

    :param AdditionalEntropy: An optional pointer to the 16 bytes of entropy that were supplied when the entry was added.

    :param CacheMissContext: An optional value that the cache passes to the cache-miss callback.

    The function returns the codes of LmqRetrieveCacheEntry(), and supports the same size query.

.. code:: cpp

    BYTE Buffer[1024];
    SIZE_T DataSize = sizeof(Buffer);

    HRESULT hr = LmqRetrieveSegmentedCacheEntry(Cache,
                                                &Key,
                                                Buffer,
                                                &DataSize,
                                                LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                                nullptr); // No cache-miss context.

.. c:function:: LMQAPI LmqRetrieveSegmentedCacheEntryFromCallback(LMQ_CACHE Cache, LMQ_CACHECOOKIE Cookie, PVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy)

    Copies the data of an entry from an eviction callback of a segmented
    cache. Call this function only from the callback, and only when
    IsCacheEviction is TRUE.

    :param Cache: The Cache value that the callback received. It is the LMQ_CACHE handle of the segment, not the LMQ_SEGMENTEDCACHE handle.

    :param Cookie: The Cookie value that the callback received.

    :param Data: A pointer to the buffer that receives the data, as for LmqRetrieveCacheEntryFromCallback().

    :param DataSize: The size of the buffer in bytes. Pass the DataSize value that the callback received.

    :param AdditionalEntropy: An optional pointer to the 16 bytes of entropy that were supplied when the entry was added.

    The function returns the codes of LmqRetrieveCacheEntryFromCallback(). If the function fails, the cookie stays valid.

.. code:: cpp

    //
    // In the callback, when IsCacheEviction is TRUE.
    //

    HRESULT hr = LmqRetrieveSegmentedCacheEntryFromCallback(Cache, // From the callback.
                                                            Cookie,
                                                            SaveBuffer,
                                                            DataSize,
                                                            LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY);

.. c:function:: LMQAPI LmqAdvSegmentedCacheMemAlloc(LMQ_SEGMENTEDCACHE Cache, PVOID* DataPointerAddress, SIZE_T DataSize)

    Allocates a buffer to carry data to a segmented cache.

    :param Cache: The cache that receives the data.

    :param DataPointerAddress: A pointer to a variable that receives the buffer pointer, or null on failure.

    :param DataSize: The size of the buffer in bytes.

    The function returns S_OK on success, or an out-of-memory error. The ownership rules of LmqAdvCacheMemAlloc() apply.

.. code:: cpp

    PVOID Buffer;

    HRESULT hr = LmqAdvSegmentedCacheMemAlloc(Cache,
                                              &Buffer,
                                              DataSize);

.. c:function:: LMQAPI LmqAdvSegmentedCacheMemFree(LMQ_SEGMENTEDCACHE Cache, PVOID* DataPointerAddress)

    Frees a buffer allocated with LmqAdvSegmentedCacheMemAlloc().

    :param Cache: The cache that was given to LmqAdvSegmentedCacheMemAlloc().

    :param DataPointerAddress: A pointer to the variable that holds the buffer pointer. The function frees the buffer and sets the variable to null.

    .. note:: Do not free a buffer that a successful addition transferred to the cache with LMQ_CACHE_TRANSFER_CACHE_MEMORY_OWNERSHIP.

.. code:: cpp

    HRESULT hr = LmqAdvSegmentedCacheMemFree(Cache,
                                             &Buffer);

.. c:function:: LMQAPI LmqAdvSegmentedCacheAddExtent(LMQ_SEGMENTEDCACHE Cache, ULONG NewExtentSizeEntries)

    Adds entries to each segment of a segmented cache and keeps the existing
    entries.

    :param Cache: The cache to extend.

    :param NewExtentSizeEntries: The total number of entries to add. It must be a multiple of the number of segments. The cache adds an equal part to each segment.

    The function returns S_OK on success, E_INVALIDARG if NewExtentSizeEntries is not a nonzero multiple of the number of segments, or an out-of-memory error. If the extension of a segment fails, the segments extended before it keep their new extents.

.. code:: cpp

    HRESULT hr = LmqAdvSegmentedCacheAddExtent(Cache,
                                               16 * 4096); // 4,096 entries for each of 16 segments.

.. seealso::

   * :doc:`../guide/caching`
     for choosing between a regular cache and a segmented cache.
   * :doc:`../guide/tutorial-secure-cache`
     for the limits of encrypted entries and an example with additional
     entropy.
