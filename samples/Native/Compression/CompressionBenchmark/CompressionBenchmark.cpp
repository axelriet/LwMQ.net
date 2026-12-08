/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CompressionBenchmark.cpp

Abstract:

    LwMQ compression API demo/benchmark.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (03-May-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-storage.h>

#include <ntrtl.inc>
#include <PayloadText.inc>

void
PrintTimeAndSize (
    _In_ PCSTR Label,
    _In_ UINT64 ElapsedNs,
    _In_ SIZE_T DataSize
    )

/*++

Routine Description:

    Prints the elapsed time and resulting size for a compression benchmark.

Arguments:

    Label     - Supplies the display label.

    ElapsedNs - Supplies the elapsed time in nanoseconds.

    DataSize  - Supplies the resulting data size in bytes.

--*/

{
    CHAR Elapsed[64]{};
    CHAR Kilobytes[64]{};

    CHECK(SampleFormatFloat(ElapsedNs / 1'000.0,
                            1,
                            &Elapsed[0],
                            ARRAYSIZE(Elapsed)));

    CHECK(SampleFormatFloat(DataSize / 1024.0,
                            2,
                            &Kilobytes[0],
                            ARRAYSIZE(Kilobytes)));

    printf("%s: %s [us] @ %.3f GB/sec. Data size: %s KB\n",
           Label,
           &Elapsed[0],
           sizeof(PayloadText) / (double)ElapsedNs,
           &Kilobytes[0]);
}

int
main (
    VOID
)
{
    CHAR PayloadBytes[64]{};
    CHAR PayloadKilobytes[64]{};

    CHECK(SampleFormatUnsigned(sizeof(PayloadText),
                               &PayloadBytes[0],
                               ARRAYSIZE(PayloadBytes)));

    CHECK(SampleFormatFloat(sizeof(PayloadText) / 1024.0,
                            2,
                            &PayloadKilobytes[0],
                            ARRAYSIZE(PayloadKilobytes)));

    printf("\nCompressionBenchmark 1.0 - LwMQ Compression API Demo.\n\nCompressible payload text: %s bytes (%s KB). All times in microseconds.\n",
           &PayloadBytes[0],
           &PayloadKilobytes[0]);

    UINT64 StartNs{};

    //
    // The compressed buffer size must be larger. This is
    // counter-intuitive but for tiny payloads (bytes) and
    // some pathological ones, the compressed data is larger
    // than the plain data, and we don't want to err. 1024
    // is arbitrary. Real applications should look for
    // buffer-too-small errors and decide if they want to
    // compress that particular data or not.
    //

    SIZE_T BufferSize{};
    BYTE* CompressedBuffer{};
    BYTE* UncompressedBuffer{};

    CHECK(SizeTAdd(sizeof(PayloadText),
                   1024,
                   &BufferSize));

    CHECK(SampleAllocate(BufferSize,
                         reinterpret_cast<PVOID*>(&CompressedBuffer)));

    CHECK(SampleAllocate(BufferSize,
                         reinterpret_cast<PVOID*>(&UncompressedBuffer)));

    //
    // One-shot compression (LZ4) ---------------------------------------------
    //

    printf("\nDemo 1: One-shot compression/decompression (LwMQ LZ4)\n");

    SIZE_T CompressedSize{};
    SIZE_T UncompressedSize{};

    LMQ_COMPRESSEDDATA CompressedBlob{};

    //
    // Warmup run.
    //

    CHECK(LmqCompressData(&PayloadText[0],
                          sizeof(PayloadText),
                          LMQ_COMPRESSION_LZ4,
                          &CompressedBlob,
                          &CompressedSize));

    UncompressedSize = BufferSize;

    CHECK(LmqDecompressData(CompressedBlob,
                            CompressedBuffer,
                            &UncompressedSize));

    CHECK(LmqFreeCompressedData(&CompressedBlob));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqCompressData(&PayloadText[0],
                          sizeof(PayloadText),
                          LMQ_COMPRESSION_LZ4,
                          &CompressedBlob,
                          &CompressedSize));

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     CompressedSize);

    UncompressedSize = BufferSize;

    StartNs = LmqGetTickCountNs();

    CHECK(LmqDecompressData(CompressedBlob,
                            CompressedBuffer,
                            &UncompressedSize));

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     UncompressedSize);

    CHECK(LmqFreeCompressedData(&CompressedBlob));

    //
    // One-shot compression (Deflate) -----------------------------------------
    //

    printf("\nDemo 2: One-shot compression/decompression (LwMQ Deflate)\n");

    //
    // Warmup run.
    //

    CHECK(LmqCompressData(&PayloadText[0],
                          sizeof(PayloadText),
                          LMQ_COMPRESSION_DEFLATE,
                          &CompressedBlob,
                          &CompressedSize));

    UncompressedSize = BufferSize;

    CHECK(LmqDecompressData(CompressedBlob,
                            CompressedBuffer,
                            &UncompressedSize));

    CHECK(LmqFreeCompressedData(&CompressedBlob));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqCompressData(&PayloadText[0],
                          sizeof(PayloadText),
                          LMQ_COMPRESSION_DEFLATE,
                          &CompressedBlob,
                          &CompressedSize));

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     CompressedSize);

    UncompressedSize = BufferSize;

    StartNs = LmqGetTickCountNs();

    CHECK(LmqDecompressData(CompressedBlob,
                            CompressedBuffer,
                            &UncompressedSize));

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     UncompressedSize);

    CHECK(LmqFreeCompressedData(&CompressedBlob));

    printf("\n----------------------------------------------------------------\n");

    //
    // Buffer compression (LZ4) -----------------------------------------------
    //

    printf("\nDemo 3: CompressedBuffer compression/decompression (LwMQ LZ4)\n");

    LMQ_COMPRESSIONWORKSPACE CompressionWorkspace{};

    CHECK(LmqAllocateCompressionWorkspace(LMQ_COMPRESSION_LZ4,
                                          &CompressionWorkspace));

    //
    // Warmup run.
    //

    CHECK(LmqCompressBuffer(&PayloadText[0],
                            sizeof(PayloadText),
                            CompressedBuffer,
                            BufferSize,
                            LMQ_COMPRESSION_LZ4,
                            &CompressedSize,
                            CompressionWorkspace));

    CHECK(LmqDecompressBuffer(CompressedBuffer,
                              CompressedSize,
                              UncompressedBuffer,
                              BufferSize,
                              LMQ_COMPRESSION_LZ4,
                              &UncompressedSize));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqCompressBuffer(&PayloadText[0],
                            sizeof(PayloadText),
                            CompressedBuffer,
                            BufferSize,
                            LMQ_COMPRESSION_LZ4,
                            &CompressedSize,
                            CompressionWorkspace));

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     CompressedSize);

    StartNs = LmqGetTickCountNs();

    CHECK(LmqDecompressBuffer(CompressedBuffer,
                              CompressedSize,
                              UncompressedBuffer,
                              BufferSize,
                              LMQ_COMPRESSION_LZ4,
                              &UncompressedSize));

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     UncompressedSize);

    CHECK(LmqFreeCompressionWorkspace(&CompressionWorkspace));

    //
    // Buffer compression (Deflate) -------------------------------------------
    //

    printf("\nDemo 4: CompressedBuffer compression/decompression (LwMQ Deflate)\n");

    CHECK(LmqAllocateCompressionWorkspace(LMQ_COMPRESSION_DEFLATE,
                                          &CompressionWorkspace));

    //
    // Warmup run.
    //

    CHECK(LmqCompressBuffer(&PayloadText[0],
                            sizeof(PayloadText),
                            CompressedBuffer,
                            BufferSize,
                            LMQ_COMPRESSION_DEFLATE,
                            &CompressedSize,
                            CompressionWorkspace));

    CHECK(LmqDecompressBuffer(CompressedBuffer,
                              CompressedSize,
                              UncompressedBuffer,
                              BufferSize,
                              LMQ_COMPRESSION_DEFLATE,
                              &UncompressedSize));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqCompressBuffer(&PayloadText[0],
                            sizeof(PayloadText),
                            CompressedBuffer,
                            BufferSize,
                            LMQ_COMPRESSION_DEFLATE,
                            &CompressedSize,
                            CompressionWorkspace));

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     CompressedSize);

    StartNs = LmqGetTickCountNs();

    CHECK(LmqDecompressBuffer(CompressedBuffer,
                              CompressedSize,
                              UncompressedBuffer,
                              BufferSize,
                              LMQ_COMPRESSION_DEFLATE,
                              &UncompressedSize));

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     UncompressedSize);

    CHECK(LmqFreeCompressionWorkspace(&CompressionWorkspace));

    //
    // Buffer compression (Windows RTL Deflate) -------------------------------
    //

    printf("\nDemo 5: CompressedBuffer compression/decompression (Windows RTL Deflate)\n");

    const USHORT CompressionFormat = COMPRESSION_ENGINE_STANDARD | COMPRESSION_FORMAT_DEFLATE;

    ULONG CompressionBufferWorkspaceSize{};
    ULONG CompressionFragmentWorkspaceSize{};

    CHECK_NT(RtlGetCompressionWorkSpaceSize(CompressionFormat,
                                            &CompressionBufferWorkspaceSize,
                                            &CompressionFragmentWorkspaceSize));

    BYTE* Workspace{};
    BYTE* FragmentWorkspace{};
    ULONG NativeBufferSize{};
    ULONG NativeInputSize{};
    ULONG NativeCompressedSize{};
    ULONG NativeUncompressedSize{};

    CHECK(SampleAllocate(CompressionBufferWorkspaceSize,
                         reinterpret_cast<PVOID*>(&Workspace)));

    CHECK(SampleAllocate(CompressionFragmentWorkspaceSize,
                         reinterpret_cast<PVOID*>(&FragmentWorkspace)));

    CHECK(SizeTToULong(BufferSize,
                       &NativeBufferSize));

    CHECK(SizeTToULong(sizeof(PayloadText),
                       &NativeInputSize));

    //
    // Warmup run.
    //

    CHECK_NT(RtlCompressBuffer(CompressionFormat,
                               reinterpret_cast<PUCHAR>(const_cast<CHAR*>(&PayloadText[0])),
                               NativeInputSize,
                               CompressedBuffer,
                               NativeBufferSize,
                               256 * 1024,
                               &NativeCompressedSize,
                               Workspace));

    CHECK_NT(RtlDecompressBufferEx(CompressionFormat,
                                   UncompressedBuffer,
                                   NativeBufferSize,
                                   CompressedBuffer,
                                   NativeCompressedSize,
                                   &NativeUncompressedSize,
                                   FragmentWorkspace));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK_NT(RtlCompressBuffer(CompressionFormat,
                               reinterpret_cast<PUCHAR>(const_cast<CHAR*>(&PayloadText[0])),
                               NativeInputSize,
                               CompressedBuffer,
                               NativeBufferSize,
                               256 * 1024,
                               &NativeCompressedSize,
                               Workspace));

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     NativeCompressedSize);

    StartNs = LmqGetTickCountNs();

    CHECK_NT(RtlDecompressBufferEx(CompressionFormat,
                                   UncompressedBuffer,
                                   NativeBufferSize,
                                   CompressedBuffer,
                                   NativeCompressedSize,
                                   &NativeUncompressedSize,
                                   FragmentWorkspace));

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     NativeUncompressedSize);

    CHECK(SampleFree(reinterpret_cast<PVOID*>(&Workspace)));
    CHECK(SampleFree(reinterpret_cast<PVOID*>(&FragmentWorkspace)));

#if 0

    //
    // ------------------------------------------------------------------------
    //

    printf("\nDemo N: Your compression/decompression\n");

    StartNs = LmqGetTickCountNs();

    //
    // Add your compression here. Store the compressed size in CompressedSize
    //

    PrintTimeAndSize("Compression",
                     LmqTimeElapsedNsSince(StartNs),
                     CompressedSize);

    StartNs = LmqGetTickCountNs();

    //
    // Add your decompression here. Store the uncompressed size in UncompressedSize
    //

    PrintTimeAndSize("Decompression",
                     LmqTimeElapsedNsSince(StartNs),
                     UncompressedSize);

#endif

    CHECK(SampleFree(reinterpret_cast<PVOID*>(&CompressedBuffer)));
    CHECK(SampleFree(reinterpret_cast<PVOID*>(&UncompressedBuffer)));

    return 0;
}
