/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    CppProjection.cpp

Abstract:

    Dispatches the C++ projection sample modes.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#include "Samples.hpp"

#include <stdio.h>

static
bool
LmqiOption (
    PCWSTR Value,
    PCWSTR Expected
    ) noexcept
{
    return CompareStringOrdinal(Value, -1, Expected, -1, FALSE) == CSTR_EQUAL;
}

#pragma warning(push)
#pragma warning(disable: 26429 26461) // The CRT supplies the counted writable argument vector.

int
wmain (
    _In_ int Argc,
    _In_reads_(Argc) PWSTR* Argv
    )
{
    printf("\nLwMQ C++20 projection samples\n\n");

    try
    {
        if (Argc == 1)
        {
            LmqpSampleData();
            LmqpSampleMessaging();
            LmqpSampleRawBuffers();
            LmqpSampleRoutes();

            return 0;
        }

        if (Argc == 3)
        {
#pragma warning(suppress: 26481) // The argument count covers these two positions.
            const PCWSTR Mode{ Argv[1] };
#pragma warning(suppress: 26481) // The argument count covers these two positions.
            const PCWSTR Value{ Argv[2] };

            if (LmqiOption(Mode, L"-store"))
            {
                LmqpSampleStore(Value);

                return 0;
            }

            if (LmqiOption(Mode, L"-file"))
            {
                LmqpSampleFile(Value);

                return 0;
            }

            if (LmqiOption(Mode, L"-locator"))
            {
                LmqpSampleLocator(Value);

                return 0;
            }

            const bool SendOne{ LmqiOption(Mode, L"-send") };
            const bool SendMany{ LmqiOption(Mode, L"-send-many") };
            const bool ReceiveOne{ LmqiOption(Mode, L"-receive") };
            const bool ReceiveMany{ LmqiOption(Mode, L"-receive-many") };
            if (SendOne || SendMany || ReceiveOne || ReceiveMany)
            {
                LmqpSampleIpcDirect(Value, SendOne || SendMany, SendMany || ReceiveMany);

                return 0;
            }
        }

        fputs("Usage: CppProjection [-file path | -store path | -locator endpoint]\n"
              "       CppProjection -send|-receive|-send-many|-receive-many endpoint\n",
              stderr);

        return 2;
    }
    catch (const lwmq::Error& Error)
    {
        fprintf(stderr, "%s (0x%08lX).\n", Error.what(), std::bit_cast<ULONG>(Error.Status()));

        return 1;
    }
    catch (const std::exception& Error)
    {
        fprintf(stderr, "%s\n", Error.what());

        return 1;
    }
}

#pragma warning(pop)
