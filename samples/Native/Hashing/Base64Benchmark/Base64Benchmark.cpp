/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    Base64Benchmark.cpp

Abstract:

    LwMQ Base64 demo/benchmark.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (15-May-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-time.h>
#include <api-lwmq-hash.h>

#include <PayloadText.inc>

void
PrintTime (
    _In_ PCSTR Label,
    _In_ UINT64 ElapsedNs
    )

/*++

Routine Description:

    Prints the elapsed time for a benchmark measurement.

Arguments:

    Label     - Supplies the display label.

    ElapsedNs - Supplies the elapsed time in nanoseconds.

--*/

{
    CHAR Elapsed[64]{};

    CHECK(SampleFormatFloat(ElapsedNs / 1'000.0,
                            1,
                            &Elapsed[0],
                            ARRAYSIZE(Elapsed)));

    printf("%s: %s [us] @ %.3f GB/sec.\n",
           Label,
           &Elapsed[0],
           sizeof(PayloadText) / (double)ElapsedNs);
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

    printf("\nBase64Benchmark 1.0 - LwMQ Base64 API Demo.\n\nPayload text: %s bytes (%s KB). All times in microseconds.\n\n",
           &PayloadBytes[0],
           &PayloadKilobytes[0]);

    UINT64 StartNs{};

    //
    // Base64 Demo ----------------------------------------------------------------
    //

    SIZE_T EncodedSize{ LmqInputSizeToBase64BufferSize(sizeof(PayloadText)) };
    CHAR* EncodedBuffer{};

    CHECK(SampleAllocate(EncodedSize,
                         reinterpret_cast<PVOID*>(&EncodedBuffer)));

    //
    // Warmup run.
    //

    CHECK(LmqBytesToBase64(&PayloadText[0],
                           sizeof(PayloadText),
                           EncodedBuffer,
                           &EncodedSize));

    SIZE_T DecodedSize{ LmqBase64BufferSizeToMaxOutputSize(EncodedSize) };

    BYTE* DecodedBuffer{};

    CHECK(SampleAllocate(DecodedSize,
                         reinterpret_cast<PVOID*>(&DecodedBuffer)));

    CHECK(LmqBase64ToBytes(EncodedBuffer,
                           EncodedSize,
                           DecodedBuffer,
                           &DecodedSize));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToBase64(&PayloadText[0],
                           sizeof(PayloadText),
                           EncodedBuffer,
                           &EncodedSize));

    PrintTime("Base64Encode",
              LmqTimeElapsedNsSince(StartNs));

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBase64ToBytes(EncodedBuffer,
                           EncodedSize,
                           DecodedBuffer,
                           &DecodedSize));

    PrintTime("Base64Decode",
              LmqTimeElapsedNsSince(StartNs));

    CHECK(SampleFree(reinterpret_cast<PVOID*>(&EncodedBuffer)));
    CHECK(SampleFree(reinterpret_cast<PVOID*>(&DecodedBuffer)));

    return 0;
}
