/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    SegCache.cpp

Abstract:

    LwMQ Segmented In-Memory LRU cache demo.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (02-May-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-segmented-cache.h>

#define TINY_PAYLOAD     // Forces small payload, uncomment for 1KB

#define CACHE_SLOTS      (1'024 * 1'024)
#define CACHE_SEGMENTS   (1'024) // [1, 2, 4, 8, ..., 1024]
#define WORKER_THREADS   (32)
#define ITEMS_PER_THREAD (CACHE_SLOTS / WORKER_THREADS)

//
// WORKER_THREADS must divide CACHE_SLOTS in this demo.
//

static_assert(CACHE_SLOTS % WORKER_THREADS == 0);

const CHAR PayloadText[] = "Lorem ipsum dolor sit amet non."
#ifndef TINY_PAYLOAD
                           " Suspendisse maximus vel odio quis ultrices. Sed bibendum "
                           "fringilla sem sit amet porta. Donec tristique tortor cursus, "
                           "ultrices turpis a, finibus tellus. Donec at velit fringilla, "
                           "volutpat nulla ut, ullamcorper risus. Maecenas non tempor "
                           "sapien, feugiat consectetur elit. Nunc sed nibh sed velit "
                           "molestie hendrerit. Sed sollicitudin, ligula vel porta fermentum, "
                           "tortor enim tempor leo, vitae convallis nulla nunc ac ante. Nam "
                           "molestie leo et urna posuere porttitor. Morbi non tincidunt purus, "
                           "quis ultricies neque. Cras sed varius lectus. Morbi dictum risus "
                           "ac neque finibus, vel iaculis odio rhoncus. Vivamus euismod neque "
                           "massa, at efficitur sem sollicitudin id. Integer iaculis odio sed "
                           "diam dignissim, a pulvinar purus scelerisque. Mauris a interdum "
                           "arcu, vitae sodales arcu. Integer ac purus venenatis odio rhoncus "
                           "interdum. Cras pretium maximus dignissim. Nulla sed diam ut risus "
                           "tristique varius at in augue. Mauris nec lectus a est sollicitudin "
                           "imperdiet vel. Maecenas scelerisque eu."
#endif
    ;

HANDLE StartEvent{};

LMQ_KEY Key{};
LMQ_SEGMENTEDCACHE Cache{};

NTSTATUS
NTAPI
InsertThread (
    PVOID Context
    ) noexcept

/*++

Routine Description:

    Waits for the start signal and inserts the entries assigned to this
    thread.

Arguments:

    Context - Supplies the cache, start event, and insertion range for the
              thread.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    //
    // Grab a local copy of the key.
    //

    LMQ_KEY LocalKey{ Key };

    //
    // Wait for the start event.
    //

    CHECK(SampleWait(StartEvent));

    //
    // Insert items.
    //

    SIZE_T StartIndex{};
    SIZE_T EndIndex{};

    //
    // IntSafe reports arithmetic errors through HRESULT and does not throw.
    //

#pragma warning(suppress: 26447)
    CHECK(SizeTMult(reinterpret_cast<UINT_PTR>(Context),
                    ITEMS_PER_THREAD,
                    &StartIndex));
#pragma warning(suppress: 26447)
    CHECK(SizeTAdd(StartIndex,
                   ITEMS_PER_THREAD,
                   &EndIndex));

    for (SIZE_T Index = StartIndex; Index < EndIndex; Index++)
    {
        LocalKey.QWord0 = Index;

        CHECK(LmqAddSegmentedCacheEntry(Cache,
                                        &LocalKey,
                                        &PayloadText[0],
                                        sizeof(PayloadText),
                                        LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                        LMQ_CACHEENTRY_FLAGS_NONE,
                                        0.0f));
    }

    return 0;
}

NTSTATUS
NTAPI
QueryThread (
    PVOID Context
    ) noexcept

/*++

Routine Description:

    Waits for the start signal and retrieves the entries assigned to this
    thread.

Arguments:

    Context - Supplies the cache, start event, and retrieval range for the
              thread.

Return Value:

    NTSTATUS

    The thread exit status.

--*/

{
    //
    // Grab a local copy of the key.
    //

    LMQ_KEY LocalKey{ Key };

    //
    // Wait for the start event.
    //

    CHECK(SampleWait(StartEvent));

    //
    // Retrieve items.
    //

    SIZE_T StartIndex{};
    SIZE_T EndIndex{};

    //
    // IntSafe reports arithmetic errors through HRESULT and does not throw.
    //

#pragma warning(suppress: 26447)
    CHECK(SizeTMult(reinterpret_cast<UINT_PTR>(Context),
                    ITEMS_PER_THREAD,
                    &StartIndex));
#pragma warning(suppress: 26447)
    CHECK(SizeTAdd(StartIndex,
                   ITEMS_PER_THREAD,
                   &EndIndex));

    for (SIZE_T Index = StartIndex; Index < EndIndex; Index++)
    {
        LocalKey.QWord0 = Index;

        SIZE_T DataSize{ sizeof(PayloadText) };
        BYTE RetrievedText[sizeof(PayloadText)]{};

        CHECK(LmqRetrieveSegmentedCacheEntry(Cache,
                                             &LocalKey,
                                             &RetrievedText[0],
                                             &DataSize,
                                             LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                             nullptr));
    }

    return 0;
}

int
main (
    VOID
)
{
    CHAR PayloadBytes[64]{};
    CHAR CacheSlots[64]{};
    CHAR Elapsed[64]{};
    CHAR Rate[64]{};

    CHECK(SampleFormatUnsigned(sizeof(PayloadText),
                               &PayloadBytes[0],
                               ARRAYSIZE(PayloadBytes)));

    CHECK(SampleFormatUnsigned(CACHE_SLOTS,
                               &CacheSlots[0],
                               ARRAYSIZE(CacheSlots)));

    CHAR CacheSegments[64]{};
    CHAR WorkerThreads[64]{};

    CHECK(SampleFormatUnsigned(CACHE_SEGMENTS,
                               &CacheSegments[0],
                               ARRAYSIZE(CacheSegments)));

    CHECK(SampleFormatUnsigned(WORKER_THREADS,
                               &WorkerThreads[0],
                               ARRAYSIZE(WorkerThreads)));

    printf("\nSegCache 1.0 - LwMQ Segmented LRU Cache Demo.\n\n"
           "%s-way Segmented Cache, %s-byte entries.\n"
           "%s slots/insertions/retrievals with %s threads.\n\n"
           "**** You need lots of cores (%u+) to see the FULL effect!\n",
           &CacheSegments[0],
           &PayloadBytes[0],
           &CacheSlots[0],
           &WorkerThreads[0],
           WORKER_THREADS);

    //
    // Create a key that we'll modify later.
    //

    CHECK(LmqMakeRfc4122Key(&Key));

    //
    // Create an event to synchronize the worker's start.
    //

    CHECK(SampleCreateEvent(&StartEvent));

    //
    // Create the segmented LRU data cache.
    //

    constexpr LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_NONE,
        CACHE_SLOTS
    };

    CHECK(LmqCreateSegmentedCache(&Parameters,
                                  LMQ_SEGMENTEDCACHE_KEYTYPE_RFC4122,
                                  0,
                                  CACHE_SEGMENTS,
                                  &Cache));

    //
    // Populate the cache.
    //

    HANDLE Threads[WORKER_THREADS]{};

    SIZE_T InsertThreadIndex{};

    for (HANDLE& Thread : Threads)
    {
        CHECK(SampleCreateThread(InsertThread,
                                 reinterpret_cast<PVOID>(InsertThreadIndex++),
                                 &Thread));
    }

    //
    // Add entries.
    //

    printf("\nInserting %s entries using %d threads.\n",
           &CacheSlots[0],
           WORKER_THREADS);

    UINT64 StartNs = LmqGetTickCountNs();

    CHECK_NT(NtSetEvent(StartEvent,
                        nullptr));

    CHECK(SampleWaitAll(&Threads[0],
                        ARRAYSIZE(Threads)));

    UINT64 ElapsedNs = LmqTimeElapsedNsSince(StartNs);

    for (const HANDLE Thread : Threads)
    {
        CHECK(SampleClose(Thread));
    }

    CHECK_NT(NtClearEvent(StartEvent));

    double Throughput = ((double)CACHE_SLOTS / ElapsedNs * 1'000'000'000.0);

    CHECK(SampleFormatFloat(ElapsedNs / 1'000'000.0,
                            0,
                            &Elapsed[0],
                            ARRAYSIZE(Elapsed)));

    CHECK(SampleFormatFloat(Throughput,
                            0,
                            &Rate[0],
                            ARRAYSIZE(Rate)));

    printf("Elapsed: %s [ms] @ %s multi-threaded insertion/sec.\n\n",
           &Elapsed[0],
           &Rate[0]);

    //
    // Retrieve entries.
    //

    SIZE_T QueryThreadIndex{};

    for (HANDLE& Thread : Threads)
    {
        CHECK(SampleCreateThread(QueryThread,
                                 reinterpret_cast<PVOID>(QueryThreadIndex++),
                                 &Thread));
    }

    printf("Retrieving %s entries using %d threads.\n",
           &CacheSlots[0],
           WORKER_THREADS);

    StartNs = LmqGetTickCountNs();

    CHECK_NT(NtSetEvent(StartEvent,
                        nullptr));

    CHECK(SampleWaitAll(&Threads[0],
                        ARRAYSIZE(Threads)));

    ElapsedNs = LmqTimeElapsedNsSince(StartNs);

    Throughput = ((double)CACHE_SLOTS / ElapsedNs * 1'000'000'000.0);

    CHECK(SampleFormatFloat(ElapsedNs / 1'000'000.0,
                            0,
                            &Elapsed[0],
                            ARRAYSIZE(Elapsed)));

    CHECK(SampleFormatFloat(Throughput,
                            0,
                            &Rate[0],
                            ARRAYSIZE(Rate)));

    printf("Elapsed: %s [ms] @ %s multi-threaded LRU retrieval/sec (%s-byte items @ %.1f GB/sec)\n",
           &Elapsed[0],
           &Rate[0],
           &PayloadBytes[0],
           (Throughput * sizeof(PayloadText)) / (1024.0 * 1024.0 * 1024.0));

    //
    // Cleanup.
    //

    for (const HANDLE Thread : Threads)
    {
        CHECK(SampleClose(Thread));
    }

    CHECK(SampleClose(StartEvent));

    //
    // Done, destroy segmented cache.
    //

    CHECK(LmqDestroySegmentedCache(&Cache));

    return 0;
}
