##########################
Channel Types and Topology
##########################

LwMQ has four channel cardinalities, each with a message variant and a raw
buffer variant. Cardinality counts the directions that the creation flags of
the **local transport instances** select. A duplex transport counts in both
directions. One multicast send transport can serve many remote receivers.

Standard channels can use transports of the same protocol or different
protocols. Select
each port's descriptor and send/receive flags independently. Client/server
roles are also independent: a listener or connector can send, receive,
or do both according to its direction flags.

.. list-table::
   :header-rows: 1
   :widths: 10 24 28 38

   * - Shape
     - Message type
     - Raw buffer type
     - Local transport limits
   * - 1:1
     - ``ONE_TO_ONE``
     - ``RAW_ONE_TO_ONE``
     - At most one receive-capable port and one send-capable port.
   * - 1:n
     - ``ONE_TO_MANY``
     - ``RAW_ONE_TO_MANY``
     - At most one receive-capable port; multiple send-capable ports.
   * - n:1
     - ``MANY_TO_ONE``
     - ``RAW_MANY_TO_ONE``
     - Multiple receive-capable ports; at most one send-capable port.
   * - n:m
     - ``MANY_TO_MANY``
     - ``RAW_MANY_TO_MANY``
     - Multiple receive-capable ports and multiple send-capable ports.

All type names have the ``LMQ_CHANNELTYPE_`` prefix. ``LmqOpenChannel()``
checks the limits before it starts the transports. The round-robin and
broadcast types have no cardinality limit; see
`Round-Robin and Broadcast Endpoints`_. A duplex port counts
once in **each** direction. As a result, two duplex ports need n:m.

Application endpoints, 1:1 and n:1, can send only, receive only, or do both.
They must contain at least one transport. Forwarders, 1:n and n:m, need
at least one receive-capable port and one send-capable port. Excluding the
ingress means that a lone duplex forwarding port has no destination.

.. figure:: /diagrams/guide-channel-types-01.svg
   :alt: Channel Types and Topology. A duplex transport between a peer and a one-to-one endpoint counts as one send-capable and one receive-capable port.
   :width: 491px
   :figclass: lwmq-diagram

Choosing a Channel Type
=======================

Some terms first. A **channel** is the endpoint that your program owns. A
**peer** is another program that connects to it. A **port** is one transport
instance of the channel: one connection path to one peer or group of peers.
**Fan-out** means that one message reaches several destinations. **Fan-in**
means that several senders reach one receiver.

The channel type states how many peers can connect and what the channel does
with a message. Select the smallest type that fits the job. Each larger type
adds routing decisions that your application must understand.

.. list-table::
   :header-rows: 1
   :widths: 18 40 42

   * - Type
     - What it does
     - Use it for
   * - 1:1
     - Connects your program with one partner. Every message you receive
       comes from that partner.
     - Request and reply, a private command path, a pipeline between two
       stages, a feed with one consumer.
   * - n:1 (fan-in)
     - Several senders deliver to your receive queue.
     - A collector for logs, metrics, or results that many producers send.
   * - 1:n (fan-out)
     - A forwarder: a buffer that arrives on the input is copied to every
       output.
     - A feed that goes to a small, fixed set of destinations.
   * - n:m
     - A forwarder: a buffer that arrives on any port is copied to every
       other send-capable port.
     - A shared bus among cooperating participants.
   * - Round-robin
     - Sends each message to one peer out of several.
     - A work queue. The workers are interchangeable and the work divides
       into independent jobs.
   * - Broadcast
     - Sends each message to every peer.
     - Publish and subscribe: prices, events, notifications.

Why 1:1 Is the Default Choice
-----------------------------

With one partner, no routing decision exists. A reply has one possible
destination, and the order of the messages is the order that the partner
sent. Back pressure is simple: when the partner is slow, the sender waits or
discards according to its queue policy. The channel needs the fewest buffers
and the least state. Start with 1:1 when exactly two programs talk. Move to
a larger type when the number of parties changes the design, not before.

Why Use n:1
-----------

Use n:1 when many producers send to one program, and the program decides
what to do with each message. Every input has its own transport, so each
input has its own connection state, buffers, and loss behavior. Messages
from one input keep the order of that transport. Messages from different
inputs can interleave in the receive queue. Choose n:1 for aggregation; the
sources do not need to know about each other.

Why Use 1:n and n:m
-------------------

A 1:n or n:m channel forwards buffers and does not deliver them to your
application. Use 1:n when one source feeds a fixed set of consumers, for
example a host that copies one command stream to several virtual machines.
Use n:m when several participants share one bus and each participant must
see what the others send. Forwarding copies opaque bytes, and the endpoints
decode them. See :doc:`switch` and :doc:`lmqswitch`.

Why Use Round-Robin
-------------------

Round-robin distributes load. Each job goes to one worker, and the next job
goes to the next worker that has a free buffer. Adding a worker raises the
capacity of the service. A worker that is slow receives fewer jobs, because
the channel skips peers that have no free buffer. Use it for work that any
worker can do. Use ``LmqSetMessagePeer()`` to send a message to one chosen
worker, for example to continue a job that a worker already started.
Round-robin does not copy a message: each message reaches exactly one peer.

Why Use Broadcast
-----------------

Broadcast distributes information. Every peer receives each message, so
every subscriber sees the same data. Use topics to let each receiver process
only the messages that it needs. The sender does not slow down for each
extra subscriber. A peer that has no free buffer misses the message, and the
``MessagesDroppedNoBuffer`` counter records it. Select
``LMQ_BROADCASTPOLICY_BLOCK`` when no peer may miss a message and the
slowest peer can set the pace.

Round-Robin or Broadcast
------------------------

Ask what each receiver does with a message. When the message is a job, one
receiver does it: use round-robin. When the message is information, every
receiver needs it: use broadcast. A system can use both: a broadcast channel
for state, and a round-robin channel for jobs.

Channel Type and Transport
--------------------------

Channel types and transports are independent choices. A multicast transport
such as :doc:`../transports/mudp` copies a packet in the network, and a
broadcast channel copies a message in the application. Use the transport
that matches the network and the channel type that matches the message flow.
See :doc:`../transports/index` for the choice of transport.

Application Endpoints: 1:1 and n:1
==================================

Message endpoints deliver messages to the application's receive queue.
The application decides whether to post an output message. Raw endpoints
expose individual transport buffers; the application drains each receiving
transport handle and controls its own output.

The examples below show possible directions. An output arrow from an
application endpoint represents a message or buffer sent by the application.

1:1 with the Same Protocol
--------------------------

.. figure:: /diagrams/guide-channel-types-02.svg
   :alt: 1:1 with the Same Protocol. A one-to-one endpoint receives from an input peer over one TCP port and sends to an output peer over a separate TCP port.
   :width: 919px
   :figclass: lwmq-diagram

The channel uses two transport instances, one port for each direction.
This is a valid 1:1 channel. One duplex connection, as shown above, is
another valid layout.

1:1 with Different Protocols
----------------------------

.. figure:: /diagrams/guide-channel-types-03.svg
   :alt: 1:1 with Different Protocols. A one-to-one application endpoint receives from a local IPC producer and sends to a TCP consumer.
   :width: 995px
   :figclass: lwmq-diagram

The counts are the same for every protocol. The application receives from
IPC and can post its own output to TCP.

n:1 with the Same Protocol
--------------------------

.. figure:: /diagrams/guide-channel-types-04.svg
   :alt: n:1 with the Same Protocol. Two named-pipe producers send to one application endpoint. A separate optional named pipe carries output.
   :width: 944px
   :figclass: lwmq-diagram

Each input has its own receiving transport. Message inputs share the
application receive queue. Raw inputs retain separate transport handles.
An optional output is limited to one send-capable transport.

n:1 with Different Protocols
----------------------------

.. figure:: /diagrams/guide-channel-types-05.svg
   :alt: n:1 with Different Protocols. A named pipe and a TCP port feed one application endpoint. An optional IPC port carries output to a local consumer.
   :width: 928px
   :figclass: lwmq-diagram

The input protocols can differ from each other and from the output.
The message form decodes each input transport's message buffers. With raw
buffers, the application must understand the data received on each handle.

IPC Direct Application Endpoints
================================

Use ``LMQ_CHANNELTYPE_IPC_DIRECT_ONE_TO_ONE`` for single-frame messages
between trusted processes in the same Windows session. Attach one
``ipc+direct://`` port. Match the endpoints' directions. A duplex port
carries messages in both directions. See :doc:`../transports/ipc-direct`.

.. figure:: /diagrams/guide-channel-types-06.svg
   :alt: IPC Direct Application Endpoints. Two Windows processes exchange messages through one duplex IPC Direct connection.
   :width: 621px
   :figclass: lwmq-diagram

Round-Robin and Broadcast Endpoints
===================================

``ROUND_ROBIN`` and ``BROADCAST`` are message endpoints with several peers.
Each transport of the channel is one peer. The channel accepts any number of
transports, and each transport can send, receive, or do both. The raw
variants, ``RAW_ROUND_ROBIN`` and ``RAW_BROADCAST``, are reserved for raw
buffer access to several peers.

.. list-table::
   :header-rows: 1
   :widths: 20 40 40

   * - Type
     - Sent message
     - Received message
   * - ``ROUND_ROBIN``
     - Goes to one peer: the peer that it is addressed to, or the next peer
       that has a free buffer.
     - Goes to the receive queue and records the peer that it came from.
   * - ``BROADCAST``
     - Goes to every peer.
     - Goes to the receive queue when it matches the subscriptions of the
       channel, and records the peer that it came from.

.. figure:: /diagrams/guide-channel-types-07.svg
   :alt: Round-Robin and Broadcast Endpoints. A round-robin endpoint sends jobs 1 and 4 to worker A, jobs 2 and 5 to worker B, and jobs 3 and 6 to worker C.
   :width: 496px
   :figclass: lwmq-diagram

Peers
-----

A received message records its peer. Use ``LmqGetMessagePeer()`` to read it,
and ``LmqSetMessagePeer()`` to address a reply to that peer:

.. code:: cpp

    LMQ_PEER Peer{};

    CHECK_RETURN(LmqGetMessagePeer(Request,
                                   &Peer));

    CHECK_RETURN(LmqSetMessagePeer(Reply,
                                   Peer));

A ``LMQ_PEER`` value names one connection of one transport. When the peer
leaves, its value names no other peer: the post of a message addressed to it
fails with ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)``.

A round-robin channel sends a message only when it has a destination. Set
``LMQ_PEER_ANY`` to send the message to the next peer that has a free buffer:

.. code:: cpp

    CHECK_RETURN(LmqSetMessagePeer(Job,
                                   LMQ_PEER_ANY));

The post of a message without a destination fails with ``E_INVALIDARG``. When
no peer has a free buffer, an ``LMQ_PEER_ANY`` message waits for the first peer
that frees one, and the messages posted after it wait too. A message addressed
to a peer that has no free buffer waits for that peer, after the earlier
messages to the same peer. The other peers continue to receive
their messages. The ``LMQ_CHANNELCONTROLCODE_ROUNDROBINPOLICY`` control code
selects whether ``LMQ_PEER_ANY`` moves to the next peer for each message or
for each buffer.

A broadcast channel sends each message to every peer. A peer that has no free
buffer for the message does not receive it, and the
``MessagesDroppedNoBuffer`` counter of the channel statistics counts it. Set
``LMQ_BROADCASTPOLICY_BLOCK`` with
``LMQ_CHANNELCONTROLCODE_BROADCASTPOLICY`` to wait for a buffer of every peer
instead. The slowest peer then sets the pace of the channel.

Topics
------

A message has at most one topic, a 16-byte ``LMQ_TOPIC``. ``QWord0`` is the
class of the topic and ``QWord1`` its item:

.. code:: cpp

    LMQ_TOPIC Topic{};

    Topic.QWord0 = CLASS_PRICES;
    Topic.QWord1 = Item;

    CHECK_RETURN(LmqSetMessageTopic(Message,
                                    &Topic));

A channel that receives messages can subscribe to any number of topics. An
exact subscription matches the whole topic. A class subscription matches
every topic of a class:

.. code:: cpp

    CHECK_RETURN(LmqSubscribeTopic(Channel,
                                   &Prices,
                                   LMQ_TOPICMATCH_CLASS));

Use ``LmqSubscribeTopics()`` to add several topics in one call, and
``LmqUnsubscribeTopic()`` or ``LmqUnsubscribeTopics()`` to remove them. A
channel without a subscription delivers every message. A channel with
subscriptions delivers only the messages whose topic matches one of them,
and skips the other messages before it allocates them. The sender sends
every message to every peer. Subscriptions select the messages that an
application processes; use separate channels, or authenticated and encrypted
transports, to control which peers receive data.

Putting it all together
-----------------------

The ``MultiPeerChannels`` sample connects three one-to-one clients to a
round-robin server and to a broadcast server over named pipes. Each client
first sends its index, so that the server knows the peer of each client. The
round-robin server hands six jobs to the next ready worker, then sends a
message to the last worker only. The broadcast server publishes two prices and
two news items. The first subscriber takes the price class, the second one
news item, and the third, without a subscription, every message. Build it as
described in :doc:`samples`.

.. code:: cpp

   /*++

   Copyright (c) Axel Rietschin Software Development, LLC

   Module Name:

       MultiPeerChannels.cpp

   Abstract:

       A round-robin channel that hands work to several workers and sends a
       message to one of them, and a broadcast channel whose subscribers select
       messages by topic.

   Prerequisites:

       Install the LwMQ SDK and WIL headers before building.
       Set LMQ_WIL_INCLUDE to the folder that contains
       wil\result.h. Restart Visual Studio after you set the
       SDK and WIL environment variables. See the build
       instructions in docs/guide/samples.rst in this repository.

   Author:

       Axel Rietschin (29-Nov-2026)

   Environment:

       User Mode.

   --*/

   #include <api-lwmq-messaging.h>

   #include <api-lwmq-samples-common.h>

   constexpr ULONG JOBS{ 6 };
   constexpr ULONG PEERS{ 3 };
   constexpr UINT64 CLASS_NEWS{ 0x4E45575300000002ULL };
   constexpr UINT64 CLASS_PRICES{ 0x5052494345530001ULL };

   struct ENDPOINT
   {
       LMQ_CHANNEL Channel;
       LMQ_SENDQUEUE Queue;
   };

   static
   _Success_(return >= 0)
   HRESULT
   CreateEndpoint (
       _In_ LMQ_CHANNELTYPE Type,
       _In_ PCWSTR Name,
       _In_ ULONG First,
       _In_ ULONG Count,
       _Out_ ENDPOINT* Endpoint
       )

   /*++

   Routine Description:

       Creates a channel with one duplex named-pipe transport for each
       index from First to First + Count - 1, and a send queue. Peer N of
       a multi-peer channel is the transport of index N.

   Arguments:

       Type     - Supplies the channel type.

       Name     - Supplies the name that the pipes of the demo share.

       First    - Supplies the index of the first pipe.

       Count    - Supplies the number of pipes.

       Endpoint - Receives the channel and its send queue.

   Return Value:

       HRESULT

   --*/

   {
       *Endpoint = {};

       CHECK_RETURN(LmqCreateChannel(Type,
                                     &Endpoint->Channel));

       for (ULONG Index = First; Index < (First + Count); Index++)
       {
           WCHAR Uri[96]{};

           CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                         ARRAYSIZE(Uri),
                                         L"npipe://MultiPeerChannels-%lu-%ls-%lu",
                                         GetCurrentProcessId(),
                                         Name,
                                         Index));

           CHECK_RETURN(LmqAddTransport(Endpoint->Channel,
                                        &Uri[0],
                                        65'536,
                                        4,
                                        4,
                                        LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                        nullptr));
       }

       CHECK_RETURN(LmqAddSendQueue(Endpoint->Channel,
                                    LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                    LMQ_SENDQUEUEPRIORITY_NORMAL,
                                    LMQ_QUEUECAPACITY_UNBOUNDED,
                                    &Endpoint->Queue));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   OpenEndpoint (
       _In_ const ENDPOINT* Endpoint,
       _In_ LMQ_CHANNELROLE Role
       ) noexcept

   /*++

   Routine Description:

       Opens a channel with an unbounded receive queue.

   Arguments:

       Endpoint - Supplies the channel.

       Role     - Supplies the role of the channel.

   Return Value:

       HRESULT

   --*/

   {
       CHECK_RETURN(LmqOpenChannel(Endpoint->Channel,
                                   Role,
                                   LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                   LMQ_QUEUECAPACITY_UNBOUNDED));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   CloseEndpoint (
       _Inout_ ENDPOINT* Endpoint
       ) noexcept

   /*++

   Routine Description:

       Closes and destroys a channel.

   Arguments:

       Endpoint - Supplies the channel and receives a cleared endpoint.

   Return Value:

       HRESULT

   --*/

   {
       CHECK_RETURN(LmqCloseChannel(Endpoint->Channel,
                                    5'000));

       CHECK_RETURN(LmqDestroyChannel(&Endpoint->Channel));

       Endpoint->Queue = nullptr;

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   PostByte (
       _In_ LMQ_SENDQUEUE Queue,
       _In_ BYTE Value,
       _In_ LMQ_PEER Peer,
       _In_opt_ PCLMQ_TOPIC Topic
       ) noexcept

   /*++

   Routine Description:

       Posts a message of one byte.

   Arguments:

       Queue - Supplies the send queue.

       Value - Supplies the byte.

       Peer  - Supplies the destination on a round-robin channel, or
               LMQ_PEER_NONE on a channel of another type.

       Topic - Supplies the topic of the message. Optional.

   Return Value:

       HRESULT

   --*/

   {
       LMQ_MESSAGE Message{};

       CHECK_RETURN(LmqCreateMessage(1,
                                     &Message));

       CHECK_RETURN(LmqAppendFrame(Message,
                                   &Value,
                                   sizeof(Value),
                                   LMQ_TIMESTAMP_NONE));

       if (Peer != LMQ_PEER_NONE)
       {
           CHECK_RETURN(LmqSetMessagePeer(Message,
                                          Peer));
       }

       if (Topic != nullptr)
       {
           CHECK_RETURN(LmqSetMessageTopic(Message,
                                           Topic));
       }

       CHECK_RETURN(LmqPostMessage(Queue,
                                   &Message,
                                   0));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   ReceiveByte (
       _In_ LMQ_CHANNEL Channel,
       _In_ UINT32 TimeoutMs,
       _Out_ PBYTE Value,
       _Out_ PLMQ_PEER Peer
       ) noexcept

   /*++

   Routine Description:

       Receives a message of one byte.

   Arguments:

       Channel   - Supplies the channel.

       TimeoutMs - Supplies the longest wait for a message.

       Value     - Receives the byte.

       Peer      - Receives the peer that the message came from.

   Return Value:

       HRESULT

       S_FALSE when no message arrives within TimeoutMs.

   --*/

   {
       PCVOID Data{};
       UINT64 Size{};
       LMQ_MESSAGE Message{};

       *Value = 0;
       *Peer = LMQ_PEER_NONE;

       const HRESULT hr{ LmqReceiveMessage(Channel,
                                           TimeoutMs,
                                           nullptr,
                                           nullptr,
                                           &Message) };

       if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
       {
           return S_FALSE;
       }

       CHECK_RETURN(hr);

       CHECK_RETURN(LmqGetFrameData(Message,
                                    0,
                                    &Data,
                                    &Size,
                                    nullptr,
                                    nullptr));

       if ((Data == nullptr) || (Size != 1))
       {
           CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
       }

       _Analysis_assume_(Data != nullptr);

       *Value = *static_cast<const BYTE*>(Data);

       CHECK_RETURN(LmqGetMessagePeer(Message,
                                      Peer));

       CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   Connect (
       _In_ LMQ_CHANNELTYPE Type,
       _In_ PCWSTR Name,
       _Out_ ENDPOINT* Server,
       _Out_writes_(PEERS) ENDPOINT* Clients,
       _Out_writes_(PEERS) PLMQ_PEER Peers
       )

   /*++

   Routine Description:

       Opens a server channel with one pipe for each client, and a one-to-
       one channel for each client. Each client sends its index; the server
       records the peer that each index came from.

   Arguments:

       Type    - Supplies the type of the server channel.

       Name    - Supplies the name that the pipes of the demo share.

       Server  - Receives the server channel.

       Clients - Receives the client channels.

       Peers   - Receives the peer of each client on the server channel.

   Return Value:

       HRESULT

   --*/

   {
       CHECK_RETURN(CreateEndpoint(Type,
                                   Name,
                                   0,
                                   PEERS,
                                   Server));

       CHECK_RETURN(OpenEndpoint(Server,
                                 LMQ_CHANNELROLE_SERVER));

       for (ULONG Index = 0; Index < PEERS; Index++)
       {
           CHECK_RETURN(CreateEndpoint(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                       Name,
                                       Index,
                                       1,
                                       &Clients[Index]));

           CHECK_RETURN(OpenEndpoint(&Clients[Index],
                                     LMQ_CHANNELROLE_CLIENT));

           CHECK_RETURN(PostByte(Clients[Index].Queue,
                                 static_cast<BYTE>(Index),
                                 LMQ_PEER_NONE,
                                 nullptr));
       }

       for (ULONG Received = 0; Received < PEERS; Received++)
       {
           BYTE Index{};
           LMQ_PEER Peer{};

           CHECK_RETURN(ReceiveByte(Server->Channel,
                                    5'000,
                                    &Index,
                                    &Peer));

           if (Index >= PEERS)
           {
               CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
           }

           Peers[Index] = Peer;
       }

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   Disconnect (
       _Inout_ ENDPOINT* Server,
       _Inout_updates_(PEERS) ENDPOINT* Clients
       ) noexcept

   /*++

   Routine Description:

       Closes the client channels, then the server channel.

   Arguments:

       Server  - Supplies the server channel and receives a cleared
                 endpoint.

       Clients - Supplies the client channels and receives cleared
                 endpoints.

   Return Value:

       HRESULT

   --*/

   {
       for (ULONG Index = 0; Index < PEERS; Index++)
       {
           CHECK_RETURN(CloseEndpoint(&Clients[Index]));
       }

       CHECK_RETURN(CloseEndpoint(Server));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   Drain (
       _In_ const ENDPOINT* Client,
       _Out_ PULONG Count
       ) noexcept

   /*++

   Routine Description:

       Counts the messages that a channel receives until none arrives for
       300 ms.

   Arguments:

       Client - Supplies the channel.

       Count  - Receives the number of messages.

   Return Value:

       HRESULT

   --*/

   {
       *Count = 0;

       for (;;)
       {
           BYTE Value{};
           LMQ_PEER Peer{};

           const HRESULT hr{ ReceiveByte(Client->Channel,
                                         300,
                                         &Value,
                                         &Peer) };

           CHECK_RETURN(hr);

           if (hr == S_FALSE)
           {
               break;
           }

           ++*Count;
       }

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   RoundRobin (
       VOID
       )

   /*++

   Routine Description:

       Hands six jobs to three workers, then sends a message to the last
       worker only.

   Return Value:

       HRESULT

   --*/

   {
       ULONG Total{};
       ENDPOINT Server{};
       LMQ_PEER Peers[PEERS]{};
       ENDPOINT Workers[PEERS]{};

       CHECK_RETURN(Connect(LMQ_CHANNELTYPE_ROUND_ROBIN,
                            L"Jobs",
                            &Server,
                            &Workers[0],
                            &Peers[0]));

       //
       // LMQ_PEER_ANY hands each job to the next worker that has a free buffer.
       //

       for (ULONG Job = 0; Job < JOBS; Job++)
       {
           CHECK_RETURN(PostByte(Server.Queue,
                                 static_cast<BYTE>(Job),
                                 LMQ_PEER_ANY,
                                 nullptr));
       }

       for (ULONG Index = 0; Index < PEERS; Index++)
       {
           ULONG Count{};

           //
           // Index is less than PEERS, the extent of Workers.
           //

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(Drain(&Workers[Index],
                              &Count));

           printf("Worker %lu received %lu jobs.\n",
                  Index,
                  Count);

           Total += Count;
       }

       if (Total != JOBS)
       {
           CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
       }

       //
       // A message addressed to a peer goes to that peer only.
       //

       CHECK_RETURN(PostByte(Server.Queue,
                             42,
                             Peers[PEERS - 1],
                             nullptr));

       BYTE Value{};
       LMQ_PEER Peer{};

       CHECK_RETURN(ReceiveByte(Workers[PEERS - 1].Channel,
                                5'000,
                                &Value,
                                &Peer));

       if (Value != 42)
       {
           CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
       }

       printf("Worker %lu received the message addressed to it.\n",
              PEERS - 1);

       CHECK_RETURN(Disconnect(&Server,
                               &Workers[0]));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   Broadcast (
       VOID
       )

   /*++

   Routine Description:

       Publishes two prices and two news items to three subscribers, each
       of which selects messages by topic.

   Return Value:

       HRESULT

   --*/

   {
       LMQ_TOPIC News{};
       LMQ_TOPIC Prices{};
       ENDPOINT Publisher{};
       LMQ_PEER Peers[PEERS]{};
       ENDPOINT Subscribers[PEERS]{};

       CHECK_RETURN(Connect(LMQ_CHANNELTYPE_BROADCAST,
                            L"Topics",
                            &Publisher,
                            &Subscribers[0],
                            &Peers[0]));

       //
       // Subscriber 0 takes every price, subscriber 1 one news item, and
       // subscriber 2, without a subscription, every message.
       //

       Prices.QWord0 = CLASS_PRICES;
       News.QWord0 = CLASS_NEWS;
       News.QWord1 = 1;

       CHECK_RETURN(LmqSubscribeTopic(Subscribers[0].Channel,
                                      &Prices,
                                      LMQ_TOPICMATCH_CLASS));

       CHECK_RETURN(LmqSubscribeTopic(Subscribers[1].Channel,
                                      &News,
                                      LMQ_TOPICMATCH_EXACT));

       for (UINT64 Item = 1; Item <= 2; Item++)
       {
           LMQ_TOPIC Topic{};

           Topic.QWord0 = CLASS_PRICES;
           Topic.QWord1 = Item;

           CHECK_RETURN(PostByte(Publisher.Queue,
                                 static_cast<BYTE>(Item),
                                 LMQ_PEER_NONE,
                                 &Topic));

           Topic.QWord0 = CLASS_NEWS;

           CHECK_RETURN(PostByte(Publisher.Queue,
                                 static_cast<BYTE>(Item),
                                 LMQ_PEER_NONE,
                                 &Topic));
       }

       const ULONG Expected[PEERS]{ 2, 1, 4 };

       for (ULONG Index = 0; Index < PEERS; Index++)
       {
           ULONG Count{};

           //
           // Index is less than PEERS, the extent of Subscribers and Expected.
           //

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(Drain(&Subscribers[Index],
                              &Count));

           printf("Subscriber %lu received %lu of 4 messages.\n",
                  Index,
                  Count);

   #pragma warning(suppress: 26446 26482)
           if (Count != Expected[Index])
           {
               CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
           }
       }

       CHECK_RETURN(Disconnect(&Publisher,
                               &Subscribers[0]));

       return S_OK;
   }

   int
   main (
       VOID
       )

   /*++

   Routine Description:

       Runs the round-robin demo, then the broadcast demo.

   Return Value:

       int

       Zero on success. The CHECK macro ends the process on a failure.

   --*/

   {
       printf("\nMultiPeerChannels 1.0 - LwMQ Round-Robin and Broadcast Demo.\n\n");

       CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

       CHECK(RoundRobin());
       CHECK(Broadcast());

       CHECK(LmqTerminate());

       return 0;
   }

Admitting Peers with a Listener
===============================

A round-robin or broadcast channel opened as a server can admit the peers
that connect to it. Add a transport with
``LMQ_TRANSPORTCREATIONFLAGS_LISTENER``: the listener binds to the address of
its descriptor and accepts any number of connections. Each connection that
passes the transport handshake becomes a peer of the channel, with the buffer
size, buffer counts and directions of the listener, when the peer callback of
the channel admits it. ``tcp://``, ``tcp+rio://``, ``tls://``, ``tls+rio://``, ``quic://``,
``npipe://``, ``ipc://``, ``rdma://``, ``hvsocket://`` and ``bth://`` support listeners. A
``hvsocket://`` listener on a Hyper-V host serves its VMs: the peer callback
receives the VM id and the service id of each peer. An ``npipe://`` or
``ipc://`` listener reports the process id and the session id of each peer.

.. code:: cpp

    CHECK_RETURN(LmqAddTransport(Server,
                                 L"tcp://127.0.0.1:5557",
                                 65'536,
                                 4,
                                 4,
                                 LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE | LMQ_TRANSPORTCREATIONFLAGS_LISTENER,
                                 nullptr));

Peer Callback
-------------

A channel with a listener does not open without a peer callback. Register it
before the channel is opened:

.. code:: cpp

    const LMQ_PEERCALLBACKREGISTRATION Registration{ PeerCallback,
                                                     &Admission };

    CHECK_RETURN(LmqChannelControl(Server,
                                   LMQ_CHANNELCONTROLCODE_PEERCALLBACK,
                                   const_cast<LMQ_PEERCALLBACKREGISTRATION*>(&Registration),
                                   sizeof(Registration),
                                   nullptr,
                                   0,
                                   nullptr));

The channel calls the callback with ``LMQ_PEEREVENT_ARRIVE`` for each
connection, with the address of the peer. Only ``LMQ_PEERADMISSION_ALLOW`` and
``LMQ_PEERADMISSION_ALLOW_GATED`` admit the peer. Any other value denies it:
the channel closes the connection, and the peer receives nothing. The channel
calls the callback with ``LMQ_PEEREVENT_LEAVE`` when an admitted peer leaves,
and for each peer when the channel closes, with the reason in ``Reason``. One
thread of each listener calls the callback, one peer at a time: keep it
short, without I/O or waits.

The address identifies a network endpoint, a process, or, for ``npipe://``
and ``ipc://``, the user of the client (its SID). Admit a peer from its address
only where the path authenticates it. Otherwise admit it with its gate closed
and authenticate it in the application (see "Gating and Disconnecting
Peers").

Peers That Leave
----------------

A peer that leaves is never replaced by another peer under the same
``LMQ_PEER`` value. The post of a message addressed to a departed peer fails
with ``HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED)``, and a message whose
peer leaves after the post is dropped and counted in
``MessagesDroppedPeerGone``. A peer that connects again is a new peer, with a
new value. A round-robin message with ``LMQ_PEER_ANY`` posted while no peer
is connected waits for the first peer.

``LMQ_CHANNELCONTROLCODE_MAXPEERS`` sets the largest number of peers, 64 by
default. The listener refuses the peers that arrive when the channel has that
many peers, and counts them in ``PeersRefused``.

Listing the Peers
-----------------

``LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS`` writes the peers of the channel into
an array, in the order of their index. It returns ``S_FALSE`` when more peers
follow; pass the last peer returned to continue after it.
``LMQ_CHANNELCONTROLCODE_GETPEERINFO`` describes one peer: its directions, the
address that the peer callback received, the messages that wait for it, and
its share of the channel counters.

.. code:: cpp

    HRESULT hr{ S_FALSE };
    LMQ_PEER Last{ LMQ_PEER_NONE };

    while (hr == S_FALSE)
    {
        ULONG BytesReturned{};
        LMQ_PEER Batch[4]{};

        hr = LmqChannelControl(Server,
                               LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS,
                               &Last,
                               sizeof(Last),
                               &Batch[0],
                               sizeof(Batch),
                               &BytesReturned);

        CHECK_RETURN(hr);

        // Then LMQ_CHANNELCONTROLCODE_GETPEERINFO for each peer in Batch,
        // and Last = the last peer of Batch.
    }

``LMQ_CHANNELCONTROLCODE_FINDPEER`` returns the admitted peer that has an
address, for example the VM id and the service id of a ``hvsocket://`` peer.

Gating and Disconnecting Peers
------------------------------

A peer that the callback admits with ``LMQ_PEERADMISSION_ALLOW_GATED`` joins
the channel with its gate closed. The peer and channel can exchange
addressed traffic. The closed gate excludes the peer from round-robin
traffic with ``LMQ_PEER_ANY`` and from broadcasts. Run the application's own confirmation with the peer, then open its gate,
or disconnect it:

.. code:: cpp

    const LMQ_PEERGATE Gate{ Peer,
                             TRUE,
                             0 };

    CHECK_RETURN(LmqChannelControl(Server,
                                   LMQ_CHANNELCONTROLCODE_SETPEERGATE,
                                   const_cast<LMQ_PEERGATE*>(&Gate),
                                   sizeof(Gate),
                                   nullptr,
                                   0,
                                   nullptr));

    // Or, when the peer failed the confirmation:

    CHECK_RETURN(LmqChannelControl(Server,
                                   LMQ_CHANNELCONTROLCODE_DISCONNECTPEER,
                                   &Peer,
                                   sizeof(Peer),
                                   nullptr,
                                   0,
                                   nullptr));

A disconnected peer leaves at once: its ``LMQ_PEER`` fails, and the callback
reports its departure with ``HRESULT_FROM_WIN32(ERROR_REQUEST_ABORTED)``. An
LwMQ client connects again after a lost connection, as a new peer: the
callback decides on it again. ``SETPEERGATE`` also closes the gate of a peer,
to take it out of the shared traffic for a while.

A broadcast channel leaves one peer out of a message with
``LmqSetMessageExcludedPeer()``, for example the peer that a relayed message
came from.

Raw Channels of Several Peers
-----------------------------

``RAW_ROUND_ROBIN`` and ``RAW_BROADCAST`` channels move the buffers of their
peers, and take listeners like their message counterparts. Each peer is
named by its ``LMQ_PEER``:

- ``LmqRawChannelReceivePeerBuffer()`` with ``LMQ_PEER_ANY`` receives the next
  buffer of any peer, with the peer it came from. The peers take turns.
- ``LmqRawChannelGetPeerBuffer()`` and ``LmqRawChannelSendPeerBuffer()``
  send a buffer to one peer; with ``LMQ_PEER_ANY``, on a raw round-robin
  channel, to the next peer that has a free buffer.
- ``LmqRawChannelBroadcast()`` sends a copy of the caller's data to every
  peer of a raw broadcast channel whose gate is open, except one.
- ``LmqRawChannelNotifyWhenReady()`` asks for a report when a full peer has a
  free buffer again: the aggregate receive returns ``S_FALSE`` with that peer.
  An application keeps a buffer for a full peer and sends it on the report,
  without a wait on that peer.

One thread at a time makes the sending calls of a channel, and one thread at
a time its receiving calls. The sending thread and the receiving thread can
differ and run at the same time without waiting for each other: a
bidirectional peer can receive on one thread and send on another. When a
peer leaves, the buffers that the
application holds stay valid until it gives them back. See
:doc:`../api/messaging` for the details.

The ``PeerRelay`` sample relays raw buffers between the peers of a TCP
listener. It admits the peers with their gate closed, opens the gate of a
peer whose first buffer is the greeting, disconnects the others, and sends
each further buffer to every other peer.

Putting it all together
-----------------------

The ``PeerAdmission`` sample opens a round-robin channel with a TCP listener
on the loopback address. Its peer callback admits the peers that connect from
a loopback address. Three one-to-one clients connect and send their index.
The server sends a message to each client, then hands six jobs to the next
ready client. One client leaves: the callback reports it, and a message
addressed to it fails. The server then lists the peers that remain, with
their addresses. Build it as described in :doc:`samples`.

.. code:: cpp

   /*++

   Copyright (c) Axel Rietschin Software Development, LLC

   Module Name:

       PeerAdmission.cpp

   Abstract:

       A round-robin channel with a TCP listener. Its peer callback admits the
       peers that connect from the loopback address, and reports the peers
       that leave. The server lists its peers with their addresses. The option
       -port selects the TCP port.

   Prerequisites:

       Install the LwMQ SDK and WIL headers before building.
       Set LMQ_WIL_INCLUDE to the folder that contains
       wil\result.h. Restart Visual Studio after you set the
       SDK and WIL environment variables. See the build
       instructions in docs/guide/samples.rst in this repository.

   Author:

       Axel Rietschin (29-Nov-2026)

   Environment:

       User Mode.

   --*/

   #include <winsock2.h>
   #include <ws2ipdef.h>

   #include <api-lwmq-messaging.h>

   #include <api-lwmq-samples-common.h>

   #include <stdlib.h>

   constexpr ULONG JOBS{ 6 };
   constexpr ULONG CLIENTS{ 3 };
   constexpr USHORT DEFAULT_PORT{ 5557 };

   struct ADMISSION
   {
       volatile LONG Admitted;
       volatile LONG Left;
       HANDLE LeftEvent;
   };

   struct CLIENT
   {
       LMQ_CHANNEL Channel;
       LMQ_SENDQUEUE Queue;
   };

   static
   BOOL
   IsLoopback (
       _In_reads_bytes_(AddressBytes) PCVOID Address,
       _In_ ULONG AddressBytes
       ) noexcept

   /*++

   Routine Description:

       Tells whether an IPv4 or IPv6 address is a loopback address.

   Arguments:

       Address      - Supplies a SOCKADDR_IN or a SOCKADDR_IN6.

       AddressBytes - Supplies the size of the address.

   Return Value:

       BOOL

   --*/

   {
       if (AddressBytes >= sizeof(SOCKADDR_IN6))
       {
           const auto Ipv6{ static_cast<const SOCKADDR_IN6*>(Address) };

           constexpr BYTE Loopback[16]{ 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 1 };

           return (Ipv6->sin6_family == AF_INET6) && RtlEqualMemory(&Ipv6->sin6_addr,
                                                                    &Loopback[0],
                                                                    sizeof(Loopback));
       }

       if (AddressBytes >= sizeof(SOCKADDR_IN))
       {
           const auto Ipv4{ static_cast<const SOCKADDR_IN*>(Address) };

           return (Ipv4->sin_family == AF_INET) && (Ipv4->sin_addr.S_un.S_un_b.s_b1 == 127);
       }

       return FALSE;
   }

   static
   LMQ_PEERADMISSION
   CALLBACK
   PeerCallback (
       _In_ LMQ_CHANNEL Channel,
       _In_ LMQ_PEEREVENT Event,
       _In_ LMQ_PEER Peer,
       _In_ LMQ_TRANSPORT Listener,
       _In_ HRESULT Reason,
       _In_reads_bytes_(PeerAddressSizeBytes) PCVOID PeerAddress,
       _In_ ULONG PeerAddressSizeBytes,
       _In_opt_ PVOID Context
       ) noexcept

   /*++

   Routine Description:

       Admits the peers that connect from the loopback address, and counts
       the peers that leave.

   Arguments:

       Channel              - Supplies the channel.

       Event                - Supplies LMQ_PEEREVENT_ARRIVE or
                              LMQ_PEEREVENT_LEAVE.

       Peer                 - Supplies the peer.

       Listener             - Supplies the listener of the peer.

       Reason               - Supplies why the peer left: S_OK on arrival.

       PeerAddress          - Supplies the address of the peer.

       PeerAddressSizeBytes - Supplies the size of the address.

       Context              - Supplies the ADMISSION counters.

   Return Value:

       LMQ_PEERADMISSION

   --*/

   {
       UNREFERENCED_PARAMETER(Channel);
       UNREFERENCED_PARAMETER(Listener);

       const auto Admission{ static_cast<ADMISSION*>(Context) };

       if (Admission == nullptr)
       {
           return LMQ_PEERADMISSION_DENY;
       }

       if (Event == LMQ_PEEREVENT_LEAVE)
       {
           printf("Peer 0x%016llx left (0x%08lx).\n",
                  Peer,
                  Reason);

           InterlockedIncrement(&Admission->Left);

           //
           // WIL logging does not throw; C++ exceptions are disabled.
           //

   #pragma warning(suppress: 26447)
           LOG_IF_NTSTATUS_FAILED(NtSetEvent(Admission->LeftEvent,
                                             nullptr));

           return LMQ_PEERADMISSION_DENY;
       }

       if (IsLoopback(PeerAddress,
                      PeerAddressSizeBytes) == FALSE)
       {
           printf("Peer 0x%016llx denied: not a loopback address.\n",
                  Peer);

           return LMQ_PEERADMISSION_DENY;
       }

       printf("Peer 0x%016llx admitted.\n",
              Peer);

       InterlockedIncrement(&Admission->Admitted);

       return LMQ_PEERADMISSION_ALLOW;
   }

   static
   _Success_(return >= 0)
   HRESULT
   PostByte (
       _In_ LMQ_SENDQUEUE Queue,
       _In_ BYTE Value,
       _In_ LMQ_PEER Peer
       ) noexcept

   /*++

   Routine Description:

       Posts a message of one byte.

   Arguments:

       Queue - Supplies the send queue.

       Value - Supplies the byte.

       Peer  - Supplies the destination on a round-robin channel, or
               LMQ_PEER_NONE on a channel of another type.

   Return Value:

       HRESULT

   --*/

   {
       LMQ_MESSAGE Message{};

       CHECK_RETURN(LmqCreateMessage(1,
                                     &Message));

       CHECK_RETURN(LmqAppendFrame(Message,
                                   &Value,
                                   sizeof(Value),
                                   LMQ_TIMESTAMP_NONE));

       if (Peer != LMQ_PEER_NONE)
       {
           CHECK_RETURN(LmqSetMessagePeer(Message,
                                          Peer));
       }

       const HRESULT hr{ LmqPostMessage(Queue,
                                        &Message,
                                        0) };

       if (FAILED(hr))
       {
           //
           // The caller keeps a message that was not posted.
           //

           CHECK_RETURN(LmqDestroyUnpostedMessage(&Message));

           return hr;
       }

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   ReceiveByte (
       _In_ LMQ_CHANNEL Channel,
       _In_ UINT32 TimeoutMs,
       _Out_ PBYTE Value,
       _Out_ PLMQ_PEER Peer
       ) noexcept

   /*++

   Routine Description:

       Receives a message of one byte.

   Arguments:

       Channel   - Supplies the channel.

       TimeoutMs - Supplies the longest wait for a message.

       Value     - Receives the byte.

       Peer      - Receives the peer that the message came from.

   Return Value:

       HRESULT

       S_FALSE when no message arrives within TimeoutMs.

   --*/

   {
       PCVOID Data{};
       UINT64 Size{};
       LMQ_MESSAGE Message{};

       *Value = 0;
       *Peer = LMQ_PEER_NONE;

       const HRESULT hr{ LmqReceiveMessage(Channel,
                                           TimeoutMs,
                                           nullptr,
                                           nullptr,
                                           &Message) };

       if (hr == HRESULT_FROM_WIN32(WAIT_TIMEOUT))
       {
           return S_FALSE;
       }

       CHECK_RETURN(hr);

       CHECK_RETURN(LmqGetFrameData(Message,
                                    0,
                                    &Data,
                                    &Size,
                                    nullptr,
                                    nullptr));

       if ((Data == nullptr) || (Size != 1))
       {
           CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
       }

       _Analysis_assume_(Data != nullptr);

       *Value = *static_cast<const BYTE*>(Data);

       CHECK_RETURN(LmqGetMessagePeer(Message,
                                      Peer));

       CHECK_RETURN(LmqDisposeReceivedMessage(&Message));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   OpenChannel (
       _In_ LMQ_CHANNEL Channel,
       _In_ LMQ_CHANNELROLE Role
       ) noexcept

   /*++

   Routine Description:

       Opens a channel with an unbounded receive queue.

   Arguments:

       Channel - Supplies the channel.

       Role    - Supplies the role of the channel.

   Return Value:

       HRESULT

   --*/

   {
       CHECK_RETURN(LmqOpenChannel(Channel,
                                   Role,
                                   LMQ_RECEIVEQUEUETYPE_MONOCONSUMER_UNBOUNDED,
                                   LMQ_QUEUECAPACITY_UNBOUNDED));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   CreateClient (
       _In_ PCWSTR Uri,
       _Out_ CLIENT* Client
       ) noexcept

   /*++

   Routine Description:

       Creates and opens a one-to-one TCP client channel with a send queue.

   Arguments:

       Uri    - Supplies the address of the listener.

       Client - Receives the channel and its send queue.

   Return Value:

       HRESULT

   --*/

   {
       *Client = {};

       CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_ONE_TO_ONE,
                                     &Client->Channel));

       CHECK_RETURN(LmqAddTransport(Client->Channel,
                                    Uri,
                                    65'536,
                                    4,
                                    4,
                                    LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                    nullptr));

       CHECK_RETURN(LmqAddSendQueue(Client->Channel,
                                    LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                    LMQ_SENDQUEUEPRIORITY_NORMAL,
                                    LMQ_QUEUECAPACITY_UNBOUNDED,
                                    &Client->Queue));

       CHECK_RETURN(OpenChannel(Client->Channel,
                                LMQ_CHANNELROLE_CLIENT));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   CloseChannel (
       _Inout_ LMQ_CHANNEL* Channel
       ) noexcept

   /*++

   Routine Description:

       Closes and destroys a channel.

   Arguments:

       Channel - Supplies the channel and receives null.

   Return Value:

       HRESULT

   --*/

   {
       CHECK_RETURN(LmqCloseChannel(*Channel,
                                    5'000));

       CHECK_RETURN(LmqDestroyChannel(Channel));

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   ListPeers (
       _In_ LMQ_CHANNEL Server
       )

   /*++

   Routine Description:

       Prints the peers of the server, four at a time, with their IPv4
       address and the messages that wait for each of them.

   Arguments:

       Server - Supplies the server channel.

   Return Value:

       HRESULT

   --*/

   {
       HRESULT hr{ S_FALSE };
       LMQ_PEER Last{ LMQ_PEER_NONE };

       //
       // S_FALSE: more peers follow the last one returned.
       //

       while (hr == S_FALSE)
       {
           ULONG BytesReturned{};
           LMQ_PEER Batch[4]{};

           hr = LmqChannelControl(Server,
                                  LMQ_CHANNELCONTROLCODE_ENUMERATEPEERS,
                                  &Last,
                                  sizeof(Last),
                                  &Batch[0],
                                  sizeof(Batch),
                                  &BytesReturned);

           CHECK_RETURN(hr);

           const ULONG Count{ BytesReturned / ULONG{ sizeof(LMQ_PEER) } };

           for (ULONG Index = 0; (Index < Count) && (Index < ARRAYSIZE(Batch)); Index++)
           {
               LMQ_PEERINFO Info{};

               //
               // Index is less than ARRAYSIZE(Batch).
               //

   #pragma warning(suppress: 26446 26482)
               Last = Batch[Index];

               CHECK_RETURN(LmqChannelControl(Server,
                                              LMQ_CHANNELCONTROLCODE_GETPEERINFO,
                                              &Last,
                                              sizeof(Last),
                                              &Info,
                                              sizeof(Info),
                                              nullptr));

               const auto Address{ reinterpret_cast<const SOCKADDR_IN*>(&Info.Address[0]) };

               if ((Info.AddressSizeBytes >= sizeof(SOCKADDR_IN)) && (Address->sin_family == AF_INET))
               {
                   printf("Peer 0x%016llx at %u.%u.%u.%u:%u, %llu messages parked.\n",
                          Info.Peer,
                          static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b1),
                          static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b2),
                          static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b3),
                          static_cast<UINT>(Address->sin_addr.S_un.S_un_b.s_b4),
                          static_cast<UINT>(_byteswap_ushort(Address->sin_port)),
                          Info.MessagesParked);
               }
           }
       }

       return S_OK;
   }

   static
   _Success_(return >= 0)
   HRESULT
   Run (
       _In_ USHORT Port
       )

   /*++

   Routine Description:

       Opens the server, connects three clients, sends a message to each
       client, hands six jobs to the clients, closes one client, and lists
       the peers that remain.

   Arguments:

       Port - Supplies the TCP port of the listener.

   Return Value:

       HRESULT

   --*/

   {
       ULONG Total{};
       WCHAR Uri[64]{};
       BYTE Values[3]{};
       LMQ_CHANNEL Server{};
       ADMISSION Admission{};
       LMQ_SENDQUEUE Queue{};
       CLIENT Clients[CLIENTS]{};
       LMQ_PEER Peers[CLIENTS]{};

       CHECK_RETURN(StringCchPrintfW(&Uri[0],
                                     ARRAYSIZE(Uri),
                                     L"tcp://127.0.0.1:%hu",
                                     Port));

       CHECK_RETURN(SampleCreateEvent(&Admission.LeftEvent));

       //
       // The server: a round-robin channel with a listener and the peer
       // callback that the listener requires.
       //

       const LMQ_PEERCALLBACKREGISTRATION Registration{ PeerCallback,
                                                        &Admission };

       CHECK_RETURN(LmqCreateChannel(LMQ_CHANNELTYPE_ROUND_ROBIN,
                                     &Server));

       CHECK_RETURN(LmqChannelControl(Server,
                                      LMQ_CHANNELCONTROLCODE_PEERCALLBACK,
                                      const_cast<LMQ_PEERCALLBACKREGISTRATION*>(&Registration),
                                      sizeof(Registration),
                                      nullptr,
                                      0,
                                      nullptr));

       CHECK_RETURN(LmqAddTransport(Server,
                                    &Uri[0],
                                    65'536,
                                    4,
                                    4,
                                    LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE | LMQ_TRANSPORTCREATIONFLAGS_LISTENER,
                                    nullptr));

       CHECK_RETURN(LmqAddSendQueue(Server,
                                    LMQ_SENDQUEUETYPE_MONOPRODUCER_UNBOUNDED,
                                    LMQ_SENDQUEUEPRIORITY_NORMAL,
                                    LMQ_QUEUECAPACITY_UNBOUNDED,
                                    &Queue));

       CHECK_RETURN(OpenChannel(Server,
                                LMQ_CHANNELROLE_SERVER));

       //
       // Each client says hello with its index: the server learns the peer of
       // each client from the message.
       //

       for (ULONG Index = 0; Index < CLIENTS; Index++)
       {
           //
           // Index is less than CLIENTS, the extent of the arrays it indexes.
           //

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(CreateClient(&Uri[0],
                                     &Clients[Index]));

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(PostByte(Clients[Index].Queue,
                                 static_cast<BYTE>(Index),
                                 LMQ_PEER_NONE));
       }

       for (ULONG Received = 0; Received < CLIENTS; Received++)
       {
           BYTE Index{};
           LMQ_PEER Peer{};

           CHECK_RETURN(ReceiveByte(Server,
                                    10'000,
                                    &Index,
                                    &Peer));

           if (Index >= CLIENTS)
           {
               CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
           }

           Peers[Index] = Peer;
       }

       //
       // A message addressed to each client, then six jobs for the next ready
       // client.
       //

       for (ULONG Index = 0; Index < CLIENTS; Index++)
       {
           //
           // Index is less than CLIENTS, the extent of the arrays it indexes.
           //

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(PostByte(Queue,
                                 static_cast<BYTE>(100 + Index),
                                 Peers[Index]));
       }

       for (ULONG Job = 0; Job < JOBS; Job++)
       {
           CHECK_RETURN(PostByte(Queue,
                                 static_cast<BYTE>(Job),
                                 LMQ_PEER_ANY));
       }

       for (ULONG Index = 0; Index < CLIENTS; Index++)
       {
           ULONG Jobs{};
           BYTE Value{};
           LMQ_PEER Peer{};

           //
           // Index is less than CLIENTS, the extent of the arrays it indexes.
           //

   #pragma warning(suppress: 26446 26482)
           CHECK_RETURN(ReceiveByte(Clients[Index].Channel,
                                    10'000,
                                    &Values[Index],
                                    &Peer));

   #pragma warning(suppress: 26446 26482)
           while (ReceiveByte(Clients[Index].Channel,
                              300,
                              &Value,
                              &Peer) == S_OK)
           {
               ++Jobs;
           }

   #pragma warning(suppress: 26446 26482)
           printf("Client %lu received message %u and %lu jobs.\n",
                  Index,
                  static_cast<UINT>(Values[Index]),
                  Jobs);

           Total += Jobs;
       }

       if ((Total != JOBS) || (Values[0] != 100) || (Values[1] != 101) || (Values[2] != 102))
       {
           CHECK_RETURN(HRESULT_FROM_WIN32(ERROR_INVALID_DATA));
       }

       //
       // Client 0 leaves. Once the callback reported it, its peer value names
       // no peer.
       //

       CHECK_RETURN(CloseChannel(&Clients[0].Channel));
       CHECK_RETURN(SampleWait(Admission.LeftEvent));

       const HRESULT Gone{ PostByte(Queue,
                                    1,
                                    Peers[0]) };

       if (Gone != HRESULT_FROM_WIN32(ERROR_CONNECTION_ABORTED))
       {
           CHECK_RETURN(E_UNEXPECTED);
       }

       printf("A message to the departed client fails with 0x%08lx (ERROR_CONNECTION_ABORTED).\n",
              Gone);

       CHECK_RETURN(ListPeers(Server));

       CHECK_RETURN(CloseChannel(&Clients[1].Channel));
       CHECK_RETURN(CloseChannel(&Clients[2].Channel));
       CHECK_RETURN(CloseChannel(&Server));

       _Analysis_assume_(Admission.LeftEvent != nullptr);

       CHECK_RETURN(SampleClose(Admission.LeftEvent));

       printf("%ld peers admitted, %ld peers left.\n",
              Admission.Admitted,
              Admission.Left);

       return S_OK;
   }

   static
   VOID
   PrintUsage (
       VOID
       ) noexcept

   /*++

   Routine Description:

       Prints the options of the sample.

   --*/

   {
       printf("Usage: PeerAdmission [-port PORT]\n\n"
              "  -port PORT   The TCP port of the listener (default %hu).\n"
              "  -help, -?    Print this text.\n",
              DEFAULT_PORT);
   }

   int
   wmain (
       int Count,
       PWSTR* Arguments
       )

   /*++

   Routine Description:

       Parses the options and runs the demo.

   Arguments:

       Count     - Supplies the number of arguments.

       Arguments - Supplies the arguments.

   Return Value:

       int

       Zero on success.

   --*/

   {
       printf("\nPeerAdmission 1.0 - LwMQ Listener and Peer Callback Demo.\n\n");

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

       CHECK(LmqInitialize(LMQ_CURRENT_API_VERSION));

       const HRESULT Result{ LOG_IF_FAILED(Run(Port)) };

       if (FAILED(Result))
       {
           printf("The demo failed (HRESULT 0x%08lx). If the TCP port is in use, select another port with -port.\n",
                  Result);
       }

       CHECK(LmqTerminate());

       if (FAILED(Result))
       {
           return 1;
       }

       return 0;
   }

Buffer Forwarders: 1:n and n:m
==============================

Forwarders copy opaque transport buffers and preserve the enclosed
message encoding. A received buffer goes to every send-capable port except its
ingress. This applies to both message and raw variants.

Every port on a forwarder must have the same nonzero buffer capacity and
support raw buffer access. ``inproc://`` cannot be a forwarding port.
It can be used by message 1:1 and n:1 endpoints.
Protocols can differ when they meet these constraints. The switch forwards the
application payload format unchanged.

1:n with the Same Protocol
--------------------------

.. figure:: /diagrams/guide-channel-types-08.svg
   :alt: 1:n with the Same Protocol. A receive-only TCP port feeds a forwarder. Each consumer has its own send-only TCP port.
   :width: 811px
   :figclass: lwmq-diagram

Each input buffer is copied to both outputs. Use this topology when both
consumers need the same input. A duplex ingress is also valid. It stays the
only receive-capable port, and its own input never goes back through it.
Every other port must be send-only.

1:n with Different Protocols
----------------------------

.. figure:: /diagrams/guide-channel-types-09.svg
   :alt: 1:n with Different Protocols. The host producer sends over IPC. The forwarder copies buffers to a TCP worker and a VM reached over a Hyper-V socket.
   :width: 986px
   :figclass: lwmq-diagram

The input and output protocols need not match. The buffer contents remain
unchanged. See :ref:`switch-ipc-vm-control` for a command channel that sends
from host IPC to several isolated VMs without a return path.

Use 1:n for Small Routing and Dispatch Groups
---------------------------------------------

The 1:n channel is intended for relatively small values of n in
routing and dispatch paths. Each output is a separate transport, and every
input buffer requires a copy to every eligible output. More destinations
increase replication work and expose the path to more downstream pressure.

For large multicast groups with no receiver count fixed in the channel
configuration, use :doc:`UDP multicast <../transports/mudp>`, including
``mudp+rio://``, or :doc:`PGM <../transports/pgm>`. One multicast send
transport can serve many receivers without adding one local transport per
receiver. Their loss and recovery behavior differs; check the transport
pages. Capacity depends on the network, protocol, and available resources.

n:m with the Same Protocol
--------------------------

.. figure:: /diagrams/guide-channel-types-10.svg
   :alt: n:m with the Same Protocol. Two TCP peers connect to duplex ports of the same forwarder. A separate send-only port feeds an observer.
   :width: 736px
   :figclass: lwmq-diagram

A buffer from A is forwarded to B and the observer. A buffer from B is
forwarded to A and the observer. Neither is reflected to its ingress. The observer
has no receive direction on the forwarder, so it cannot inject traffic.

n:m with Different Protocols
----------------------------

.. figure:: /diagrams/guide-channel-types-11.svg
   :alt: n:m with Different Protocols. A host application and VM exchange buffers through a forwarder. A send-only TCP port feeds an audit collector.
   :width: 992px
   :figclass: lwmq-diagram

The same forwarding rule applies across protocols. A host buffer is
forwarded to the VM and audit collector. A VM buffer is forwarded to the
host and audit collector.
The message n:m type can also have local message send queues; local posts
go to every writable port. Its raw variant has no message send queues.
The 1:n variants also have no local send queues.

Transport Compatibility
=======================

Transports have capabilities; channels have requirements for each direction.
``LmqAddTransport()`` checks the selected adapter against those requirements.
The creation flags select the directions of that instance. A 1:n channel can
have one receive-only ingress and several send-only egress transports.

Raw channels and message 1:n/n:m forwarders require transport buffers. Inproc
uses direct message handover for message 1:1 and n:1 application channels.
PGM, MUDP, and MUDP+RIO support one direction per instance; duplex exchange
uses separate sending and receiving instances under a suitable channel policy.

See :ref:`transport-channel-compatibility` for valid examples, rejected pairs,
and the errors returned at add time. Open-time checks apply to the complete
configuration as described below.

Invalid Cardinalities
=====================

These limits are based on capabilities, even if a port has not yet carried
traffic. Open checks the complete configuration.

.. figure:: /diagrams/guide-channel-types-12.svg
   :alt: Invalid 1:1 with two output ports. A channel configured as one-to-one rejects a layout with two send-capable ports.
   :width: 417px
   :figclass: lwmq-diagram

.. figure:: /diagrams/guide-channel-types-13.svg
   :alt: Invalid 1:n with two input ports. A channel configured as one-to-many rejects a layout with two receive-capable ports.
   :width: 571px
   :figclass: lwmq-diagram

The duplex port above is a second receiver, even if its peer is expected
to stay silent. Use n:m when more than one input must be forwarded.

.. figure:: /diagrams/guide-channel-types-14.svg
   :alt: Invalid n:1 with two output ports. A channel configured as many-to-one rejects a layout with two send-capable ports.
   :width: 570px
   :figclass: lwmq-diagram

Local cardinality checks cover one channel. The operator validates a graph of
several forwarders.
The operator must also ensure connectivity and prevent forwarding cycles;
see :doc:`switch-graphs`. See :doc:`switch` for buffer ownership, ordering,
and pressure, and :doc:`samples` for standard channel examples.

.. seealso::

   * :doc:`messaging-lifecycle`
     for handling the messages and buffers that a selected channel type
     returns.
