/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    CompressionRoundTrip.cpp

Abstract:

    Buffer compression and decompression with reusable workspaces.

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

//
// This fixed-size demonstration uses 16 KiB of buffers on the main stack.
// It has no recursive or variable-size stack allocation.
//

#pragma warning(suppress: 6262)

int
main (
    VOID
)
{
    printf("\nCompressionRoundTrip 1.0 - LwMQ Buffer Compression Demo.\n\n");

    BYTE Input[4096]{};
    BYTE Compressed[8192]{};
    BYTE Restored[4096]{};

    RtlFillMemory(&Input[0],
                  sizeof(Input),
                  'A');

    const LMQ_COMPRESSIONTYPE Types[]{ LMQ_COMPRESSION_LZ4, LMQ_COMPRESSION_DEFLATE };

    for (const LMQ_COMPRESSIONTYPE Type : Types)
    {
        LMQ_COMPRESSIONWORKSPACE Workspace{};

        CHECK(LmqAllocateCompressionWorkspace(Type,
                                              &Workspace));

        SIZE_T CompressedSize{};
        SIZE_T RestoredSize{};

        //
        // A workspace belongs to one caller. Reuse it for sequential calls.
        //

        CHECK(LmqCompressBuffer(&Input[0],
                                sizeof(Input),
                                &Compressed[0],
                                sizeof(Compressed),
                                Type,
                                &CompressedSize,
                                Workspace));

        CHECK(LmqDecompressBuffer(&Compressed[0],
                                  CompressedSize,
                                  &Restored[0],
                                  sizeof(Restored),
                                  Type,
                                  &RestoredSize));

        if ((RestoredSize != sizeof(Input)) ||
            (RtlCompareMemory(&Restored[0],
                              &Input[0],
                              sizeof(Input)) != sizeof(Input)))
        {
            PRINT_HR(E_UNEXPECTED);

            return 1;
        }

        printf("%s: %zu -> %zu -> %zu bytes, contents verified.\n",
               (Type == LMQ_COMPRESSION_LZ4) ? "LZ4" : "DEFLATE",
               sizeof(Input),
               CompressedSize,
               RestoredSize);

        CHECK(LmqFreeCompressionWorkspace(&Workspace));
    }

    return 0;
}
