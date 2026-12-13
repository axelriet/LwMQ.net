################
LwMQ SDK Samples
################

Getting the Samples
===================

The `GitHub page`_ has sample programs that show different
aspects of LwMQ.

For example, in a ``D:\GIT`` folder on your computer, run:

.. code::

    git clone https://github.com/axelriet/LwMQ.net.git

This command clones the GitHub repository into a subfolder named ``LwMQ.net``.

Building the Samples
====================

Open ``samples/LwMQ.Samples.sln`` in Visual Studio. The ``Native``,
``Cpp``, ``CSharp``, ``Python``, and ``Rust`` solution folders match the
source directories. **Build Solution** builds Native, Cpp, and CSharp.
The C++ projects use C++20 and the MSVC v145 toolset. Install that toolset
and the Windows SDK. C# requires .NET 8 or later. Use the Python workload
to run Python samples. Build and run Rust samples with Cargo.

You can download Visual Studio Community Edition free of charge from:

    https://visualstudio.microsoft.com/downloads/

To build the samples, you also need the latest LwMQ SDK. Download it from:

    https://www.lwmq.net

To install the SDK, double-click the ``lwmq.sdk.setup.msi`` installer and
follow the prompts. The SDK installs the runtime used by all Windows
samples, including the language projections.

The samples use the Windows Implementation Libraries (WIL) to check HRESULT
results. Get the headers and set ``LMQ_WIL_INCLUDE`` to the directory that contains
``wil\result.h``. For example, from a command prompt in ``D:\GIT``:

.. code::

    git clone https://github.com/microsoft/wil.git
    set LMQ_WIL_INCLUDE=D:\GIT\wil\include

Set this variable before you start Visual Studio, or pass
``/property:LMQ_WIL_INCLUDE=D:\GIT\wil\include`` to MSBuild. You can also set
``LMQ_SDK_INCLUDE`` and ``LMQ_SDK_LIB`` to use an SDK outside the default install
folder. An explicit SDK include directory takes precedence over the installed SDK.

.. _GitHub page: https://github.com/axelriet/LwMQ.net

You can build the samples from the VS IDE or from the command line:

1. Start the ":command:`x64 Native Tools Command Prompt`" for your Visual Studio installation (from your start menu).
2. Go to the samples folder that contains ``LwMQ.Samples.sln`` (e.g. ``D:\GIT\LwMQ.net\samples``).
3. Run:

.. code::

    "%VSINSTALLDIR%MSBuild\Current\Bin\amd64\MSBuild.exe" ^
        /property:Configuration=Release /property:Platform=x64 ^
        /property:PreferredToolArchitecture=x64 LwMQ.Samples.sln

Use the 64-bit MSBuild executable shown above. Select the 64-bit MSBuild
executable explicitly. The target platform and the compiler tool architecture
set the build output, and the MSBuild executable sets the build process.

Output:

.. table::
   :width: 66%
   :widths: 44, 56
   :align: left

   =========================  =====================================
   What                       Where
   =========================  =====================================
   Built samples              ``.\bin`` subfolder
   -------------------------  -------------------------------------
   Temporary build artifacts  ``.\.obj`` subfolder (can be deleted)
   =========================  =====================================

See :doc:`coding-assistants` for a task-to-guide-and-source index.
Use :doc:`verify-examples` to run the core samples and a TCP exchange
and check their results.

Sample Programs
===============

The solution groups the samples by API area. The benchmark programs measure
performance; use a Release build for those measurements.

Messaging
---------

   - ``ServiceDiscovery`` - Publish a local named-pipe endpoint, query its
     instance, resolve a route, and send a message with a route envelope. Start
     ``lwmq-locator.exe`` first, or start your configured locator service. An
     optional positional argument selects its local RPC endpoint.

   - ``ServiceLifecycle`` - Follow a service record through its life. A
     publisher connection registers an instance, marks it ``DRAINING`` with
     ``LmqLocatorUpdateService()``, withdraws it, registers it again, and closes
     its connection, which withdraws the registration. A second connection
     waits for each change with ``LmqLocatorWaitForChange()`` and reads the
     service again. A ``DRAINING`` instance stays in the directory, and a
     default route no longer selects it. Start ``lwmq-locator.exe`` first.
     Options: ``-locator ENDPOINT``; ``-watch`` runs only the watcher, which
     prints the instances of the sample service after each directory change.
     Run it in a second terminal next to a run of the sample.

   - ``DirectoryInspector`` - Print the local node, every service instance of a
     namespace in every state, and the nodes that host them. Each node shows
     its load, in hundredths of a percent, and the age of its last heartbeat,
     from ``LmqLocatorQueryNode()``. The sample reads only. Run it next to
     publishers such as ``BalancedWorkers``. Options: ``-locator ENDPOINT``,
     ``-namespace GUID``, ``-service GUID``.

   - ``BalancedWorkers`` - Workers and a producer for ``LmqSwitch -balance``.
     Each worker opens a raw TCP endpoint and registers it with the locator
     as a READY instance of one service; the switch gives each buffer of the
     producer to one worker, the worker on the least loaded node first, and
     workers on the same node take turns. Start ``lwmq-locator.exe``, then
     ``BalancedWorkers worker URI`` for each worker, then ``LmqSwitch
     -balance {4C2F6A1D-8E3B-4F57-9A0C-2D1E7B6F5A93} -in URI -buffer-size
     256``, then ``BalancedWorkers produce URI``. Options: ``-count N`` and,
     for a worker, ``-locator ENDPOINT``.

   - ``NamespaceDiscovery`` - Take part in several locator namespaces from one
     process. Publish the same service GUID in each namespace, find a
     separate instance in each one, and exchange a routed message inside each
     namespace. Start ``lwmq-locator.exe`` with one ``-namespace`` option for
     each namespace. Options: ``-locator NAME``, ``-namespace GUID`` (repeat).

   - ``NamespaceGateway`` - A gateway that takes part in two namespaces. The
     ``client`` role finds the gateway in the front namespace. The ``gateway``
     role finds the ``backend`` role in the back namespace, and forwards each
     work item with a route of that namespace. Options: ``-locator NAME``,
     ``-front GUID``, ``-back GUID``, ``-count N``.

   - ``NestedRealmRouting`` - Send routed raw buffers from a container inside
     one VM to a service in a container inside another VM. An ``LmqSwitch``
     instance on the host is between the two VM routers. The ``client``,
     ``router``, and ``service`` roles register the directed links, resolve the
     four-node route, and check each hop before forwarding.
     ``Run-Loopback.ps1`` runs the complete path on one Windows instance with
     five locator hosts. See :ref:`scenario-nested-realms` for the deployment
     commands.

   - ``MiniChat`` - Chat with copied message frames.
   - ``MiniChatEx`` - Chat with precise frame timestamps and per-message latency output.
   - ``MiniChatHMAC`` - Chat with application-level message authentication.
   - ``MiniChatHMACCompressed`` - Chat with authentication and LZ4 compression.

The ``Native/Messaging/Advanced`` group contains:

   - ``RawChannels`` - Interactive raw buffer exchanges, with a timestamp and bounded UTF-16 text.
   - ``RawPingPong`` - A finite request/reply exchange with explicit server and client roles.
   - ``BluetoothLink`` - A finite request/reply exchange between two computers over a Bluetooth RFCOMM link (``bth://``). It lists the Bluetooth radios of the computer.
   - ``MultipartMessages`` - Copied and static frames, per-frame size queries, and message references.
   - ``TransportSwitch`` - Relay opaque buffers between ports. Each port has a client or server role and send or receive flags. Select one-to-many fan-out with ``-one-to-many`` and raw payload intent with ``-raw``. The ``-send`` and ``-receive`` modes supply finite one-way endpoints. See :doc:`switch` for examples.
   - ``SwitchMessages`` - Exchange multipart request/reply messages through a switch and verify their frames and timestamps. ``RawPingPong`` provides the raw buffer counterpart.
   - ``IpcDirect`` - Two processes exchange single-frame IPC Direct messages. Run one producer with a borrowed receive callback or eight producer threads with one retained-message reader.
   - ``SendQueues`` - Concurrent producers sharing an input queue, plus a separate single-producer queue.
   - ``ReceiveWorkers`` - Two consumer threads share a receive queue. The
     sample verifies every task and stops both workers. It accepts any
     distribution of work and any completion order.
   - ``QueuePolicies`` - Bounded blocking timeouts and discard-oldest/discard-newest behavior, including tagged queues, with deterministic backlog checks.
   - ``TaggedTopics`` - Two topic IDs, several revisions, and untagged events. The sample verifies last-pending-value replacement and puts the topic and revision in the payload.
   - ``BarrierPhases`` - Local signal-and-wait coordination, two paused send queues, explicit approval, and finite waits.
   - ``AutoIncrementBarrier`` - Auto-increment barriers count batches that a paused channel hands to its transport. The sample waits on the address of the counter, then runs the six combinations of the increment and wake flags. It verifies the counter and the message order. See :doc:`barrier-autoincrement`.
   - ``FanInMessages`` - Two independent in-process producers feed one n:1 application receive queue.
   - ``MultiPeerChannels`` - A round-robin channel hands six jobs to three workers and sends one message to the last worker only. A broadcast channel publishes four messages with topics; one subscriber takes a topic class, one an exact topic, and one, without a subscription, every message. The sample verifies the counts.
   - ``PeerAdmission`` - A round-robin channel with a TCP listener. Its peer callback admits the peers that connect from the loopback address. Three clients connect; the server sends a message to each client and hands six jobs to the next ready client. One client leaves: the callback reports it, and a message addressed to it fails with ``ERROR_CONNECTION_ABORTED``. Option: ``-port``.
   - ``PeerRecovery`` - One process, TCP loopback. A receiver closes while the sender channel stays open and posts 20 messages. A new receiver opens on the same endpoint, the flow resumes on the same sender channel, and the sample verifies 20 messages in order. See :doc:`reliability`.
   - ``MulticastFeed`` - One publisher sends a MUDP multicast feed with 10 messages on each of three topics. Three subscribers select an exact topic, a topic class, and every message. The sample verifies each subscriber count. Run it on a multicast-capable interface. See :doc:`pub-sub`.
   - ``PeerRelay`` - A raw broadcast channel with a TCP listener. Its peer callback admits the loopback peers with their gate closed. A peer whose first buffer is the greeting has its gate opened; another peer is disconnected. The relay sends each other buffer to every peer whose gate is open, except the sender. Option: ``-port``.
   - ``GatewayPlugin`` - An in-process adapter DLL for ``LmqGateway`` that has no external protocol.
     It writes one trace line for each call of the gateway to the adapter,
     to a file or to the debug output, and can echo submitted messages back
     to LwMQ. The project builds ``GatewayPlugin.dll`` with the required
     interface marker. Authenticode-sign it before loading.
   - ``FanInBuffers`` - Two named-pipe inputs feed one raw n:1 endpoint. The application drains each transport handle and validates every buffer.
   - ``BufferLimits`` - Query ``LmqQueryTransportBufferLimits()`` for ``inproc://``, ``npipe://``, ``tcp://``, and ``udp://`` descriptors. Size the buffers of a TCP loopback channel from the limits, and show ``LmqQueryMaxInlineFrameSize()``. The post rejects a message larger than a buffer, and the caller keeps the message. The sample builds a multipart message and enumerates its frames with an enumeration hint. It sends the message over TCP loopback, and verifies the frame count and contents on receipt. Options: ``-frames COUNT``, ``-bytes SIZE``, ``-port PORT``.
   - ``ExternalFrames`` - Zero-copy external frames with an acquire and release callback. The application lends one large buffer to each message with ``LmqAppendExternalFrame()``, and keeps it valid until ``RELEASE_DATA``. The sample shows a refused ``ACQUIRE_DATA`` and counts every callback. A server channel and a client channel run on two threads over TCP loopback. Options: ``-count``, ``-size``, ``-port``.
   - ``ChannelStatistics`` - ``LmqChannelControl()`` over TCP loopback and ``inproc://``. The sample sets a receive size limit before the open. It shows every counter of a channel, and the share of one of its transports, after dropped and discarded messages. It shows the placement of the send service thread. It shows the failure status of a healthy channel, and after a permanent send failure. A second server on the same port shows the open failure. Option: ``-port``.
   - ``CallbackBarriers`` - Signal and wait barriers, direct callback, APC, and thread-pool work-item barriers, and a tagged barrier that replaces a pending one. Each run queues messages before and after one barrier on a paused channel. It verifies the order that the barrier gives, the thread that ran the callback, and whether later messages waited for it.
   - ``BoundedReceiveQueues`` - A fast producer posts a burst over ``inproc://`` when the consumer is paused. The sample verifies which messages a discard-oldest and a discard-newest receive queue keep. It verifies that an unbounded receive queue keeps all of them. It also verifies that ``LmqOpenChannel()`` rejects a zero capacity for a discarding queue, and any capacity other than ``LMQ_QUEUECAPACITY_NA`` for an unbounded queue. Options: ``-capacity N``, ``-burst N``.
   - ``RouteEnvelopes`` - Build a route record with the published wire layout,
     and parse it from a routing envelope on a raw buffer. The sample prints
     the route information and hop records, and walks the forward and reply
     paths with ``LmqRouteGetNextHop()``. It round-trips the ``lmqroute:1:``
     moniker, rejects a changed moniker, and writes a correlated reply
     envelope. It runs in one process. Option: ``-moniker
     TEXT``. ``ServiceDiscovery`` shows live route resolution with a running
     ``lwmq-locator.exe``.

The ``Native/Messaging/Protobuf`` group shows Protocol Buffers payloads. See
:doc:`protobuf` for the guide:

   - ``ProtobufMessages`` - One process, TCP loopback. The sample encodes the ``Greeting`` message of ``greeting.proto`` with the text ``Hello Protobuf over LwMQ Messages``. It appends the protobuf bytes as the frame of an ``LMQ_MESSAGE``, posts it, receives it, and decodes the frame. It prints the bytes at each stage. A second message has a field that the schema does not declare, which the decoder skips. Option: ``-port PORT``.
   - ``ProtobufRawSender`` and ``ProtobufRawReceiver`` - Send the text ``Hello Protobuf over LwMQ Raw Buffers`` as a protobuf message in a raw transport buffer. The sender encodes into the buffer that the transport lends. The receiver decodes the buffer and checks the result of the disposal. Start the receiver, then the sender. Both take an optional transport URI; the default is ``tcp://127.0.0.1:5558``.

The protobuf samples share ``Native/Assets/greeting.proto``,
``Native/Assets/greeting.options``, and the nanopb runtime and generated code in
``Native/Assets/nanopb``. See :doc:`protobuf`.

The samples cover the eight standard channel types and the round-robin and
broadcast types. ``IpcDirect`` also demonstrates the IPC Direct application
endpoint. See
:doc:`channel-types` for direction limits and topology diagrams.

.. list-table::
   :header-rows: 1
   :widths: 35 65

   * - Channel type
     - Example
   * - ``ONE_TO_ONE``
     - The chat samples, ``SendQueues``, ``MultipartMessages``, ``ProtobufMessages``, and ``SwitchMessages`` endpoints.
   * - ``ONE_TO_MANY``
     - ``TransportSwitch -one-to-many`` forwards one ingress to its egress ports.
   * - ``MANY_TO_ONE``
     - ``FanInMessages`` receives and checks messages from two independent in-process producers.
   * - ``MANY_TO_MANY``
     - ``TransportSwitch`` forwards between ports; add ``-post TEXT`` for a local message broadcast.
   * - ``RAW_ONE_TO_ONE``
     - ``RawChannels``, ``RawPingPong``, ``ProtobufRawSender``, ``ProtobufRawReceiver``, and finite ``TransportSwitch`` peer helpers.
   * - ``RAW_ONE_TO_MANY``
     - ``TransportSwitch -one-to-many -raw``. One egress is valid, giving a 1:1 buffer forwarder.
   * - ``RAW_MANY_TO_ONE``
     - ``FanInBuffers`` receives and checks buffers from two same-protocol inputs.
   * - ``RAW_MANY_TO_MANY``
     - ``TransportSwitch -raw`` forwards opaque buffers between all eligible ports.
   * - ``ROUND_ROBIN``
     - ``MultiPeerChannels`` hands jobs to the next ready worker and addresses one worker. ``PeerAdmission`` admits its peers through a TCP listener. ``PeerRelay`` relays raw buffers between the peers of a listener.
   * - ``BROADCAST``
     - ``MultiPeerChannels`` sends every message to every subscriber, which selects messages by topic.

The finite peer helpers fill or verify endpoint buffers. The forwarding
modes use the forwarding channel types. ``MANY_TO_MANY`` and
``RAW_MANY_TO_MANY`` have the same transit behavior. Only the message switch
has optional local message send queues.

``TransportSwitch`` demonstrates the channel API and uses its own positional
command line. For an installed console tool or Windows service with
``-in``, ``-out``, and ``-inout`` options, use :doc:`lmqswitch`. That guide
includes host IPC and Hyper-V socket topologies for isolated VM workloads.

The chat programs and ``RawChannels`` need two instances, as do
``ProtobufRawSender`` and ``ProtobufRawReceiver``. ``MultipartMessages``,
``ProtobufMessages``, and ``SendQueues`` run both endpoints within one process. ``QueuePolicies``,
``TaggedTopics``, ``PeerRecovery``, ``BarrierPhases``, ``AutoIncrementBarrier``, ``ReceiveWorkers``, ``CallbackBarriers``, and
``BoundedReceiveQueues`` also run both endpoints in one process over ``inproc://``;
``BufferLimits``, ``ExternalFrames``, and ``ChannelStatistics`` do the same over
``tcp://127.0.0.1``. They run with default arguments and without elevation.
They verify their results and return a nonzero exit code on failure.
See :doc:`queues` for how to adapt their policies to other transports. For ``RawPingPong``,
start a server and a client with the same URI:

.. code:: text

   RawPingPong server ipc://RawPingPong-v1
   RawPingPong client ipc://RawPingPong-v1

You can also use a bidirectional transport such as ``tcp://``, ``npipe://``,
or ``unix://``. The program sends requests, verifies the replies, and exits.

For a Bluetooth example, pair the radios of two computers in Windows. Run
``BluetoothLink server`` on the first computer. It prints the address of each
of its radios. Run ``BluetoothLink client`` on the second computer with the
address of the radio that the client has paired with, a 12-digit hexadecimal
number without separators:

.. code:: text

   BluetoothLink server
   BluetoothLink client 5CF3707F3F17

An optional last argument gives the service identifier, a GUID that both peers
use. See :doc:`../transports/bth`.

For a WebSocket compatibility example, run these in separate terminals:

.. code:: text

   RawPingPong server ws://127.0.0.1:5555/raw
   RawPingPong client ws://127.0.0.1:5555/raw

Each binary WebSocket message carries one four-byte counter buffer. The
sample verifies every reply. A standard binary WebSocket echo peer can
return those bytes without decoding LwMQ messages. This is a raw-channel
example; message channels still use the LwMQ message encoding. See
:doc:`../transports/ws` for compatibility requirements and limits.
``RawPingPong``, ``SwitchMessages``, and the finite ``TransportSwitch`` peer
helpers use 256-byte buffers. Use that common capacity on relay ports when
connecting these examples through a switch.

The ``Native/Messaging/Interop/Posix`` folder contains ``lwmq-posix-peer``, a minimal
C sample for Linux message exchange and replies. It connects to
``SwitchMessages`` over TCP or UDP. On a Linux Hyper-V guest, its
``AF_VSOCK`` mode uses the Windows ``hvsocket://`` wire protocol. The peer
uses one blocking connection and implements message framing and decoding.
The LwMQ runtime, queue APIs, Locator, and Switch remain Windows components.
Build with ``make`` on Linux. See :doc:`linux-interop` for commands, WSL and
VM topologies, the implemented subset, and limits.

Caching
-------

   - ``MiniCache`` - LRU data-cache insertion and retrieval timing.
   - ``SegCache`` - A segmented cache used by concurrent callers.
   - ``ExpiringCache`` - Relative time-to-live and normal cache-miss handling after expiry.
   - ``CacheCallbacks`` - Read-through and write-behind callbacks on a small LRU cache. The cache-miss callback fills an entry from a backing store with ``LmqAddCacheEntryFromCallback()``. Before the cache destroys an evicted value, the eviction callback copies it back to the store with ``LmqRetrieveCacheEntryFromCallback()``. The sample also shows lookups, removal, clearing, and the cache metrics. Options: ``-records N``, ``-slots N``.
   - ``SecureCache`` - Encrypted and compressed entries with per-entry entropy. A retrieval with another entropy fails with ``STATUS_AUTH_TAG_MISMATCH`` for an entry above the inline capacity. For an inline entry, it returns other bytes. The sample also shows a ``MaxCacheDataSizeGB`` quota that evicts entries when slots are free, and an added extent with ``LmqAdvAddCacheExtent()``. It shows sliding and relative TTL, and the ``AllocatedBytes`` and ``AvgCompressedSizeFactor`` metrics. Option: ``-deflate``.

Compression
-----------

   - ``CompressionBenchmark`` - Compression measurements.
   - ``CompressionRoundTrip`` - LZ4 and DEFLATE round trips with reusable workspaces and byte-for-byte verification.
   - ``CompressedBlobs`` - Compressed data BLOBs. The sample compresses text into a BLOB, reads the sizes that it records, and writes it to a file. It decompresses the loaded copy after the size check that the BLOB functions need. The same run shows the ``E_NOT_SUFFICIENT_BUFFER`` results of ``LmqCompressBuffer()``, ``LmqDecompressBuffer()``, and ``LmqDecompressData()`` with one reused workspace. Options: ``-deflate``, ``-file PATH``.

Hashing, Authentication, and Encoding
-------------------------------------

   - ``HashingBenchmark`` - Hashing and authentication measurements.
   - ``Base64Benchmark`` - Base64 encoding and decoding measurements.
   - ``AuthenticatedPayload`` - A reusable HMAC context, successful verification, rejection of changed data, and key cleanup.
   - ``KeyProtection`` - Keys from text, from bytes, and from the random generator. A key is protected in memory, used through the HMAC functions and through an unprotected copy, then erased. The sample compares hashes and HMACs with the functions and the C++ operators. It shows GUID text, hexadecimal text, and Base64 with the needed-size query. The program prints the HMAC caveat: the LwMQ construction is not a standard HMAC. Option: ``-name TEXT``.

Storage, Files, and Time
------------------------

   - ``Storage/KeyValueStore`` - Store a compressed value, close the temporary database, reopen it read-only, and retrieve the value.
   - ``Storage/StoreMaintenance`` - Look up entries, and query a value size with a null buffer. Delete an entry, then a missing key. Store LZ4, DEFLATE, and incompressible values in a sparse backing file. Show that a second open of the same file fails with a sharing violation. The sample prints the file size, the allocated size, and the sparse attribute of the backing file. Options: ``-path <file>``, ``-keep``.
   - ``Files/HashFile`` - Read a file's size and SHA-256 digest. Supply the pathname on the command line: ``HashFile <file>``.
   - ``Files/CleanupFiles`` - Create a temporary folder tree. Delete files by name and age, remove empty subfolders and the root, and keep or follow a directory junction. Read the cleanup counters, also for a zero timeout and a read-only file. The sample also reads file sizes, and prints the CRC-32C, ZIP CRC-32, Adler-32, and SHA-256 values of a file. It measures the elapsed time between two ``FILETIME`` values. Option: ``-root <folder>``.
   - ``Time/Stopwatch`` - Monotonic tick counts, elapsed time, and reversed timestamps.

Running the Samples
===================

.. important::

    IPC samples run under the same Windows account at medium integrity or
    higher. Ordinary TCP, IPC, and in-process samples can run from a normal
    terminal. Samples that use protected drivers or PGM senders need their
    documented access rights. See :doc:`permissions` and
    :doc:`../transports/ipc` for details.

To run a sample, for example the MiniChat sample:

1. Go to the ``.\bin\MiniChat\x64\Release`` subfolder.

2. Run two copies of the sample executable under the same Windows account:

.. code::

       start MiniChat
       start MiniChat

The account of the command prompt can lack the permissions to use the
``ipc://`` transport. In that case, start the sample elevated with
PowerShell (Windows can prompt you for permission):

.. code::

       powershell -Command "Start-Process MiniChat -Verb RunAs"
       powershell -Command "Start-Process MiniChat -Verb RunAs"

Change the sample code and experiment with it to learn how to use LwMQ.

If you made an experiment that is worth sharing, you can contribute it
back to the samples repository on GitHub.

The samples demonstrate API use. Review error handling, permissions,
shutdown, and resource limits before adapting them for deployment.

For a reproducible failure, run the sample under Visual Studio, WinDbg, or
WinDbgX and capture its diagnostic output. For a crash outside a debugger,
configure crash-dump collection or a post-mortem debugger. Debugger
registration changes system settings and needs elevation.

Use the matching symbols from the SDK or the symbol server described in
:doc:`debugging`. See :doc:`tracelogging` for diagnostic collection.

Language Projection Examples
============================

The :doc:`cpp`, :doc:`csharp`, :doc:`rust`, and :doc:`python` guides explain
projection setup and ownership. All four include an IPC Direct sample with
one or eight producer threads. See :doc:`../transports/ipc-direct` for
commands and diagrams.

.. list-table::
   :header-rows: 1

   * - Projection
     - Build or run
     - Examples
   * - :doc:`cpp`
     - Build ``CppProjection`` under ``Cpp`` in ``LwMQ.Samples.sln``.
     - The default run covers caching, segmented caching, hashing,
       authentication, compression, time, messages, raw buffers, wire
       headers, and routing. Use ``-store``, ``-file``, and ``-locator``
       for the store, file, and discovery examples. Use the IPC Direct
       modes for two-process exchanges.
   * - :doc:`csharp`
     - Build ``LwMQ.Examples`` under ``CSharp`` in the solution. Use the
       ``Messages``, ``IPC Direct - 1 Sender``, or
       ``IPC Direct - 8 Senders`` launch profile.
     - ``messages``, ``raw_buffers``, ``cache``, ``hashing``,
       ``compression``, ``storage``, ``files``, ``timing``, ``peer``,
       and ``ipc_direct``.
   * - :doc:`rust`
     - In ``samples/Rust``, run ``cargo run --release --example NAME``.
     - ``messages``, ``raw_buffers``, ``cache``, ``hashing``,
       ``compression``, ``storage``, ``file_hash``, ``timing``, and
       ``ipc_direct``.
   * - :doc:`python`
     - Start ``LwMQ.Python.Samples`` in Visual Studio. Select
       ``ipc_direct_one_sender.py`` or ``ipc_direct_eight_senders.py``
       as the startup item for IPC Direct.
     - ``messages``, ``raw_buffers``, ``cache``, ``hashing``,
       ``compression_example``, ``storage``, ``files``, ``timing``,
       ``peer``, ``ipc_direct``, and :ref:`directed_switch <directed-switch-local-sample>`.

First-party sample and projection source uses the MIT license. The native
runtime and SDK use the terms described in :doc:`licensing`.

.. _sample-switch-tap:

Audit With LmqSwitch
====================

The ``samples/Python/switch_tap.py`` sample sends a multipart message or
listens for decoded messages. Use two listeners, one on a regular
destination port and one on a send-only tap port. Run the four-terminal walkthrough in the
`sample README <https://github.com/axelriet/LwMQ.net/tree/main/samples#audit-messages-through-lmqswitch>`_.
Both listeners receive the message. See :doc:`lmqswitch` for tap delivery limits
and the Hyper-V deployment.
