/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    KeyValueStore.cpp

Abstract:

    Persistent key-value storage, compression, and read-only reopening.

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

#include <api-lwmq-storage.h>
#include <api-lwmq-hash.h>

#include <api-lwmq-samples-common.h>

int
main (
    VOID
)
{
    printf("\nKeyValueStore 1.0 - LwMQ Persistent Storage Demo.\n\n");

    WCHAR Directory[MAX_PATH]{};
    WCHAR Path[MAX_PATH]{};

    const DWORD Length{ GetTempPathW(ARRAYSIZE(Directory),
                                     &Directory[0]) };

    if ((Length == 0) ||
        (Length >= ARRAYSIZE(Directory)) ||
        (GetTempFileNameW(&Directory[0],
                          L"lmq",
                          0,
                          &Path[0]) == 0))
    {
        PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

        return 1;
    }

    LMQ_KEY Key{};
    LMQ_KVSTORE Store{};
    CHAR Value[] = "A persistent LwMQ value.";

    CHECK(LmqMakeRfc4122Key(&Key));

    CHECK(LmqOpenKvStore(&Path[0],
                         LMQ_KVSTORE_NORMAL,
                         LMQ_KVSTORE_1MB_MAX_SIZE,
                         FALSE,
                         &Store));

    CHECK(LmqAddKvStoreEntry(Store,
                             &Key,
                             &Value[0],
                             sizeof(Value),
                             LMQ_COMPRESSION_LZ4));

    CHECK(LmqCloseKvStore(&Store));

    //
    // The value survives closing the store. Reopen it for read access.
    //

    CHECK(LmqOpenKvStore(&Path[0],
                         LMQ_KVSTORE_NORMAL,
                         LMQ_KVSTORE_1MB_MAX_SIZE,
                         TRUE,
                         &Store));

    CHAR Retrieved[sizeof(Value)]{};
    SIZE_T Size{ sizeof(Retrieved) };

    CHECK(LmqRetrieveKvStoreEntry(Store,
                                  &Key,
                                  &Retrieved[0],
                                  &Size));

    if ((Size != sizeof(Value)) || (memcmp(&Value[0],
                                           &Retrieved[0],
                                           sizeof(Value)) != 0))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("Stored, closed, reopened, and retrieved %zu bytes: %s\n",
           Size,
           &Retrieved[0]);

    CHECK(LmqCloseKvStore(&Store));

    if (!DeleteFileW(&Path[0]))
    {
        PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

        return 1;
    }

    return 0;
}
