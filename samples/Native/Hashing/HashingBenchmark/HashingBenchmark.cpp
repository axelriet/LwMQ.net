/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    HashingBenchmark.cpp

Abstract:

    LwMQ Hashing, CRC, and HMAC demo/benchmark.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

Author:

    Axel Rietschin (04-May-2026)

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

    printf("\nHashingBenchmark 1.0 - LwMQ Hashing, CRC, and HMAC API Demo.\n\nPayload text: %s bytes (%s KB). All times in microseconds.\n\n",
           &PayloadBytes[0],
           &PayloadKilobytes[0]);

    UINT64 StartNs{};

    //
    // CRC-16 Demo ----------------------------------------------------------------
    //

    UINT16 Crc16{};

    //
    // Warmup run.
    //

    CHECK(LmqBytesToCrc16(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc16));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToCrc16(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc16));

    PrintTime("CRC-16  ",
              LmqTimeElapsedNsSince(StartNs));

    //
    // CRC-32 Demo ----------------------------------------------------------------
    //

    UINT32 Crc32{};

    //
    // Warmup run.
    //

    CHECK(LmqBytesToCrc32(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc32));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToCrc32(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc32));

    PrintTime("CRC-32  ",
              LmqTimeElapsedNsSince(StartNs));

    //
    // CRC-64 Demo ----------------------------------------------------------------
    //

    UINT64 Crc64{};

    //
    // Warmup run.
    //

    CHECK(LmqBytesToCrc64(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc64));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToCrc64(&PayloadText[0],
                          sizeof(PayloadText),
                          &Crc64));

    PrintTime("CRC-64  ",
              LmqTimeElapsedNsSince(StartNs));

    //
    // Hash-64 Demo ----------------------------------------------------------------
    //

    UINT64 Hash64{};

    //
    // Warmup run.
    //

    CHECK(LmqBytesToHash64(&PayloadText[0],
                           sizeof(PayloadText),
                           &Hash64));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToHash64(&PayloadText[0],
                           sizeof(PayloadText),
                           &Hash64));

    PrintTime("Hash-64 ",
              LmqTimeElapsedNsSince(StartNs));


    //
    // Hash-128 Demo ----------------------------------------------------------------
    //

    LMQ_HASH Hash{};

    //
    // Warmup run.
    //

    CHECK(LmqBytesToHash(&PayloadText[0],
                         sizeof(PayloadText),
                         &Hash));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqBytesToHash(&PayloadText[0],
                         sizeof(PayloadText),
                         &Hash));

    PrintTime("Hash-128",
              LmqTimeElapsedNsSince(StartNs));

    //
    // HMAC Demo ----------------------------------------------------------------
    //

    LMQ_KEY Key{};
    LMQ_HMAC HMAC{};

    CHECK(LmqMakeRfc4122Key(&Key));

    //
    // Warmup run.
    //

    CHECK(LmqComputeHMAC(&PayloadText[0],
                         sizeof(PayloadText),
                         &Key,
                         FALSE,
                         &HMAC));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqComputeHMAC(&PayloadText[0],
                         sizeof(PayloadText),
                         &Key,
                         FALSE,
                         &HMAC));

    PrintTime("HMAC    ",
              LmqTimeElapsedNsSince(StartNs));

    CHECK(LmqVerifyHMAC(&PayloadText[0],
                        sizeof(PayloadText),
                        &Key,
                        FALSE,
                        &HMAC));

    //
    // Timed run.
    //

    StartNs = LmqGetTickCountNs();

    CHECK(LmqVerifyHMAC(&PayloadText[0],
                        sizeof(PayloadText),
                        &Key,
                        FALSE,
                        &HMAC));

    PrintTime("VerifyHM",
              LmqTimeElapsedNsSince(StartNs));

    return 0;
}
