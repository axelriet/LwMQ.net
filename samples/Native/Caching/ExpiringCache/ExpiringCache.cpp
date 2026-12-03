/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    ExpiringCache.cpp

Abstract:

    A small data cache with relative expiry and cache-miss handling.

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

#include <api-lwmq-cache.h>
#include <api-lwmq-hash.h>

#include <api-lwmq-samples-common.h>

int
main (
    VOID
)
{
    printf("\nExpiringCache 1.0 - LwMQ Cache Expiration Demo.\n\n");

    constexpr LMQ_CACHEPARAMETERS Parameters
    {
        sizeof(LMQ_CACHEPARAMETERS),
        LMQ_CACHETYPE_DATA_CACHE,
        LMQ_CACHEFLAGS_USE_TTL_EVICTION,
        16
    };

    LMQ_CACHE Cache{};
    LMQ_KEY Key{};
    const CHAR Value[] = "This value expires.";

    CHECK(LmqCreateCache(&Parameters,
                         &Cache));

    CHECK(LmqMakeRfc4122Key(&Key));

    CHECK(LmqAddCacheEntry(Cache,
                           &Key,
                           &Value[0],
                           sizeof(Value),
                           LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                           LMQ_CACHEENTRY_FLAGS_RELATIVE_TTL,
                           0.1f));

    //
    // A relative TTL starts when the entry is added. Reading does not renew it.
    // Expiration is observed on access; it does not require a timer thread.
    //

    const ULONGLONG Start{ GetTickCount64() };
    HRESULT hr{ S_OK };

    do
    {
        CHAR Retrieved[sizeof(Value)]{};
        SIZE_T Size{ sizeof(Retrieved) };

        hr = LmqRetrieveCacheEntry(Cache,
                                   &Key,
                                   &Retrieved[0],
                                   &Size,
                                   LMQ_CACHEENTRY_NO_ADDITIONAL_ENTROPY,
                                   nullptr);

        if (hr == HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
        {
            break;
        }

        CHECK(hr);
        Sleep(10);
    }

    while ((GetTickCount64() - Start) < 5'000);

    CHECK(LmqDestroyCache(&Cache));

    if (hr != HRESULT_FROM_WIN32(ERROR_NOT_FOUND))
    {
        PRINT_HR(HRESULT_FROM_WIN32(WAIT_TIMEOUT));

        return 1;
    }

    printf("The entry expired. A cache miss is an expected result.\n");

    return 0;
}
