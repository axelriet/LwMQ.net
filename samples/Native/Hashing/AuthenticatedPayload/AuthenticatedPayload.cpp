/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    AuthenticatedPayload.cpp

Abstract:

    Reusable message authentication and rejection of changed data.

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

#include <api-lwmq-hash.h>

int
main (
    VOID
)
{
    printf("\nAuthenticatedPayload 1.0 - LwMQ Message Authentication Demo.\n\n");

    LMQ_KEY Key{};
    LMQ_HMAC Hmac{};
    LMQ_HMAC_CONTEXT Context{};
    BYTE Payload[256]{};

    RtlFillMemory(&Payload[0],
                  sizeof(Payload),
                  0x5A);

    CHECK(LmqMakeRfc4122Key(&Key));

    CHECK(LmqInitHMACEx(&Key,
                        FALSE,
                        &Context));

    //
    // Keep the key private. The context can be reused for sequential calls.
    // Send the authentication code with the payload, never the key.
    //

    CHECK(LmqComputeHMACEx(&Payload[0],
                           sizeof(Payload),
                           &Context,
                           &Hmac));

    CHECK(LmqVerifyHMACEx(&Payload[0],
                          sizeof(Payload),
                          &Context,
                          &Hmac));

    printf("Authentication succeeded.\n");

    Payload[0] ^= 1;

    const HRESULT hr{ LOG_IF_FAILED(LmqVerifyHMACEx(&Payload[0],
                                                    sizeof(Payload),
                                                    &Context,
                                                    &Hmac)) };

    CHECK(LmqDestroyHMACEx(&Context));
    CHECK(LmqEraseKey(&Key));

    if (SUCCEEDED(hr))
    {
        PRINT_HR(E_UNEXPECTED);

        return 1;
    }

    printf("Modified payload rejected.\n");

    return 0;
}
