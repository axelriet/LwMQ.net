/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    Stopwatch.cpp

Abstract:

    Monotonic tick counts and elapsed-time conversion.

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

#include <api-lwmq-time.h>

#include <api-lwmq-samples-common.h>

int
main (
    VOID
)
{
    printf("\nStopwatch 1.0 - LwMQ Elapsed Time Demo.\n\n");

    const UINT64 Start{ LmqGetTickCountNs() };

    Sleep(10);

    const UINT64 Stop{ LmqGetTickCountNs() };
    const UINT64 Elapsed{ LmqTimeElapsedNs(Start,
                                           Stop) };

    printf("Requested sleep: 10 ms\nElapsed: %.3f ms\n",
           Elapsed / 1'000'000.0);

    printf("A sleep can take longer than requested. Use these functions to time work, too.\n");

    //
    // Reversed timestamps produce zero rather than an unsigned underflow.
    //

    printf("Reversed timestamps: %llu ns\n",
           LmqTimeElapsedNs(Stop,
                            Start));

    return 0;
}
