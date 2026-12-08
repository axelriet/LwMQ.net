/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    SecureCache.cpp

Abstract:

    Encrypted and compressed cache entries with per-entry entropy, a
    data-size quota, an added cache extent, and sliding versus relative TTL.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-cache.h>

#include <PayloadText.inc>

//
// A retrieval with the wrong entropy of an encrypted entry that is stored
// outside of the cache entry fails with this result.
//

#ifndef STATUS_AUTH_TAG_MISMATCH
#define STATUS_AUTH_TAG_MISMATCH ((NTSTATUS)0xC000A002L)
#endif

constexpr HRESULT AuthTagMismatch{ HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH) };

static
HRESULT
PrintMetrics (
    _In_ LMQ_CACHE Cache,
    _In_ PCSTR Label
    )

/*++

Routine Description:

    Queries and prints cache metrics under a display label.

Arguments:

    Cache - Supplies the cache handle.

    Label - Supplies the display label.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LMQ_CACHEMETRICS Metrics{ sizeof(LMQ_CACHEMETRICS) };

    RETURN_IF_FAILED(LmqGetCacheMetrics(Cache,
                                        &Metrics));

    printf("%s: %lld entries in %lld slots and %lu extent(s).\n",
           Label,
           Metrics.EntryCount,
           Metrics.MaxCacheEntries,
           Metrics.CacheExtentCount);

    return S_OK;
}

static
HRESULT
DemonstrateEncryption (
    _In_ WORD CacheFlags,
    _In_ PCSTR CompressionName
    )

/*++

Routine Description:

    Creates an encrypted cache and verifies a round trip with the selected
    compression.

Arguments:

    CacheFlags      - Supplies the flags used to create the cache.

    CompressionName - Supplies the display name of the compression
                      algorithm.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    const LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        CacheFlags,
        16
    };

    LMQ_CACHE Cache{};
    PVOID Buffer{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        LOG_IF_FAILED(SampleFree(&Buffer));

        if (Cache != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyCache(&Cache));
        }
    })};

    LMQ_CACHEMETRICS Metrics{ sizeof(LMQ_CACHEMETRICS) };

    RETURN_IF_FAILED(LmqCreateCache(&Parameters,
                                    &Cache));

    RETURN_IF_FAILED(LmqGetCacheMetrics(Cache,
                                        &Metrics));

    printf("Encrypted %s cache. Entries up to %zu bytes are stored inline. The cache compresses entries of %zu bytes or more, and keeps the result when it is smaller.\n",
           CompressionName,
           Metrics.InternalBufferCapacityBytes,
           Metrics.MinimumSizeForCompression);

    //
    // The additional entropy is part of the key of an encrypted entry. The
    // cache does not keep it: the caller supplies it again for each retrieval.
    //

    LMQ_KEY LargeKey{};
    LMQ_KEY SmallKey{};
    LMQ_ENTROPY Entropy{};
    LMQ_ENTROPY OtherEntropy{};

    RETURN_IF_FAILED(LmqMakeRfc4122Key(&LargeKey));
    RETURN_IF_FAILED(LmqMakeRfc4122Key(&SmallKey));
    RETURN_IF_FAILED(LmqMakeEntropy(&Entropy));
    RETURN_IF_FAILED(LmqMakeEntropy(&OtherEntropy));

    //
    // An entry above the inline capacity is compressed, then encrypted with
    // AES-GCM. The cache stores the authentication tag and the nonce with it.
    //

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     sizeof(PayloadText) <= Metrics.InternalBufferCapacityBytes,
                     "The payload must not fit inline.");

    RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                      &LargeKey,
                                      &PayloadText[0],
                                      sizeof(PayloadText),
                                      &Entropy,
                                      LMQ_CACHEENTRY_FLAGS_NONE,
                                      0.0f));

    RETURN_IF_FAILED(SampleAllocate(sizeof(PayloadText),
                                    &Buffer));

    SIZE_T DataSize{ sizeof(PayloadText) };

    RETURN_IF_FAILED(LmqRetrieveCacheEntry(Cache,
                                           &LargeKey,
                                           Buffer,
                                           &DataSize,
                                           &Entropy,
                                           nullptr));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (DataSize != sizeof(PayloadText)) ||
                     (RtlCompareMemory(Buffer,
                                       &PayloadText[0],
                                       sizeof(PayloadText)) != sizeof(PayloadText)),
                     "The retrieved data does not match the payload.");

    CHAR PayloadBytes[64]{};

    RETURN_IF_FAILED(SampleFormatUnsigned(sizeof(PayloadText),
                                          &PayloadBytes[0],
                                          ARRAYSIZE(PayloadBytes)));

    printf("Added and retrieved a %s-byte entry with the same entropy: the data matches.\n",
           &PayloadBytes[0]);

    //
    // Another entropy is another key. The authentication fails, and the
    // cache returns no data. The entry stays in the cache.
    //

    DataSize = sizeof(PayloadText);

    const HRESULT Wrong{ LmqRetrieveCacheEntry(Cache,
                                               &LargeKey,
                                               Buffer,
                                               &DataSize,
                                               &OtherEntropy,
                                               nullptr) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Wrong != AuthTagMismatch,
                     "Unexpected result 0x%08lx with the wrong entropy.",
                     Wrong);

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     FAILED(LmqLookupCacheEntry(Cache,
                                                &LargeKey,
                                                nullptr)),
                     "The entry left the cache.");

    printf("Retrieval with another entropy: 0x%08lx, HRESULT_FROM_NT(STATUS_AUTH_TAG_MISMATCH). The entry stays in the cache.\n",
           Wrong);

    //
    // An entry that fits inline is encrypted without authentication. The
    // wrong entropy returns S_OK and other bytes: a successful retrieval
    // alone is not an integrity check.
    //

    const CHAR Note[] = "Inline entries are not authenticated.";

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     sizeof(Note) > Metrics.InternalBufferCapacityBytes,
                     "The note must fit inline.");

    RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                      &SmallKey,
                                      &Note[0],
                                      sizeof(Note),
                                      &Entropy,
                                      LMQ_CACHEENTRY_FLAGS_NONE,
                                      0.0f));

    CHAR Retrieved[sizeof(Note)]{};

    DataSize = sizeof(Retrieved);

    RETURN_IF_FAILED(LmqRetrieveCacheEntry(Cache,
                                           &SmallKey,
                                           &Retrieved[0],
                                           &DataSize,
                                           &OtherEntropy,
                                           nullptr));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     RtlCompareMemory(&Retrieved[0],
                                      &Note[0],
                                      sizeof(Note)) == sizeof(Note),
                     "The wrong entropy returned the note.");

    printf("A %zu-byte inline entry retrieved with another entropy: S_OK and other bytes. Success alone is not an integrity check.\n",
           sizeof(Note));

    //
    // AllocatedBytes counts the data stored outside of the cache entries:
    // the compressed and encrypted payload, the 16-byte authentication tag,
    // and the 12-byte nonce. Inline entries count zero bytes.
    //
    // AvgCompressedSizeFactor is an average that starts at
    // ExpectedAvgCompressedSizeFactor, 0.5 by default. With one compressed
    // entry, it is the mean of 0.5 and the real factor of that entry.
    //

    RETURN_IF_FAILED(LmqGetCacheMetrics(Cache,
                                        &Metrics));

    ULONGLONG AllocatedBytes{};
    CHAR Allocated[64]{};

    RETURN_IF_FAILED(LongLongToULongLong(Metrics.AllocatedBytes,
                                         &AllocatedBytes));

    RETURN_IF_FAILED(SampleFormatUnsigned(AllocatedBytes,
                                          &Allocated[0],
                                          ARRAYSIZE(Allocated)));

    const double Factor{ Metrics.AvgCompressedSizeFactor };

    printf("Metrics: %lld entries, %s allocated bytes, average compressed size factor %.2f, %lld hits, %lld misses.\n",
           Metrics.EntryCount,
           &Allocated[0],
           Factor,
           Metrics.CacheHits,
           Metrics.CacheMisses);

    return S_OK;
}

static
HRESULT
DemonstrateQuota (
    VOID
)

/*++

Routine Description:

    Demonstrates the cache's quota with repeated insertions.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // The quota is 32 KB of cached data: four 8 KB blocks. The cache has 16
    // slots, so the quota, and not the slot count, drives the evictions.
    //

    constexpr SIZE_T BlockSize{ 8 * 1'024 };
    constexpr FLOAT QuotaGB{ 32'768.0f / (1'024.0f * 1'024.0f * 1'024.0f) };

    constexpr LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_MAINTAIN_METRICS,
        16,
        LMQ_CACHE_USER_BUFFER,
        QuotaGB
    };

    LMQ_CACHE Cache{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Cache != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyCache(&Cache));
        }
    })};

    RETURN_IF_FAILED(LmqCreateCache(&Parameters,
                                    &Cache));

    printf("\nQuota cache: 16 slots and a 32 KB data quota. Adding eight 8 KB blocks.\n");

    LMQ_KEY Key{};
    const BYTE Block[BlockSize]{};

    RETURN_IF_FAILED(LmqMakeRfc4122Key(&Key));

    //
    // The key is made unique for each block by its first DWORD. From the
    // fifth block on, each addition evicts the least recently used block.
    //

    for (DWORD Index = 1; Index <= 8; Index++)
    {
        Key.DWord0 = Index;

        RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                          &Key,
                                          &Block[0],
                                          sizeof(Block),
                                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                          LMQ_CACHEENTRY_FLAGS_NONE,
                                          0.0f));

        LMQ_CACHEMETRICS Metrics{ sizeof(LMQ_CACHEMETRICS) };

        RETURN_IF_FAILED(LmqGetCacheMetrics(Cache,
                                            &Metrics));

        printf("Block %lu added: entry count %lld, allocated bytes %lld.\n",
               Index,
               Metrics.EntryCount,
               Metrics.AllocatedBytes);
    }

    for (DWORD Index = 1; Index <= 8; Index++)
    {
        Key.DWord0 = Index;

        const HRESULT Found{ LmqLookupCacheEntry(Cache,
                                                 &Key,
                                                 nullptr) };

        const HRESULT Expected{ (Index <= 4) ? HRESULT_FROM_WIN32(ERROR_NOT_FOUND) : S_OK };

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         Found != Expected,
                         "Block %lu: unexpected lookup result 0x%08lx.",
                         Index,
                         Found);
    }

    printf("Blocks 1 to 4 were evicted by the quota. Blocks 5 to 8 are present, and 12 slots are free.\n");

    return S_OK;
}

static
HRESULT
DemonstrateExtents (
    VOID
)

/*++

Routine Description:

    Demonstrates cache growth across extents.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // The cache maintains the EntryCount metric only with
    // LMQ_CACHEFLAGS_MAINTAIN_METRICS. The slot and extent
    // counts are always available.
    //

    constexpr LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_MAINTAIN_METRICS,
        4
    };

    LMQ_CACHE Cache{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Cache != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyCache(&Cache));
        }
    })};

    RETURN_IF_FAILED(LmqCreateCache(&Parameters,
                                    &Cache));

    printf("\nExtents: a cache with 4 slots.\n");

    LMQ_KEY Key{};
    const CHAR Value[] = "A small value, stored inline.";

    RETURN_IF_FAILED(LmqMakeRfc4122Key(&Key));

    //
    // The fifth addition evicts the least recently used entry: the first one.
    //

    for (DWORD Index = 1; Index <= 5; Index++)
    {
        Key.DWord0 = Index;

        RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                          &Key,
                                          &Value[0],
                                          sizeof(Value),
                                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                          LMQ_CACHEENTRY_FLAGS_NONE,
                                          0.0f));
    }

    Key.DWord0 = 1;

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     LmqLookupCacheEntry(Cache,
                                         &Key,
                                         nullptr) != HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                     "Entry 1 was not evicted.");

    RETURN_IF_FAILED(PrintMetrics(Cache,
                                  "After 5 additions, entry 1 was evicted"));

    //
    // An extent adds slots and keeps the entries. Use few large extents.
    // An extent of 31 slots uses exactly one page of metadata.
    //

    RETURN_IF_FAILED(LmqAdvAddCacheExtent(Cache,
                                          31));

    RETURN_IF_FAILED(PrintMetrics(Cache,
                                  "After adding an extent of 31 slots"));

    for (DWORD Index = 6; Index <= 35; Index++)
    {
        Key.DWord0 = Index;

        RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                          &Key,
                                          &Value[0],
                                          sizeof(Value),
                                          LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                          LMQ_CACHEENTRY_FLAGS_NONE,
                                          0.0f));
    }

    Key.DWord0 = 2;

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     FAILED(LmqLookupCacheEntry(Cache,
                                                &Key,
                                                nullptr)),
                     "Entry 2 was evicted.");

    RETURN_IF_FAILED(PrintMetrics(Cache,
                                  "After 30 more additions, no eviction"));

    //
    // LmqClearCache() with RemoveExtents set to TRUE removes the entries and
    // the added extent: the cache has its initial capacity again.
    //

    RETURN_IF_FAILED(LmqClearCache(Cache,
                                   TRUE));

    RETURN_IF_FAILED(PrintMetrics(Cache,
                                  "After LmqClearCache() with RemoveExtents"));

    return S_OK;
}

static
HRESULT
DemonstrateTtl (
    VOID
)

/*++

Routine Description:

    Demonstrates lookup after a cache entry expires.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    constexpr LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_USE_TTL_EVICTION,
        16
    };

    LMQ_CACHE Cache{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Cache != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyCache(&Cache));
        }
    })};

    RETURN_IF_FAILED(LmqCreateCache(&Parameters,
                                    &Cache));

    LMQ_KEY SlidingKey{};
    LMQ_KEY RelativeKey{};
    const CHAR Value[] = "A value with a time-to-live.";

    RETURN_IF_FAILED(LmqMakeRfc4122Key(&SlidingKey));
    RETURN_IF_FAILED(LmqMakeRfc4122Key(&RelativeKey));

    //
    // A sliding TTL starts again at each hit. A relative TTL starts when the
    // entry is added, and the hits do not change it. The ExpiringCache sample
    // waits for one relative expiry. This loop retrieves both entries every
    // 200 ms: the sliding entry stays, the relative entry expires.
    //

    RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                      &SlidingKey,
                                      &Value[0],
                                      sizeof(Value),
                                      LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                      LMQ_CACHEENTRY_FLAGS_SLIDING_TTL,
                                      1.0f));

    RETURN_IF_FAILED(LmqAddCacheEntry(Cache,
                                      &RelativeKey,
                                      &Value[0],
                                      sizeof(Value),
                                      LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                      LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL,
                                      0.5f));

    printf("\nTTL cache: a sliding TTL of 1.0 s and a relative TTL of 0.5 s, one retrieval of each entry every 200 ms.\n");

    const ULONGLONG Start{ GetTickCount64() };
    ULONGLONG RelativeExpiredAfterMs{};

    for (int Iteration = 0; Iteration < 10; Iteration++)
    {
        Sleep(200);

        CHAR Retrieved[sizeof(Value)]{};
        SIZE_T Size{ sizeof(Retrieved) };

        RETURN_IF_FAILED(LmqRetrieveCacheEntry(Cache,
                                               &SlidingKey,
                                               &Retrieved[0],
                                               &Size,
                                               LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                               nullptr));

        Size = sizeof(Retrieved);

        const HRESULT Relative{ LmqRetrieveCacheEntry(Cache,
                                                      &RelativeKey,
                                                      &Retrieved[0],
                                                      &Size,
                                                      LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                                      nullptr) };

        if (Relative != HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            RETURN_IF_FAILED(Relative);
        }
        else if (RelativeExpiredAfterMs == 0)
        {
            RelativeExpiredAfterMs = GetTickCount64() - Start;
        }
    }

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     RelativeExpiredAfterMs == 0,
                     "The relative entry did not expire.");

    printf("The relative entry expired after %llu ms. The sliding entry was found at every retrieval for %llu ms.\n",
           RelativeExpiredAfterMs,
           GetTickCount64() - Start);

    //
    // Without hits, the sliding entry expires too.
    //

    Sleep(1'500);

    const HRESULT Sliding{ LmqLookupCacheEntry(Cache,
                                               &SlidingKey,
                                               nullptr) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Sliding != HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                     "The sliding entry did not expire.");

    printf("After 1,500 ms without a hit, the sliding entry expired too.\n");

    return S_OK;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nSecureCache 1.0 - LwMQ Encrypted, Compressed, and Bounded Cache Demo.\n\n");

    bool UseDeflate{};

    for (int Index = 1; Index < Argc; Index++)
    {
        if (CompareStringOrdinal(Argv[Index],
                                 -1,
                                 L"-deflate",
                                 -1,
                                 FALSE) == CSTR_EQUAL)
        {
            UseDeflate = true;
        }
        else
        {
            const bool Help{ (CompareStringOrdinal(Argv[Index],
                                                   -1,
                                                   L"-help",
                                                   -1,
                                                   FALSE) == CSTR_EQUAL) ||
                             (CompareStringOrdinal(Argv[Index],
                                                   -1,
                                                   L"-?",
                                                   -1,
                                                   FALSE) == CSTR_EQUAL) };

            printf("Usage: SecureCache [-deflate]\n"
                   "  -deflate   Use DEFLATE compression. The default is LZ4.\n"
                   "  -help, -?  Print this text.\n");

            return Help ? 0 : 1;
        }
    }

    //
    // The compression values are one field of the cache flags, not
    // independent bits: combine at most one of them with the other flags.
    //

    constexpr WORD Lz4Flags{ LMQ_CACHEFLAGS_ENCRYPTED | LMQ_CACHEFLAGS_COMPRESSION_LZ4 | LMQ_CACHEFLAGS_MAINTAIN_METRICS };
    constexpr WORD DeflateFlags{ LMQ_CACHEFLAGS_ENCRYPTED | LMQ_CACHEFLAGS_COMPRESSION_DEFLATE | LMQ_CACHEFLAGS_MAINTAIN_METRICS };

    CHECK(DemonstrateEncryption(UseDeflate ? DeflateFlags : Lz4Flags,
                                UseDeflate ? "DEFLATE" : "LZ4"));

    CHECK(DemonstrateQuota());
    CHECK(DemonstrateExtents());
    CHECK(DemonstrateTtl());

    return 0;
}
