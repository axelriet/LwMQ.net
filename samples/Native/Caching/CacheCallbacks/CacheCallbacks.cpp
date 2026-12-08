/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CacheCallbacks.cpp

Abstract:

    Read-through and write-behind cache callbacks, lookups, removal,
    clearing, and metrics.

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
#include <api-lwmq-hash.h>

//
// The backing store stands in for a database or a file. On a cache miss,
// the callback reads the record from the store: this is read-through. When
// an entry leaves the cache, the callback writes the cached value to the
// store: this is write-behind. This sample uses the cache from one thread.
// A concurrent application protects its store with a lock.
//

constexpr ULONG MAX_RECORDS{ 64 };
constexpr ULONG DEFAULT_RECORDS{ 8 };
constexpr ULONG DEFAULT_SLOTS{ 4 };
constexpr SIZE_T RECORD_CAPACITY{ 64 };

struct STORE_RECORD
{
    LMQ_KEY Key;
    CHAR Text[RECORD_CAPACITY];     // A zero-terminated string.
    SIZE_T TextSize;                // Includes the terminator.
};

struct BACKING_STORE
{
    STORE_RECORD Records[MAX_RECORDS];
    ULONG RecordCount;
    DWORD MainThreadId;
    ULONG Fills;                    // Entries filled on a cache miss.
    ULONG WriteBacks;               // Values written back on an eviction.
    ULONG OtherThreadCallbacks;     // Callbacks that ran on another thread.
    SIZE_T LastMissBufferSize;      // The DataSize of the last cache miss.
    UINT64 LastMissRequest;         // The CacheMissContext of the last cache miss.
    const STORE_RECORD* LastWriteBack;
};

static
HRESULT
FindRecord (
    _In_ BACKING_STORE* Store,
    _In_ PCLMQ_KEY Key,
    _Outptr_ STORE_RECORD** Record
    ) noexcept

/*++

Routine Description:

    Finds a backing-store record by its cache key.

Arguments:

    Store  - Supplies the backing store.

    Key    - Supplies the cache key of the record to find.

    Record - Receives the matching backing-store record.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Record = nullptr;

    for (ULONG Index = 0; Index < Store->RecordCount; Index++)
    {
        STORE_RECORD* Candidate{ &Store->Records[0] + Index };

        if ((Candidate->Key.QWord0 == Key->QWord0) && (Candidate->Key.QWord1 == Key->QWord1))
        {
            *Record = Candidate;

            return S_OK;
        }
    }

    RETURN_WIN32(ERROR_NOT_FOUND);
}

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
    ) noexcept

/*++

Routine Description:

    Loads a backing-store record on a cache miss or writes it back on
    eviction.

Arguments:

    Cache               - Supplies the cache handle.

    Cookie              - Supplies the cache callback cookie.

    Key                 - Supplies the key of the missed or evicted entry.

    DataSize            - Supplies the data size in bytes.

    CacheContext        - Supplies the context registered with the cache.

    CacheMissContext    - Supplies the caller's context for the cache miss.

    IsCacheEviction     - Specifies whether this invocation is an eviction
                          notification.

    CacheErrorOnFailure - Receives a flag indicating whether to cache a
                          failed retrieval.

    FailureEntryFlags   - Receives the flags for an entry that caches a
                          failure.

    FailureTTLSec       - Receives the lifetime of a cached failure in
                          seconds.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure. The cache ignores the result of
    an eviction callback.

--*/

{
    //
    // The cache calls this function on the thread that caused the miss or
    // the eviction, and waits for it to return. The function can call
    // LmqAddCacheEntryFromCallback() on a miss, and
    // LmqRetrieveCacheEntryFromCallback() on an eviction, with the Cookie
    // of this call. It calls no other cache function. The cookie is not
    // valid after the function returns.
    //

    const auto Store{ static_cast<BACKING_STORE*>(CacheContext) };

    RETURN_HR_IF_NULL(E_INVALIDARG,
                      Store);

    if (GetCurrentThreadId() != Store->MainThreadId)
    {
        Store->OtherThreadCallbacks++;
    }

    //
    // The three failure options apply to a cache miss only. Their default,
    // FALSE, keeps nothing in the cache when the callback fails: the next
    // retrieval of the key calls the callback again. TRUE keeps the failure
    // as a cached error, with the given entry flags and TTL.
    //

    if (CacheErrorOnFailure != nullptr)
    {
        *CacheErrorOnFailure = FALSE;
    }

    if (FailureEntryFlags != nullptr)
    {
        *FailureEntryFlags = LMQ_CACHEENTRY_FLAGS_NONE;
    }

    if (FailureTTLSec != nullptr)
    {
        *FailureTTLSec = 0.0f;
    }

    STORE_RECORD* Record{};

    RETURN_IF_FAILED(FindRecord(Store,
                                &Key,
                                &Record));

    if (IsCacheEviction)
    {
        //
        // Write-behind. DataSize is the size of the buffer necessary to
        // retrieve the entry. Pass the same value, with a buffer of at
        // least that size: the cache writes exactly DataSize bytes. A
        // smaller value fails with E_NOT_SUFFICIENT_BUFFER, and the cookie
        // stays valid for another call. A larger value is not valid: the
        // cache writes the size of the entry and does not report it. The
        // return value of an eviction callback has no effect: the cache
        // evicts the entry in all cases.
        //

        RETURN_HR_IF_MSG(E_NOT_SUFFICIENT_BUFFER,
                         DataSize > sizeof(Record->Text),
                         "The cached value does not fit the store record.");

        RETURN_IF_FAILED(LmqRetrieveCacheEntryFromCallback(Cache,
                                                           Cookie,
                                                           &Record->Text[0],
                                                           DataSize,
                                                           LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY));

        Record->TextSize = DataSize;
        Store->WriteBacks++;
        Store->LastWriteBack = Record;

        return S_OK;
    }

    //
    // Read-through. On a miss, DataSize is the size of the buffer that the
    // caller of LmqRetrieveCacheEntry() supplied, and CacheMissContext is
    // the value that the caller passed. The fill supplies the real size of
    // the value. The cache copies the data: the record stays with the store.
    //

    Store->LastMissBufferSize = DataSize;

    if (CacheMissContext != nullptr)
    {
        Store->LastMissRequest = *static_cast<const UINT64*>(CacheMissContext);
    }

    RETURN_IF_FAILED(LmqAddCacheEntryFromCallback(Cache,
                                                  Cookie,
                                                  &Record->Text[0],
                                                  Record->TextSize,
                                                  LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                                  LMQ_CACHEENTRY_FLAGS_NONE,
                                                  0.0f));

    Store->Fills++;

    return S_OK;
}

static
HRESULT
SetRecordText (
    _Inout_ STORE_RECORD* Record,
    _In_ ULONG Index,
    _In_ ULONG Version
    )

/*++

Routine Description:

    Formats the backing-store record text and updates its stored length.

Arguments:

    Record  - Supplies and receives the backing-store record whose text is
              updated.

    Index   - Supplies the zero-based sample index.

    Version - Supplies the version embedded in the record text.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SIZE_T Length{};

    RETURN_IF_FAILED(StringCchPrintfA(&Record->Text[0],
                                      ARRAYSIZE(Record->Text),
                                      "Record %lu, version %lu",
                                      Index,
                                      Version));

    RETURN_IF_FAILED(StringCchLengthA(&Record->Text[0],
                                      ARRAYSIZE(Record->Text),
                                      &Length));

    RETURN_IF_FAILED(SizeTAdd(Length,
                              1,
                              &Record->TextSize));

    return S_OK;
}

static
HRESULT
InitializeStore (
    _Inout_ BACKING_STORE* Store,
    _In_ ULONG RecordCount
    )

/*++

Routine Description:

    Populates the in-memory backing store with the requested number of
    records.

Arguments:

    Store       - Supplies and receives the backing store.

    RecordCount - Supplies the number of records to create.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(E_INVALIDARG,
                 (RecordCount == 0) || (RecordCount > MAX_RECORDS));

    Store->RecordCount = RecordCount;
    Store->MainThreadId = GetCurrentThreadId();

    for (ULONG Index = 0; Index < RecordCount; Index++)
    {
        STORE_RECORD* Record{ &Store->Records[0] + Index };
        CHAR Name[32]{};

        //
        // The key is derived from the record name. Hash-derived keys can
        // collide: LmqMakeRfc4122Key() makes unique keys.
        //

        RETURN_IF_FAILED(StringCchPrintfA(&Name[0],
                                          ARRAYSIZE(Name),
                                          "record-%lu",
                                          Index));

        RETURN_IF_FAILED(LmqStringToKeyA(&Name[0],
                                         ARRAYSIZE(Name),
                                         &Record->Key));

        RETURN_IF_FAILED(SetRecordText(Record,
                                       Index,
                                       1));
    }

    return S_OK;
}

static
HRESULT
Expect (
    _In_ bool Condition,
    _In_ PCSTR Description
    )

/*++

Routine Description:

    Reports a failed verification with the supplied description.

Arguments:

    Condition   - Supplies the condition to verify.

    Description - Supplies the description of the verification.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    if (!Condition)
    {
        printf("Unexpected result: %s.\n",
               Description);

        RETURN_HR_MSG(E_UNEXPECTED,
                      "The sample observed an unexpected cache result.");
    }

    return S_OK;
}

static
constexpr
PCSTR
Plural (
    _In_ ULONG Count
    ) noexcept

/*++

Routine Description:

    Selects a plural suffix for a record count.

Arguments:

    Count - Supplies the number of entries to process.

Return Value:

    PCSTR

    An empty suffix for one record, or "s" otherwise.

--*/

{
    return (Count == 1) ? "" : "s";
}

static
bool
IsOption (
    _In_ PCWSTR Argument,
    _In_ PCWSTR Name
    )

/*++

Routine Description:

    Compares a command-line argument to an option name without regard to
    case.

Arguments:

    Argument - Supplies the command-line argument to examine.

    Name     - Supplies the option name to match.

Return Value:

    bool

    true if the option matches, or false otherwise.

--*/

{
    return CompareStringOrdinal(Argument,
                                -1,
                                Name,
                                -1,
                                TRUE) == CSTR_EQUAL;
}

static
HRESULT
ParseCount (
    _In_ PCWSTR Text,
    _Out_ ULONG* Count
    )

/*++

Routine Description:

    Parses a positive record count within the sample's limit.

Arguments:

    Text  - Supplies the text associated with the operation.

    Count - Receives the parsed record count.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    UINT64 Value{};

    *Count = 0;

    RETURN_IF_FAILED(SampleParsePositiveInteger(Text,
                                                &Value));

    RETURN_HR_IF(E_INVALIDARG,
                 Value > MAX_RECORDS);

    RETURN_IF_FAILED(ULongLongToULong(Value,
                                      Count));

    return S_OK;
}

static
void
PrintUsage (
    VOID
)

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: CacheCallbacks [-records N] [-slots N]\n\n"
           "  -records N  The number of records in the backing store, 1 to %lu. Default: %lu.\n"
           "  -slots N    The number of entries in the cache, 1 to %lu. Default: %lu.\n"
           "  -help, -?   Print this text.\n\n"
           "A store with more records than the cache has slots shows LRU evictions\n"
           "during the first read.\n",
           MAX_RECORDS,
           DEFAULT_RECORDS,
           MAX_RECORDS,
           DEFAULT_SLOTS);
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nCacheCallbacks 1.0 - LwMQ Cache Callbacks Demo.\n\n");

    ULONG Records{ DEFAULT_RECORDS };
    ULONG Slots{ DEFAULT_SLOTS };

    for (int Index = 1; Index < Argc; Index++)
    {
        if (IsOption(Argv[Index],
                     L"-help") || IsOption(Argv[Index],
                                           L"-?"))
        {
            PrintUsage();

            return 0;
        }

        const bool HasValue{ (Index + 1) < Argc };
        HRESULT Parsed{ E_INVALIDARG };

        if (HasValue && IsOption(Argv[Index],
                                 L"-records"))
        {
            Index++;

            Parsed = LOG_IF_FAILED(ParseCount(Argv[Index],
                                              &Records));
        }
        else if (HasValue && IsOption(Argv[Index],
                                      L"-slots"))
        {
            Index++;

            Parsed = LOG_IF_FAILED(ParseCount(Argv[Index],
                                              &Slots));
        }

        if (FAILED(Parsed))
        {
            PrintUsage();

            return 1;
        }
    }

    BACKING_STORE Store{};

    CHECK(InitializeStore(&Store,
                          Records));

    printf("Store: %lu record%s. Cache: %lu slot%s, a cache-miss callback, and an eviction callback.\n\n",
           Records,
           Plural(Records),
           Slots,
           Plural(Slots));

    //
    // The callback flags require a callback, and a callback requires at
    // least one of the flags. The cache passes CacheContext to every call.
    //

    const LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_CALLBACK_ON_CACHE_MISS | LMQ_CACHEFLAGS_CALLBACK_ON_EVICTION | LMQ_CACHEFLAGS_MAINTAIN_METRICS,
        Slots,
        LMQ_CACHE_USER_BUFFER,
        0.0f,
        StoreCallback,
        &Store,
        0.0f
    };

    LMQ_CACHE Cache{};

    CHECK(LmqCreateCache(&Parameters,
                         &Cache));

    //
    // 1. Read every record through the cache. Each retrieval is a miss: the
    //    callback fills the entry, and the retrieval returns the data. When
    //    the cache is full, a fill evicts the least recently used entry, and
    //    the eviction callback writes that value back to the store.
    //

    printf("Reading %lu record%s through the cache.\n",
           Records,
           Plural(Records));

    UINT64 Request{};
    CHAR Value[RECORD_CAPACITY]{};

    for (ULONG Index = 0; Index < Records; Index++)
    {
        const STORE_RECORD* Record{ &Store.Records[0] + Index };
        const ULONG WriteBacks{ Store.WriteBacks };
        SIZE_T Size{ sizeof(Value) };

        Request++;

        CHECK(LmqRetrieveCacheEntry(Cache,
                                    &Record->Key,
                                    &Value[0],
                                    &Size,
                                    LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                    &Request));

        CHECK(Expect((Size == Record->TextSize) && (memcmp(&Value[0],
                                                           &Record->Text[0],
                                                           Size) == 0),
                     "the retrieval returns the record"));

        CHECK(Expect((Store.LastMissBufferSize == sizeof(Value)) && (Store.LastMissRequest == Request),
                     "the callback receives the buffer size and the context of the retrieval"));

        printf("  Request %llu: miss. The callback filled \"%s\" (%zu bytes) from the store.\n",
               Request,
               &Value[0],
               Size);

        if ((Store.WriteBacks != WriteBacks) && (Store.LastWriteBack != nullptr))
        {
            printf("  The cache was full: it evicted \"%s\", and the callback wrote it back.\n",
                   &Store.LastWriteBack->Text[0]);
        }
    }

    const ULONG Evicted{ (Records > Slots) ? (Records - Slots) : 0 };
    const ULONG Cached{ Records - Evicted };

    CHECK(Expect((Store.Fills == Records) && (Store.WriteBacks == Evicted),
                 "every record was filled once, and the cache evicted the oldest entries"));

    printf("\nOn each miss, the callback received the size of the caller's buffer (%zu bytes),\n"
           "not the size of the value, and the address of the request number as CacheMissContext.\n",
           sizeof(Value));

    //
    // 2. Read the cached records again. They are hits: the callback does
    //    not run.
    //

    printf("\nReading the %lu cached record%s again.\n",
           Cached,
           Plural(Cached));

    for (ULONG Index = Evicted; Index < Records; Index++)
    {
        const STORE_RECORD* Record{ &Store.Records[0] + Index };
        SIZE_T Size{ sizeof(Value) };

        CHECK(LmqRetrieveCacheEntry(Cache,
                                    &Record->Key,
                                    &Value[0],
                                    &Size,
                                    LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                    nullptr));

        CHECK(Expect((Size == Record->TextSize) && (memcmp(&Value[0],
                                                           &Record->Text[0],
                                                           Size) == 0),
                     "the retrieval returns the cached record"));
    }

    CHECK(Expect((Store.Fills == Records) && (Store.WriteBacks == Evicted),
                 "a hit does not call the callback"));

    printf("  %lu hit%s. The callback did not run.\n",
           Cached,
           Plural(Cached));

    //
    // 3. Replace the cached value of the last record. The old value leaves
    //    the cache through the eviction callback. The store receives the new
    //    value when the new entry leaves the cache: this is write-behind.
    //

    const STORE_RECORD* Last{ &Store.Records[0] + (Records - 1) };
    STORE_RECORD Updated{ *Last };

    CHECK(SetRecordText(&Updated,
                        Records - 1,
                        2));

    printf("\nReplacing the cached value of the last record with \"%s\".\n",
           &Updated.Text[0]);

    CHECK(LmqAddCacheEntry(Cache,
                           &Last->Key,
                           &Updated.Text[0],
                           Updated.TextSize,
                           LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                           LMQ_CACHEENTRY_FLAGS_NONE,
                           0.0f));

    CHECK(Expect((Store.WriteBacks == Evicted + 1) && (Store.LastWriteBack == Last),
                 "the replaced value leaves the cache through the eviction callback"));

    CHECK(Expect(memcmp(&Last->Text[0],
                        &Updated.Text[0],
                        Updated.TextSize) != 0,
                 "the store keeps the old value until the new value leaves the cache"));

    printf("  The callback wrote the old value back. The store still has \"%s\".\n",
           &Last->Text[0]);

    //
    // 4. A lookup gives the size of the buffer necessary to retrieve an
    //    entry. A lookup of a key that is not cached does not call the
    //    cache-miss callback.
    //

    SIZE_T Needed{};
    LMQ_KEY Unknown{};

    CHECK(LmqLookupCacheEntry(Cache,
                              &Last->Key,
                              &Needed));

    CHECK(Expect(Needed == Updated.TextSize,
                 "a lookup returns the size of the cached value"));

    printf("\nLookup of the last record: %zu bytes are necessary to retrieve it.\n",
           Needed);

    CHECK(LmqStringToKeyA("record-unknown",
                          sizeof("record-unknown"),
                          &Unknown));

    const HRESULT NotCached{ LmqLookupCacheEntry(Cache,
                                                 &Unknown,
                                                 &Needed) };

    CHECK(Expect((NotCached == HRESULT_FROM_WIN32(ERROR_NOT_FOUND)) && (Needed == 0) && (Store.Fills == Records),
                 "a lookup of an unknown key reports ERROR_NOT_FOUND without a callback"));

    printf("Lookup of an unknown key: ERROR_NOT_FOUND. A lookup never calls the cache-miss callback.\n");

    //
    // 5. Remove the last record from the cache. The eviction callback runs
    //    before the cache destroys the entry, and writes the new value back.
    //

    printf("\nRemoving the last record from the cache.\n");

    CHECK(LmqRemoveCacheEntry(Cache,
                              &Last->Key));

    CHECK(Expect((Store.WriteBacks == Evicted + 2) &&
                 (Last->TextSize == Updated.TextSize) &&
                 (memcmp(&Last->Text[0],
                         &Updated.Text[0],
                         Updated.TextSize) == 0),
                 "the removal writes the new value back to the store"));

    const HRESULT Removed{ LmqRemoveCacheEntry(Cache,
                                               &Last->Key) };

    CHECK(Expect(Removed == HRESULT_FROM_WIN32(ERROR_NOT_FOUND),
                 "a second removal reports ERROR_NOT_FOUND"));

    printf("  The callback wrote the new value back. The store now has \"%s\".\n"
           "  A second removal reports ERROR_NOT_FOUND.\n",
           &Last->Text[0]);

    //
    // 6. The metrics. LMQ_CACHEFLAGS_MAINTAIN_METRICS adds work to each
    //    operation: use it during development and measurements. Lookups and
    //    retrievals count as hits or misses. A retrieval that the callback
    //    filled counts as a miss.
    //

    LMQ_CACHEMETRICS Metrics{ sizeof(LMQ_CACHEMETRICS) };

    CHECK(LmqGetCacheMetrics(Cache,
                             &Metrics));

    CHECK(Expect((Metrics.EntryCount == Cached - 1) && (Metrics.MaxCacheEntries == Slots),
                 "the metrics report the cached entries"));

    printf("\nMetrics: %lld of %lld entries in use, %lld hits, %lld misses, %lld bytes allocated outside of the entries.\n"
           "The cache stores values up to %zu bytes in the entry itself, without an allocation.\n",
           Metrics.EntryCount,
           Metrics.MaxCacheEntries,
           Metrics.CacheHits,
           Metrics.CacheMisses,
           Metrics.AllocatedBytes,
           Metrics.InternalBufferCapacityBytes);

    //
    // 7. Clear the cache. The eviction callback runs for each entry while
    //    the cache is locked. The cache stays usable: the next retrieval is
    //    a miss, and the callback fills it from the store.
    //

    printf("\nClearing the cache.\n");

    CHECK(LmqClearCache(Cache,
                        FALSE));

    CHECK(LmqGetCacheMetrics(Cache,
                             &Metrics));

    CHECK(Expect((Store.WriteBacks == Records + 1) && (Metrics.EntryCount == 0),
                 "the clear writes every remaining entry back"));

    printf("  The callback wrote %lu cached value%s back. The cache is empty.\n",
           Cached - 1,
           Plural(Cached - 1));

    const STORE_RECORD* First{ &Store.Records[0] };

    SIZE_T Size{ sizeof(Value) };

    Request++;

    CHECK(LmqRetrieveCacheEntry(Cache,
                                &First->Key,
                                &Value[0],
                                &Size,
                                LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                &Request));

    CHECK(Expect((Store.Fills == Records + 1) &&
                 (Size == First->TextSize) &&
                 (memcmp(&Value[0],
                         &First->Text[0],
                         Size) == 0),
                 "the cache stays usable after a clear"));

    printf("  Request %llu: miss. The callback filled \"%s\" (%zu bytes) from the store.\n",
           Request,
           &Value[0],
           Size);

    //
    // 8. Destroy the cache. The eviction callback runs for the entry that
    //    is still cached. Every value that entered the cache left it
    //    through the eviction callback exactly once.
    //

    printf("\nDestroying the cache.\n");

    CHECK(LmqDestroyCache(&Cache));

    CHECK(Expect((Store.WriteBacks == Records + 2) && (Store.WriteBacks == Store.Fills + 1),
                 "the destruction writes the last entry back"));

    CHECK(Expect(Store.OtherThreadCallbacks == 0,
                 "the callbacks run on the calling thread"));

    printf("  The callback wrote the last entry back.\n\n"
           "%lu fills and 1 addition entered the cache. %lu write-backs left it.\n"
           "All callbacks ran on the calling thread.\n",
           Store.Fills,
           Store.WriteBacks);

    return 0;
}
