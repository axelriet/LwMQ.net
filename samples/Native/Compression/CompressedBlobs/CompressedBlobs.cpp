/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CompressedBlobs.cpp

Abstract:

    Compressed data BLOBs, a file round trip, and buffer size queries.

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

#include <api-lwmq-storage.h>
#include <api-lwmq-files.h>

#include <PayloadText.inc>

//
// Synchronous NT file I/O. winternl.h declares NtCreateFile() and NtClose().
// SystemFunction036() is the system random number generator, RtlGenRandom()
// in ntsecapi.h.
//

extern "C"
{
    NTSYSAPI
    NTSTATUS
    NTAPI
    RtlDosPathNameToNtPathName_U_WithStatus (
        _In_ PCWSTR DosFileName,
        _Out_ PUNICODE_STRING NtFileName,
        _Out_opt_ PWSTR* FilePart,
        _Reserved_ PVOID Reserved
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtReadFile (
        _In_ HANDLE FileHandle,
        _In_opt_ HANDLE Event,
        _In_opt_ PIO_APC_ROUTINE ApcRoutine,
        _In_opt_ PVOID ApcContext,
        _Out_ PIO_STATUS_BLOCK IoStatusBlock,
        _Out_writes_bytes_(Length) PVOID Buffer,
        _In_ ULONG Length,
        _In_opt_ PLARGE_INTEGER ByteOffset,
        _In_opt_ PULONG Key
        );

    NTSYSAPI
    NTSTATUS
    NTAPI
    NtWriteFile (
        _In_ HANDLE FileHandle,
        _In_opt_ HANDLE Event,
        _In_opt_ PIO_APC_ROUTINE ApcRoutine,
        _In_opt_ PVOID ApcContext,
        _Out_ PIO_STATUS_BLOCK IoStatusBlock,
        _In_reads_bytes_(Length) PCVOID Buffer,
        _In_ ULONG Length,
        _In_opt_ PLARGE_INTEGER ByteOffset,
        _In_opt_ PULONG Key
        );

    BOOLEAN
    WINAPI SystemFunction036 (
        _Out_writes_bytes_(Length) PVOID Buffer,
        _In_ ULONG Length
        );
}

HRESULT
OpenBlobFile (
    _In_ PCWSTR Path,
    _In_ BOOL Write,
    _Out_ PHANDLE File
    ) noexcept

/*++

Routine Description:

    Opens a blob file for synchronous reading or writing.

    Close the returned file handle with SampleClose.

Arguments:

    Path  - Supplies the file path.

    Write - Specifies whether to open the file for writing.

    File  - Receives the open file handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *File = nullptr;

    UNICODE_STRING Name{};

    RETURN_IF_NTSTATUS_FAILED(RtlDosPathNameToNtPathName_U_WithStatus(Path,
                                                                      &Name,
                                                                      nullptr,
                                                                      nullptr));

    OBJECT_ATTRIBUTES Attributes{};
    IO_STATUS_BLOCK Status{};

    Attributes.Length = sizeof(Attributes);
    Attributes.ObjectName = &Name;
    Attributes.Attributes = OBJ_CASE_INSENSITIVE;

    const NTSTATUS Opened{ NtCreateFile(File,
                                        Write ? FILE_GENERIC_WRITE : FILE_GENERIC_READ,
                                        &Attributes,
                                        &Status,
                                        nullptr,
                                        FILE_ATTRIBUTE_NORMAL,
                                        Write ? 0 : FILE_SHARE_READ,
                                        Write ? FILE_OVERWRITE_IF : FILE_OPEN,
                                        FILE_SYNCHRONOUS_IO_NONALERT | FILE_NON_DIRECTORY_FILE,
                                        nullptr,
                                        0) };

    RtlFreeUnicodeString(&Name);
    RETURN_IF_NTSTATUS_FAILED(Opened);

    return S_OK;
}

HRESULT
WriteFileBytes (
    _In_ HANDLE File,
    _In_reads_bytes_(Length) PCVOID Bytes,
    _In_ ULONG Length
    ) noexcept

/*++

Routine Description:

    Writes the entire byte buffer or reports a short write.

Arguments:

    File   - Supplies the open file handle.

    Bytes  - Supplies the byte buffer.

    Length - Supplies the number of bytes to write.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LARGE_INTEGER Offset{};
    IO_STATUS_BLOCK Status{};

    RETURN_IF_NTSTATUS_FAILED(NtWriteFile(File,
                                          nullptr,
                                          nullptr,
                                          nullptr,
                                          &Status,
                                          Bytes,
                                          Length,
                                          &Offset,
                                          nullptr));

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_WRITE_FAULT),
                 Status.Information != Length);

    return S_OK;
}

HRESULT
ReadFileBytes (
    _In_ HANDLE File,
    _Out_writes_bytes_(Length) PVOID Bytes,
    _In_ ULONG Length
    ) noexcept

/*++

Routine Description:

    Reads the requested number of bytes or reports a short read.

Arguments:

    File   - Supplies the open file handle.

    Bytes  - Receives the byte buffer.

    Length - Supplies the number of bytes to read.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    LARGE_INTEGER Offset{};
    IO_STATUS_BLOCK Status{};

    RETURN_IF_NTSTATUS_FAILED(NtReadFile(File,
                                         nullptr,
                                         nullptr,
                                         nullptr,
                                         &Status,
                                         Bytes,
                                         Length,
                                         &Offset,
                                         nullptr));

    RETURN_HR_IF(HRESULT_FROM_WIN32(ERROR_HANDLE_EOF),
                 Status.Information != Length);

    return S_OK;
}

HRESULT
MakeRandomBytes (
    _Out_writes_bytes_(Length) PVOID Bytes,
    _In_ ULONG Length
    ) noexcept

/*++

Routine Description:

    Fills a buffer with random bytes.

Arguments:

    Bytes  - Receives the byte buffer.

    Length - Supplies the number of random bytes to generate.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF_MSG(E_FAIL,
                     SystemFunction036(Bytes,
                                       Length) == FALSE,
                     "The system random number generator failed.");

    return S_OK;
}

HRESULT
ExpectResult (
    _In_ HRESULT Result,
    _In_ HRESULT Expected
    ) noexcept

/*++

Routine Description:

    Checks that an HRESULT matches the expected value.

    An unexpected failure is propagated. An unexpected success becomes
    E_UNEXPECTED.

Arguments:

    Result   - Supplies the status of the operation.

    Expected - Supplies the expected status code.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(Result,
                 FAILED(Result) && (Result != Expected));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Result != Expected,
                     "The result is 0x%08lx; 0x%08lx was expected.",
                     Result,
                     Expected);

    return S_OK;
}

HRESULT
DecompressReceivedBlob (
    _In_reads_bytes_(ReceivedSize) PCVOID Received,
    _In_ SIZE_T ReceivedSize,
    _Outptr_result_bytebuffer_(*DataSize) PVOID* Data,
    _Out_ PSIZE_T DataSize
    ) noexcept

/*++

Routine Description:

    Validates and decompresses a serialized blob read from a file.

    Decompresses a BLOB received as bytes: here, read from a file.

    The caller releases the output buffer with SampleFree.

Arguments:

    Received     - Supplies the serialized compressed blob.

    ReceivedSize - Supplies the serialized blob size in bytes.

    Data         - Receives the allocated buffer containing the decompressed
                   bytes.

    DataSize     - Receives the decompressed size in bytes.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    *Data = nullptr;
    *DataSize = 0;

    //
    // The handle is the address of the BLOB bytes. The sizes in a BLOB
    // cannot be verified: a BLOB that announces more bytes than were
    // received is truncated. Reject it before any decompression.
    //

    const LMQ_COMPRESSEDDATA Blob{ LmqPointerToCompressedData(Received) };
    SIZE_T BlobSize{};
    SIZE_T OriginalSize{};

    RETURN_IF_FAILED(LmqGetCompressedDataSize(Blob,
                                              &BlobSize,
                                              &OriginalSize));

    RETURN_HR_IF_MSG(HRESULT_FROM_WIN32(ERROR_INVALID_DATA),
                     BlobSize > ReceivedSize,
                     "The BLOB announces %zu bytes; %zu bytes were received.",
                     BlobSize,
                     ReceivedSize);

    //
    // Size query: with a null buffer and a size of zero, LmqDecompressData()
    // returns E_NOT_SUFFICIENT_BUFFER and the size of the original data.
    //

    SIZE_T Needed{};

    RETURN_IF_FAILED(ExpectResult(LmqDecompressData(Blob,
                                                    nullptr,
                                                    &Needed),
                                  E_NOT_SUFFICIENT_BUFFER));

    RETURN_HR_IF(E_UNEXPECTED,
                 Needed != OriginalSize);

    PVOID Buffer{};

    RETURN_IF_FAILED(SampleAllocate(Needed,
                                    &Buffer));

    SIZE_T Count{ Needed };
    const HRESULT Decompressed{ LmqDecompressData(Blob,
                                                  Buffer,
                                                  &Count) };

    if (FAILED(Decompressed) || (Count != Needed))
    {
        const HRESULT Freed{ SampleFree(&Buffer) };

        RETURN_IF_FAILED(Decompressed);
        RETURN_IF_FAILED(Freed);
        RETURN_HR(E_UNEXPECTED);
    }

    *Data = Buffer;
    *DataSize = Count;

    return S_OK;
}

VOID
PrintUsage (
    VOID
) noexcept

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: CompressedBlobs [-deflate] [-file <file>]\n"
           "  -deflate      Use DEFLATE compression. The default is LZ4.\n"
           "  -file <file>  Write the BLOB to this file and keep it. An existing file is replaced.\n"
           "                The default is a new file in the temporary folder, deleted at the end.\n"
           "  -help, -?     Print this text.\n");
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nCompressedBlobs 1.0 - LwMQ Compressed Data BLOB Demo.\n\n");

    LMQ_COMPRESSIONTYPE Type{ LMQ_COMPRESSION_LZ4 };
    PCWSTR FilePath{};
    int Index{ 1 };

    while (Index < Argc)
    {
        if (CompareStringOrdinal(Argv[Index],
                                 -1,
                                 L"-deflate",
                                 -1,
                                 FALSE) == CSTR_EQUAL)
        {
            Type = LMQ_COMPRESSION_DEFLATE;
            Index++;
        }
        else if ((CompareStringOrdinal(Argv[Index],
                                       -1,
                                       L"-file",
                                       -1,
                                       FALSE) == CSTR_EQUAL) &&
                 ((Index + 1) < Argc) &&
                 (Argv[Index + 1][0] != L'\0'))
        {
            FilePath = Argv[Index + 1];
            Index += 2;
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
                printf("Invalid option: %ls\n",
                       Argv[Index]);
            }

            PrintUsage();

            return Help ? 0 : 1;
        }
    }

    //
    // The default BLOB file is a temporary file.
    //

    const bool Temporary{ FilePath == nullptr };
    WCHAR TemporaryPath[MAX_PATH]{};

    if (Temporary)
    {
        WCHAR Directory[MAX_PATH]{};

        const DWORD Length{ GetTempPathW(ARRAYSIZE(Directory),
                                         &Directory[0]) };

        if ((Length == 0) ||
            (Length >= ARRAYSIZE(Directory)) ||
            (GetTempFileNameW(&Directory[0],
                              L"lmq",
                              0,
                              &TemporaryPath[0]) == 0))
        {
            PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

            return 1;
        }

        FilePath = &TemporaryPath[0];
    }

    printf("Compression type: %s. BLOB file: %ls\n\n",
           (Type == LMQ_COMPRESSION_LZ4) ? "LZ4" : "DEFLATE",
           FilePath);

    //
    // Part 1: a BLOB records the compression type and both sizes. The
    // handle is the address of the BLOB bytes: write them to a file.
    //

    printf("Part 1: BLOB functions and a file round trip.\n");

    LMQ_COMPRESSEDDATA Blob{};
    SIZE_T BlobSize{};
    SIZE_T RecordedBlobSize{};
    SIZE_T RecordedDataSize{};

    CHECK(LmqCompressData(&PayloadText[0],
                          sizeof(PayloadText),
                          Type,
                          &Blob,
                          &BlobSize));

    CHECK(LmqGetCompressedDataSize(Blob,
                                   &RecordedBlobSize,
                                   &RecordedDataSize));

    if ((RecordedBlobSize != BlobSize) || (RecordedDataSize != sizeof(PayloadText)))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqCompressData: %zu bytes of text -> a BLOB of %zu bytes.\n",
           sizeof(PayloadText),
           BlobSize);

    printf("LmqGetCompressedDataSize: BLOB %zu bytes, original data %zu bytes.\n",
           RecordedBlobSize,
           RecordedDataSize);

    HANDLE File{};
    ULONG BlobLength{};

    CHECK(SizeTToULong(BlobSize,
                       &BlobLength));

    CHECK(OpenBlobFile(FilePath,
                       TRUE,
                       &File));

    CHECK(WriteFileBytes(File,
                         Blob,
                         BlobLength));

    CHECK(SampleClose(File));
    CHECK(LmqFreeCompressedData(&Blob));

    //
    // The receiver knows how many bytes it has: here, the file size.
    //

    ULONGLONG FileSize{};
    ULONG ReceivedLength{};
    SIZE_T ReceivedSize{};
    PVOID Received{};

    CHECK(LmqGetFileSizeBytes(FilePath,
                              &FileSize));

    CHECK(ULongLongToSizeT(FileSize,
                           &ReceivedSize));

    CHECK(SizeTToULong(ReceivedSize,
                       &ReceivedLength));

    CHECK(SampleAllocate(ReceivedSize,
                         &Received));

    CHECK(OpenBlobFile(FilePath,
                       FALSE,
                       &File));

    CHECK(ReadFileBytes(File,
                        Received,
                        ReceivedLength));

    CHECK(SampleClose(File));

    printf("Wrote %zu bytes to the file and read %zu bytes back.\n",
           BlobSize,
           ReceivedSize);

    PVOID Restored{};
    SIZE_T RestoredSize{};

    CHECK(DecompressReceivedBlob(Received,
                                 ReceivedSize,
                                 &Restored,
                                 &RestoredSize));

    if ((RestoredSize != sizeof(PayloadText)) ||
        (RtlCompareMemory(Restored,
                          &PayloadText[0],
                          sizeof(PayloadText)) != sizeof(PayloadText)))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqDecompressData: size query, then %zu bytes restored from the file, contents verified.\n",
           RestoredSize);

    CHECK(SampleFree(&Restored));

    //
    // A truncated transfer: the same bytes, one byte short. The size
    // comparison rejects the BLOB before any decompression.
    //

    SIZE_T TruncatedSize{};

    CHECK(SizeTSub(ReceivedSize,
                   1,
                   &TruncatedSize));

    CHECK(ExpectResult(DecompressReceivedBlob(Received,
                                              TruncatedSize,
                                              &Restored,
                                              &RestoredSize),
                       HRESULT_FROM_WIN32(ERROR_INVALID_DATA)));

    printf("A BLOB that is one byte short is rejected before decompression: ERROR_INVALID_DATA.\n\n");

    CHECK(SampleFree(&Received));

    //
    // Part 2: the buffer functions, with one workspace for every call.
    // A workspace serves one caller at a time: reuse it for calls in
    // sequence. The buffer functions do not record the original size.
    // The application keeps it with the compressed data.
    //

    printf("Part 2: buffer functions with one reused workspace.\n");

    LMQ_COMPRESSIONWORKSPACE Workspace{};
    PVOID Compressed{};
    SIZE_T CompressedSize{};

    CHECK(LmqAllocateCompressionWorkspace(Type,
                                          &Workspace));

    CHECK(SampleAllocate(sizeof(PayloadText),
                         &Compressed));

    //
    // Data that gets smaller fits in a buffer of its own size. Data that
    // does not, such as random, encrypted, or already compressed data,
    // returns E_NOT_SUFFICIENT_BUFFER. The normal response is to keep
    // that data as it is.
    //

    CHECK(LmqCompressBuffer(&PayloadText[0],
                            sizeof(PayloadText),
                            Compressed,
                            sizeof(PayloadText),
                            Type,
                            &CompressedSize,
                            Workspace));

    printf("LmqCompressBuffer: %zu bytes of text -> %zu bytes.\n",
           sizeof(PayloadText),
           CompressedSize);

    constexpr ULONG RandomLength{ 4096 };
    BYTE Random[RandomLength]{};
    BYTE Scratch[RandomLength]{};
    SIZE_T ScratchSize{};

    CHECK(MakeRandomBytes(&Random[0],
                          RandomLength));

    CHECK(ExpectResult(LmqCompressBuffer(&Random[0],
                                         RandomLength,
                                         &Scratch[0],
                                         RandomLength,
                                         Type,
                                         &ScratchSize,
                                         Workspace),
                       E_NOT_SUFFICIENT_BUFFER));

    printf("LmqCompressBuffer: %lu random bytes do not fit in %lu bytes: E_NOT_SUFFICIENT_BUFFER. Keep such data as it is.\n",
           RandomLength,
           RandomLength);

    //
    // Decompression needs a buffer of at least the original size. A
    // smaller buffer returns E_NOT_SUFFICIENT_BUFFER.
    //

    PVOID Output{};
    SIZE_T OutputSize{};

    CHECK(SampleAllocate(sizeof(PayloadText),
                         &Output));

    CHECK(ExpectResult(LmqDecompressBuffer(Compressed,
                                           CompressedSize,
                                           Output,
                                           sizeof(PayloadText) / 2,
                                           Type,
                                           &OutputSize),
                       E_NOT_SUFFICIENT_BUFFER));

    printf("LmqDecompressBuffer into %zu bytes: E_NOT_SUFFICIENT_BUFFER.\n",
           sizeof(PayloadText) / 2);

    CHECK(LmqDecompressBuffer(Compressed,
                              CompressedSize,
                              Output,
                              sizeof(PayloadText),
                              Type,
                              &OutputSize));

    if ((OutputSize != sizeof(PayloadText)) ||
        (RtlCompareMemory(Output,
                          &PayloadText[0],
                          sizeof(PayloadText)) != sizeof(PayloadText)))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("LmqDecompressBuffer into %zu bytes: %zu bytes restored, contents verified.\n",
           sizeof(PayloadText),
           OutputSize);

    CHECK(SampleFree(&Output));
    CHECK(SampleFree(&Compressed));
    CHECK(LmqFreeCompressionWorkspace(&Workspace));

    if (Temporary)
    {
        if (!DeleteFileW(FilePath))
        {
            PRINT_HR(HRESULT_FROM_WIN32(GetLastError()));

            return 1;
        }

        printf("\nDeleted the temporary file.\n");
    }

    return 0;
}
