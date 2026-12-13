/*++

Copyright (c) Axel Rietschin Software Development, LLC

Module Name:

    BluetoothLink.cpp

Abstract:

    A finite raw buffer request/reply exchange between two computers over a
    Bluetooth RFCOMM link (bth://), with explicit roles. The sample lists the
    Bluetooth radios of this computer, so that the address of the server
    radio can be given to the client.

Prerequisites:

    Install the LwMQ SDK and WIL headers before building.
    Set LMQ_WIL_INCLUDE to the folder that contains
    wil\result.h. Restart Visual Studio after you set the
    SDK and WIL environment variables. See the build
    instructions in docs/guide/samples.rst in this repository.

    Each computer needs a Bluetooth radio, and the two radios must be
    paired in Windows before the client runs. The transport does not start
    a pairing.

Author:

    Axel Rietschin (11-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <BluetoothAPIs.h>

#include <api-lwmq-messaging.h>

#define SERVICE_ID L"a3f2c6e8-5b14-4d7a-9e03-61c8b27d4f95"

_Must_inspect_result_
static
HRESULT
SamplePrintRadios (
    VOID
    )

/*++

Routine Description:

    Prints the name and the address of each Bluetooth radio of this
    computer. The address is the 12 hexadecimal digits that a client puts in
    the descriptor of the server: bth://ADDRESS/SERVICE.

Return Value:

    HRESULT

--*/

{
#pragma warning(suppress: 26496) // The API takes a pointer to a non-const structure.
    BLUETOOTH_FIND_RADIO_PARAMS Params{ sizeof(Params) };
    HANDLE Radio{};

    HBLUETOOTH_RADIO_FIND Find{ BluetoothFindFirstRadio(&Params,
                                                        &Radio) };

    if (Find == nullptr)
    {
        const DWORD Error{ GetLastError() };

        if (Error == ERROR_NO_MORE_ITEMS)
        {
            printf("No Bluetooth radio found on this computer.\n");

            return S_OK;
        }

        RETURN_HR(HRESULT_FROM_WIN32(Error));
    }

    do
    {
        BLUETOOTH_RADIO_INFO Info{ sizeof(Info) };

        const DWORD Status{ BluetoothGetRadioInfo(Radio,
                                                  &Info) };

        CloseHandle(Radio);

        if (Status != ERROR_SUCCESS)
        {
            BluetoothFindRadioClose(Find);

            RETURN_HR(HRESULT_FROM_WIN32(Status));
        }

        printf("Radio %ls: %012I64X\n",
               &Info.szName[0],
               Info.address.ullLong);
    }
    while (BluetoothFindNextRadio(Find,
                                  &Radio));

    BluetoothFindRadioClose(Find);

    return S_OK;
}

int
wmain (
    int Argc,
    WCHAR* Argv[]
    )
{
    printf("\nBluetoothLink 1.0 - LwMQ Bluetooth RFCOMM Demo.\n\n");

    const bool Server{ (Argc >= 2) && (CompareStringOrdinal(Argv[1],
                                                            -1,
                                                            L"server",
                                                            -1,
                                                            FALSE) == CSTR_EQUAL) };

    const bool Client{ (Argc >= 2) && (CompareStringOrdinal(Argv[1],
                                                            -1,
                                                            L"client",
                                                            -1,
                                                            FALSE) == CSTR_EQUAL) };

    //
    // server [service] or client radio [service].
    //

    if ((!Server && !Client) ||
        (Server && (Argc > 3)) ||
        (Client && ((Argc < 3) || (Argc > 4))))
    {
        printf("Usage: BluetoothLink server [service-guid]\n");
        printf("       BluetoothLink client <radio-address> [service-guid]\n");
        printf("Pair the two radios in Windows first. Start the server, then the client.\n");
        printf("The client names the radio of the server (12 hexadecimal digits, no separators).\n");
        printf("Default service: %ls\n\n", SERVICE_ID);

        CHECK(SamplePrintRadios());

        SamplePrintTransportSchemes(TRUE,
                                    TRUE);

        return 1;
    }

    PCWSTR Radio{ Server ? L"*" : Argv[2] };
    PCWSTR Service{ SERVICE_ID };

    if (Server && (Argc == 3))
    {
        Service = Argv[2];
    }
    else if (Client && (Argc == 4))
    {
        Service = Argv[3];
    }

    WCHAR Uri[160];

    CHECK(StringCchPrintfW(&Uri[0],
                           ARRAYSIZE(Uri),
                           L"bth://%ls/%ls",
                           Radio,
                           Service));

    printf("Transport: %ls\n\n", &Uri[0]);

    if (Server)
    {
        CHECK(SamplePrintRadios());

        printf("\nWaiting for the client.\n");
    }

    CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Channel{};
    LMQ_TRANSPORT Transport{};

    CHECK(LmqCreateChannel(LMQ_CHANNELTYPE_RAW_ONE_TO_ONE,
                           &Channel));

    CHECK(LmqAddTransport(Channel,
                          &Uri[0],
                          256,
                          4,
                          4,
                          LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                          &Transport));

    CHECK(LmqOpenChannel(Channel,
                         Server ? LMQ_CHANNELROLE_SERVER : LMQ_CHANNELROLE_CLIENT,
                         LMQ_RECEIVEQUEUETYPE_NA,
                         LMQ_QUEUECAPACITY_NA));

    //
    // The receive buffer belongs to the transport. Use a separate send buffer
    // for the reply, then dispose of the receive buffer before the next turn.
    // A connection attempt over Bluetooth takes longer than over a network, so
    // the first wait is long.
    //

    for (UINT32 Sequence = 0; Sequence < 100; Sequence++)
    {
        PLMQ_TRANSPORTBUFFER Received{};
        PLMQ_TRANSPORTBUFFER Outgoing{};

        if (Server)
        {
            CHECK(LmqRawChannelReceiveBuffer(Transport,
                                             60'000,
                                             &Received));

            _Analysis_assume_(Received != nullptr);
        }

        CHECK(LmqRawChannelGetBuffer(Transport,
                                     60'000,
                                     &Outgoing));

        _Analysis_assume_(Outgoing != nullptr);

        if (Outgoing->BufferSizeBytes < sizeof(Sequence))
        {
            PRINT_HR(E_UNEXPECTED);

            return 1;
        }

        if (Server)
        {
            if ((Received->BufferSizeBytes != sizeof(Sequence)) ||
                (memcmp(Received->Buffer,
                        &Sequence,
                        sizeof(Sequence)) != 0))
            {
                PRINT_HR(E_UNEXPECTED);

                return 1;
            }
        }

        memcpy(Outgoing->Buffer,
               &Sequence,
               sizeof(Sequence));

        Outgoing->BufferSizeBytes = sizeof(Sequence);

        CHECK(LmqRawChannelSendBuffer(Transport,
                                      &Outgoing,
                                      FALSE));

        if (!Server)
        {
            CHECK(LmqRawChannelReceiveBuffer(Transport,
                                             60'000,
                                             &Received));

            _Analysis_assume_(Received != nullptr);

            if ((Received->BufferSizeBytes != sizeof(Sequence)) ||
                (memcmp(Received->Buffer,
                        &Sequence,
                        sizeof(Sequence)) != 0))
            {
                PRINT_HR(E_UNEXPECTED);

                return 1;
            }
        }

        CHECK(LmqRawChannelDisposeBuffer(Transport,
                                         &Received,
                                         FALSE));
    }

    printf("100 request/reply buffer exchanges completed.\n");

    CHECK(LmqCloseChannel(Channel,
                          5'000));

    CHECK(LmqDestroyChannel(&Channel));
    CHECK(LmqTerminate());

    return 0;
}
