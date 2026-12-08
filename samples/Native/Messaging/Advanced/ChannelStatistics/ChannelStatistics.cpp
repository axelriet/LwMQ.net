/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    ChannelStatistics.cpp

Abstract:

    Channel controls: a receive size limit, the counters, the placement of
    the send service thread, and the failure status.

Prerequisites:

    Install the LwMQ SDK and WIL headers. Both endpoints run in one process,
    over TCP loopback and inproc. The option -port selects the TCP port
    (default 5556). This sample needs no elevation.

Author:

    Axel Rietschin (08-Nov-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-samples-common.h>

#include <api-lwmq-messaging.h>

constexpr USHORT DEFAULT_PORT{ 5556 };

//
// The server transport has smaller buffers than the client transport, and the
// server channel limits the payload of a received message. Three payload sizes
// show three outcomes: delivered, discarded by the receiver (above the limit),
// and dropped by the sender (does not fit an empty buffer of the peer).
//

constexpr SIZE_T SERVER_BUFFER_BYTES{ 1024 };
constexpr SIZE_T CLIENT_BUFFER_BYTES{ 4096 };
constexpr UINT64 RECEIVE_LIMIT_BYTES{ 256 };
constexpr UINT64 SMALL_PAYLOAD_BYTES{ 64 };
constexpr UINT64 LARGE_PAYLOAD_BYTES{ 512 };
constexpr UINT64 OVERSIZED_PAYLOAD_BYTES{ 2048 };
constexpr ULONG SMALL_COUNT{ 3 };
constexpr ULONG LARGE_COUNT{ 2 };

//
// The content of the payload has no effect on the counters.
//

static const BYTE g_Payload[OVERSIZED_PAYLOAD_BYTES]{};

static
HRESULT
PostPayload (
    _In_ LMQ_SENDQUEUE Queue,
    _In_ UINT64 Bytes
    ) noexcept

/*++

Routine Description:

    Posts a message with the requested number of payload bytes.

Arguments:

    Queue - Supplies the send queue handle.

    Bytes - Supplies the number of payload bytes to post.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_HR_IF(E_INVALIDARG,
                 Bytes > sizeof(g_Payload));

    LMQ_MESSAGE Message{};

    RETURN_IF_FAILED(LmqCreateMessage(1,
                                      &Message));

    HRESULT hr{ LmqAppendFrame(Message,
                               &g_Payload[0],
                               Bytes,
                               LMQ_TIMESTAMP_NONE) };

    if (SUCCEEDED(hr))
    {
        hr = LmqPostMessage(Queue,
                            &Message,
                            0);
    }

    //
    // A failed post keeps the ownership of the message with the caller.
    //

    if (FAILED(hr))
    {
#pragma warning(suppress: 26447) // WIL logging does not throw; C++ exceptions are disabled.
        LOG_IF_FAILED(LmqDestroyUnpostedMessage(&Message));
        RETURN_HR(hr);
    }

    return S_OK;
}

static
HRESULT
PrintStatistics (
    _In_ PCSTR Title,
    _In_ LMQ_CHANNEL Channel,
    _In_opt_ LMQ_TRANSPORT Transport,
    _Out_ PLMQ_CHANNELSTATISTICS Statistics
    ) noexcept

/*++

Routine Description:

    Reads and prints statistics for the channel or one transport.

    Without an input, GETSTATISTICS returns the counters of the channel.
    With the LMQ_TRANSPORT of one of its transports as the input, it returns
    the share of that transport. The counters cover the whole life of the
    channel.

Arguments:

    Title      - Supplies the heading printed before the results.

    Channel    - Supplies the channel handle.

    Transport  - Supplies the optional transport whose counters are
                 requested.

    Statistics - Receives the returned channel statistics.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    ULONG BytesReturned{};

    if (Transport != nullptr)
    {
        RETURN_IF_FAILED(LmqChannelControl(Channel,
                                           LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                                           &Transport,
                                           sizeof(Transport),
                                           Statistics,
                                           sizeof(*Statistics),
                                           &BytesReturned));
    }
    else
    {
        RETURN_IF_FAILED(LmqChannelControl(Channel,
                                           LMQ_CHANNELCONTROLCODE_GETSTATISTICS,
                                           nullptr,
                                           0,
                                           Statistics,
                                           sizeof(*Statistics),
                                           &BytesReturned));
    }

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     BytesReturned != sizeof(*Statistics),
                     "Unexpected statistics size.");

    printf("%s\n",
           Title);

    printf("  MessagesDroppedNotFittingBuffer  %llu\n",
           Statistics->MessagesDroppedNotFittingBuffer);

    printf("  BuffersDiscardedMalformed        %llu\n",
           Statistics->BuffersDiscardedMalformed);

    printf("  MessagesDiscardedTooLarge        %llu\n",
           Statistics->MessagesDiscardedTooLarge);

    printf("  Reserved                         %llu\n",
           Statistics->Reserved);

    return S_OK;
}

static
HRESULT
PrintFailureStatus (
    _In_ PCSTR Title,
    _In_ LMQ_CHANNEL Channel,
    _Out_ PLMQ_CHANNELFAILURESTATUS Status
    ) noexcept

/*++

Routine Description:

    Reads and prints the channel's failure status.

    GETFAILURESTATUS takes no input. It reports the permanent transport
    failures since the last open. A lost peer and a timeout are not
    failures.

Arguments:

    Title   - Supplies the heading printed before the results.

    Channel - Supplies the channel handle.

    Status  - Receives the returned channel failure status.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqChannelControl(Channel,
                                       LMQ_CHANNELCONTROLCODE_GETFAILURESTATUS,
                                       nullptr,
                                       0,
                                       Status,
                                       sizeof(*Status),
                                       nullptr));

    printf("%s\n",
           Title);

    printf("  SendFailure                0x%08lx\n",
           Status->SendFailure);

    printf("  ReceiveFailure             0x%08lx\n",
           Status->ReceiveFailure);

    printf("  FailedSendingTransports    %lu\n",
           Status->FailedSendingTransports);

    printf("  FailedReceivingTransports  %lu\n",
           Status->FailedReceivingTransports);

    return S_OK;
}

static
HRESULT
PlaceServiceThread (
    _In_ LMQ_CHANNEL Channel
    ) noexcept

/*++

Routine Description:

    Pins the channel service thread within the caller's processor group.

    The two placement controls act on the send service thread of an open
    channel. Make the highest processor of the group of the calling thread
    the ideal processor of the thread, then restrict the thread to that
    processor. Each control returns the previous value in its output buffer.

Arguments:

    Channel - Supplies the channel handle.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    GROUP_AFFINITY Current{};

    RETURN_IF_WIN32_BOOL_FALSE(GetThreadGroupAffinity(GetCurrentThread(),
                                                      &Current));

    ULONG Highest{};

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     BitScanReverse64(&Highest,
                                      Current.Mask) == 0,
                     "The affinity mask is empty.");

    PROCESSOR_NUMBER Ideal{};
    PROCESSOR_NUMBER PreviousIdeal{};

    Ideal.Group = Current.Group;

#pragma warning(suppress: 26447) // The intsafe helpers do not throw; C++ exceptions are disabled.
    RETURN_IF_FAILED(ULongToUChar(Highest,
                                  &Ideal.Number));

    RETURN_IF_FAILED(LmqChannelControl(Channel,
                                       LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR,
                                       &Ideal,
                                       sizeof(Ideal),
                                       &PreviousIdeal,
                                       sizeof(PreviousIdeal),
                                       nullptr));

    GROUP_AFFINITY Affinity{};
    GROUP_AFFINITY PreviousAffinity{};

    Affinity.Group = Current.Group;
    Affinity.Mask = KAFFINITY{ 1 } << Highest;

    RETURN_IF_FAILED(LmqChannelControl(Channel,
                                       LMQ_CHANNELCONTROLCODE_SERVICETHREADGROUPAFFINITY,
                                       &Affinity,
                                       sizeof(Affinity),
                                       &PreviousAffinity,
                                       sizeof(PreviousAffinity),
                                       nullptr));

    const ULONG PreviousNumber{ PreviousIdeal.Number };
    const ULONG Number{ Ideal.Number };
    const ULONGLONG PreviousMask{ PreviousAffinity.Mask };
    const ULONGLONG Mask{ Affinity.Mask };

    printf("  Ideal processor: group %hu, processor %lu -> group %hu, processor %lu\n",
           PreviousIdeal.Group,
           PreviousNumber,
           Ideal.Group,
           Number);

    printf("  Group affinity:  group %hu, mask 0x%016llx -> group %hu, mask 0x%016llx\n",
           PreviousAffinity.Group,
           PreviousMask,
           Affinity.Group,
           Mask);

    return S_OK;
}

static
HRESULT
Run (
    _In_ USHORT Port
    )

/*++

Routine Description:

    Exchanges messages and queries channel statistics and failure status.

Arguments:

    Port - Supplies the transport port.

Return Value:

    HRESULT

    S_OK on success or an HRESULT failure.

--*/

{
    RETURN_IF_FAILED(LmqInitialize(LMQ_CURRENT_API_VERSION));

    LMQ_CHANNEL Server{};
    LMQ_CHANNEL Client{};
    LMQ_CHANNEL SecondServer{};
    LMQ_CHANNEL DeadEnd{};
    LMQ_CHANNEL Probe{};

    const auto Cleanup{ wil::scope_exit([&]()
    {
        if (Client != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Client,
                                          5'000));

            LOG_IF_FAILED(LmqDestroyChannel(&Client));
        }

        if (Server != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Server,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Server));
        }

        //
        // The second server never opens: it is destroyed without a close.
        //

        if (SecondServer != nullptr)
        {
            LOG_IF_FAILED(LmqDestroyChannel(&SecondServer));
        }

        if (Probe != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(Probe,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&Probe));
        }

        if (DeadEnd != nullptr)
        {
            LOG_IF_FAILED(LmqCloseChannel(DeadEnd,
                                          0));

            LOG_IF_FAILED(LmqDestroyChannel(&DeadEnd));
        }

        LOG_IF_FAILED(LmqTerminate());
    })};

    WCHAR Descriptor[64]{};

    RETURN_IF_FAILED(StringCchPrintfW(&Descriptor[0],
                                      ARRAYSIZE(Descriptor),
                                      L"tcp://127.0.0.1:%hu",
                                      Port));

    //
    // The server receives, the client sends. The server has the smaller
    // buffers: the client learns their size when it connects.
    //

    LMQ_TRANSPORT ServerTransport{};
    LMQ_SENDQUEUE ClientQueue{};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Server));

    RETURN_IF_FAILED(LmqAddTransport(Server,
                                     &Descriptor[0],
                                     SERVER_BUFFER_BYTES,
                                     0,
                                     16,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     &ServerTransport));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Client));

    RETURN_IF_FAILED(LmqAddTransport(Client,
                                     &Descriptor[0],
                                     CLIENT_BUFFER_BYTES,
                                     16,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(Client,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &ClientQueue));

    //
    // MAXRECEIVEMESSAGESIZE is legal at any time, also before the channel is
    // opened. Zero, the default, means no limit. The output receives the
    // previous value.
    //

    UINT64 Limit{ RECEIVE_LIMIT_BYTES };
    UINT64 PreviousLimit{};

    RETURN_IF_FAILED(LmqChannelControl(Server,
                                       LMQ_CHANNELCONTROLCODE_MAXRECEIVEMESSAGESIZE,
                                       &Limit,
                                       sizeof(Limit),
                                       &PreviousLimit,
                                       sizeof(PreviousLimit),
                                       nullptr));

    printf("Receive limit of the server channel: %llu -> %llu bytes, set before the open.\n",
           PreviousLimit,
           Limit);

    RETURN_IF_FAILED(LmqOpenChannel(Server,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                    LMQ_QUEUECAPACITY_UNBOUNDED));

    printf("The TCP server listens on %ls.\n",
           &Descriptor[0]);

    //
    // A second server cannot bind the same port: LmqOpenChannel() fails with
    // WSAEADDRINUSE and the channel stays closed. The open reports its own
    // failure. The failure status reports the failures of an open channel.
    //

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &SecondServer));

    RETURN_IF_FAILED(LmqAddTransport(SecondServer,
                                     &Descriptor[0],
                                     SERVER_BUFFER_BYTES,
                                     0,
                                     16,
                                     LMQ_TRANSPORTCREATIONFLAGS_RECEIVE,
                                     nullptr));

    const HRESULT Conflict{ LmqOpenChannel(SecondServer,
                                           LMQ_CHANNELROLE_SERVER,
                                           LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                           LMQ_QUEUECAPACITY_UNBOUNDED) };

    if (SUCCEEDED(Conflict))
    {
        LOG_IF_FAILED(LmqCloseChannel(SecondServer,
                                      0));

        RETURN_HR_MSG(E_UNEXPECTED,
                      "A second TCP server opened on a port that is in use.");
    }

    RETURN_HR_IF_MSG(Conflict,
                     Conflict != HRESULT_FROM_WIN32(WSAEADDRINUSE),
                     "The second server failed with an unexpected status.");

    RETURN_IF_FAILED(LmqDestroyChannel(&SecondServer));

    printf("A second server on the same port: LmqOpenChannel fails with 0x%08lx (WSAEADDRINUSE).\n",
           Conflict);

    //
    // The placement controls need an open channel: they act on its send
    // service thread. Before the open, they fail with E_UNEXPECTED.
    //

    PROCESSOR_NUMBER Early{};

    const HRESULT NotOpen{ LmqChannelControl(Client,
                                             LMQ_CHANNELCONTROLCODE_SERVICETHREADIDEALPROCESSOR,
                                             &Early,
                                             sizeof(Early),
                                             nullptr,
                                             0,
                                             nullptr) };

    RETURN_HR_IF_MSG(E_FAIL,
                     NotOpen != E_UNEXPECTED,
                     "A placement control did not fail before the open.");

    printf("Service thread placement before the open: 0x%08lx (E_UNEXPECTED). Open the channel first.\n",
           NotOpen);

    RETURN_IF_FAILED(LmqOpenChannel(Client,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    printf("Service thread placement of the open client channel:\n");

    RETURN_IF_FAILED(PlaceServiceThread(Client));

    //
    // Post in this order: one message that fits the client buffers but not
    // the server buffers, two messages above the receive limit, and three
    // small messages. TCP keeps the order: when the three small messages
    // arrive, the others were dropped or discarded, and the counters are
    // final.
    //

    RETURN_IF_FAILED(PostPayload(ClientQueue,
                                 OVERSIZED_PAYLOAD_BYTES));

    for (ULONG Index = 0; Index < LARGE_COUNT; Index++)
    {
        RETURN_IF_FAILED(PostPayload(ClientQueue,
                                     LARGE_PAYLOAD_BYTES));
    }

    for (ULONG Index = 0; Index < SMALL_COUNT; Index++)
    {
        RETURN_IF_FAILED(PostPayload(ClientQueue,
                                     SMALL_PAYLOAD_BYTES));
    }

    for (ULONG Index = 0; Index < SMALL_COUNT; Index++)
    {
        LMQ_MESSAGE Received{};
        UINT64 PayloadBytes{};

        RETURN_IF_FAILED(LmqReceiveMessage(Server,
                                           5'000,
                                           nullptr,
                                           &PayloadBytes,
                                           &Received));

        RETURN_IF_FAILED(LmqDisposeReceivedMessage(&Received));

        RETURN_HR_IF_MSG(E_UNEXPECTED,
                         PayloadBytes != SMALL_PAYLOAD_BYTES,
                         "Received a message with an unexpected payload size.");
    }

    printf("\nPosted 1 message of %llu bytes, %lu of %llu bytes and %lu of %llu bytes. Received %lu messages of %llu bytes.\n\n",
           OVERSIZED_PAYLOAD_BYTES,
           LARGE_COUNT,
           LARGE_PAYLOAD_BYTES,
           SMALL_COUNT,
           SMALL_PAYLOAD_BYTES,
           SMALL_COUNT,
           SMALL_PAYLOAD_BYTES);

    LMQ_CHANNELSTATISTICS ClientStatistics{};
    LMQ_CHANNELSTATISTICS ServerStatistics{};
    LMQ_CHANNELSTATISTICS TransportStatistics{};

    RETURN_IF_FAILED(PrintStatistics("Counters of the client channel (the sender):",
                                     Client,
                                     nullptr,
                                     &ClientStatistics));

    RETURN_IF_FAILED(PrintStatistics("Counters of the server channel (the receiver):",
                                     Server,
                                     nullptr,
                                     &ServerStatistics));

    RETURN_IF_FAILED(PrintStatistics("Share of the server transport:",
                                     Server,
                                     ServerTransport,
                                     &TransportStatistics));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (ClientStatistics.MessagesDroppedNotFittingBuffer != 1) ||
                     (ServerStatistics.MessagesDiscardedTooLarge != LARGE_COUNT) ||
                     (TransportStatistics.MessagesDiscardedTooLarge != LARGE_COUNT),
                     "The counters do not match the posted messages.");

    LMQ_CHANNELFAILURESTATUS Status{};

    printf("\n");

    RETURN_IF_FAILED(PrintFailureStatus("Failure status of the server channel (healthy):",
                                        Server,
                                        &Status));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Status.SendFailure != S_OK) ||
                     (Status.ReceiveFailure != S_OK) ||
                     (Status.FailedSendingTransports != 0) ||
                     (Status.FailedReceivingTransports != 0),
                     "The healthy server channel reports a failure.");

    //
    // A permanent failure: the inproc transport hands each message over to
    // the receive queue of its peer. A peer created without
    // LMQ_TRANSPORTCREATIONFLAGS_RECEIVE has none. This configuration error
    // does not go away: the first handover fails the sending transport for
    // good, and the channel reports it. A lost peer is not a failure: the
    // transport waits for the next peer. LmqOpenChannel() requires a send
    // queue for a channel with a sending transport: the dead end never uses
    // its queue.
    //

    LMQ_SENDQUEUE DeadEndQueue{};
    LMQ_SENDQUEUE ProbeQueue{};

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &DeadEnd));

    RETURN_IF_FAILED(LmqAddTransport(DeadEnd,
                                     L"inproc://ChannelStatistics-v1",
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(DeadEnd,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &DeadEndQueue));

    RETURN_IF_FAILED(LmqOpenChannel(DeadEnd,
                                    LMQ_CHANNELROLE_SERVER,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    RETURN_IF_FAILED(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                      &Probe));

    RETURN_IF_FAILED(LmqAddTransport(Probe,
                                     L"inproc://ChannelStatistics-v1",
                                     0,
                                     0,
                                     0,
                                     LMQ_TRANSPORTCREATIONFLAGS_SEND,
                                     nullptr));

    RETURN_IF_FAILED(LmqAddSendQueue(Probe,
                                     LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                     LMQ_SENDQUEUEPRIORITY_NORMAL,
                                     LMQ_QUEUECAPACITY_UNBOUNDED,
                                     &ProbeQueue));

    RETURN_IF_FAILED(LmqOpenChannel(Probe,
                                    LMQ_CHANNELROLE_CLIENT,
                                    LMQ_RECEIVEQUEUETYPE_NA,
                                    LMQ_QUEUECAPACITY_NA));

    //
    // The first post succeeds: the message is queued. The send service thread
    // fails to hand it over. The flush returns when the thread has taken every
    // queued message, so the failure is recorded when it returns.
    //

    RETURN_IF_FAILED(PostPayload(ProbeQueue,
                                 SMALL_PAYLOAD_BYTES));

    RETURN_IF_FAILED(LmqFlushChannel(Probe,
                                     5'000));

    printf("\n");

    RETURN_IF_FAILED(PrintFailureStatus("Failure status of the probe channel (the inproc peer cannot receive):",
                                        Probe,
                                        &Status));

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     (Status.SendFailure != HRESULT_FROM_WIN32(ERROR_NOT_SUPPORTED)) ||
                     (Status.FailedSendingTransports != 1),
                     "The probe channel does not report the permanent send failure.");

    const HRESULT Rejected{ PostPayload(ProbeQueue,
                                        SMALL_PAYLOAD_BYTES) };

    RETURN_HR_IF_MSG(E_UNEXPECTED,
                     Rejected != Status.SendFailure,
                     "LmqPostMessage did not report the permanent failure.");

    printf("LmqPostMessage now returns 0x%08lx (ERROR_NOT_SUPPORTED). The caller keeps the message and destroys it.\n",
           Rejected);

    printf("\nAll channel controls verified.\n");

    return S_OK;
}

static
void
PrintUsage (
    VOID
) noexcept

/*++

Routine Description:

    Prints the command-line options.

--*/

{
    printf("Usage: ChannelStatistics [-port PORT]\n\n"
           "  -port PORT   The TCP port of the loopback server (default %hu).\n"
           "  -help, -?    Print this text.\n",
           DEFAULT_PORT);
}

int
wmain (
    int Count,
    PWSTR* Arguments
    )
{
    printf("\nChannelStatistics 1.0 - LwMQ Channel Control and Statistics Demo.\n\n");

    USHORT Port{ DEFAULT_PORT };

    for (int Index = 1; Index < Count; Index++)
    {
        if ((CompareStringOrdinal(Arguments[Index],
                                  -1,
                                  L"-port",
                                  -1,
                                  TRUE) == CSTR_EQUAL) &&
            ((Index + 1) < Count))
        {
            UINT64 Value{};

            Index++;

            if (FAILED(LOG_IF_FAILED(SampleParsePositiveInteger(Arguments[Index],
                                                                &Value))) ||
                FAILED(LOG_IF_FAILED(ULongLongToUShort(Value,
                                                       &Port))))
            {
                printf("The port must be a number from 1 to 65535.\n\n");
                PrintUsage();

                return 1;
            }
        }
        else if ((CompareStringOrdinal(Arguments[Index],
                                       -1,
                                       L"-help",
                                       -1,
                                       TRUE) == CSTR_EQUAL) ||
                 (CompareStringOrdinal(Arguments[Index],
                                       -1,
                                       L"-?",
                                       -1,
                                       TRUE) == CSTR_EQUAL))
        {
            PrintUsage();

            return 0;
        }
        else
        {
            PrintUsage();

            return 1;
        }
    }

    const HRESULT Result{ LOG_IF_FAILED(Run(Port)) };

    if (FAILED(Result))
    {
        printf("The demo failed (HRESULT 0x%08lx). If the TCP port is in use, select another port with -port.\n",
               Result);
    }

    return FAILED(Result) ? 1 : 0;
}
