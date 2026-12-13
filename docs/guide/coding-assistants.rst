####################################
Coding with LwMQ and an AI Assistant
####################################

Use this page to find the API contract, tutorial, and complete sample for an
application task. It also provides a reading path for coding assistants that
work from the public repository or installed SDK.

Start with the Contract
=======================

1. Read :doc:`compatibility` to select the runtime and projection versions.
   Read :doc:`requirements` and :doc:`sdk` for architecture,
   installation, and build requirements. The native runtime uses Windows or
   Windows Server x64 with AVX2. Match the SDK, native DLLs, and process architecture.
2. Choose C, C++, :doc:`rust`, :doc:`python`, or :doc:`csharp`. Each projection's
   README describes its interfaces, coverage, examples, and tests. Check the
   checked-in bindings for the exact functions and constants available in that
   projection version before generating code from a newer native API contract.
3. Select the :doc:`channel type <channel-types>`, :doc:`queue policy <queues>`,
   and :doc:`transport <../transports/index>` for the application.
4. Find each function in :doc:`../api/index` and the matching installed SDK
   header. Read its parameters, ownership rules, return codes, and prerequisites.
5. Start from the complete sample below. Build and run it in the intended
   environment, then adapt its endpoint, payload, queue policy, and cleanup.

The installed headers define the declarations and ABI for that SDK version.
The SDK's :doc:`WinMD files <sdk>` describe the native API for projection and
interop tools. The guides explain behavior and provide application examples.
Use a projection's documented wrapper API or its available native bindings.

Describe how to verify the result. Name the command, expected output or
assertion, and the resource to release. For messaging, record which step
the example proves: local posting, transport handoff, receipt, or application
processing. See :doc:`reliability` for the distinction.

Verify a Deployment
===================

Choose the matching versions in :doc:`compatibility` before using a
deployment example. Use the linked contract to decide which behavior to
depend on. Use :doc:`troubleshooting` to collect evidence when an
acceptance check fails.

.. list-table::
   :header-rows: 1
   :widths: 23 24 24 29

   * - Task
     - Contract
     - Run
     - Acceptance check
   * - Relay traffic through a Windows service
     - :doc:`lmqswitch`
     - :ref:`deploy-windows-relay`
     - Verify all 100 buffers at the receiver. Confirm the timeout and
       repeat after starting the service.
   * - Reach a VM over VMBus
     - :doc:`../transports/hvsocket`
     - :ref:`deploy-isolated-worker`
     - Check the guest adapter configuration and verify 100 buffers
       in the guest.
   * - Publish a reading over MQTT
     - :doc:`lmqgateway`
     - :ref:`deploy-mqtt-route`
     - Check the gateway's publication outcome and the subscriber value.
   * - Verify a runtime or SDK baseline
     - :doc:`compatibility`
     - :doc:`verify-examples`
     - Require the sample checks to pass. Record the versions and
       verify the application paths separately.

Find a Task, Guide, and Sample
==============================

The linked samples include setup, error handling, and cleanup. Build instructions
and command-line options are in :doc:`samples` and each sample's help output.

.. list-table::
   :header-rows: 1
   :widths: 37 25 38

   * - Task
     - Guide
     - Complete native sample
   * - Verify a first two-process TCP exchange
     - :doc:`getting-started`
     - `Python peer sample <https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/peer.py>`_
   * - Observe a disconnect and resumed traffic
     - :ref:`peer-recovery-exercise`
     - `PeerRecovery <https://github.com/axelriet/LwMQ.net/tree/main/samples/Native/Messaging/Advanced/PeerRecovery>`_
   * - Publish a reading to a test MQTT broker
     - :doc:`lmqgateway`
     - `Gateway publication sender <https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/gateway_publish.py>`_
   * - Exchange multipart messages
     - :doc:`tutorial-buffers-and-frames`
     - `MultipartMessages <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/MultipartMessages/MultipartMessages.cpp>`_
   * - Select buffer capacity and enumerate frames
     - :doc:`tutorial-buffers-and-frames`
     - `BufferLimits <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BufferLimits/BufferLimits.cpp>`_
   * - Use externally owned frame data
     - :doc:`tutorial-buffers-and-frames`
     - `ExternalFrames <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/ExternalFrames/ExternalFrames.cpp>`_
   * - Exchange raw buffers with explicit ownership
     - :doc:`messaging`
     - `RawPingPong <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/RawPingPong/RawPingPong.cpp>`_
   * - Exchange raw buffers over a Bluetooth link
     - :doc:`../transports/bth`
     - `BluetoothLink <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BluetoothLink/BluetoothLink.cpp>`_
   * - Forward buffers across transports
     - :doc:`switch`
     - `TransportSwitch <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/TransportSwitch/TransportSwitch.cpp>`_
   * - Send multipart requests through a switch
     - :doc:`switch`
     - `SwitchMessages <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/SwitchMessages/SwitchMessages.cpp>`_
   * - Exchange messages with a Linux or POSIX peer (sample)
     - :doc:`linux-interop`
     - `lwmq-posix-peer <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Interop/Posix/lwmq-posix-peer.c>`_
   * - Send a Protocol Buffers message in a message frame
     - :doc:`protobuf`
     - `ProtobufMessages <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Protobuf/ProtobufMessages/ProtobufMessages.cpp>`_
   * - Send a Protocol Buffers message in a raw buffer
     - :doc:`protobuf`
     - `ProtobufRawSender <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Protobuf/ProtobufRawSender/ProtobufRawSender.cpp>`_ and `ProtobufRawReceiver <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Protobuf/ProtobufRawReceiver/ProtobufRawReceiver.cpp>`_
   * - Merge several message producers
     - :doc:`channel-types`
     - `FanInMessages <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/FanInMessages/FanInMessages.cpp>`_
   * - Hand work to several peers and select broadcast messages by topic
     - :doc:`channel-types`
     - `MultiPeerChannels <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/MultiPeerChannels/MultiPeerChannels.cpp>`_
   * - Admit the peers of a TCP listener with a peer callback
     - :doc:`channel-types`
     - `PeerAdmission <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/PeerAdmission/PeerAdmission.cpp>`_
   * - Relay raw buffers between the peers of a listener, with peer gates
     - :doc:`channel-types`
     - `PeerRelay <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/PeerRelay/PeerRelay.cpp>`_
   * - Receive from several raw inputs
     - :doc:`channel-types`
     - `FanInBuffers <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/FanInBuffers/FanInBuffers.cpp>`_
   * - Share a send queue between producers
     - :doc:`queues`
     - `SendQueues <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/SendQueues/SendQueues.cpp>`_
   * - Share a receive queue between workers
     - :doc:`queues`
     - `ReceiveWorkers <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/ReceiveWorkers/ReceiveWorkers.cpp>`_
   * - Bound pending work and choose a discard policy
     - :doc:`queues`
     - `QueuePolicies <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/QueuePolicies/QueuePolicies.cpp>`_
   * - Keep the latest pending value per topic
     - :doc:`pub-sub`
     - `TaggedTopics <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/TaggedTopics/TaggedTopics.cpp>`_
   * - Resume the flow after a peer restarts
     - :doc:`reliability`
     - `PeerRecovery <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/PeerRecovery/PeerRecovery.cpp>`_
   * - Publish one multicast feed and select by topic in each subscriber
     - :doc:`pub-sub`
     - `MulticastFeed <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/MulticastFeed/MulticastFeed.cpp>`_
   * - Bound received-message backlog
     - :doc:`queues`
     - `BoundedReceiveQueues <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BoundedReceiveQueues/BoundedReceiveQueues.cpp>`_
   * - Coordinate send phases
     - :doc:`barriers`
     - `BarrierPhases <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BarrierPhases/BarrierPhases.cpp>`_
   * - Count batches or channels that reached a queue position
     - :doc:`barrier-autoincrement`
     - `AutoIncrementBarrier <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/AutoIncrementBarrier/AutoIncrementBarrier.cpp>`_
   * - Schedule queued batches with a Windows timer
     - :ref:`barrier-timer-lab`
     - `barrier_timer.py <https://github.com/axelriet/LwMQ.net/blob/main/samples/Python/barrier_timer.py>`_
   * - Run a local callback at a queue barrier
     - :ref:`barrier-handoff-lab`
     - `CallbackBarriers <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/CallbackBarriers/CallbackBarriers.cpp>`_
   * - Read channel counters and failure status
     - :doc:`messaging`
     - `ChannelStatistics <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/ChannelStatistics/ChannelStatistics.cpp>`_
   * - Register a service and resolve a route
     - :doc:`locator`
     - `ServiceDiscovery <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/ServiceDiscovery/ServiceDiscovery.cpp>`_
   * - Update, withdraw, and watch a service record
     - :doc:`locator`
     - `ServiceLifecycle <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/ServiceLifecycle/ServiceLifecycle.cpp>`_
   * - Read the services, nodes, and node load of a namespace
     - :doc:`locator`
     - `DirectoryInspector <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/DirectoryInspector/DirectoryInspector.cpp>`_
   * - Balance work across the instances of a service with a switch
     - :doc:`lmqswitch`
     - `BalancedWorkers <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/BalancedWorkers/BalancedWorkers.cpp>`_
   * - Take part in several locator namespaces
     - :doc:`locator`
     - `NamespaceDiscovery <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/NamespaceDiscovery/NamespaceDiscovery.cpp>`_
   * - Forward work between two locator namespaces
     - :doc:`locator-switch-scenarios`
     - `NamespaceGateway <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/NamespaceGateway/NamespaceGateway.cpp>`_
   * - Route buffers across containers, VMs, and a host switch
     - :doc:`locator-switch-scenarios`
     - `NestedRealmRouting <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/NestedRealmRouting/NestedRealmRouting.cpp>`_
   * - Read and write forward/reply route envelopes
     - :doc:`locator`
     - `RouteEnvelopes <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/RouteEnvelopes/RouteEnvelopes.cpp>`_
   * - Build a read-through cache
     - :doc:`tutorial-cache-callbacks`
     - `CacheCallbacks <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Caching/CacheCallbacks/CacheCallbacks.cpp>`_
   * - Expire cached entries
     - :doc:`caching`
     - `ExpiringCache <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Caching/ExpiringCache/ExpiringCache.cpp>`_
   * - Keep encrypted cached values
     - :doc:`tutorial-secure-cache`
     - `SecureCache <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Caching/SecureCache/SecureCache.cpp>`_
   * - Use segmented caching
     - :doc:`caching`
     - `SegCache <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Caching/SegCache/SegCache.cpp>`_
   * - Store and retrieve persistent values
     - :doc:`storage`
     - `KeyValueStore <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Storage/KeyValueStore/KeyValueStore.cpp>`_
   * - Compact and maintain a store
     - :doc:`storage`
     - `StoreMaintenance <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Storage/StoreMaintenance/StoreMaintenance.cpp>`_
   * - Store compressed values
     - :doc:`tutorial-compressed-storage`
     - `CompressedBlobs <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Compression/CompressedBlobs/CompressedBlobs.cpp>`_
   * - Compress and decompress a bounded payload
     - :doc:`supporting-features`
     - `CompressionRoundTrip <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Compression/CompressionRoundTrip/CompressionRoundTrip.cpp>`_
   * - Authenticate application data
     - :doc:`tutorial-keys-and-authentication`
     - `AuthenticatedPayload <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Hashing/AuthenticatedPayload/AuthenticatedPayload.cpp>`_
   * - Protect application keys
     - :doc:`tutorial-keys-and-authentication`
     - `KeyProtection <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Hashing/KeyProtection/KeyProtection.cpp>`_
   * - Hash a file
     - :doc:`tutorial-files`
     - `HashFile <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Files/HashFile/HashFile.cpp>`_
   * - Remove selected files
     - :doc:`tutorial-files`
     - `CleanupFiles <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Files/CleanupFiles/CleanupFiles.cpp>`_
   * - Measure an elapsed interval
     - :doc:`supporting-features`
     - `Stopwatch <https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Time/Stopwatch/Stopwatch.cpp>`_

Use these references:

- Cache contracts: :doc:`../api/caching` and :doc:`../api/segmented-cache`.
- Storage: :doc:`../api/storage`.
- Compression: :doc:`../api/compression`.
- Hashes, encodings, keys, and authentication: :doc:`../api/hashing`.
- Files and time: :doc:`../api/utilities/index`.

For network multicast, read :doc:`pub-sub`, :doc:`../transports/mudp`, and
:doc:`../transports/pgm`. The topic and filtering policy belong to the
application protocol. For connected forwarders, read :doc:`switch-graphs`.
For service discovery and directed routes, read :doc:`../api/locator` and
:doc:`../api/locator-wire`.

Advanced Task Paths
===================

* **Discovery across namespaces:** read :doc:`locator`, then
  :doc:`locator-switch-scenarios` and the ``NamespaceDiscovery`` sample.
  Open one locator connection per namespace with
  ``LmqLocatorConnectNamespace()``. Publisher policies and endpoint
  authentication supply the application's access controls.
* **An authorized gateway between directories:** use the ``NamespaceGateway``
  sample. The application opens both namespace connections, publishes its
  front endpoint, and selects and authorizes a backend route.
* **Container to VM to another host:** use :ref:`directed-switch-two-hosts`.
  Run the complete :ref:`directed-switch-local-sample` before adapting the
  transport descriptors. Use ``NestedRealmRouting`` for an application router
  with an opaque host bridge.
* **RDMA pipeline, multicast snapshot recovery, worker replacement, or fleet
  diagnostics:** start with :doc:`scenario-patterns`. Then select the API and
  the complete samples for each stage from the task table above.
* **Shutdown or receive-resource bounds:** use :doc:`messaging-lifecycle` and
  :doc:`../api/messaging`. Configure both payload and frame-count limits,
  preserve ownership on failure, and coordinate callbacks and close.
* **Named network endpoint recovery:** read :doc:`../transports/addressing`
  and the selected transport page. Check bind addresses, certificate names,
  and adapter reachability in the deployment environment.

Details to Keep in Generated Code
=================================

* Check HRESULTs with ``SUCCEEDED()`` or ``FAILED()``. Interpret ``S_FALSE``
  according to the function's contract. Native C++ samples use WIL macros
  such as ``RETURN_IF_FAILED()``. C snippets can use the equivalent checked
  macro shown in :doc:`tutorial-buffers-and-frames`.
* Follow ownership on every success and failure path. For example, successful
  message posting transfers ownership; a failed post leaves the message with
  the caller. Keep static and external frame storage valid for its documented
  lifetime. Match each raw-buffer acquisition to its send or disposal operation.
* Query buffer limits, keep space for encoded frames, and size send and
  receive pools for the selected transport. See
  :ref:`transport-channel-compatibility` for attachment requirements and
  rejected combinations.
* Count the directions enabled on each local transport instance when selecting
  1:1, 1:n, n:1, or n:m. Configure connection roles separately from directions.
  Forwarding ports need equal nonzero buffer capacities.
* Preserve queue producer/consumer contracts, tag replacement rules, and barrier
  handle lifetimes. Use finite waits where the application needs cancellation
  or a bounded response time.
* Read the chosen transport's delivery, peer-loss, and restart behavior. Add
  application acknowledgments when the workflow requires confirmation that a
  peer has processed a request.
* Configure the documented access permissions, credentials, providers, and
  drivers. :doc:`permissions` identifies operations that need elevation.
* Keep wire formats, frame order, size limits, and schema versions explicit
  when communicating with independently implemented clients. See
  :doc:`../transports/transport-protocols` and :doc:`../api/locator-wire`.
* Build and run the relevant sample and application tests. The SDK provides
  :doc:`scenario tests <sdk>` for end-to-end transport and topology checks.
  Their prerequisites and skip messages identify which paths were exercised.

A Useful Application Brief
==========================

Give an assistant the application constraints and the relevant guide or sample.
For example:

.. code:: text

   Build a Windows x64 C++ application with LwMQ.
   Two processes exchange multipart requests over TCP on a trusted network.
   Use one sender and one receiver per endpoint, bounded send queues,
   a 4 KiB maximum encoded message, finite waits, and explicit shutdown.
   Start from the MultipartMessages and BufferLimits samples.
   Check the installed SDK declarations, transport limits, ownership rules,
   and all HRESULT results. Include a loopback test and cleanup on failure.

For a deployed system, also specify authentication, confidentiality, service
identity, restart policy, loss handling, and whether a reply confirms receipt
or completed work. :doc:`scenarios` and :doc:`distributed-systems` provide
architecture examples to discuss with an assistant.

Program and plan a routed deployment
====================================

Give the assistant the SDK version, application language, realm hierarchy,
service identities, traffic directions, and trust boundaries. Include the
transport providers available at each boundary. Ask it to produce separate
directory and data diagrams and a table that records the listening side,
connecting side, endpoint, and port access for every link.

.. figure:: /diagrams/guide-coding-assistants-01.svg
   :alt: Program and plan a routed deployment. Plan the realms and service IDs, draw directory and data paths, map the link IDs and APIs, then check the deployment.
   :width: 1400px
   :figclass: lwmq-diagram

Give the assistant this brief for the two-host example:

.. code-block:: text

   A in Container A sends a request to the service GUID of B in Container B.
   Each container runs in a separate VM on a separate Windows host.
   Use HvSocket at both guest boundaries and RDMA between hosts.
   One locator runs in each realm. Use one namespace for this pair.
   Produce separate directory and data graphs and a per-link setup table.
   Describe how A publishes its reply service and resolves both paths.
   Give configuration for directed egress. Give a mirroring layout only for
   traffic intended for every peer on its bus.
   Check the installed SDK declarations and the switch help before
   generating code. Start from directed_switch.py for a one-machine check.
   List the real HvSocket and RDMA checks that still need the target machines.

Ask for tests of exact recipient, reply correlation, stale link generation,
wrong ingress, repeated hop, and link loss. Size the buffer for the
payload and envelope. Specify when to resolve a fresh route and how the
application identifies a duplicate request. Identify the permissions and
prerequisites for each endpoint. Keep mesh keys and other credentials in
protected local files.

Machine-Readable Entry Points
=============================

``llms.txt`` is a compact link map for the documentation and sample sources.
The website also provides ``llms-full.txt`` with a longer product and application
summary. Public documentation is available as HTML and RST source through each
page's source link. Sphinx publishes ``objects.inv`` with documented symbol names
and their URL targets for programmatic lookup. The public repository includes
``AGENTS.md`` and a sample index for repository-based coding tools.

* `Documentation link map <https://www.lwmq.net/docs/llms.txt>`_
* `Website link map <https://www.lwmq.net/llms.txt>`_
* `Extended summary <https://www.lwmq.net/llms-full.txt>`_
* `Public repository <https://github.com/axelriet/LwMQ.net>`_

* `API symbol inventory <https://www.lwmq.net/docs/objects.inv>`_
* `RST source tree <https://github.com/axelriet/LwMQ.net/tree/main/docs>`_
