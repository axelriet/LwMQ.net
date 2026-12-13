# LwMQ

<p>
  <img src="https://www.lwmq.net/assets/img/logo-1024x1024.jpg" alt="LwMQ logo" width="256"/>
</p>

**Native messaging, service discovery, and data APIs for Windows and Windows Server.**

LwMQ connects threads, processes, virtual machines, and networked computers.
Applications use framed messages or raw buffers, select transports for each
link, and combine service discovery with buffer forwarding. The platform also
provides in-memory caches, persistent key-value storage, compression, hashing,
authentication helpers, file utilities, and time utilities.

Use C or C++ directly, or the **Rust, Python, and C# projections**. Shared-memory
IPC, RDMA, Hyper-V sockets, network multicast, and conventional socket transports
support different deployment scopes through the same messaging API.

[Website](https://www.lwmq.net) ·
[User guide](https://www.lwmq.net/docs/guide/index.html) ·
[API reference](https://www.lwmq.net/docs/api/index.html) ·
[Samples](samples/README.md) ·
[Projections](projections/README.md)

## Deployment scenarios

LwMQ is applicable to industrial control, robotics, simulation and wargaming,
defense systems, financial services, cloud infrastructure, and AI laboratories.
Select the communication path, queue policy, resource limits, and access controls
for the workload.

| Workload | A possible LwMQ architecture |
| --- | --- |
| Isolated AI workers, renderers, or financial risk engines | A host orchestrator sends jobs to headless VMs through Hyper-V sockets; the guests can operate without network adapters or IP addresses. |
| Image acquisition, machine vision, and analysis | Raw shared-memory IPC between local stages; RDMA between suitably equipped acquisition and analysis machines. |
| Market data and fleet-wide state distribution | MUDP or PGM multicast, topic frames, receiver-side filtering, and a separate snapshot/recovery service. |
| Simulation steps and synchronized image viewers | Message queues and local barriers coordinate phases; application replies confirm participant completion. |
| Node management and diagnostic collection | Locator discovery, private command channels, switch distribution, and raw-buffer transfer of trace or dump chunks. |
| Services across hosts, VMs, and containers | A replicated service directory resolves instances and directional paths; application gateways connect the required boundaries. |

The [scenario catalog](docs/guide/scenarios.rst),
[advanced application patterns](docs/guide/scenario-patterns.rst), and
[locator/switch architectures](docs/guide/locator-switch-scenarios.rst) show
topologies, configuration, and application responsibilities.

```mermaid
flowchart LR
    subgraph H[Windows host]
        O[Orchestrator]
        L[LmqLocator]
        S[LmqSwitch]
        subgraph V[Isolated Windows VM]
            A[Worker]
            VL[Guest locator]
        end
        O -.->|Discover an instance and route| L
        L <-.->|HvSocket directory link| VL
        O <-->|Private HvSocket jobs and replies| A
        O -->|Shared commands over IPC| S
        S -->|Send-only HvSocket| A
    end
    P[Linux sample peer] <-->|TCP or UDP| O
```

The guest's Hyper-V socket links use VMBus. Windows and Hyper-V provide the
isolation boundary; applications configure endpoint permissions and their own
authorization policy. The Linux peer in this diagram uses the minimal
[interoperability sample](docs/guide/linux-interop.rst).

## Messages, buffers, and queue policies

**Messages** contain frames. Frames can carry payloads, timestamps, topic IDs,
correlation IDs, or application routing metadata. The API supports copied data,
externally owned frame data, and explicit ownership transfer when posting and
receiving messages. Read the [message lifetime guide](docs/guide/messaging-lifecycle.rst)
and [buffer/frame tutorial](docs/guide/tutorial-buffers-and-frames.rst) before
adapting an example.

**Raw channels** expose transport buffers for application-defined formats and
buffer exchanges. Applications acquire, fill or consume, and dispose of buffers
under the raw-channel ownership contract. Choose buffer capacities and counts
for the maximum encoded data and expected concurrent work.

**Several send queues can feed one channel.** Choose single- or multiple-producer
queues, bounded blocking or unbounded capacity, tagged replacement, and
discard-oldest or discard-newest overflow policies. Queue priorities let an
application distinguish commands, current state, and background diagnostics.
The channel's application receive queue delivers incoming messages to consumers.
Queue availability depends on the channel type.

```mermaid
flowchart LR
    C[Command producer] --> Q1[Bounded command queue]
    W[State producers] --> Q2[Tagged current-value queue]
    D[Diagnostic producers] --> Q3[Lower-priority discarding queue]
    Q1 --> CH[Message channel]
    Q2 --> CH
    Q3 --> CH
    CH --> T[Configured writable transport]
    T --> P[Peer]
```

A nonzero **tag** replaces the matching message while it remains pending in that
same tagged queue. This supports last-pending-value behavior for prices, viewer
positions, actuator targets, and other absolute state. Put the topic or object
ID in a frame when the receiver needs it; queue tags are local metadata.
See [queues, tags, and priorities](docs/guide/queues.rst).

**Message barriers** signal local queue progress, count it in a 64-bit
counter, or pause a channel's local
message sending on an event or timer. Combine them with application replies for
phased C2, industrial operations, simulation, and coordinated presentation.
Remote completion is established through the application's reply protocol.
See [barrier workflows](docs/guide/barriers.rst).

## Four channel shapes, for messages and raw buffers

| Shape | Local receive-capable transports | Local send-capable transports | Application role |
| --- | --- | --- | --- |
| **1:1** | At most one | At most one | Direct application endpoint |
| **1:n** | At most one | Several permitted | Buffer forwarding from one ingress |
| **n:1** | Several permitted | At most one | Fan-in application endpoint |
| **n:m** | Several permitted | Several permitted | Buffer switch with ingress exclusion |

Each shape has a message and a raw-buffer channel type. A duplex transport
counts in both directions. Forwarding channels require receiving and sending
ports, and their ports use equal buffer capacities. Transport capabilities are
checked against channel requirements during setup; the channel's directional
limits are checked when it opens. Ports can use the **same protocol or different
protocols**.

The 1:n and n:m types forward at the raw-buffer level. A message n:m channel also
accepts local queued message broadcasts. To inject local data into a raw switch,
connect an input transport. The [channel guide](docs/guide/channel-types.rst)
explains the queue and local-posting rules for all eight types.

Use explicit fan-out for relatively small destination sets in routing and
dispatch systems. For large multicast receiver groups, consider MUDP or PGM.
The network replicates multicast traffic, and receivers can filter topic frames.
See [pub/sub](docs/guide/pub-sub.rst) and
[transport/channel compatibility examples](docs/api/messaging.rst#transport-channel-compatibility).

## Select a transport for each link

| Scope or requirement | Schemes | Deployment considerations |
| --- | --- | --- |
| Threads in one process | `inproc://` | Message exchange within the process |
| Processes on one Windows machine | `ipc://`, `alpc://`, `npipe://`, `unix://` | Shared-memory IPC, ALPC, named pipes, or Unix domain sockets; each has its own endpoint and access rules |
| Hyper-V host/guest boundary | `hvsocket://` | Host service registration and endpoint permissions; communication over VMBus |
| Bluetooth link between two computers | `bth://` | Paired Bluetooth radios; RFCOMM stream with an authenticated, encrypted link |
| Network streams | `tcp://`, `tcp+rio://` | TCP, with an optional Registered I/O adapter |
| Encrypted network streams | `tls://`, `tls+rio://` | Certificate identity and trust configuration |
| Datagram links | `udp://`, `udp+rio://`, `xdp://` | Datagram delivery behavior, path MTU, and provider/driver requirements |
| Network multicast | `mudp://`, `mudp+rio://`, `pgm://` | Multicast-capable network; PGM adds its reliability protocol and Windows feature requirements |
| RDMA | `rdma://` | NetworkDirect v2 provider, suitable hardware, and fabric configuration |
| QUIC | `quic://` | MsQuic, TLS 1.3 support, and certificates |
| WebSocket compatibility | `ws://`, `wss://` | Compatible binary framing and request target; WSS uses TLS |
| LLDP Ethernet path | `lldp://` | Separately installed LwMQ LLDP driver, device access, and a compatible link |

**True shared-memory IPC** exchanges buffers between processes under the same
Windows account, including across sessions. **RDMA** supports registered-memory
transfer over the selected NetworkDirect provider. Depending on adapter and
provider support, RDMA deployments can use InfiniBand, RoCEv2, or iWARP.

Choose **WebSocket** transports for compatible peers and application integration.
Use the [transport catalog](docs/transports/index.rst) for direction support,
message/raw compatibility, addressing, limits, and security prerequisites.
The [performance guide](docs/transports/performance.rst) and individual transport
pages cover settings to assess with the application's workload, including
TCP ECN/DCTCP and RDMA fabric configuration.

## Discover services with LmqLocator

Services have GUIDs. Applications register service instances with their local
locator and query for matching instances, endpoints, and routes. Locators
maintain replicated directories, exchange heartbeats, and expire records from
unheard peers. Namespaces organize separate service directories.

The client API lives in `api-lwmq-locator-1-0.dll`. `lwmq-locator.exe` runs in console
or Windows service mode, with one production locator per Windows realm. Local
clients use authenticated Windows local RPC. Locator peers exchange directory
traffic through LwMQ raw channels, including links across host/guest boundaries.

`LmqLocatorResolveRoute()` produces a route that can contain independently
resolved forward and reply paths. Routed-message and raw-envelope helpers carry
the route with application data. Application routers select next hops and apply
the required access and freshness checks. Publisher policies restrict eligible
local registrations; applications authenticate and authorize their endpoints.

Read the [locator guide](docs/guide/locator.rst),
[API reference](docs/api/locator.rst), and
[namespace, gateway, and nested-realm examples](docs/guide/locator-switch-scenarios.rst).

## Forward buffers with LmqSwitch

`lwmq-switch.exe` configures a raw n:m channel from `-in`, `-out`, and `-inout`
descriptors. It forwards each received buffer to the other writable ports,
excluding its ingress. Forwarding preserves the encoded message bytes and works
with application-defined raw data. All ports have the same configured capacity.

Run it in a console or configure a Windows service. Multiple switch instances
can serve separate topologies. The service display name is **LwMQ Network Switch
Service**. Both host tools publish Event Log events and performance counters for
operations and traffic.

A switch can connect local IPC producers to VM command feeds, join different
network protocols, or form part of a larger service route. Operators keep switch
graphs connected as required and free of forwarding cycles. See the
[switch guide](docs/guide/switch.rst), [tool configuration](docs/guide/lmqswitch.rst),
and [valid graph examples and counter-examples](docs/guide/switch-graphs.rst).

The runtime installer places the host executables and guides in
`%SystemRoot%\System32\LwMQ`. Administrators supply deployment configuration and
explicitly create the required services. See the installation and service guides
before deploying a switch or locator.

## Use the other platform components

| Component | Application use | Guide |
| --- | --- | --- |
| In-memory cache | Working sets, expiry, read-through/write-behind callbacks, compression, encryption, and segmented concurrency | [Caching](docs/guide/caching.rst) |
| Persistent key-value storage | Application state, snapshots, and indexed records with transaction and size contracts | [Storage](docs/guide/storage.rst) |
| Compression | Encode and decode application data through the published compression APIs | [Compression reference](docs/api/compression.rst) |
| Hashing and authentication helpers | Hashes, HMACs, keys, GUID-related helpers, and application data checks | [Hashing reference](docs/api/hashing.rst) |
| Files and time | File operations, enumeration, and time conversion/formatting helpers | [Supporting APIs](docs/guide/supporting-features.rst) |

Applications choose how these components work together. For example, a
multicast feed can use a cached current state and a persistent snapshot service
for newly joined receivers. The advanced guides describe the corresponding
application recovery and consistency responsibilities.

## Start with a working sample

1. Install the matching [SDK/runtime packages](docs/guide/installation.rst).
   The SDK includes the runtime for development machines. Restart Visual Studio
   and terminals after installation to load the SDK environment variables.
2. For native samples, follow the [sample build instructions](docs/guide/samples.rst),
   including the WIL include configuration, and open `samples/LwMQ.Samples.sln`.
3. Build `SwitchMessages`. From its output directory, run the server and client
   in separate terminals:

```text
SwitchMessages.exe server tcp://127.0.0.1:5555
```

```text
SwitchMessages.exe client tcp://127.0.0.1:5555
```

This finite exchange checks multipart requests and replies. Follow the
[complete sample](samples/Native/Messaging/Advanced/SwitchMessages/SwitchMessages.cpp)
for checked API calls and cleanup. The [sample index](samples/README.md) covers
queue policies, external frames, barriers, raw access, forwarding, discovery,
cache callbacks, storage, compression, and supporting APIs.

| Language or peer | Entry point |
| --- | --- |
| C / C++ | [C-style API contracts](docs/api/index.rst) and [native samples](samples/README.md) |
| Rust | [`lwmq` ownership wrappers and `lwmq-sys` bindings](projections/Rust/README.md) |
| Python | [`ctypes` bindings, wrappers, examples, and tests](projections/Python/README.md) |
| C# | [.NET bindings, wrappers, examples, and tests](projections/CSharp/README.md) |
| Linux / POSIX | [Minimal C wire-interoperability peer](samples/Native/Messaging/Interop/Posix/README.md) |

The projections use the Windows native runtime. Check each projection's API
coverage and requirements against the installed SDK version. The SDK also
contains per-DLL **WinMD metadata** for native binding generation; see
[SDK contents](docs/guide/sdk.rst).

### Minimal Linux interoperability

The MIT-licensed POSIX sample decodes multipart messages and sends replies over
TCP or UDP. Its Linux VSOCK mode uses Hyper-V socket framing with the `hv_sock`
driver. Examples cover WSL 2, Linux machines, and VM host/guest deployments.
A Windows switch can bridge the peer's wire traffic to another transport.

This is a **minimal interoperability sample** with one blocking peer
and a finite exchange. The runtime, queue APIs, Locator, and Switch run on
Windows. See the [Linux interoperability guide](docs/guide/linux-interop.rst)
for the implemented subset, commands, diagrams, and limits. The sample is grouped
under **Messaging / Advanced / POSIX Interop** in the Visual Studio solution;
build the Linux peer with its Makefile.

## Requirements, deployment, and tests

The native runtime packages target Windows x64 with AVX2 and AES-NI. Supported
Windows versions and transport-specific prerequisites are listed in
[runtime requirements](docs/guide/requirements.rst). RDMA, RIO, XDP, QUIC, PGM,
and LLDP have additional provider, hardware, driver, or Windows feature needs.
The LLDP driver is a separate installation.

Some operations require elevation: installation, protected device access,
Hyper-V service registration, firewall policy changes, and service creation.
The [permissions guide](docs/guide/permissions.rst) explains each protected
operation and its access requirements. Read the selected transport's guidance
before changing machine configuration.

The SDK includes x64 **TAEF unit and end-to-end scenario suites**. Scenarios
exercise public APIs, transports, queue and buffer pressure, switch topologies,
locator behavior, reconnect, and shutdown. Prerequisite-dependent tests explain
their skips; the full suite requires elevation and the documented dependencies.
See [how to obtain and run `TE.exe`](docs/guide/sdk.rst#running-tests).

## Documentation for people and coding assistants

- [Task-to-guide-and-sample map](docs/guide/coding-assistants.rst): find the contract
  and a complete example for an application task.
- [User guide](docs/guide/index.rst): setup, tutorials, architectures, and operations.
- [API reference](docs/api/index.rst): parameters, results, ownership, threading,
  and resource limits. Installed SDK headers define declarations and ABI.
- [Wire contracts](docs/transports/transport-protocols.rst),
  [message encoding](docs/transports/wire-format.rst), and
  [locator/routing wire format](docs/api/locator-wire.rst): contracts for
  independently implemented interoperable peers.
- [llms.txt](llms.txt): compact guide and reference link map.
- [Repository guidance](AGENTS.md): navigation and contribution conventions.

## Repository contents and licensing

| Path | Contents | License |
| --- | --- | --- |
| [`docs/`](docs) | RST user guide, tutorials, API reference, and wire contracts | See the repository and documentation terms |
| [`samples/`](samples/README.md) | Native examples and the POSIX interoperability sample | [MIT for first-party sample source](samples/LICENSE) |
| [`projections/`](projections/README.md) | Rust, Python, and C# bindings, wrappers, examples, and tests | [MIT for projection source](projections/LICENSE) |

The **LwMQ native runtime and SDK are proprietary, copyrighted software** and
are installed separately. Samples and projection licenses apply to their source;
runtime, SDK, and third-party components retain their supplied license terms.
See the [licensing guide](docs/guide/licensing.rst).
