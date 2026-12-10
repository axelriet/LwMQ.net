/*++

Copyright (c) Axel Rietschin Software Development, LLC
SPDX-License-Identifier: MIT

Module Name:

    Messaging.cpp

Abstract:

    Demonstrates messages, raw buffers, and cross-process IPC Direct with one or eight producers.

Author:

    Axel Rietschin (02-Dec-2026)

Environment:

    User Mode.

--*/

#include <api-lwmq-messaging.hpp>

#include "Samples.hpp"

#include <algorithm>
#include <array>
#include <mutex>
#include <stdio.h>
#include <thread>
#include <vector>

#pragma warning(push)
#pragma warning(disable: 26821) // The std::span operations use checked extents, ranges or counted APIs.

namespace
{

using namespace lwmq::messaging;

constexpr UINT32 WaitMs{ 15'000 };
constexpr UINT32 MessagesPerProducer{ 128 };
constexpr UINT32 MaximumProducers{ 8 };

struct WorkItem
{
    UINT32 Producer;
    UINT32 Sequence;
};
static_assert(sizeof(WorkItem) == 8);

VOID
LmqiProduce (
    const Sender& Queue,
    UINT32 Producer
    )
{
    for (UINT32 Sequence = 0; Sequence < MessagesPerProducer; ++Sequence)
    {
        const WorkItem Item{ Producer, Sequence };
        Queue.Write(std::as_bytes(std::span{ &Item, 1 }), WaitMs);
    }
}

VOID
LmqiProduceConcurrently (
    const std::vector<Sender>& Queues
    )
{
    std::mutex Gate;
    std::array<std::exception_ptr, MaximumProducers> Errors{};
    std::vector<std::jthread> Workers;
    Workers.reserve(Queues.size());
    std::unique_lock Start{ Gate };

    UINT32 Producer{};
    for (const auto& Queue : Queues)
    {
        auto& Error{ Errors.at(Producer) };
        Workers.emplace_back([&Gate, &Queue, &Error, Producer]()
        {
            try
            {
                {
                    const std::lock_guard WaitForStart{ Gate };
                }
                LmqiProduce(Queue, Producer);
            }
            catch (...)
            {
                Error = std::current_exception();
            }
        });

        ++Producer;
    }

    Start.unlock();

    for (auto& Worker : Workers)
    {
        Worker.join();
    }

    for (const auto& Error : Errors)
    {
        if (Error)
        {
            std::rethrow_exception(Error);
        }
    }
}

}

VOID
LmqpSampleMessaging (
    VOID
    )
{
    using namespace lwmq::messaging;

    const Runtime Session;
    Channel Input{ Session };
    Channel Output{ Session };
    WCHAR Endpoint[80]{};

    lwmq::Check(StringCchPrintfW(&Endpoint[0],
                                 _countof(Endpoint),
                                 L"inproc://cpp-sample-%lu",
                                 GetCurrentProcessId()));

    static_cast<VOID>(Input.AddTransport(&Endpoint[0], { 0, 0, 0, LMQ_TRANSPORTCREATIONFLAGS_RECEIVE }));
    static_cast<VOID>(Output.AddTransport(&Endpoint[0], { 0, 0, 0, LMQ_TRANSPORTCREATIONFLAGS_SEND }));
    const auto Queue{ Output.AddSender() };
    Input.Open(LMQ_CHANNELROLE_SERVER);
    Output.Open(LMQ_CHANNELROLE_CLIENT, LMQ_RECEIVEQUEUETYPE_NA);

    constexpr std::array<CHAR, 3> First{ 'L', 'w', 'M' };
    constexpr std::array<CHAR, 2> Second{ 'Q', '!' };
    Message MessageToSend{ Session, 2 };
    MessageToSend.Append(std::as_bytes(std::span{ First }), 42);
    MessageToSend.Append(std::as_bytes(std::span{ Second }));
    Queue.Post(MessageToSend);
    const auto Received{ Input.Receive(WaitMs) };
    const auto Frame{ Received.GetFrame(0) };
    lwmq::Check(Received.FrameCount() == 2 &&
                Frame.Timestamp == 42 &&
                std::ranges::equal(Frame.Data, std::as_bytes(std::span{ First })) &&
                std::ranges::equal(Received.GetFrame(1).Data, std::as_bytes(std::span{ Second })) ? S_OK : E_FAIL);

    printf("Multipart InProc message passed.\n");
}

VOID
LmqpSampleRawBuffers (
    VOID
    )
{
    using namespace lwmq::messaging;

    const Runtime Session;
    Channel Input{ Session, LMQ_CHANNELTYPE_RAW_ONE_TO_ONE };
    Channel Output{ Session, LMQ_CHANNELTYPE_RAW_ONE_TO_ONE };
    WCHAR Endpoint[80]{};

    lwmq::Check(StringCchPrintfW(&Endpoint[0],
                                 _countof(Endpoint),
                                 L"npipe://cpp-raw-%lu",
                                 GetCurrentProcessId()));

    const auto InputPort{ Input.AddTransport(&Endpoint[0], { 4096, 0, 2, LMQ_TRANSPORTCREATIONFLAGS_RECEIVE }) };
    const auto OutputPort{ Output.AddTransport(&Endpoint[0], { 4096, 2, 0, LMQ_TRANSPORTCREATIONFLAGS_SEND }) };
    Input.Open(LMQ_CHANNELROLE_SERVER, LMQ_RECEIVEQUEUETYPE_NA);
    Output.Open(LMQ_CHANNELROLE_CLIENT, LMQ_RECEIVEQUEUETYPE_NA);

    constexpr std::array Data{ std::byte{ 0x12 }, std::byte{ 0x34 } };
    auto Send{ OutputPort.GetBuffer(WaitMs) };
    const auto Destination{ Send.Bytes() };
    lwmq::Check(Destination.size() >= Data.size() ? S_OK : E_FAIL);
    std::ranges::copy(Data, Destination.begin());
    Send.Send(Data.size());

    auto Receive{ InputPort.Receive(WaitMs) };
    const bool Match{ std::ranges::equal(Receive.Bytes(), Data) };
    lwmq::Check(Receive.Dispose() == S_OK && Match ? S_OK : E_FAIL);

    printf("Named-pipe raw buffer passed.\n");
}

VOID
LmqpSampleIpcDirect (
    PCWSTR Name,
    bool Send,
    bool Many
    )
{
    using namespace lwmq::messaging;
    const Runtime Session;
    Channel Peer{ Session, LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE };
    WCHAR Endpoint[94]{};

    lwmq::Check(StringCchPrintfW(&Endpoint[0],
                                 _countof(Endpoint),
                                 L"ipc+direct://%ls",
                                 Name));

    const UINT32 Producers{ Many ? MaximumProducers : 1 };
    constexpr UINT32 MultiProducerTotal{ MaximumProducers * MessagesPerProducer };
    const UINT32 Total{ Many ? MultiProducerTotal : MessagesPerProducer };
    static_cast<VOID>(Peer.AddIpcDirectTransport(&Endpoint[0], sizeof(WorkItem)));
    std::vector<Sender> Queues;
    const UINT32 QueueCount{ Send ? Producers : 1 };
    Queues.reserve(QueueCount);

    for (UINT32 Index = 0; Index < QueueCount; ++Index)
    {
        Queues.emplace_back(Peer.AddSender(LMQ_SENDQUEUETYPE_IPC_DIRECT));
    }

    Peer.Open(Send ? LMQ_CHANNELROLE_CLIENT : LMQ_CHANNELROLE_SERVER);

    if (Send)
    {
        if (Many)
        {
            LmqiProduceConcurrently(Queues);
        }
        else
        {
            LmqiProduce(Queues.front(), 0);
        }

        Peer.VisitIpcDirect(WaitMs, [Total](Frame Reply)
        {
            lwmq::Check(Reply.Data.size() == sizeof(Total) ? S_OK : E_FAIL);

            UINT32 Count{};
            RtlCopyMemory(&Count, Reply.Data.data(), sizeof(Count));
            lwmq::Check(Count == Total ? S_OK : E_FAIL);
        });

        printf("Acknowledged %u messages from %u producer thread(s).\n", Total, Producers);
    }
    else
    {
        std::vector<UINT32> Expected(Producers, 0);
        for (UINT32 Index = 0; Index < Total; ++Index)
        {
            Peer.VisitIpcDirect(WaitMs, [&Expected](Frame Received)
            {
                lwmq::Check(Received.Data.size() == sizeof(WorkItem) ? S_OK : E_FAIL);

                WorkItem Item{};
                RtlCopyMemory(&Item, Received.Data.data(), sizeof(Item));
                auto& Sequence{ Expected.at(Item.Producer) };
                lwmq::Check(Item.Sequence == Sequence && Sequence < MessagesPerProducer ? S_OK : E_FAIL);
                ++Sequence;
            });
        }

        Queues.front().Write(std::as_bytes(std::span{ &Total, 1 }), WaitMs);
        printf("Validated %u messages from %u producer thread(s).\n", Total, Producers);
    }
}

#pragma warning(pop)
