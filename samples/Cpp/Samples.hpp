/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    Samples.hpp

Abstract:

    Entry points for the C++ projection samples.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#pragma once

#include <api-lwmq-common.hpp>

VOID
LmqpSampleMessaging (
    VOID
    );

VOID
LmqpSampleRawBuffers (
    VOID
    );

VOID
LmqpSampleIpcDirect (
    PCWSTR Name,
    bool Send,
    bool Many
    );

VOID
LmqpSampleData (
    VOID
    );

VOID
LmqpSampleStore (
    PCWSTR Path
    );

VOID
LmqpSampleFile (
    PCWSTR Path
    );

VOID
LmqpSampleRoutes (
    VOID
    );

VOID
LmqpSampleLocator (
    PCWSTR Endpoint
    );
