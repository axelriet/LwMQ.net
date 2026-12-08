/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    StoreMaintenance.cpp

Abstract:

    Key-value store lookups, size queries, deletions, a sparse backing
    file, and the single-process rule.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

    The backing file is a new file in the temporary folder of
    the user, which the demo deletes unless -keep is given, or
    the file given with -path, which the demo keeps. The
    sparse-file creation flag needs a volume that supports
    sparse files, such as NTFS or ReFS. No elevation is needed.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-storage.h>
#include <api-lwmq-hash.h>

//
// Repeated text compresses well. Random bytes do not.
//

#define SAMPLE_PARAGRAPH "A key-value store keeps each value under a 16-byte key. " \
                         "LZ4 and DEFLATE make a text value smaller. "                \
                         "Random bytes stay as they are. "

//
// The maximum size of the memory map, and the limit of the backing file.
// The store does not reserve it on disk: the file grows as entries are
// written.
//

constexpr SIZE_T MaximumSize{ LMQ_KVSTORE_1GB_MAX_SIZE };

struct STORE_ENTRY
{
    PCSTR Name;
    LMQ_COMPRESSIONTYPE Compression;
    PVOID Data;
    SIZE_T Size;
    LMQ_KEY Key;
};

static
constexpr
PCSTR
CompressionName (
    _In_ LMQ_COMPRESSIONTYPE Compression
    ) noexcept

/*++

Routine Description:

    Returns the display name of the selected store compression algorithm.

Arguments:

    Compression - Supplies the compression algorithm identifier.

Return Value:

    PCSTR

    The display name of the compression algorithm.

--*/

{
    return (Compression == LMQ_COMPRESSION_LZ4) ? "LZ4" : "DEFLATE";
}

static
HRESULT
ExpectResult (
    _In_ HRESULT Actual,
    _In_ HRESULT Expected
    ) noexcept

/*++

Routine Description:

    Checks that an HRESULT matches the expected value.

    An unexpected failure is propagated. An unexpected success becomes
    E_UNEXPECTED.

Arguments:

    Actual   - Supplies the HRESULT returned by the operation.

    Expected - Supplies the expected status code.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(Actual,
                 FAILED(Actual) && (Actual != Expected));

    RETURN_HR_IF(E_UNEXPECTED,
                 Actual != Expected);

    return S_OK;
}

static
HRESULT
AddEntry (
    _In_ LMQ_KVSTORE Store,
    _Inout_ STORE_ENTRY& Entry
    ) noexcept

/*++

Routine Description:

    Adds an entry and reports the compression result for its contents.

    Add an entry, then show what the store keeps. The store runs the same
    compressor: when the compressed form is not smaller than the data, it
    keeps the raw bytes, and a retrieval returns them as they are.

Arguments:

    Store - Supplies the backing store.

    Entry - Supplies and receives the store entry and its test data.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqMakeRfc4122Key(&Entry.Key));

    RETURN_IF_FAILED(LmqAddKvStoreEntry(Store,
                                        &Entry.Key,
                                        Entry.Data,
                                        Entry.Size,
                                        Entry.Compression));

    SIZE_T Capacity{};
    PVOID Scratch{};

    //
    // Twice the size of the data holds the largest output of both
    // compressors for data of 16 bytes or more: LZ4 adds at most 16 bytes
    // plus 1 byte per 255 bytes, and DEFLATE at most 5 bytes per 64 KB.
    //

#pragma warning(suppress: 26447) // The intsafe helpers do not throw; C++ exceptions are disabled.
    RETURN_IF_FAILED(SizeTMult(Entry.Size,
                               2,
                               &Capacity));

    RETURN_IF_FAILED(SampleAllocate(Capacity,
                                    &Scratch));

    SIZE_T CompressedSize{};

    const HRESULT Compressed{ LmqCompressBuffer(Entry.Data,
                                                Entry.Size,
                                                Scratch,
                                                Capacity,
                                                Entry.Compression,
                                                &CompressedSize,
                                                nullptr) };

    RETURN_IF_FAILED(SampleFree(&Scratch));
    RETURN_IF_FAILED(Compressed);

    printf("Added %-14s %5zu bytes; %-7s output %5zu bytes: %s.\n",
           Entry.Name,
           Entry.Size,
           CompressionName(Entry.Compression),
           CompressedSize,
           (CompressedSize < Entry.Size) ? "stored compressed" : "not smaller, stored raw");

    return S_OK;
}

static
HRESULT
RetrieveEntry (
    _In_ LMQ_KVSTORE Store,
    _In_ const STORE_ENTRY& Entry
    ) noexcept

/*++

Routine Description:

    Queries the required size, retrieves the entry, and verifies its
    original data.

    Look up an entry, ask for its size with a null buffer, retrieve it into
    a buffer of that exact size, and compare it with the original data.

Arguments:

    Store - Supplies the backing store.

    Entry - Supplies the store entry and its test data.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SIZE_T Found{};

    RETURN_IF_FAILED(LmqLookupKvStoreEntry(Store,
                                           &Entry.Key,
                                           &Found));

    //
    // A null buffer and a size of zero select the size query. The function
    // returns E_NOT_SUFFICIENT_BUFFER and writes the necessary size, which
    // is the size of the original data, compressed or not.
    //

    SIZE_T Size{};

    RETURN_IF_FAILED(ExpectResult(LmqRetrieveKvStoreEntry(Store,
                                                          &Entry.Key,
                                                          nullptr,
                                                          &Size),
                                  E_NOT_SUFFICIENT_BUFFER));

    RETURN_HR_IF(E_UNEXPECTED,
                 (Size != Found) || (Size != Entry.Size));

    PVOID Buffer{};

    RETURN_IF_FAILED(SampleAllocate(Size,
                                    &Buffer));

    const HRESULT Retrieved{ LmqRetrieveKvStoreEntry(Store,
                                                     &Entry.Key,
                                                     Buffer,
                                                     &Size) };

    bool Verified{ false };

    if (SUCCEEDED(Retrieved))
    {
        Verified = (Size == Entry.Size) && (RtlCompareMemory(Buffer,
                                                             Entry.Data,
                                                             Size) == Size);
    }

    RETURN_IF_FAILED(SampleFree(&Buffer));
    RETURN_IF_FAILED(Retrieved);

    RETURN_HR_IF(E_UNEXPECTED,
                 !Verified);

    printf("Found %-14s lookup %5zu bytes; size query E_NOT_SUFFICIENT_BUFFER, %5zu bytes; retrieved and verified.\n",
           Entry.Name,
           Found,
           Size);

    return S_OK;
}

static
HRESULT
PrintBackingFile (
    _In_z_ PCWSTR Path
    ) noexcept

/*++

Routine Description:

    Prints the backing file's logical size, disk allocation, and sparse
    attribute.

    Print the size of the backing file, the size allocated on disk, and the
    sparse attribute.

Arguments:

    Path - Supplies the path of the store's backing file.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WIN32_FILE_ATTRIBUTE_DATA Attributes{};

    RETURN_IF_WIN32_BOOL_FALSE(GetFileAttributesExW(Path,
                                                    GetFileExInfoStandard,
                                                    &Attributes));

    ULARGE_INTEGER FileSize{};
    ULARGE_INTEGER Allocated{};

    FileSize.LowPart = Attributes.nFileSizeLow;
    FileSize.HighPart = Attributes.nFileSizeHigh;

    //
    // For a sparse file, the function reports the allocated size. The low
    // part can legitimately be INVALID_FILE_SIZE: the last error decides.
    //

    Allocated.LowPart = GetCompressedFileSizeW(Path,
                                               &Allocated.HighPart);

    if (Allocated.LowPart == INVALID_FILE_SIZE)
    {
        RETURN_IF_WIN32_ERROR(GetLastError());
    }

    CHAR Maximum[32]{};
    CHAR Size[32]{};
    CHAR OnDisk[32]{};

    RETURN_IF_FAILED(SampleFormatUnsigned(MaximumSize,
                                          &Maximum[0],
                                          ARRAYSIZE(Maximum)));

    RETURN_IF_FAILED(SampleFormatUnsigned(FileSize.QuadPart,
                                          &Size[0],
                                          ARRAYSIZE(Size)));

    RETURN_IF_FAILED(SampleFormatUnsigned(Allocated.QuadPart,
                                          &OnDisk[0],
                                          ARRAYSIZE(OnDisk)));

    printf("Backing file: %s bytes of a %s-byte maximum; %s bytes allocated on disk; sparse attribute %s.\n",
           &Size[0],
           &Maximum[0],
           &OnDisk[0],
           ((Attributes.dwFileAttributes & FILE_ATTRIBUTE_SPARSE_FILE) != 0) ? "set" : "not set");

    return S_OK;
}

static
HRESULT
CheckSparseFileSupport (
    _In_z_ PCWSTR Path
    ) noexcept

/*++

Routine Description:

    Checks that the volume containing the backing file supports sparse
    files.

    The sparse-file flag needs a volume that supports sparse files. On
    another volume, the open fails. Check the volume first, and name the
    fix.

Arguments:

    Path - Supplies the path of the store's backing file.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Root[MAX_PATH]{};
    DWORD Flags{};

    RETURN_IF_WIN32_BOOL_FALSE(GetVolumePathNameW(Path,
                                                  &Root[0],
                                                  ARRAYSIZE(Root)));

    RETURN_IF_WIN32_BOOL_FALSE(GetVolumeInformationW(&Root[0],
                                                     nullptr,
                                                     0,
                                                     nullptr,
                                                     nullptr,
                                                     &Flags,
                                                     nullptr,
                                                     0));

    if ((Flags & FILE_SUPPORTS_SPARSE_FILES) == 0)
    {
        printf("The volume %ls does not support sparse files, which LMQ_KVSTORE_USE_NTFS_SPARSE_FILE needs.\n"
               "Use -path with a file on an NTFS or ReFS volume.\n",
               &Root[0]);

        RETURN_HR_MSG(HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED),
                      "The volume does not support sparse files.");
    }

    return S_OK;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nStoreMaintenance 1.0 - LwMQ Key-Value Store Maintenance Demo.\n\n");

    PCWSTR PathOption{};

    bool Keep{};

    for (int Index = 1; Index < Argc; Index++)
    {
        if ((CompareStringOrdinal(Argv[Index],
                                  -1,
                                  L"-path",
                                  -1,
                                  FALSE) == CSTR_EQUAL) && ((Index + 1) < Argc))
        {
            PathOption = Argv[++Index];
        }
        else if (CompareStringOrdinal(Argv[Index],
                                      -1,
                                      L"-keep",
                                      -1,
                                      FALSE) == CSTR_EQUAL)
        {
            Keep = true;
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

            if (!Help)
            {
                printf("Invalid option or missing value: %ls\n",
                       Argv[Index]);
            }

            printf("Usage: StoreMaintenance [-path <file>] [-keep]\n"
                   "  -path <file>  Use this backing file and keep it. The default is a new file in the\n"
                   "                temporary folder.\n"
                   "  -keep         Keep the temporary backing file after the demo. The default deletes it.\n"
                   "  -help, -?     Print this text.\n");

            return Help ? 0 : 1;
        }
    }

    WCHAR Path[MAX_PATH]{};

    if (PathOption != nullptr)
    {
        const DWORD Length{ GetFullPathNameW(PathOption,
                                             ARRAYSIZE(Path),
                                             &Path[0],
                                             nullptr) };

        if ((Length == 0) || (Length >= ARRAYSIZE(Path)))
        {
            PRINT_HR((Length == 0) ? HRESULT_FROM_WIN32(GetLastError()) : HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER));

            return 1;
        }
    }
    else
    {
        WCHAR Directory[MAX_PATH]{};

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
    }

    CHECK(CheckSparseFileSupport(&Path[0]));

    LMQ_KVSTORE Store{};

    CHECK(LmqOpenKvStore(&Path[0],
                         LMQ_KVSTORE_USE_NTFS_SPARSE_FILE,
                         MaximumSize,
                         FALSE,
                         &Store));

    printf("Opened %ls as a sparse backing file.\n\n",
           &Path[0]);

    CHAR Text[] = SAMPLE_PARAGRAPH SAMPLE_PARAGRAPH SAMPLE_PARAGRAPH SAMPLE_PARAGRAPH;
    LMQ_ENTROPY Random[256]{};

    for (LMQ_ENTROPY& Block : Random)
    {
        CHECK(LmqMakeEntropy(&Block));
    }

    STORE_ENTRY Entries[]
    {
        { "text/LZ4", LMQ_COMPRESSION_LZ4, &Text[0], sizeof(Text), {} },
        { "text/DEFLATE", LMQ_COMPRESSION_DEFLATE, &Text[0], sizeof(Text), {} },
        { "random/LZ4", LMQ_COMPRESSION_LZ4, &Random[0], sizeof(Random), {} },
        { "random/DEFLATE", LMQ_COMPRESSION_DEFLATE, &Random[0], sizeof(Random), {} }
    };

    for (STORE_ENTRY& Entry : Entries)
    {
        CHECK(AddEntry(Store,
                       Entry));
    }

    //
    // The store holds the backing file until it closes. A second open of the
    // same file, read-only or not, by this process or another one, fails at
    // once with ERROR_SHARING_VIOLATION. It does not wait for the first store
    // to close.
    //

    LMQ_KVSTORE Second{};

    CHECK(ExpectResult(LmqOpenKvStore(&Path[0],
                                      LMQ_KVSTORE_USE_NTFS_SPARSE_FILE,
                                      MaximumSize,
                                      TRUE,
                                      &Second),
                       HRESULT_FROM_WIN32(ERROR_SHARING_VIOLATION)));

    printf("\nA second, read-only open of the backing file failed with ERROR_SHARING_VIOLATION: a store is single-process.\n\n");

    for (const STORE_ENTRY& Entry : Entries)
    {
        CHECK(RetrieveEntry(Store,
                            Entry));
    }

    //
    // A lookup reports a key that was never added as not found.
    //

    LMQ_KEY Absent{};

    CHECK(LmqMakeRfc4122Key(&Absent));

    CHECK(ExpectResult(LmqLookupKvStoreEntry(Store,
                                             &Absent,
                                             nullptr),
                       HRESULT_FROM_WIN32(ERROR_NOT_FOUND)));

    printf("\nA lookup of a key that was never added failed with ERROR_NOT_FOUND.\n");

    //
    // Delete the first entry. A delete of a missing key succeeds: the second
    // delete changes nothing.
    //

    const STORE_ENTRY& Deleted{ Entries[0] };

    CHECK(LmqDeleteKvStoreEntry(Store,
                                &Deleted.Key));

    CHECK(ExpectResult(LmqLookupKvStoreEntry(Store,
                                             &Deleted.Key,
                                             nullptr),
                       HRESULT_FROM_WIN32(ERROR_NOT_FOUND)));

    CHECK(LmqDeleteKvStoreEntry(Store,
                                &Deleted.Key));

    printf("Deleted %s: its lookup failed with ERROR_NOT_FOUND, and a second delete succeeded.\n\n",
           Deleted.Name);

    CHECK(LmqCloseKvStore(&Store));
    CHECK(PrintBackingFile(&Path[0]));

    if (Keep || (PathOption != nullptr))
    {
        printf("The backing file is kept: %ls\n",
               &Path[0]);
    }
    else if (!DeleteFileW(&Path[0]))
    {
        PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

        return 1;
    }

    return 0;
}
