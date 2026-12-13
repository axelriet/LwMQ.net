****************
LwMQ Caching API
****************

The caching API stores keyed values in memory. Entries can have a
time-to-live (TTL), and the cache removes least recently used (LRU) entries
when it needs capacity. Applications can select compression, encryption,
or both.

A cache-miss callback can supply a missing value. See :doc:`../guide/caching`
for configuration and callback use. For segmented access, see
:doc:`segmented-cache`.

Encryption behavior depends on entry size. Larger entries use authenticated
encryption; small inline entries have no authentication check.
Supply the same ``AdditionalEntropy`` when adding and retrieving an entry.
Authentication failure is reported as
``HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH)``. An incorrect entropy value can
also return unusable data without an authentication error. Do not use
retrieval success alone as an integrity check.

.. note::

    Cache keys are opaque 128-bit values supplied by the application. Use an
    existing identifier, generate a key with ``LmqMakeRfc4122Key()``, or
    derive one with ``LmqStringToKey()`` or ``LmqBytesToKey()``.

    Hash-derived keys can collide. Adding a value with an existing key
    replaces that key's previous value. Select keys that meet the
    application's uniqueness requirements.

Header File
===========

.. code:: cpp

    #include <api-lwmq-cache.h>

Binaries
========

.. code:: cpp

    api-lwmq-cache-1-0.dll

Dependencies
============

.. code:: cpp

    api-lwmq-hash-1-0.dll
    api-lwmq-heap-1-0.dll
    api-lwmq-storage-1-0.dll

Overview
========

Types
-----

.. code:: cpp

    LMQ_CACHE
    LMQ_CACHEPARAMETERS
    LMQ_CACHEMETRICS

In-Memory Cache Functions
-------------------------

Describes the thread-safe in-memory cache API.

Core Cache Functions
^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqCreateCache (
        PCLMQ_CACHEPARAMETERS Parameters,
        PLMQ_CACHE Cache
        );

    LMQAPI
    LmqClearCache (
        LMQ_CACHE Cache,
        BOOL RemoveExtents
        );

    LMQAPI
    LmqDestroyCache (
        PLMQ_CACHE Cache
        );

    LMQAPI
    LmqGetCacheMetrics (
        LMQ_CACHE Cache,
        PLMQ_CACHEMETRICS Metrics
        );

    LMQAPI
    LmqAddCacheEntry (
        LMQ_CACHE Cache,
        PCLMQ_KEY Key,
        PCVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        WORD EntryFlags,
        FLOAT TTLSec
        );

    LMQAPI
    LmqAddCacheEntryFromCallback (
        LMQ_CACHE Cache,
        LMQ_CACHECOOKIE Cookie,
        PCVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        WORD EntryFlags,
        FLOAT TTLSec
        );

    LMQAPI
    LmqRemoveCacheEntry (
        LMQ_CACHE Cache,
        PCLMQ_KEY Key
        );

    LMQAPI
    LmqLookupCacheEntry (
        LMQ_CACHE Cache,
        PCLMQ_KEY Key,
        PSIZE_T DataSize
        );

    LMQAPI
    LmqRetrieveCacheEntry (
        LMQ_CACHE Cache,
        PCLMQ_KEY Key,
        PVOID Data,
        PSIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy,
        PVOID CacheMissContext
        );

    LMQAPI
    LmqRetrieveCacheEntryFromCallback (
        LMQ_CACHE Cache,
        LMQ_CACHECOOKIE Cookie,
        PVOID Data,
        SIZE_T DataSize,
        PCLMQ_ENTROPY AdditionalEntropy
        );

Cache Memory Allocation (Advanced)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqAdvCacheMemAlloc (
        LMQ_CACHE Cache,
        PVOID* DataPointerAddress,
        SIZE_T DataSize
        );

    LMQAPI
    LmqAdvCacheMemFree (
        LMQ_CACHE Cache,
        PVOID* DataPointerAddress
        );

Cache Extents Functions (Advanced)
^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^^

.. code:: cpp

    LMQAPI
    LmqAdvAddCacheExtent (
        LMQ_CACHE Cache,
        ULONG NewExtentSizeEntries
        );

Constants
=========

.. code:: cpp

    //
    // Cache types.
    //

    #define LMQ_CACHETYPE_IUNKNOWN_CACHE             1
    #define LMQ_CACHETYPE_DATA_CACHE                 2

    //
    // Cache flags.
    //

    #define LMQ_CACHEFLAGS_NONE                      0x0000
    #define LMQ_CACHEFLAGS_ENCRYPTED                 0x0010
    #define LMQ_CACHEFLAGS_COMPRESSION_NONE          0x0000
    #define LMQ_CACHEFLAGS_COMPRESSION_DEFLATE       0x0020
    #define LMQ_CACHEFLAGS_COMPRESSION_LZ4           0x0021
    #define LMQ_CACHEFLAGS_COMPRESSION_QAT_DEFLATE   0x0022
    #define LMQ_CACHEFLAGS_MAINTAIN_METRICS          0x0040
    #define LMQ_CACHEFLAGS_USE_TTL_EVICTION          0x0080
    #define LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS    0x0100
    #define LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION      0x0200

    //
    // Memory disposition of the data added to the cache.
    //

    typedef enum
    {
        LMQ_CACHE_USER_BUFFER,
        LMQ_CACHE_USER_BUFFER_FROM_CACHE_MEMORY,
        LMQ_CACHE_TRANSFER_CACHE_MEMORY_OWNERSHIP
    }
    LMQ_CACHE_ADVMEMORYDISPOSITION;

    //
    // Entry flags and constants.
    //

    #define LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY     nullptr

    #define LMQ_CACHEENTRY_FLAGS_NONE                0x0000
    #define LMQ_CACHEENTRY_FLAGS_SLIDING_TTL         0x8000
    #define LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL        0x4000

    //
    // HRESULT_FROM_NT(STATUS_UNSUPPORTED_COMPRESSION)
    //

    #define E_UNSUPPORTEDCOMPRESSION                 (0xd000025f)

The three ``LMQ_CACHEFLAGS_COMPRESSION_*`` values other than
``LMQ_CACHEFLAGS_COMPRESSION_NONE`` are values of one field, not independent
bits. Combine at most one of them with the other flags.

Types
=====

.. c:type:: LMQ_CACHE

    An opaque cache handle. Pass only handles returned by
    LmqCreateCache(). An invalid handle can terminate the calling process.

.. c:type:: LMQ_CACHECOOKIE

    An opaque value that identifies an entry during one callback. It is
    valid only during that callback.

.. c:type:: PLMQ_CACHECALLBACK

    The application callback for cache misses and evictions. Set it in
    LMQ_CACHEPARAMETERS, together with LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS,
    LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION, or both.

.. code:: cpp

    typedef HRESULT(REENTRANT_CALLBACK* PLMQ_CACHECALLBACK) (
        LMQ_CACHE Cache,
        LMQ_CACHECOOKIE Cookie,
        LMQ_KEY Key,
        SIZE_T DataSize,
        PVOID CacheContext,
        PVOID CacheMissContext,
        BOOL IsCacheEviction,
        PBOOL CacheErrorOnFailure,
        PWORD FailureEntryFlags,
        PFLOAT FailureTTLSec
        ) LMQ_NOEXCEPT;

The cache supplies these values to the callback:

* ``Cache``: the handle to pass back to LmqAddCacheEntryFromCallback() or
  LmqRetrieveCacheEntryFromCallback().
* ``Cookie``: the cookie to pass back to the same function.
* ``Key``: the key of the entry.
* ``DataSize``: on a cache miss, the buffer size that the caller of the
  retrieval supplied. The cache uses it as an estimate of the entry size for
  ``MaxCacheDataSizeGB``. On an eviction, the size of the buffer necessary
  to retrieve the entry.
* ``CacheContext``: the ``CacheContext`` value of LMQ_CACHEPARAMETERS.
* ``CacheMissContext``: the ``CacheMissContext`` value of the retrieval
  that caused the call.
* ``IsCacheEviction``: TRUE for an eviction, FALSE for a cache miss.
* ``CacheErrorOnFailure``, ``FailureEntryFlags``, ``FailureTTLSec``: for a
  cache miss only. To keep a failure of the callback as a cached error
  entry, set ``*CacheErrorOnFailure`` to TRUE. Set the entry flags and the
  TTL in the two other variables. Later lookups and retrievals of the key
  return the cached error and do not call the callback, until the cached
  error is evicted. The default is FALSE.

On a cache miss, the cache calls the callback once for a key, also when
several threads retrieve the same key at the same time. The other threads
wait for the result. A failure that the callback returns goes to all of
them. If the callback returns success and leaves the entry empty, the
retrieval fails with ``HRESULT_FROM_WIN32(ERROR_CALLBACK_INVOKE_INLINE)``.
On an eviction, the cache ignores the return value and always evicts the
entry. When a callback fills an entry, other operations on the same key
wait until the fill is complete.

The callback must obey these rules:

* It is reentrant. The cache can call it for many keys at the same time.
* It returns quickly, and it does not raise exceptions.
* It calls only LmqAddCacheEntryFromCallback() on a cache miss, and only
  LmqRetrieveCacheEntryFromCallback() on an eviction. It calls no other
  cache function.
* It uses the cookie only during the call, and it does not keep it.
  A value that is not the cookie of the current call has undefined
  behavior and can terminate the process.

Eviction callbacks and ``IUnknown::Release()`` calls caused by
``LmqClearCache()`` and ``LmqDestroyCache()`` complete within those calls.
Keep them short and follow the callback restrictions above. Code reached
through an object's ``Release()`` must also avoid re-entering this cache.

.. c:struct:: LMQ_CACHEPARAMETERS

    The parameters of a new cache. Pass the structure to LmqCreateCache() or
    LmqCreateSegmentedCache().

.. code:: cpp

    typedef struct _LMQ_CACHEPARAMETERS
    {
        DWORD ParametersSize;
        BYTE CacheType;
        WORD CacheFlags;
        ULONG MaxCacheEntries;
        LMQ_CACHE_ADVMEMORYDISPOSITION AdvMemoryDisposition;
        FLOAT MaxCacheDataSizeGB;
        PLMQ_CACHECALLBACK Callback;
        PVOID CacheContext;
        FLOAT ExpectedAvgCompressedSizeFactor;

    } LMQ_CACHEPARAMETERS;

The fields have these values:

* ``ParametersSize``: ``sizeof(LMQ_CACHEPARAMETERS)``. Other values return
  ``E_INVALIDARG``.
* ``CacheType``: ``LMQ_CACHETYPE_DATA_CACHE`` stores copies of byte buffers.
  ``LMQ_CACHETYPE_IUNKNOWN_CACHE`` stores COM object pointers and manages
  their reference counts. Other values return ``E_INVALIDARG``.
* ``CacheFlags``: zero, or a combination of the cache flags. An IUnknown
  cache does not accept a compression value. A compression value other than
  the three defined values returns ``E_INVALIDARG``.
  ``LMQ_CACHEFLAGS_COMPRESSION_QAT_DEFLATE`` returns
  ``E_UNSUPPORTEDCOMPRESSION`` when the build has no Intel QuickAssist
  Technology (QAT) support, or when the computer has no QAT hardware or
  ``qatzip.dll``. A callback flag without a ``Callback``, and a ``Callback``
  without a callback flag, return ``E_INVALIDARG``.
* ``MaxCacheEntries``: the number of entries in the initial extent, at least
  1. Zero returns ``E_INVALIDARG``. Include memory for cache metadata in
  addition to stored values.
* ``AdvMemoryDisposition``: the memory disposition of added data. See
  LmqAdvCacheMemAlloc(). An IUnknown cache requires
  ``LMQ_CACHE_USER_BUFFER``.
* ``MaxCacheDataSizeGB``: a soft limit on the size of the cached data, in GB,
  without the cache metadata. For a compressed cache, it applies to the
  compressed size. Zero means no limit. A negative, NaN, or infinite value
  returns ``E_INVALIDARG``.
* ``Callback``: the cache-miss and eviction callback, or null.
* ``CacheContext``: a value that the cache passes to the callback.
* ``ExpectedAvgCompressedSizeFactor``: the expected ratio of the compressed
  size to the original size. A size-limited compressed cache with a
  cache-miss callback uses it to estimate the size of a new entry. Zero
  selects the default value, 0.5. A negative, NaN, or infinite value returns
  ``E_INVALIDARG``.

Without a parameter structure, LmqCreateCache() creates a data cache with
1,024 entries, no flags, ``LMQ_CACHE_USER_BUFFER``, no size limit, and no
callback.

``LMQ_CACHEFLAGS_ENCRYPTED`` has these effects:

* An IUnknown cache encodes the stored pointers.
* A data cache encrypts each entry. An entry of up to
  ``InternalBufferCapacityBytes`` (see LMQ_CACHEMETRICS) is stored in the
  cache entry. Encryption is specific to the cache instance. Repeated values
  under the same key and entropy can produce the same stored content. These
  small entries have no authentication check: a wrong
  ``AdditionalEntropy`` or a modified entry can return ``S_OK`` with
  incorrect data.
* A larger entry uses authenticated encryption. A wrong
  ``AdditionalEntropy`` or a modified entry returns
  ``HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH)``. For an entry that is not
  compressed, the function sets the output buffer to zeros. For a
  compressed entry, it does not write the output buffer. The encryption
  overhead adds to the stored size. After 2^64 - 1 encryptions in one cache,
  additions fail with ``HRESULT_FROM_NT(STATUS_INTEGER_OVERFLOW)``. Create
  the cache again to continue.

The encryption keys are in the memory of the process. Code that can read
the process memory can decrypt the entries. The part of the key that the
caller supplies as ``AdditionalEntropy`` for each entry is not in that
memory. For tenant separation, use one cache for each tenant and a
different ``AdditionalEntropy`` for each entry.

.. c:struct:: LMQ_CACHEMETRICS

    The metrics of a cache, from LmqGetCacheMetrics().

.. code:: cpp

    typedef struct _LMQ_CACHEMETRICS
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

    } LMQ_CACHEMETRICS;

The fields have these values:

* ``MetricsSize``: set it to ``sizeof(LMQ_CACHEMETRICS)`` before the call.
* ``CacheType``, ``CacheFlags``: the values given at creation.
* ``InternalBufferCapacityBytes``: the largest entry that the cache stores
  inline for the selected flags. Query this value for each configured cache.
* ``MinimumSizeForCompression``: the cache does not compress smaller entries.
* ``AvgCompressedSizeFactor``: an indication of the ratio of the compressed
  size to the original size. A cache without compression reports 1.0.
* ``MaxCacheDataSizeGB``: the size limit given at creation.
* ``EntryCount``: the number of occupied entries. It requires
  ``LMQ_CACHEFLAGS_MAINTAIN_METRICS``.
* ``AllocatedBytes``: the number of bytes allocated for data stored outside
  of the cache entries. It requires ``LMQ_CACHEFLAGS_MAINTAIN_METRICS`` or a
  nonzero ``MaxCacheDataSizeGB``.
* ``CacheHits``, ``CacheMisses``: the lookup counters. They require
  ``LMQ_CACHEFLAGS_MAINTAIN_METRICS``. Retrievals filled by the cache-miss
  callback count as misses.
* ``MaxCacheEntries``: the total number of entries in all extents.
* ``CacheExtentCount``: the number of extents.

The values can change when the function returns them. Metrics collection
adds work to each cache operation. Set ``LMQ_CACHEFLAGS_MAINTAIN_METRICS``
only when you need the data.

Functions
=========

.. c:function:: LMQAPI LmqCreateCache(PCLMQ_CACHEPARAMETERS Parameters, PLMQ_CACHE Cache)

    Creates an in-memory cache. The function allocates the cache metadata
    for all entries of the initial extent.

    :param Parameters: An optional pointer to an LMQ_CACHEPARAMETERS structure. If null, the function uses the default values.

    :param Cache: A pointer to a variable that receives the cache handle. On failure, the variable receives null. Destroy the cache with LmqDestroyCache().

    The function returns S_OK on success, E_INVALIDARG for an invalid parameter value, E_UNSUPPORTEDCOMPRESSION for an unavailable compression method, or an out-of-memory error.

.. code:: cpp

    LMQ_CACHEPARAMETERS Parameters = { 0 };

    Parameters.ParametersSize = sizeof(Parameters);
    Parameters.CacheType = LMQ_CACHETYPE_DATA_CACHE;
    Parameters.CacheFlags = LMQ_CACHEFLAGS_COMPRESSION_LZ4 |
                            LMQ_CACHEFLAGS_USE_TTL_EVICTION;
    Parameters.MaxCacheEntries = 65535;
    Parameters.AdvMemoryDisposition = LMQ_CACHE_USER_BUFFER;
    Parameters.MaxCacheDataSizeGB = 0.5f;

    LMQ_CACHE Cache;

    HRESULT hr = LmqCreateCache(&Parameters,
                                &Cache);

.. c:function:: LMQAPI LmqClearCache(LMQ_CACHE Cache, BOOL RemoveExtents)

    Removes all entries from a cache. The cache stays available.

    :param Cache: The cache to clear. The function releases the cached data. With LMQ_CACHEFLAGS_ENCRYPTED, it overwrites the data before release. In an IUnknown cache, it releases the object references.

    :param RemoveExtents: TRUE to remove the extents added with LmqAdvAddCacheExtent(). The cache then has the entries of its initial extent only. FALSE keeps all extents.

    .. note:: With LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION, the function calls the eviction callback for each entry before it returns. Follow the callback reentrancy rules. To end the use of a cache, call LmqDestroyCache() directly.

.. code:: cpp

    HRESULT hr = LmqClearCache(Cache,
                               FALSE); // Keep the extents.

.. c:function:: LMQAPI LmqDestroyCache(PLMQ_CACHE Cache)

    Removes all entries from a cache, then destroys the cache.

    :param Cache: A pointer to the cache handle. The function sets the handle to null. The function releases the data as LmqClearCache() does, and calls the eviction callback in the same way.

    .. note:: Call this function exactly once for each cache. Make sure that no other thread uses the cache during and after the call.

.. code:: cpp

    HRESULT hr = LmqDestroyCache(&Cache);

.. c:function:: LMQAPI LmqGetCacheMetrics(LMQ_CACHE Cache, PLMQ_CACHEMETRICS Metrics)

    Gets the metrics of a cache.

    :param Cache: The cache to query.

    :param Metrics: A pointer to an LMQ_CACHEMETRICS structure that receives the metrics. Set MetricsSize to sizeof(LMQ_CACHEMETRICS) before the call. Another value returns E_INVALIDARG.

.. code:: cpp

    LMQ_CACHEMETRICS Metrics = { 0 };

    Metrics.MetricsSize = sizeof(Metrics);

    HRESULT hr = LmqGetCacheMetrics(Cache,
                                    &Metrics);

.. c:function:: LMQAPI LmqAddCacheEntry(LMQ_CACHE Cache, PCLMQ_KEY Key, PCVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, WORD EntryFlags, FLOAT TTLSec)

    Adds an entry to a cache. The new entry replaces an entry with the same
    key. If the cache is full, the cache evicts the least recently used
    entry according to its LRU policy. Larger caches can use approximate
    recent-use order. Applications must accept the eviction of any entry
    when the cache needs capacity.

    :param Cache: The cache to add the entry to.

    :param Key: A pointer to the 16-byte key of the entry.

    :param Data: In a data cache, a pointer to the data to copy into the cache, or null for an entry without data. In an IUnknown cache, the object pointer. The cache adds a reference to the object. The object pointer must not be null. See LMQ_CACHEPARAMETERS.AdvMemoryDisposition for the ownership of the buffer.

    :param DataSize: In a data cache, the size of the data in bytes, at most ULONG_MAX. In an IUnknown cache, sizeof(IUnknown*).

    :param AdditionalEntropy: An optional pointer to 16 bytes of entropy for an encrypted data cache. Supply the same value to retrieve the entry. Pass LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY for none. An IUnknown cache ignores this parameter.

    :param EntryFlags: LMQ_CACHEENTRY_FLAGS_NONE, LMQ_CACHEENTRY_FLAGS_SLIDING_TTL, or LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL. A sliding TTL starts again at each hit. A relative TTL starts when the entry is added. The TTL flags require LMQ_CACHEFLAGS_USE_TTL_EVICTION on the cache.

    :param TTLSec: The time-to-live of the entry in seconds, a finite value of zero or more. Without a TTL flag, it must be zero. The TTL counts elapsed time, and it includes the time that the system spends in sleep or hibernation. A change of the system date or time does not change it.

    The function returns these values:

    - S_OK on success.
    - E_INVALIDARG for incorrect entry flags.
    - E_INVALIDARG for a TTL flag on a cache without LMQ_CACHEFLAGS_USE_TTL_EVICTION, and for a nonzero TTLSec without a TTL flag.
    - E_INVALIDARG for a negative, NaN, or infinite TTLSec.
    - E_INVALIDARG for a DataSize larger than ULONG_MAX, and for a null object pointer in an IUnknown cache.
    - HRESULT_FROM_NT(STATUS_INVALID_BUFFER_SIZE) in an IUnknown cache, for a DataSize other than sizeof(IUnknown*).
    - An out-of-memory, compression, or encryption error.

    .. note:: The cache does not return an expired entry. It removes expired
       entries during later cache operations. A cache-miss callback is called for
       an expired entry. The LRU eviction applies to all entries, also entries
       with a TTL.

.. code:: cpp

    HRESULT hr = LmqAddCacheEntry(Cache,
                                  &Key,
                                  Data,
                                  DataSize,
                                  LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                  LMQ_CACHEENTRY_FLAGS_SLIDING_TTL,
                                  60.0f); // Expires after 60 seconds without a hit.

.. c:function:: LMQAPI LmqAddCacheEntryFromCallback(LMQ_CACHE Cache, LMQ_CACHECOOKIE Cookie, PCVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, WORD EntryFlags, FLOAT TTLSec)

    Fills the missing entry from a cache-miss callback. Call this function
    only from the callback, and only when IsCacheEviction is FALSE.

    :param Cache: The Cache value that the callback received.

    :param Cookie: The Cookie value that the callback received. A cookie from an eviction callback returns E_INVALIDARG.

    :param Data: The data of the entry, as for LmqAddCacheEntry(). The function only reads the data.

    :param DataSize: The size of the data, as for LmqAddCacheEntry().

    :param AdditionalEntropy: An optional pointer to 16 bytes of entropy for an encrypted data cache, as for LmqAddCacheEntry().

    :param EntryFlags: The entry flags, as for LmqAddCacheEntry(). The TTL flags require LMQ_CACHEFLAGS_USE_TTL_EVICTION on the cache.

    :param TTLSec: The time-to-live of the entry in seconds, as for LmqAddCacheEntry().

    The function returns the codes of LmqAddCacheEntry(). If the function fails, the entry stays unfilled and the cookie stays valid: the callback can call the function again.

.. code:: cpp

    //
    // In the callback, when IsCacheEviction is FALSE.
    //

    HRESULT hr = LmqAddCacheEntryFromCallback(Cache,
                                              Cookie,
                                              Record,
                                              RecordSize,
                                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                              LMQ_CACHEENTRY_FLAGS_NONE,
                                              0.0f);

.. c:function:: LMQAPI LmqRemoveCacheEntry(LMQ_CACHE Cache, PCLMQ_KEY Key)

    Removes an entry from a cache. In an IUnknown cache, the function
    releases the object reference.

    :param Cache: The cache to remove the entry from.

    :param Key: A pointer to the 16-byte key of the entry.

    The function returns S_OK if it removed the entry, and HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if the cache does not have the key. An entry can be evicted at any time by other cache operations.

.. code:: cpp

    HRESULT hr = LmqRemoveCacheEntry(Cache,
                                     &Key);

.. c:function:: LMQAPI LmqLookupCacheEntry(LMQ_CACHE Cache, PCLMQ_KEY Key, PSIZE_T DataSize)

    Finds an entry and gets the buffer size necessary to retrieve it.

    :param Cache: The cache to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param DataSize: An optional pointer to a variable that receives the buffer size necessary to retrieve the entry. In an IUnknown cache, the value is sizeof(IUnknown*). For an entry without data, and when the function fails, the value is zero.

    The function returns S_OK if it found the entry, and HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if it did not. An entry that holds a cached callback error returns that error.

    .. note:: A lookup does not call the cache-miss callback. If the callback fills the entry for a concurrent retrieval, the lookup waits for the fill. Other threads can replace or evict the entry after the lookup. Use a larger buffer, or retry the retrieval when the buffer is too small.

.. code:: cpp

    SIZE_T DataSize;

    HRESULT hr = LmqLookupCacheEntry(Cache,
                                     &Key,
                                     &DataSize);

.. c:function:: LMQAPI LmqRetrieveCacheEntry(LMQ_CACHE Cache, PCLMQ_KEY Key, PVOID Data, PSIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy, PVOID CacheMissContext)

    Finds an entry and copies its data. With
    LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS, the cache calls the callback to
    fill a missing or expired entry.

    :param Cache: The cache to search.

    :param Key: A pointer to the 16-byte key of the entry.

    :param Data: In a data cache, a pointer to the buffer that receives the data, or null to get the necessary size. In an IUnknown cache, a pointer to an IUnknown* variable that receives the object pointer. The function adds a reference to the object, and the caller must call Release() once on it.

    :param DataSize: A pointer to a variable. On input, it holds the size of the buffer in bytes. On output, it holds the number of bytes written, or the necessary size when the buffer is too small. On a miss, it holds zero. In an IUnknown cache, the input value must be sizeof(IUnknown*).

    :param AdditionalEntropy: An optional pointer to the 16 bytes of entropy that were supplied when the entry was added. An IUnknown cache ignores this parameter.

    :param CacheMissContext: An optional value that the cache passes to the cache-miss callback.

    The function returns these values:

    - S_OK on success.
    - HRESULT_FROM_WIN32(ERROR_NOT_FOUND) if the entry is not in the cache and the cache has no cache-miss callback.
    - E_NOT_SUFFICIENT_BUFFER (HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER)) for a buffer that is too small. The function writes nothing to the buffer.
    - HRESULT_FROM_NT(STATUS_INVALID_BUFFER_SIZE) in an IUnknown cache, for a DataSize other than sizeof(IUnknown*).
    - A failure of the cache-miss callback, or a cached callback error.
    - A decryption error, or HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH).

    .. note:: To get the necessary buffer size, pass a null Data pointer and set the size variable to zero. The function returns E_NOT_SUFFICIENT_BUFFER and the necessary size, and the entry stays in the cache. With a cache-miss callback, the callback fills a missing entry also for this size query.

.. code:: cpp

    BYTE Buffer[1024];
    SIZE_T DataSize = sizeof(Buffer);

    HRESULT hr = LmqRetrieveCacheEntry(Cache,
                                       &Key,
                                       Buffer,
                                       &DataSize,
                                       LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                       nullptr); // No cache-miss context.

.. c:function:: LMQAPI LmqRetrieveCacheEntryFromCallback(LMQ_CACHE Cache, LMQ_CACHECOOKIE Cookie, PVOID Data, SIZE_T DataSize, PCLMQ_ENTROPY AdditionalEntropy)

    Copies the data of an entry from an eviction callback, before the cache
    destroys the entry. Call this function only from the callback, and only
    when IsCacheEviction is TRUE.

    :param Cache: The Cache value that the callback received.

    :param Cookie: The Cookie value that the callback received. A cookie from a cache-miss callback returns E_INVALIDARG.

    :param Data: A pointer to the buffer that receives the data, or to an IUnknown* variable as for LmqRetrieveCacheEntry(). The caller must call Release() once on a returned object pointer.

    :param DataSize: The size of the buffer in bytes. Pass the DataSize value that the callback received.

    :param AdditionalEntropy: An optional pointer to the 16 bytes of entropy that were supplied when the entry was added.

    The function returns S_OK on success. A buffer that is too small returns E_NOT_SUFFICIENT_BUFFER. The function can also return a cached callback error or a decryption error. If the function fails, the cookie stays valid: the callback can call the function again.

.. code:: cpp

    //
    // In the callback, when IsCacheEviction is TRUE.
    //

    HRESULT hr = LmqRetrieveCacheEntryFromCallback(Cache,
                                                   Cookie,
                                                   SaveBuffer,
                                                   DataSize, // From the callback.
                                                   LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY);

.. c:function:: LMQAPI LmqAdvCacheMemAlloc(LMQ_CACHE Cache, PVOID* DataPointerAddress, SIZE_T DataSize)

    Allocates a buffer to carry data to the cache. Use the buffer only to
    add data to the cache, and free it as soon as possible.

    :param Cache: The cache that receives the data.

    :param DataPointerAddress: A pointer to a variable that receives the buffer pointer, or null on failure.

    :param DataSize: The size of the buffer in bytes.

    The function returns S_OK on success, or an out-of-memory error.

    .. note:: LMQ_CACHEPARAMETERS.AdvMemoryDisposition sets the ownership rules of the buffer, for all additions to the cache:

        * LMQ_CACHE_USER_BUFFER: the caller owns the buffer of each addition. The buffer can come from any allocator. The cache copies the data.

        * LMQ_CACHE_USER_BUFFER_FROM_CACHE_MEMORY: the buffer must come from LmqAdvCacheMemAlloc(). The cache copies the data. The caller frees the buffer with LmqAdvCacheMemFree() after the call, on success and on failure.

        * LMQ_CACHE_TRANSFER_CACHE_MEMORY_OWNERSHIP: the buffer must come from LmqAdvCacheMemAlloc(). A successful LmqAddCacheEntry() or LmqAddCacheEntryFromCallback() transfers the buffer to the cache. After success, the caller must not use or free the buffer. After a failure, the caller still owns the buffer and frees it with LmqAdvCacheMemFree().

.. code:: cpp

    //
    // The cache was created with LMQ_CACHE_TRANSFER_CACHE_MEMORY_OWNERSHIP.
    //

    PVOID Buffer;

    HRESULT hr = LmqAdvCacheMemAlloc(Cache,
                                     &Buffer,
                                     DataSize);

    if (SUCCEEDED(hr))
    {
        //
        // Fill the buffer, then add it as the last step.
        //

        hr = LmqAddCacheEntry(Cache,
                              &Key,
                              Buffer,
                              DataSize,
                              LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                              LMQ_CACHEENTRY_FLAGS_NONE,
                              0.0f);

        if (FAILED(hr))
        {
            LmqAdvCacheMemFree(Cache,
                               &Buffer);
        }

        Buffer = nullptr; // The cache owns it after success.
    }

.. c:function:: LMQAPI LmqAdvCacheMemFree(LMQ_CACHE Cache, PVOID* DataPointerAddress)

    Frees a buffer allocated with LmqAdvCacheMemAlloc().

    :param Cache: The cache that was given to LmqAdvCacheMemAlloc().

    :param DataPointerAddress: A pointer to the variable that holds the buffer pointer. The function frees the buffer and sets the variable to null.

    .. note:: Do not free a buffer that a successful addition transferred to the cache with LMQ_CACHE_TRANSFER_CACHE_MEMORY_OWNERSHIP. The result is undefined.

.. code:: cpp

    HRESULT hr = LmqAdvCacheMemFree(Cache,
                                    &Buffer);

.. c:function:: LMQAPI LmqAdvAddCacheExtent(LMQ_CACHE Cache, ULONG NewExtentSizeEntries)

    Adds entries to a cache and keeps the existing entries. Use it when the
    memory available to the cache increases, for example with Hyper-V Dynamic
    Memory.

    :param Cache: The cache to extend.

    :param NewExtentSizeEntries: The number of entries to add, from 1 to ULONG_MAX. Include memory for their metadata in addition to their stored values.

    The function returns S_OK on success, E_INVALIDARG for zero, or an out-of-memory error.

    .. note:: Each call adds one extent. Select the extent size from the application's expected growth and memory budget. LmqClearCache() with RemoveExtents set to TRUE removes all added extents.

.. code:: cpp

    HRESULT hr = LmqAdvAddCacheExtent(Cache,
                                      65535); // Add 65,535 entries.

.. seealso::

   * :doc:`../guide/tutorial-cache-callbacks`
     for a complete lookup, fill, and eviction example.
   * :doc:`../guide/tutorial-secure-cache`
     for capacity limits, compression, and encrypted entries.
