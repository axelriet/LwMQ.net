/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CleanupFiles.cpp

Abstract:

    File cleanup by name and age, folder removal, timeouts, cleanup
    counters, file sizes, checksums, and elapsed time between FILETIMEs.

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
#include <api-lwmq-time.h>

#include <winioctl.h>

#pragma comment(lib, "advapi32.lib")

//
// LmqCleanupFiles() and LmqTimeElapsed() count time in 100-nanosecond
// units. Every cleanup below gets a budget of 10 seconds.
//

constexpr UINT64 CLUNKS_PER_SECOND{ 10'000'000 };
constexpr UINT64 CLUNKS_PER_DAY{ 24ULL * 60 * 60 * CLUNKS_PER_SECOND };
constexpr UINT32 CLEANUP_TIMEOUT_MS{ 10'000 };

//
// Reference values for the content "123456789". A checksum is four
// bytes, the most significant byte first.
//

constexpr CHAR CHECK_DATA[]{ "123456789" };
constexpr BYTE CRC32C_REFERENCE[]{ 0xe3, 0x06, 0x92, 0x83 };
constexpr BYTE ZIPCRC_REFERENCE[]{ 0xcb, 0xf4, 0x39, 0x26 };
constexpr BYTE ADLER_REFERENCE[]{ 0x09, 0x1e, 0x01, 0xde };
constexpr BYTE SHA256_REFERENCE[]{ 0x15, 0xe2, 0xb0, 0xd3, 0xc3, 0x38, 0x91, 0xeb, 0xb0, 0xf1, 0xef, 0x60, 0x9e, 0xc4, 0x19, 0x42,
                                   0x0c, 0x20, 0xe3, 0x20, 0xce, 0x94, 0xc6, 0x5f, 0xbc, 0x8c, 0x33, 0x12, 0x44, 0x8e, 0xb2, 0x25 };

//
// The mount point layout of REPARSE_DATA_BUFFER (ntifs.h). A directory
// junction needs only this. The header is the tag, the data length, and
// the reserved field. The data is the four name fields and the path
// buffer, which holds the substitute name, the print name, and their
// terminators.
//

struct MOUNT_POINT_REPARSE_BUFFER
{
    ULONG ReparseTag;
    USHORT ReparseDataLength;
    USHORT Reserved;
    USHORT SubstituteNameOffset;
    USHORT SubstituteNameLength;
    USHORT PrintNameOffset;
    USHORT PrintNameLength;
    WCHAR PathBuffer[2 * MAX_PATH + 8];
};

constexpr SIZE_T REPARSE_HEADER_BYTES{ sizeof(ULONG) + sizeof(USHORT) + sizeof(USHORT) };
constexpr SIZE_T REPARSE_NAME_FIELDS_BYTES{ 4 * sizeof(USHORT) };

//
// The paths of the temporary tree. The parent folder holds the root
// and the junction target. Their names are unique for each run.
//

struct SAMPLE_TREE
{
    WCHAR Parent[MAX_PATH];
    WCHAR RootName[64];
    WCHAR TargetName[64];
    WCHAR Root[MAX_PATH];
    WCHAR Target[MAX_PATH];
    WCHAR Link[MAX_PATH];
    WCHAR CheckFile[MAX_PATH];
};

static
HRESULT
GetParentFolder (
    _In_opt_z_ PCWSTR Selected,
    _Out_writes_z_(Capacity) PWSTR Parent,
    _In_ DWORD Capacity
    ) noexcept

/*++

Routine Description:

    Resolves the selected parent folder or uses the system temporary folder.

Arguments:

    Selected - Supplies the optional parent folder selected by the caller.

    Parent   - Receives the resolved parent path.

    Capacity - Supplies the output capacity.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // LmqCleanupFiles() rejects a path that starts with "." or "..".
    // GetFullPathNameW() makes the selected folder absolute.
    //

    const DWORD Length{ (Selected != nullptr) ? GetFullPathNameW(Selected,
                                                                 Capacity,
                                                                 Parent,
                                                                 nullptr)
                        : GetTempPathW(Capacity,
                                       Parent) };

    RETURN_LAST_ERROR_IF(Length == 0);

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER),
                 Length >= Capacity);

    return S_OK;
}

static
HRESULT
CreateFolder (
    _In_z_ PCWSTR Folder,
    _In_opt_z_ PCWSTR Name
    ) noexcept

/*++

Routine Description:

    Creates a directory at the supplied path or beneath it.

Arguments:

    Folder - Supplies the directory path.

    Name   - Supplies the optional subdirectory name.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Path[MAX_PATH]{};

    RETURN_IF_FAILED(PathCchCombineEx(&Path[0],
                                      ARRAYSIZE(Path),
                                      Folder,
                                      Name,
                                      PATHCCH_NONE));

    RETURN_IF_WIN32_BOOL_FALSE(CreateDirectoryW(&Path[0],
                                                nullptr));

    return S_OK;
}

static
HRESULT
WriteSampleFile (
    _In_ HANDLE File,
    _In_z_ PCSTR Text,
    _In_ UINT64 Age
    )

/*++

Routine Description:

    Writes the sample text and sets the file's last-write time.

Arguments:

    File - Supplies the open file handle.

    Text - Supplies the text associated with the operation.

    Age  - Supplies the sample file age in 100-nanosecond units.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    SIZE_T Length{};
    DWORD Size{};
    DWORD Written{};

    RETURN_IF_FAILED(StringCchLengthA(Text,
                                      STRSAFE_MAX_CCH,
                                      &Length));

    RETURN_IF_FAILED(SizeTToDWord(Length,
                                  &Size));

    RETURN_IF_WIN32_BOOL_FALSE(WriteFile(File,
                                         Text,
                                         Size,
                                         &Written,
                                         nullptr));

    RETURN_HR_IF(E_UNEXPECTED,
                 Written != Size);

    if (Age != 0)
    {
        //
        // Move the last write time into the past. LmqCleanupFiles()
        // compares this time with its own start time.
        //

        FILETIME Now{};
        ULARGE_INTEGER Time{};

        GetSystemTimeAsFileTime(&Now);

        Time.LowPart = Now.dwLowDateTime;
        Time.HighPart = Now.dwHighDateTime;

        RETURN_IF_FAILED(ULongLongSub(Time.QuadPart,
                                      Age,
                                      &Time.QuadPart));

        const FILETIME LastWrite{ Time.LowPart, Time.HighPart };

        RETURN_IF_WIN32_BOOL_FALSE(SetFileTime(File,
                                               nullptr,
                                               nullptr,
                                               &LastWrite));
    }

    return S_OK;
}

static
HRESULT
CreateSampleFile (
    _In_z_ PCWSTR Folder,
    _In_z_ PCWSTR Name,
    _In_z_ PCSTR Text,
    _In_ DWORD Attributes,
    _In_ UINT64 Age
    )

/*++

Routine Description:

    Creates a file with the requested contents, attributes, and age.

Arguments:

    Folder     - Supplies the directory path.

    Name       - Supplies the name of the file to create.

    Text       - Supplies the text associated with the operation.

    Attributes - Supplies the file attributes to apply.

    Age        - Supplies the sample file age in 100-nanosecond units.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Path[MAX_PATH]{};

    RETURN_IF_FAILED(PathCchCombineEx(&Path[0],
                                      ARRAYSIZE(Path),
                                      Folder,
                                      Name,
                                      PATHCCH_NONE));

    const HANDLE File{ CreateFileW(&Path[0],
                                   GENERIC_WRITE,
                                   0,
                                   nullptr,
                                   CREATE_NEW,
                                   Attributes,
                                   nullptr) };

    RETURN_LAST_ERROR_IF(File == INVALID_HANDLE_VALUE);

    const HRESULT Result{ WriteSampleFile(File,
                                          Text,
                                          Age) };

    RETURN_IF_FAILED(SampleClose(File));
    RETURN_IF_FAILED(Result);

    return S_OK;
}

static
HRESULT
CreateJunction (
    _In_z_ PCWSTR Link,
    _In_z_ PCWSTR Target
    )

/*++

Routine Description:

    Creates a directory junction for the cleanup demonstration.

    Create a directory junction. A junction needs no privilege: write access
    to the parent folder is enough. A directory symbolic link needs
    SeCreateSymbolicLinkPrivilege or Developer Mode. LmqCleanupFiles()
    applies the same rules to both.

Arguments:

    Link   - Supplies the path of the junction to create.

    Target - Supplies the directory to which the junction points.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    MOUNT_POINT_REPARSE_BUFFER Buffer{};
    SIZE_T SubstituteChars{};
    SIZE_T SubstituteBytes{};
    SIZE_T PrintOffset{};
    SIZE_T PrintCapacity{};
    SIZE_T PrintBytes{};
    SIZE_T DataBytes{};
    SIZE_T TotalBytes{};
    DWORD InputBytes{};
    DWORD Returned{};
    DWORD Error{};

    //
    // The substitute name is the NT path of the target. The print name
    // is the path as the user sees it.
    //

    RETURN_IF_FAILED(StringCchPrintfW(&Buffer.PathBuffer[0],
                                      ARRAYSIZE(Buffer.PathBuffer),
                                      L"\\??\\%ls",
                                      Target));

    RETURN_IF_FAILED(StringCchLengthW(&Buffer.PathBuffer[0],
                                      ARRAYSIZE(Buffer.PathBuffer),
                                      &SubstituteChars));

    RETURN_IF_FAILED(SizeTMult(SubstituteChars,
                               sizeof(WCHAR),
                               &SubstituteBytes));

    RETURN_IF_FAILED(SizeTAdd(SubstituteChars,
                              1,
                              &PrintOffset));

    RETURN_IF_FAILED(SizeTSub(ARRAYSIZE(Buffer.PathBuffer),
                              PrintOffset,
                              &PrintCapacity));

    RETURN_IF_FAILED(StringCchCopyW(&Buffer.PathBuffer[0] + PrintOffset,
                                    PrintCapacity,
                                    Target));

    RETURN_IF_FAILED(SampleStringBytes(Target,
                                       PrintCapacity,
                                       false,
                                       &PrintBytes));

    RETURN_IF_FAILED(SizeTAdd(SubstituteBytes,
                              sizeof(WCHAR),
                              &DataBytes));

    RETURN_IF_FAILED(SizeTToUShort(DataBytes,
                                   &Buffer.PrintNameOffset));

    RETURN_IF_FAILED(SizeTAdd(DataBytes,
                              PrintBytes,
                              &DataBytes));

    RETURN_IF_FAILED(SizeTAdd(DataBytes,
                              sizeof(WCHAR),
                              &DataBytes));

    RETURN_IF_FAILED(SizeTAdd(DataBytes,
                              REPARSE_NAME_FIELDS_BYTES,
                              &DataBytes));

    RETURN_IF_FAILED(SizeTAdd(DataBytes,
                              REPARSE_HEADER_BYTES,
                              &TotalBytes));

    RETURN_IF_FAILED(SizeTToUShort(DataBytes,
                                   &Buffer.ReparseDataLength));

    RETURN_IF_FAILED(SizeTToUShort(SubstituteBytes,
                                   &Buffer.SubstituteNameLength));

    RETURN_IF_FAILED(SizeTToUShort(PrintBytes,
                                   &Buffer.PrintNameLength));

    RETURN_IF_FAILED(SizeTToDWord(TotalBytes,
                                  &InputBytes));

    Buffer.ReparseTag = IO_REPARSE_TAG_MOUNT_POINT;

    RETURN_IF_WIN32_BOOL_FALSE(CreateDirectoryW(Link,
                                                nullptr));

    const HANDLE Folder{ CreateFileW(Link,
                                     GENERIC_WRITE,
                                     0,
                                     nullptr,
                                     OPEN_EXISTING,
                                     FILE_FLAG_BACKUP_SEMANTICS | FILE_FLAG_OPEN_REPARSE_POINT,
                                     nullptr) };

    if (Folder == INVALID_HANDLE_VALUE)
    {
        Error = GetLastError();
    }
    else
    {
        if (!DeviceIoControl(Folder,
                             FSCTL_SET_REPARSE_POINT,
                             &Buffer,
                             InputBytes,
                             nullptr,
                             0,
                             &Returned,
                             nullptr))
        {
            Error = GetLastError();
        }

        RETURN_IF_FAILED(SampleClose(Folder));
    }

    if (Error != ERROR_SUCCESS)
    {
        //
        // Leave no plain folder behind. The caller reports the result.
        //

        LOG_IF_WIN32_BOOL_FALSE(RemoveDirectoryW(Link));
    }

    RETURN_IF_WIN32_ERROR_EXPECTED(Error);

    return S_OK;
}

static
HRESULT
DescribeFile (
    _In_z_ PCWSTR Folder,
    _In_z_ PCWSTR Name
    ) noexcept

/*++

Routine Description:

    Prints the size, attributes, and age of a sample file.

Arguments:

    Folder - Supplies the directory path.

    Name   - Supplies the name of the file to describe.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Path[MAX_PATH]{};
    ULONGLONG Size{};
    WIN32_FILE_ATTRIBUTE_DATA Data{};
    FILETIME Now{};

    RETURN_IF_FAILED(PathCchCombineEx(&Path[0],
                                      ARRAYSIZE(Path),
                                      Folder,
                                      Name,
                                      PATHCCH_NONE));

    RETURN_IF_FAILED(LmqGetFileSizeBytes(&Path[0],
                                         &Size));

    RETURN_IF_WIN32_BOOL_FALSE(GetFileAttributesExW(&Path[0],
                                                    GetFileExInfoStandard,
                                                    &Data));

    GetSystemTimeAsFileTime(&Now);

    //
    // LmqTimeElapsed() subtracts two FILETIMEs. The result has the unit
    // of the MinimumAge argument of LmqCleanupFiles().
    //

    const UINT64 Age{ LmqTimeElapsed(&Data.ftLastWriteTime,
                                     &Now) };

    printf("    %-12ls %2llu bytes, last write %llu s ago\n",
           Name,
           Size,
           Age / CLUNKS_PER_SECOND);

    return S_OK;
}

static
HRESULT
ReportItem (
    _In_z_ PCWSTR Folder,
    _In_z_ PCWSTR Name
    ) noexcept

/*++

Routine Description:

    Reports whether a sample item survived cleanup.

Arguments:

    Folder - Supplies the directory path.

    Name   - Supplies the name of the item to check.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    WCHAR Path[MAX_PATH]{};
    PCSTR State{ "present" };

    RETURN_IF_FAILED(PathCchCombineEx(&Path[0],
                                      ARRAYSIZE(Path),
                                      Folder,
                                      Name,
                                      PATHCCH_NONE));

    if (GetFileAttributesW(&Path[0]) == INVALID_FILE_ATTRIBUTES)
    {
        //
        // Only a missing item counts as removed.
        //

        const DWORD Error{ GetLastError() };

        RETURN_HR_IF(HRESULT_FROM_WIN32(Error),
                     (Error != ERROR_FILE_NOT_FOUND) && (Error != ERROR_PATH_NOT_FOUND));

        State = "removed";
    }

    printf("    %-12ls %s\n",
           Name,
           State);

    return S_OK;
}

static
void
PrintStats (
    _In_ const LMQ_CLEANUPFILES_STATS& Stats
    ) noexcept

/*++

Routine Description:

    Prints the cleanup counters.

Arguments:

    Stats - Supplies the statistics from the cleanup operation.

--*/

{
    printf("    Files: %u considered, %u removed, %llu bytes. Folders: %u visited, %u removed. Elapsed: %u ms.\n",
           Stats.FilesConsidered,
           Stats.FilesRemoved,
           Stats.FilesRemovedSizeBytes,
           Stats.FoldersVisited,
           Stats.FoldersRemoved,
           Stats.ElapsedTimeMs);
}

static
HRESULT
ExpectResult (
    _In_ HRESULT Actual,
    _In_ HRESULT Expected,
    _In_z_ PCSTR Name
    ) noexcept

/*++

Routine Description:

    Reports an unexpected HRESULT from a sample operation.

Arguments:

    Actual   - Supplies the HRESULT returned by the operation.

    Expected - Supplies the expected status code.

    Name     - Supplies the name used by the sample.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    if (Actual != Expected)
    {
        printf("    Expected 0x%08lx (%s), received 0x%08lx.\n",
               Expected,
               Name,
               Actual);

        RETURN_HR(E_UNEXPECTED);
    }

    printf("    Result 0x%08lx (%s), as expected.\n",
           Actual,
           Name);

    return S_OK;
}

static
HRESULT
PrintChecksum (
    _In_z_ PCSTR Algorithm,
    _In_z_ PCWSTR File,
    _In_ ALG_ID AlgID,
    _In_reads_(4) const BYTE* Reference
    ) noexcept

/*++

Routine Description:

    Computes a file checksum, verifies the reference bytes, and prints the
    result.

Arguments:

    Algorithm - Supplies the display name of the checksum algorithm.

    File      - Supplies the path of the file to hash.

    AlgID     - Supplies the identifier of the checksum algorithm.

    Reference - Supplies the checksum bytes expected from the reference
                implementation.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    BYTE Checksum[4]{};
    UINT32 Length{ sizeof(Checksum) };

    //
    // The checksum algorithms ignore the provider. The file size is an
    // optional output.
    //

    RETURN_IF_FAILED(LmqHashFile(File,
                                 0,
                                 AlgID,
                                 &Checksum[0],
                                 &Length,
                                 nullptr));

    RETURN_HR_IF(E_UNEXPECTED,
                 Length != sizeof(Checksum));

    const bool Matches{ memcmp(&Checksum[0],
                               Reference,
                               sizeof(Checksum)) == 0 };

    printf("    %-11s %02x %02x %02x %02x  %s\n",
           Algorithm,
           Checksum[0],
           Checksum[1],
           Checksum[2],
           Checksum[3],
           Matches ? "matches the reference value" : "does not match the reference value");

    RETURN_HR_IF(E_UNEXPECTED,
                 !Matches);

    return S_OK;
}

static
HRESULT
PrintSha256 (
    _In_z_ PCWSTR File,
    _In_ HCRYPTPROV Provider
    ) noexcept

/*++

Routine Description:

    Computes the SHA-256 file hash with the supplied provider and checks
    it against the reference digest.

Arguments:

    File     - Supplies the path of the file to hash.

    Provider - Supplies the cryptographic provider handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    BYTE Digest[32]{};
    UINT32 Length{};

    //
    // A buffer length of zero asks for the required length. The function
    // reports it before it reads the file.
    //

    RETURN_IF_FAILED(ExpectResult(LmqHashFile(File,
                                              Provider,
                                              CALG_SHA_256,
                                              &Digest[0],
                                              &Length,
                                              nullptr),
                                  HRESULT_FROM_WIN32(ERROR_INSUFFICIENT_BUFFER),
                                  "ERROR_INSUFFICIENT_BUFFER"));

    printf("    SHA-256 needs a buffer of %u bytes.\n",
           Length);

    RETURN_HR_IF(E_UNEXPECTED,
                 Length != sizeof(Digest));

    RETURN_IF_FAILED(LmqHashFile(File,
                                 Provider,
                                 CALG_SHA_256,
                                 &Digest[0],
                                 &Length,
                                 nullptr));

    RETURN_HR_IF(E_UNEXPECTED,
                 Length != sizeof(Digest));

    const bool Matches{ memcmp(&Digest[0],
                               &SHA256_REFERENCE[0],
                               sizeof(Digest)) == 0 };

    const BYTE* Byte{ &Digest[0] };

    printf("    SHA-256     ");

    for (UINT32 Index = 0; Index < Length; Index++)
    {
        printf("%02x",
               *Byte++);
    }

    printf("\n                %s\n",
           Matches ? "matches the reference value" : "does not match the reference value");

    RETURN_HR_IF(E_UNEXPECTED,
                 !Matches);

    return S_OK;
}

static
HRESULT
RemoveFolder (
    _In_z_ PCWSTR Folder
    ) noexcept

/*++

Routine Description:

    Removes a leftover sample tree. The cleanup removes the junction
    and preserves its target. A missing sample tree is accepted.

Arguments:

    Folder - Supplies the directory path.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    const HRESULT Result{ LmqCleanupFiles(Folder,
                                          nullptr,
                                          0,
                                          LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING | LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS,
                                          CLEANUP_TIMEOUT_MS,
                                          nullptr) };

    if (Result == HRESULT_FROM_WIN32(ERROR_PATH_NOT_FOUND))
    {
        return S_OK;
    }

    RETURN_IF_FAILED(Result);

    return S_OK;
}

static
HRESULT
Demonstrate (
    _In_ const SAMPLE_TREE& Tree
    )

/*++

Routine Description:

    Creates the sample tree and runs the file hashing and cleanup
    demonstrations.

    Create the temporary tree and run the demonstrations. On failure, the
    caller removes what is left of the tree.

Arguments:

    Tree - Supplies the paths used for the sample tree.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    //
    // The temporary tree:
    //
    //     <root>\old.tmp         written two days ago
    //     <root>\recent.log
    //     <root>\locked.tmp      read-only
    //     <root>\check.txt       "123456789"
    //     <root>\notes.txt
    //     <root>\sub\old.log     written two days ago
    //     <root>\sub\deep\       empty
    //     <root>\link            junction to <root>-target
    //     <root>-target\outside.tmp
    //

    CHECK_RETURN(CreateFolder(&Tree.Root[0],
                              nullptr));

    CHECK_RETURN(CreateFolder(&Tree.Root[0],
                              L"sub"));

    CHECK_RETURN(CreateFolder(&Tree.Root[0],
                              L"sub\\deep"));

    CHECK_RETURN(CreateFolder(&Tree.Target[0],
                              nullptr));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"old.tmp",
                                  "old temporary data",
                                  FILE_ATTRIBUTE_NORMAL,
                                  2ULL * CLUNKS_PER_DAY));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"recent.log",
                                  "recent log data",
                                  FILE_ATTRIBUTE_NORMAL,
                                  0));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"locked.tmp",
                                  "read-only data",
                                  FILE_ATTRIBUTE_READONLY,
                                  0));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"check.txt",
                                  &CHECK_DATA[0],
                                  FILE_ATTRIBUTE_NORMAL,
                                  0));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"notes.txt",
                                  "notes",
                                  FILE_ATTRIBUTE_NORMAL,
                                  0));

    CHECK_RETURN(CreateSampleFile(&Tree.Root[0],
                                  L"sub\\old.log",
                                  "old log data",
                                  FILE_ATTRIBUTE_NORMAL,
                                  2ULL * CLUNKS_PER_DAY));

    CHECK_RETURN(CreateSampleFile(&Tree.Target[0],
                                  L"outside.tmp",
                                  "data outside of the root",
                                  FILE_ATTRIBUTE_NORMAL,
                                  0));

    const HRESULT Linked{ CreateJunction(&Tree.Link[0],
                                         &Tree.Target[0]) };

    printf("Temporary tree: %ls\n",
           &Tree.Root[0]);

    if (SUCCEEDED(Linked))
    {
        printf("Junction: link -> %ls\n",
               &Tree.Target[0]);
    }
    else
    {
        printf("Skipped the reparse point rules: this volume or policy does not allow a directory junction (0x%08lx).\n",
               Linked);
    }

    printf("\nFile sizes and ages:\n");

    CHECK_RETURN(DescribeFile(&Tree.Root[0],
                              L"old.tmp"));

    CHECK_RETURN(DescribeFile(&Tree.Root[0],
                              L"recent.log"));

    CHECK_RETURN(DescribeFile(&Tree.Root[0],
                              L"check.txt"));

    printf("\nChecksums of check.txt (\"%s\"), the most significant byte first:\n",
           &CHECK_DATA[0]);

    CHECK_RETURN(PrintChecksum("CRC-32C",
                               &Tree.CheckFile[0],
                               CALG_CRC32C,
                               &CRC32C_REFERENCE[0]));

    CHECK_RETURN(PrintChecksum("ZIP CRC-32",
                               &Tree.CheckFile[0],
                               CALG_ZIPCRC,
                               &ZIPCRC_REFERENCE[0]));

    CHECK_RETURN(PrintChecksum("Adler-32",
                               &Tree.CheckFile[0],
                               CALG_ADLER,
                               &ADLER_REFERENCE[0]));

    //
    // A cryptographic hash needs a CryptoAPI provider that supports it.
    //

    HCRYPTPROV Provider{};

    if (!CryptAcquireContextW(&Provider,
                              nullptr,
                              nullptr,
                              PROV_RSA_AES,
                              CRYPT_VERIFYCONTEXT))
    {
        const HRESULT Error{ HRESULT_FROM_WIN32(GetLastError()) };

        PRINT_HR(Error);
        RETURN_HR(Error);
    }

    const HRESULT Hashed{ LOG_IF_FAILED(PrintSha256(&Tree.CheckFile[0],
                                                    Provider)) };

    if (!CryptReleaseContext(Provider,
                             0))
    {
        const HRESULT Error{ HRESULT_FROM_WIN32(GetLastError()) };

        PRINT_HR(Error);
        RETURN_HR(Error);
    }

    CHECK_RETURN(Hashed);

    LMQ_CLEANUPFILES_STATS Stats{};

    //
    // A timeout of zero returns WAIT_TIMEOUT before any work. When a
    // budget runs out during a cleanup, the function also returns
    // WAIT_TIMEOUT, and the counters hold the work done until then.
    //

    printf("\nTimeout of 0 ms, nothing is deleted:\n");

    CHECK_RETURN(ExpectResult(LmqCleanupFiles(&Tree.Root[0],
                                              nullptr,
                                              0,
                                              LMQ_CLEANUPFILES_DEFAULT,
                                              0,
                                              &Stats),
                              HRESULT_FROM_WIN32(WAIT_TIMEOUT),
                              "WAIT_TIMEOUT"));

    PrintStats(Stats);

    //
    // Two file specifications, a minimum age of one day, and recursion.
    // The cleanup does not go into the junction: nothing outside of the
    // root is touched.
    //

    printf("\n*.tmp;*.log older than one day, with subfolders:\n");

    CHECK_RETURN(LmqCleanupFiles(&Tree.Root[0],
                                 L"*.tmp;*.log",
                                 CLUNKS_PER_DAY,
                                 LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS,
                                 CLEANUP_TIMEOUT_MS,
                                 &Stats));

    PrintStats(Stats);

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"old.tmp"));

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"sub\\old.log"));

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"recent.log"));

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"locked.tmp"));

    //
    // Without LMQ_CLEANUPFILES_DELETE_READONLY_FILES, a read-only file
    // stops the cleanup with E_ACCESSDENIED. The counters hold the work
    // done before the failure. LMQ_CLEANUPFILES_IGNORE_FILE_DELETION_ERRORS
    // skips such a file instead.
    //

    printf("\n*.tmp without LMQ_CLEANUPFILES_DELETE_READONLY_FILES:\n");

    CHECK_RETURN(ExpectResult(LmqCleanupFiles(&Tree.Root[0],
                                              L"*.tmp",
                                              0,
                                              0,
                                              CLEANUP_TIMEOUT_MS,
                                              &Stats),
                              E_ACCESSDENIED,
                              "E_ACCESSDENIED"));

    PrintStats(Stats);

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"locked.tmp"));

    printf("\n*.tmp with LMQ_CLEANUPFILES_DELETE_READONLY_FILES:\n");

    CHECK_RETURN(LmqCleanupFiles(&Tree.Root[0],
                                 L"*.tmp",
                                 0,
                                 LMQ_CLEANUPFILES_DELETE_READONLY_FILES,
                                 CLEANUP_TIMEOUT_MS,
                                 &Stats));

    PrintStats(Stats);

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"locked.tmp"));

    //
    // LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS removes every empty
    // subfolder, also one that was empty before the call: sub\deep goes
    // first, then sub, which is left empty.
    // LMQ_CLEANUPFILES_DELETE_SUBFOLDERS_LEFT_EMPTY removes only the
    // subfolders that the deletions leave empty. The two flags exclude
    // each other.
    //

    printf("\n*.log with subfolders and LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS:\n");

    CHECK_RETURN(LmqCleanupFiles(&Tree.Root[0],
                                 L"*.log",
                                 0,
                                 LMQ_CLEANUPFILES_RECURSE_SUBFOLDERS | LMQ_CLEANUPFILES_DELETE_EMPTY_SUBFOLDERS,
                                 CLEANUP_TIMEOUT_MS,
                                 &Stats));

    PrintStats(Stats);

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"recent.log"));

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"sub\\deep"));

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"sub"));

    //
    // LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING also removes the root when
    // it is left empty. By default, the cleanup does not go into the
    // junction and does not remove it: the root is not empty and stays.
    //

    printf("\nAll files, LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING, links not followed:\n");

    CHECK_RETURN(LmqCleanupFiles(&Tree.Root[0],
                                 nullptr,
                                 0,
                                 LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING,
                                 CLEANUP_TIMEOUT_MS,
                                 &Stats));

    PrintStats(Stats);

    CHECK_RETURN(ReportItem(&Tree.Root[0],
                            L"notes.txt"));

    if (SUCCEEDED(Linked))
    {
        CHECK_RETURN(ReportItem(&Tree.Root[0],
                                L"link"));

        CHECK_RETURN(ReportItem(&Tree.Target[0],
                                L"outside.tmp"));

        CHECK_RETURN(ReportItem(&Tree.Parent[0],
                                &Tree.RootName[0]));

        //
        // LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS is never part of an
        // aggregate flag: pass it explicitly. The cleanup then goes into
        // the junction, deletes outside.tmp in the target folder, removes
        // the link, not the target folder, and then removes the root.
        //

        printf("\nAll files with LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS:\n");

        CHECK_RETURN(LmqCleanupFiles(&Tree.Root[0],
                                     nullptr,
                                     0,
                                     LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING | LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS,
                                     CLEANUP_TIMEOUT_MS,
                                     &Stats));

        PrintStats(Stats);

        CHECK_RETURN(ReportItem(&Tree.Root[0],
                                L"link"));

        CHECK_RETURN(ReportItem(&Tree.Target[0],
                                L"outside.tmp"));
    }

    CHECK_RETURN(ReportItem(&Tree.Parent[0],
                            &Tree.RootName[0]));

    //
    // Remove the target folder. The counters are optional.
    //

    CHECK_RETURN(LmqCleanupFiles(&Tree.Target[0],
                                 nullptr,
                                 0,
                                 LMQ_CLEANUPFILES_TRY_DELETING_EVERYTHING,
                                 CLEANUP_TIMEOUT_MS,
                                 nullptr));

    CHECK_RETURN(ReportItem(&Tree.Parent[0],
                            &Tree.TargetName[0]));

    return S_OK;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nCleanupFiles 1.0 - LwMQ File Cleanup Demo.\n\n");

    PCWSTR Selected{};

    if (Argc != 1)
    {
        if ((Argc != 3) || (CompareStringOrdinal(Argv[1],
                                                 -1,
                                                 L"-root",
                                                 -1,
                                                 FALSE) != CSTR_EQUAL))
        {
            const bool Help{ (Argc == 2) &&
                             ((CompareStringOrdinal(Argv[1],
                                                    -1,
                                                    L"-help",
                                                    -1,
                                                    FALSE) == CSTR_EQUAL) ||
                              (CompareStringOrdinal(Argv[1],
                                                    -1,
                                                    L"-?",
                                                    -1,
                                                    FALSE) == CSTR_EQUAL)) };

            printf("Usage: CleanupFiles [-root <folder>]\n"
                   "The sample creates a temporary folder tree under %%TEMP%% and cleans it up.\n"
                   "-root selects another parent folder for the temporary tree.\n");

            return Help ? 0 : 1;
        }

        Selected = Argv[2];
    }

    FILETIME Started{};

    GetSystemTimePreciseAsFileTime(&Started);

    SAMPLE_TREE Tree{};

    CHECK(GetParentFolder(Selected,
                          &Tree.Parent[0],
                          ARRAYSIZE(Tree.Parent)));

    CHECK(StringCchPrintfW(&Tree.RootName[0],
                           ARRAYSIZE(Tree.RootName),
                           L"CleanupFiles-%llu",
                           LmqGetTickCountNs()));

    CHECK(StringCchPrintfW(&Tree.TargetName[0],
                           ARRAYSIZE(Tree.TargetName),
                           L"%ls-target",
                           &Tree.RootName[0]));

    CHECK(PathCchCombineEx(&Tree.Root[0],
                           ARRAYSIZE(Tree.Root),
                           &Tree.Parent[0],
                           &Tree.RootName[0],
                           PATHCCH_NONE));

    CHECK(PathCchCombineEx(&Tree.Target[0],
                           ARRAYSIZE(Tree.Target),
                           &Tree.Parent[0],
                           &Tree.TargetName[0],
                           PATHCCH_NONE));

    CHECK(PathCchCombineEx(&Tree.Link[0],
                           ARRAYSIZE(Tree.Link),
                           &Tree.Root[0],
                           L"link",
                           PATHCCH_NONE));

    CHECK(PathCchCombineEx(&Tree.CheckFile[0],
                           ARRAYSIZE(Tree.CheckFile),
                           &Tree.Root[0],
                           L"check.txt",
                           PATHCCH_NONE));

    //
    // A stopped run leaves nothing behind: the tree is also removed
    // when a demonstration fails.
    //

    if (FAILED(Demonstrate(Tree)))
    {
        const HRESULT RootRemoved{ LOG_IF_FAILED(RemoveFolder(&Tree.Root[0])) };
        const HRESULT TargetRemoved{ LOG_IF_FAILED(RemoveFolder(&Tree.Target[0])) };

        if (FAILED(RootRemoved) || FAILED(TargetRemoved))
        {
            printf("Remove %ls and %ls by hand.\n",
                   &Tree.Root[0],
                   &Tree.Target[0]);
        }
        else
        {
            printf("No temporary files are left behind.\n");
        }

        return 1;
    }

    FILETIME Finished{};

    GetSystemTimePreciseAsFileTime(&Finished);

    printf("\nDone in %.1f ms (LmqTimeElapsed on two FILETIMEs).\n",
           LmqTimeElapsed(&Started,
                          &Finished) / 10'000.0);

    return 0;
}
