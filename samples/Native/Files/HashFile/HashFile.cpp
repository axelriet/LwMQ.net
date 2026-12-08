/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    HashFile.cpp

Abstract:

    File size queries and SHA-256 hashing of a caller-selected file.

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

#include <api-lwmq-files.h>

#pragma comment(lib, "advapi32.lib")

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nHashFile 1.0 - LwMQ File Hash Demo.\n\n");

    if (Argc != 2)
    {
        printf("Usage: HashFile <file>\n");

        return 1;
    }

    HCRYPTPROV Provider{};

    if (!CryptAcquireContextW(&Provider,
                              nullptr,
                              nullptr,
                              PROV_RSA_AES,
                              CRYPT_VERIFYCONTEXT))
    {
        PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

        return 1;
    }

    BYTE Hash[32]{};
    UINT32 HashSize{ sizeof(Hash) };
    ULONGLONG FileSize{};

    const HRESULT hr{ LOG_IF_FAILED(LmqHashFile(Argv[1],
                                                Provider,
                                                CALG_SHA_256,
                                                &Hash[0],
                                                &HashSize,
                                                &FileSize)) };

    const bool HashSucceeded{ SUCCEEDED(hr) };

    if (!CryptReleaseContext(Provider,
                             0))
    {
        PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

        return 1;
    }

    if (!HashSucceeded)
    {
        CHECK(hr);
    }

    printf("Size: %llu bytes\nSHA-256: ",
           FileSize);

    if (HashSize > sizeof(Hash))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    const BYTE* HashByte{ &Hash[0] };

    for (UINT32 Index = 0; Index < HashSize; Index++)
    {
        printf("%02x",
               *HashByte++);
    }

    printf("\n");

    return 0;
}
