# LwMQ samples

The samples demonstrate the native Windows API and the language projections.
Install the LwMQ SDK before you build and run the Windows samples. The SDK
installs the native runtime. See the [sample guide](https://www.lwmq.net/docs/guide/samples.html) for groups, build steps,
and transport requirements.

| Language | Source | Build or run |
| --- | --- | --- |
| Native | [Native](Native) | Build the Native projects in `LwMQ.Samples.sln`. |
| C++20 | [Cpp](Cpp) | Build `CppProjection` in the solution. |
| C# | [CSharp](CSharp) | Build `LwMQ.Examples` in the solution and select the `Messages` or an IPC Direct launch profile. |
| Python | [Python](Python) | Start `LwMQ.Python.Samples` in Visual Studio with x64 CPython 3.13 or later. |
| Rust | [Rust](Rust) | Run `cargo run --release --example messages` from `samples/Rust`. |

The [POSIX interoperability sample](Native/Messaging/Interop/Posix/README.md)
uses a C99 compiler on Linux and exchanges multipart messages and replies
with a Windows LwMQ endpoint. See the [Linux interoperability guide](../docs/guide/linux-interop.rst)
for TCP, UDP, WSL, and Hyper-V VSOCK topologies.

The [TransportSwitch service example](Native/Messaging/Advanced/TransportSwitch/README.md)
shows how to register **LwMQ Network Switch Service** with an explicit SCM
name and saved topology.

First-party sample source in this directory is open source under the
[MIT license](LICENSE). Preserve any separate third-party or contributed-file
copyright and license notices; this license does not replace them.
The files in `Native/Assets/nanopb` are the third-party nanopb runtime, with its
license in `LICENSE.txt`, and code that the nanopb generator made from
`Native/Assets/greeting.proto`.

The native LwMQ runtime and SDK are proprietary, copyrighted software and remain
subject to their own terms. The samples' MIT license does not grant a license to
the runtime or SDK binaries, headers, libraries, or other separately supplied
components.

## Find a complete example by task

The [coding-assistant guide](https://www.lwmq.net/docs/guide/coding-assistants.html)
links each task to its tutorial and API contract. Read the installed SDK header for
function declarations, ownership, return values, and limits.

| Task | Complete source |
| --- | --- |
| Exchange multipart messages | [MultipartMessages](Native/Messaging/Advanced/MultipartMessages/MultipartMessages.cpp) |
| Select buffer capacity and enumerate frames | [BufferLimits](Native/Messaging/Advanced/BufferLimits/BufferLimits.cpp) |
| Use externally owned frame data | [ExternalFrames](Native/Messaging/Advanced/ExternalFrames/ExternalFrames.cpp) |
| Exchange raw buffers with explicit ownership | [RawPingPong](Native/Messaging/Advanced/RawPingPong/RawPingPong.cpp) |
| Exchange raw buffers between two computers over a Bluetooth RFCOMM link | [BluetoothLink](Native/Messaging/Advanced/BluetoothLink/BluetoothLink.cpp) |
| Forward buffers across transports | [TransportSwitch](Native/Messaging/Advanced/TransportSwitch/TransportSwitch.cpp) |
| Decode tapped messages | [switch_tap.py](Python/switch_tap.py) |
| Trace the calls of LmqGateway to an adapter | [GatewayPlugin](Native/Messaging/Advanced/GatewayPlugin/GatewayPlugin.cpp) |
| Send multipart requests through a switch | [SwitchMessages](Native/Messaging/Advanced/SwitchMessages/SwitchMessages.cpp) |
| Exchange messages with a Linux or POSIX peer (sample) | [lwmq-posix-peer](Native/Messaging/Interop/Posix/lwmq-posix-peer.c) |
| Merge several message producers | [FanInMessages](Native/Messaging/Advanced/FanInMessages/FanInMessages.cpp) |
| Hand work to several peers, address one peer, and select broadcast messages by topic | [MultiPeerChannels](Native/Messaging/Advanced/MultiPeerChannels/MultiPeerChannels.cpp) |
| Admit the peers that connect to a TCP listener with a peer callback | [PeerAdmission](Native/Messaging/Advanced/PeerAdmission/PeerAdmission.cpp) |
| Relay raw buffers between the peers of a listener, with peer gates and disconnection | [PeerRelay](Native/Messaging/Advanced/PeerRelay/PeerRelay.cpp) |
| Receive from several raw inputs | [FanInBuffers](Native/Messaging/Advanced/FanInBuffers/FanInBuffers.cpp) |
| Send a Protocol Buffers message in an LwMQ message frame | [ProtobufMessages](Native/Messaging/Protobuf/ProtobufMessages/ProtobufMessages.cpp) |
| Send a Protocol Buffers message in a raw transport buffer | [ProtobufRawSender](Native/Messaging/Protobuf/ProtobufRawSender/ProtobufRawSender.cpp), [ProtobufRawReceiver](Native/Messaging/Protobuf/ProtobufRawReceiver/ProtobufRawReceiver.cpp) |
| Exchange IPC Direct messages with one or eight producers | [IpcDirect](Native/Messaging/Advanced/IpcDirect/IpcDirect.cpp) |
| Share a send queue between producers | [SendQueues](Native/Messaging/Advanced/SendQueues/SendQueues.cpp) |
| Share a receive queue between workers | [ReceiveWorkers](Native/Messaging/Advanced/ReceiveWorkers/ReceiveWorkers.cpp) |
| Bound pending work and choose a discard policy | [QueuePolicies](Native/Messaging/Advanced/QueuePolicies/QueuePolicies.cpp) |
| Keep the latest pending value per topic | [TaggedTopics](Native/Messaging/Advanced/TaggedTopics/TaggedTopics.cpp) |
| Resume the flow after a peer restarts | [PeerRecovery](Native/Messaging/Advanced/PeerRecovery/PeerRecovery.cpp) |
| Publish one multicast feed and select by topic in each subscriber | [MulticastFeed](Native/Messaging/Advanced/MulticastFeed/MulticastFeed.cpp) |
| Bound received-message backlog | [BoundedReceiveQueues](Native/Messaging/Advanced/BoundedReceiveQueues/BoundedReceiveQueues.cpp) |
| Coordinate send phases | [BarrierPhases](Native/Messaging/Advanced/BarrierPhases/BarrierPhases.cpp) |
| Count batches handed to the transport with an auto-increment barrier | [AutoIncrementBarrier](Native/Messaging/Advanced/AutoIncrementBarrier/AutoIncrementBarrier.cpp) |
| Run a local callback at a queue barrier | [CallbackBarriers](Native/Messaging/Advanced/CallbackBarriers/CallbackBarriers.cpp) |
| Read channel counters and failure status | [ChannelStatistics](Native/Messaging/Advanced/ChannelStatistics/ChannelStatistics.cpp) |
| Register a service and resolve a route | [ServiceDiscovery](Native/Messaging/Advanced/ServiceDiscovery/ServiceDiscovery.cpp) |
| Update, withdraw, and watch a service record | [ServiceLifecycle](Native/Messaging/Advanced/ServiceLifecycle/ServiceLifecycle.cpp) |
| Read the services, nodes, and node load of a locator namespace | [DirectoryInspector](Native/Messaging/Advanced/DirectoryInspector/DirectoryInspector.cpp) |
| Balance work across the instances of a service with LmqSwitch -balance | [BalancedWorkers](Native/Messaging/Advanced/BalancedWorkers/BalancedWorkers.cpp) |
| Take part in several locator namespaces | [NamespaceDiscovery](Native/Messaging/Advanced/NamespaceDiscovery/NamespaceDiscovery.cpp) |
| Forward work between two locator namespaces | [NamespaceGateway](Native/Messaging/Advanced/NamespaceGateway/NamespaceGateway.cpp) |
| Resolve both paths across six local realms and verify single-egress delivery | [Directed switch](Python/directed_switch.py) |
| Route buffers across containers, VMs, and a host switch | [NestedRealmRouting](Native/Messaging/Advanced/NestedRealmRouting/NestedRealmRouting.cpp) |
| Read and write forward/reply route envelopes | [RouteEnvelopes](Native/Messaging/Advanced/RouteEnvelopes/RouteEnvelopes.cpp) |
| Build a read-through cache | [CacheCallbacks](Native/Caching/CacheCallbacks/CacheCallbacks.cpp) |
| Expire cached entries | [ExpiringCache](Native/Caching/ExpiringCache/ExpiringCache.cpp) |
| Keep encrypted cached values | [SecureCache](Native/Caching/SecureCache/SecureCache.cpp) |
| Use segmented caching | [SegCache](Native/Caching/SegCache/SegCache.cpp) |
| Store and retrieve persistent values | [KeyValueStore](Native/Storage/KeyValueStore/KeyValueStore.cpp) |
| Compact and maintain a store | [StoreMaintenance](Native/Storage/StoreMaintenance/StoreMaintenance.cpp) |
| Store compressed values | [CompressedBlobs](Native/Compression/CompressedBlobs/CompressedBlobs.cpp) |
| Compress and decompress a bounded payload | [CompressionRoundTrip](Native/Compression/CompressionRoundTrip/CompressionRoundTrip.cpp) |
| Authenticate application data | [AuthenticatedPayload](Native/Hashing/AuthenticatedPayload/AuthenticatedPayload.cpp) |
| Protect application keys | [KeyProtection](Native/Hashing/KeyProtection/KeyProtection.cpp) |
| Hash a file | [HashFile](Native/Files/HashFile/HashFile.cpp) |
| Remove selected files | [CleanupFiles](Native/Files/CleanupFiles/CleanupFiles.cpp) |
| Measure an elapsed interval | [Stopwatch](Native/Time/Stopwatch/Stopwatch.cpp) |

## Audit messages through LmqSwitch

`switch_tap.py` uses a receive-only LwMQ message channel, which
decodes buffers from the switch and prints the sizes of the decoded frames.
Use the installed Python projection or run
these commands from `samples\Python` after setting
`$env:PYTHONPATH = (Resolve-Path '..\..\projections\Python\src').Path`.

Run the commands in separate PowerShell terminals under the same Windows
account. Start the audit listener and destination first. Use unused names on
the host if the example pipe names are already in use.

| Terminal | Command |
| --- | --- |
| Audit listener | `python switch_tap.py -receive npipe://SwitchSampleAudit` |
| Destination | `python switch_tap.py -receive npipe://SwitchSampleConsumer` |
| Switch | `lwmq-switch.exe -in npipe://SwitchSampleInput -out npipe://SwitchSampleConsumer -tap npipe://SwitchSampleAudit -buffer-size 4096 -buffer-count 8` |
| Producer | `python switch_tap.py -send npipe://SwitchSampleInput -bytes 16` |

Run `lwmq-switch.exe` by its full installed path if needed. Both listeners
report two decoded frames of 13 and 16 bytes for the message. Stop the switch
with Ctrl+C and check the tap counts in its summary.

To inspect the tap connection with the LwMQ dissector for Wireshark, replace
`npipe://SwitchSampleAudit` in both the audit listener and switch commands
with an unused loopback TCP endpoint such as `tcp://127.0.0.1:7000`. Start a
loopback capture before starting the switch, then apply the `lwmq` display
filter. The audit listener still receives and decodes the messages. See the
[Wireshark dissector guide](../docs/transports/wireshark.rst) for setup.

See the [LmqSwitch command guide](../docs/guide/lmqswitch.rst) for the
forwarding diagram, signing requirements, and Hyper-V deployment.

## C++20 projection

Build `CppProjection` under `Cpp` in `LwMQ.Samples.sln`. The
[projection guide](../docs/guide/cpp.rst) lists the headers, ownership rules,
and sample modes. Run the executable without arguments for the
self-contained examples.

## Run IPC Direct

Build `IpcDirect` in the sample solution with an SDK and runtime that support
IPC Direct. Run the peers in two terminals under the same Windows account
and session. Start the second peer within 15 seconds. Use the same endpoint
name in both commands.

| Run | Receiver terminal | Sender terminal |
| --- | --- | --- |
| One producer and a borrowed receive callback | `IpcDirect.exe -receive direct-one` | `IpcDirect.exe -send direct-one` |
| Eight producer threads and one retained-message reader | `IpcDirect.exe -receive-many direct-eight` | `IpcDirect.exe -send-many direct-eight` |

The receiver checks 128 messages per producer in queue order. It sends an
acknowledgment after it validates all messages and releases their payloads.
See the [IPC Direct transport guide](../docs/transports/ipc-direct.rst) for setup
and ownership.

Use the [sample guide](https://www.lwmq.net/docs/guide/samples.html) for build steps,
command-line options, prerequisite checks, benchmark programs, and all sample groups.
The [projection index](../projections/README.md) links the C++20, C#, Python, and Rust APIs and tests. The [API reference](https://www.lwmq.net/docs/api/index.html) covers the
native functions used by those projections.
