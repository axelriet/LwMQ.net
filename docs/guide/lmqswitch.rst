##################
LmqSwitch Command
##################

``LmqSwitch.exe`` connects LwMQ transport endpoints. Its mirroring mode forwards opaque
buffers. It runs in a console or as an own-process Windows service. It
forwards buffers between its ports directly. Both LwMQ messages and raw
payloads
can pass through it, provided all endpoints agree on the buffer contents.
See :doc:`switch` for routing, ordering, backpressure, and delivery rules.

For multiple switches, the operator must ensure connectivity, intended
reachability, and the absence of forwarding cycles. Use a connected tree
for a duplex bus. Local configuration validation checks this switch;
operators validate the complete graph and deployed connections. See :doc:`switch-graphs` before adding inter-switch connections.

Command-Line Options
====================

Use single-dash options. Quote a URI or service name that contains spaces.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Meaning
   * - ``-in URI``
     - Receive-only port. Listens by default.
   * - ``-out URI``
     - Send-only port. Connects by default.
   * - ``-inout URI``
     - Bidirectional port. Listens by default.
   * - ``-tap URI``
     - Send-only copy port. The switch dials a collector at this URI and
       attempts one copy of each buffer allowed by screening. See `Tap Ports and Plug-Ins`_.
   * - ``-listen`` or ``-connect``
     - Override the role of the next port only.
   * - ``-admit VALUE``
     - Make the next listening port a listener that admits the peers whose address matches VALUE. Repeat for up to 16 values.
   * - ``-admit-any``
     - Make the next listening port a listener that admits every peer.
   * - ``-max-peers COUNT``
     - Peers that listener ports admit together, 1 to 65,536 minus the number of ports. Default 8.
   * - ``-peer-policy drop`` or ``block``
     - For an admitted peer without a free buffer: it misses the buffer (``drop``, the default), or the switch waits for one (``block``).
   * - ``-certificate CERT``
     - Server certificate of the next listening TLS port. See `TLS Ports`_.
   * - ``-tls-name NAME``
     - Server name that the next connecting TLS port validates.
   * - ``-balance SERVICE``
     - Give each received buffer to one instance of a locator service. See `Balancing`_.
   * - ``-locator ENDPOINT``, ``-namespace GUID``
     - Locator and namespace of a balancing switch.
   * - ``-max-workers COUNT``
     - Instances that a balancing switch dials, 1 to 64. Default 16.
   * - ``-balance-policy drop`` or ``block``
     - When no instance has a free buffer: drop the buffer, or wait for one (``block``, the default).
   * - ``-worker-tls-name NAME``
     - Server name that a balancing switch validates on TLS instances.
   * - ``-plugin PATH``
     - Path of a signed plug-in DLL. See `Tap Ports and Plug-Ins`_.
   * - ``-buffer-size BYTES``
     - Buffer capacity on every port. Alias: ``-size``.
   * - ``-buffer-count COUNT``
     - Buffer count for each enabled direction of every port. Alias: ``-count``.
   * - ``-service "Service Name"``
     - Save service configuration when ports are supplied; otherwise run it through SCM.
   * - ``-help``
     - Show usage and defaults.

At least two ports are required, including at least one receive-capable
port and one send-capable port. A balancing switch needs one ``-in`` port
at least; see `Balancing`_. A received buffer goes to every writable
port except its ingress. Exactly one receive-capable port selects
``RAW_ONE_TO_MANY`` (1:n); multiple receive-capable ports select
``RAW_MANY_TO_MANY`` (n:m). A duplex port counts in both directions. A
one-to-many topology can have one egress: a 1:1 buffer forwarder runs the
receive, copy, and send loop for you.

The default count is 8 buffers for each enabled direction. Without a size,
the tool uses the smallest queried transport maximum, up to 65,536 bytes.
An explicit size and count must be positive and meet the limits of every
transport. All ports use the same size. These limits apply:

- At most 64 ports.
- At most 2,048 UTF-16 code units in a URI.
- At most 1 GiB of configured buffer data in total. That budget is size
  times count times the number of enabled directions. Transport metadata
  and other allocations are in addition to it.

The tool validates descriptors and closed transport configuration before
running or saving. Validation checks the configuration. Binding of network
addresses and peer reachability are checked when the ports open. Runtime
permissions and transport prerequisites
still apply. ``inproc://`` is not supported by this tool.
TLS, TLS+RIO, QUIC, and WSS ports take their certificate settings from
``-certificate`` and ``-tls-name``. See `TLS Ports`_.

Console Examples
================

Forward one TCP ingress to two named-pipe endpoints:

.. code:: text

   LmqSwitch -in tcp://127.0.0.1:5555 -out npipe://SinkA -out npipe://SinkB -buffer-size 4096 -buffer-count 8

The TCP port listens; both named-pipe ports connect. The peers must use
matching capacities. Press Ctrl-C or Ctrl-Break to stop.

For the full list of schemes, see :doc:`../transports/index`.
``LmqSwitch -help`` also lists the schemes. The tool does not support
``inproc://``, which has no transport buffers. It does not support
``ipc+direct://``, because IPC Direct needs its own channel type. PGM, MUDP,
and MUDP+RIO ports must be one-way. TLS, TLS+RIO, QUIC, and WSS listening
ports need ``-certificate``.

Use :doc:`WebSocket ports <../transports/ws>` for integration with
WebSocket peers. Each binary WebSocket message carries one raw transport
buffer. The switch preserves its contents. Applications using LwMQ
message channels use the compatible message format.

For bidirectional TCP to Hyper-V forwarding:

.. code:: text

   LmqSwitch -inout tcp://127.0.0.1:5555 -connect -inout hvsocket://{vm-guid}:{service-guid} -buffer-size 4096

The TCP port listens, and the Hyper-V port connects. Register the service
GUID and start the guest endpoint as described in
:doc:`../transports/hvsocket`. The switch forwards the buffers from each side
to the other side. It forwards the messages as opaque buffers.

.. _switch-ipc-vm-control:

IPC Commands for Isolated VMs
=============================

A host controller can use ``ipc://`` to send commands to isolated workloads
in several Hyper-V VMs. LmqSwitch listens on the host IPC endpoint and
forwards each command buffer to each guest through ``hvsocket://``.
This is a command and control (C2) channel for starting work, changing
configuration, and cancelling work over the Hyper-V socket.

.. mermaid::

   flowchart TB
       subgraph Host["Windows Hyper-V host"]
           Controller["Controller / command sender"]
           Commands["LmqSwitch: RAW_ONE_TO_MANY"]
           Controller -->|"IPC shared memory"| Commands
       end
       subgraph GuestA["VM A: no virtual NIC"]
           WorkerA["Worker A / command receiver"]
       end
       subgraph GuestB["VM B: no virtual NIC"]
           WorkerB["Worker B / command receiver"]
       end
       Commands -->|"Hyper-V socket / VMBus"| WorkerA
       Commands -->|"Hyper-V socket / VMBus"| WorkerB

**The channel runs over VMBus.** Hyper-V sockets connect the host and the VMs
directly. The VMs can have any network configuration, including none.
Microsoft
explains this network-independent mechanism in its
`Hyper-V socket guide <https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/make-integration-service>`_.
The IPC endpoint is on the host. Each guest needs Hyper-V socket support
and a compatible LwMQ endpoint. See :ref:`hvsocket-without-networking` for prerequisites.

The directions in this example are deliberate:

.. list-table::
   :header-rows: 1
   :widths: 25 25 50

   * - Switch port
     - Connection role
     - Data flow
   * - ``-in ipc://...``
     - Listen on the host
     - Controller to switch
   * - ``-out hvsocket://VM_A:Service``
     - Connect to VM A
     - Switch to worker A
   * - ``-out hvsocket://VM_B:Service``
     - Connect to VM B
     - Switch to worker B

Register the command service GUID on the host as described in
:doc:`../transports/hvsocket`. Use the same service GUID in the guest
listeners. On the host, use concrete VM GUIDs; the Hyper-V ``Get-VM``
command below obtains them without relying on the transport's HCS name
resolution. The account that creates the host IPC section also needs the
privilege described in :doc:`../transports/ipc`.

On the host, set the VM names to those of your workloads and run:

.. code:: powershell

   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   $VmA = (Get-VM -Name 'WorkerA').Id.Guid
   $VmB = (Get-VM -Name 'WorkerB').Id.Guid
   $CommandService = '4276db9c-d3f0-4f22-92ba-d01f5542f216'
   $CommandIpc = 'ipc://Example/Workloads/Commands'
   $CommandsA = 'hvsocket://{0}:{1}' -f $VmA, $CommandService
   $CommandsB = 'hvsocket://{0}:{1}' -f $VmB, $CommandService

   & $Switch -in $CommandIpc `
       -out $CommandsA -out $CommandsB `
       -buffer-size 256 -buffer-count 4

The service GUID above is an example. Use your own registered service GUID
for a deployed application. Each Hyper-V socket port connects to one guest
endpoint; add a port for each additional VM.

The existing ``TransportSwitch`` sample supplies finite test peers. Build
it as described in :doc:`samples`. In a terminal in each guest, from its
built sample directory, run:

.. code:: powershell

   $CommandService = '4276db9c-d3f0-4f22-92ba-d01f5542f216'
   .\TransportSwitch.exe -receive ('hvsocket://*:{0}' -f $CommandService)

In another host terminal, from the built sample directory, send test
buffers to the switch:

.. code:: powershell

   .\TransportSwitch.exe -send 'ipc://Example/Workloads/Commands'

Both guests report the number of buffers received and verified. Leave the
sender and switch open until both receivers finish; follow the sender's
prompt before closing it. These peers use 256-byte buffers and a count of
4, which is why the switch example uses those values. The test payloads
are sequence numbers; an application supplies its own command format.
This example uses IPC and Hyper-V sockets.

This topology broadcasts commands in one direction. A slow or absent
guest can apply backpressure to the other guests. If commands must reach
only one workload, use a per-VM channel or define addressing in the
application payload. The switch sends each buffer to every egress port.

Separate Commands from Reports
------------------------------

For command broadcast with reports returned only to the controller, use
two directed switches and two service GUIDs. The first switch is the
command fan-out above. The second receives reports from the VMs and
forwards them to a separate host IPC endpoint.

.. mermaid::

   flowchart TB
       Controller["Host controller"]
       CommandRelay["Command switch: fan-out"]
       ReportRelay["Report switch: fan-in"]
       A["VM A worker"]
       B["VM B worker"]
       Controller -->|"IPC: Commands"| CommandRelay
       CommandRelay -->|"hvsocket: command service"| A
       CommandRelay -->|"hvsocket: command service"| B
       A -->|"hvsocket: report service"| ReportRelay
       B -->|"hvsocket: report service"| ReportRelay
       ReportRelay -->|"IPC: Reports"| Controller

In a second host terminal, set ``$Switch``, ``$VmA``, and ``$VmB`` as in the
previous example, then start the report switch:

.. code:: powershell

   $ReportService = '8bb70562-58a2-4a67-a4b0-564392b61657'
   $ReportsA = 'hvsocket://{0}:{1}' -f $VmA, $ReportService
   $ReportsB = 'hvsocket://{0}:{1}' -f $VmB, $ReportService

   & $Switch -connect -in $ReportsA `
       -connect -in $ReportsB `
       -out 'ipc://Example/Workloads/Reports' `
       -buffer-size 256 -buffer-count 4

Register the separate report service GUID on the host too. Each guest
application listens on that service and sends reports. The host controller
listens on ``ipc://Example/Workloads/Reports`` to receive them. Connection
role and data direction are independent: the report switch connects to
each guest listener, but it receives data on those connections.

Guest applications need distinct command and report endpoints in this
design. All peers must use the same capacity on each relayed path. The
finite ``TransportSwitch -receive`` helper above only demonstrates command
receipt; a workload application implements the report side. Include a
worker identifier and a request identifier in the application data so the
controller can identify interleaved reports.

The report switch has the controller as its only destination, so a guest
report reaches the controller only. In contrast, making every port ``-inout``
on
one shared switch also sends each guest's reports to the other writable
VM ports. That shared-bus behavior is useful for VM-to-VM communication and
host auditing, as shown below. Excluding ingress prevents an immediate echo.
Recipient selection is an application function. The directed design uses two
separate Hyper-V socket connections per guest, one for each service.

.. _lmqswitch-vm-bus:

A Shared VM Bus
===============

Give every VM port both send and receive capability to create a bus.
LmqSwitch receives a buffer from one VM and copies it to every other
send-capable port. For ``n`` duplex VM ports, a VM-origin buffer has
``n - 1`` other VM destinations. The switch sends it to every other port.

A host application can join this bus to inject commands, receive audit
traffic, or do both. The host port's direction is defined from the switch's
point of view, so it is the opposite of the application endpoint's direction:

.. list-table::
   :header-rows: 1
   :widths: 20 25 20 35

   * - Host application
     - Application transport
     - Switch port
     - Effect
   * - Not attached
     - None
     - No IPC port
     - Only the VMs exchange buffers.
   * - Send only
     - ``SEND``
     - ``-in IPC_URI``
     - Each VM is a destination for host buffers. There is no receive path to the host.
   * - Receive only
     - ``RECEIVE``
     - ``-out IPC_URI``
     - The host is a destination for VM-origin buffers. It does not inject traffic.
   * - Send and receive
     - ``SENDRECEIVE``
     - ``-inout IPC_URI``
     - The host can broadcast to the VMs and is a destination for VM-origin buffers. Its own input is excluded.

``SEND``, ``RECEIVE``, and ``SENDRECEIVE`` in this table are the suffixes of
``LMQ_TRANSPORTCREATIONFLAGS_*``. Connection roles remain independent of
these directions. The diagram shows the receive-only audit variant:

.. mermaid::

   flowchart TB
       subgraph Host["Windows Hyper-V host"]
           Bus["LmqSwitch: RAW_MANY_TO_MANY"]
           Audit["Host audit / logging application"]
           Bus -->|"IPC: audit copies"| Audit
       end
       A["VM A: duplex"] <-->|"hvsocket / VMBus"| Bus
       B["VM B: duplex"] <-->|"hvsocket / VMBus"| Bus
       C["VM C: duplex"] <-->|"hvsocket / VMBus"| Bus

A buffer from VM A is forwarded toward VMs B and C and the audit application.
A buffer from VM B is forwarded toward VMs A and C and the audit application. The
VM-to-VM paths pass through the host switch; they require no guest network
adapters or IP network. With the host attached for receiving, each VM-origin
buffer has ``n - 1`` VM copies plus one host copy. With a duplex host port,
a host-origin buffer is forwarded toward all ``n`` VMs and is excluded from
the host port.

For three guest listeners, prepare a separate bus service GUID and endpoints:

.. code:: powershell

   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   $VmA = (Get-VM -Name 'WorkerA').Id.Guid
   $VmB = (Get-VM -Name 'WorkerB').Id.Guid
   $VmC = (Get-VM -Name 'WorkerC').Id.Guid
   $BusService = 'd4d7f605-e6de-4f05-bd20-7e4f96dadb0a'
   $BusA = 'hvsocket://{0}:{1}' -f $VmA, $BusService
   $BusB = 'hvsocket://{0}:{1}' -f $VmB, $BusService
   $BusC = 'hvsocket://{0}:{1}' -f $VmC, $BusService

Register that service GUID on the host. Each guest application listens on
``hvsocket://*:<BusService>`` with both send and receive buffers. The
receive-only finite peers used for the C2 demonstration cannot send bus
traffic; use duplex workload endpoints here. All examples below use
256-byte buffers with a count of 4 on every endpoint.

Each following block is an alternative switch configuration for those
listeners. Run only one at a time: a guest listener accepts one connection.

**VM bus without a host application:**

.. code:: powershell

   & $Switch -connect -inout $BusA `
       -connect -inout $BusB -connect -inout $BusC `
       -buffer-size 256 -buffer-count 4

**VM bus with host broadcast injection only:**

.. code:: powershell

   & $Switch -in 'ipc://Example/Workloads/BusCommands' `
       -connect -inout $BusA -connect -inout $BusB -connect -inout $BusC `
       -buffer-size 256 -buffer-count 4

The host application connects to the IPC listener with a send-only
transport. Its buffers reach all VMs. VM-origin buffers continue to reach
the other VMs, but no host receive path exists.

**VM bus with a host audit or logging receiver only:**

.. code:: powershell

   & $Switch -out 'ipc://Example/Workloads/BusAudit' `
       -connect -inout $BusA -connect -inout $BusB -connect -inout $BusC `
       -buffer-size 256 -buffer-count 4

The host application listens on that IPC endpoint with a receive-only
transport. The switch connects to it and sends copies of all VM-origin
traffic. This host endpoint cannot inject data into the bus.

**VM bus with a duplex host controller and audit receiver:**

.. code:: powershell

   & $Switch -inout 'ipc://Example/Workloads/BusControl' `
       -connect -inout $BusA -connect -inout $BusB -connect -inout $BusC `
       -buffer-size 256 -buffer-count 4

The host application connects with a send/receive transport. It can
broadcast and observe every VM-origin buffer through the same IPC
connection. Alternatively, attach both a receive-only switch ingress for
a sender and a send-only switch egress for a separate logger, using
different IPC names.

These bus configurations select ``RAW_MANY_TO_MANY`` because multiple VM
ports can receive as well as send. A one-to-many channel rejects a second
receive-capable port at open. A slow or
absent observer applies backpressure. Keep its receive loop draining buffers. A permanent port
failure stops LmqSwitch, and a failure can occur after another destination
has accepted a copy.

The switch forwards the bytes unchanged. Put a VM ID, label, timestamp, or
request ID in the payload. Put the information needed for attribution and
correlation in
the application data. A raw logger can record opaque buffers; a message
receiver must use matching message settings to decode them. Each source keeps
its own order. Put a sequence number in the payload for a bus-wide order. See
:ref:`switch-vm-bus` for the exact forwarding rule.

Per-VM Duplex Control
=====================

For independent request/reply channels, run a two-port switch for each VM.
Use a separate IPC name per VM. This avoids guest-to-guest forwarding and
lets each relay apply backpressure independently.

.. mermaid::

   flowchart TB
       Controller["Host controller"]
       RelayA["Switch process A"]
       RelayB["Switch process B"]
       A["VM A worker"]
       B["VM B worker"]
       Controller <-->|"IPC: ControlA"| RelayA
       RelayA <-->|"hvsocket / VMBus"| A
       Controller <-->|"IPC: ControlB"| RelayB
       RelayB <-->|"hvsocket / VMBus"| B

This is an alternative to the earlier command-only guest listeners. Use
a separately registered service GUID and duplex guest endpoints, as below;
do not reuse the receive-only test peers. In each host terminal, set
``$Switch``, ``$VmA``, and ``$VmB`` as above, then define:

.. code:: powershell

   $DuplexService = '80260d1e-43ff-4e9c-bc7e-1bca4ad5b116'
   $DuplexA = 'hvsocket://{0}:{1}' -f $VmA, $DuplexService
   $DuplexB = 'hvsocket://{0}:{1}' -f $VmB, $DuplexService

Run the first command in one terminal and the second in another:

.. code:: powershell

   & $Switch -inout 'ipc://Example/Workloads/ControlA' `
       -connect -inout $DuplexA -buffer-size 256 -buffer-count 4

.. code:: powershell

   & $Switch -inout 'ipc://Example/Workloads/ControlB' `
       -connect -inout $DuplexB -buffer-size 256 -buffer-count 4

Each guest application listens on its Hyper-V service and uses both send
and receive buffers. The controller connects to the corresponding IPC
endpoint. These are general ``RAW_MANY_TO_MANY`` channels with two bidirectional
ports. The guests continue to use Hyper-V sockets.

Permissions
===========

Console mode needs the rights for its selected transports. TCP and local
named-pipe ports run without elevation. IPC ports
connect processes of the same Windows account at medium integrity or higher.
For example, IPC clients of a LocalSystem service also run as LocalSystem.
Use named pipes with appropriate permissions for clients of another account.
LLDP and XDP open protected devices or sockets. Their default access policy requires SYSTEM
or an elevated administrator token; explicit access can permit another
account.

Saving a service configuration writes to HKLM. Use an elevated terminal or
an account granted write access to that configuration key. Creating a
service, changing its configuration, or registering its Event Log source
normally needs elevation. Starting and stopping an existing service require
the corresponding service access rights; a status query normally does not.

SCM starts the switch under its configured service account. That account
needs configuration read access and the rights for every selected port.
Running ``-service`` without ports manually from an elevated terminal does
not turn it into a service. Use ``sc.exe start`` after registration.

See :doc:`permissions` for transport, certificate, and Hyper-V requirements.

Save and Run a Service
======================

Use ``LmqSwitch`` as a standard SCM service name, or choose a distinct name
for each instance. The ``-service`` argument must match it. The optional
``sc.exe create`` ``displayName=`` setting supplies the name shown in Services
and msconfig; ``LwMQ Network Switch Service`` is suitable for a single instance.

Mirroring services use the saved configuration described below. For a
directed service, set the executable's ImagePath arguments to
``-service NAME -directed -locator ENDPOINT -namespace {GUID}`` followed
by its duplex port mappings. Each mapping gives the adjacent node GUID,
local outgoing link GUID, generation, and URI. Use ``-listen`` or
``-connect`` before each mapping. The ``-listen-reliable`` and
``-connect-reliable`` options advertise a reliable link. When the port that
a route selects has no free send buffer, the buffer waits for one, in order,
behind the buffers already waiting for that port. Up to eight buffers wait
per port; a further buffer for that port is discarded and counted.

A directed switch takes ``-tap URI`` and ``-plugin PATH`` after
``-namespace {GUID}``, before, between, or after the port mappings.
Configure at least two port mappings. A tap port counts toward the 64 ports
of the switch, has no link, and is not registered with the locator. The
plug-in receives each buffer that the switch accepts for one of its ports,
with the hop index that the next node receives. A tap port receives a copy
of each of these buffers that the plug-in allows. A buffer that the switch
rejects reaches neither the plug-in nor a tap port. See
`Tap Ports and Plug-Ins`_.

Give the directed service an SCM dependency on its local locator. Run
the switch with an account that the local locator can authenticate and
that can publish links. The switch reads its own identity and publishes
its outgoing links as part of startup. It reports Running after it opens
its ports and registers those links. It stops forwarding if its locator
connection fails. Start it again when the locator is available. See
:ref:`directed-switch-two-hosts` for the topology and sample.

The runtime MSI installs ``LmqSwitch.exe`` and its ``LmqSwitch.md`` guide in
``%SystemRoot%\System32\LwMQ``. It installs the core runtime DLLs in
``%SystemRoot%\System32``. Administrators save the topology and create each
required SCM service. Stop configured services before replacing or removing
the runtime files.

The tool first tries the messaging DLL beside its executable. If that file
is absent, it tries the Windows system directory. A sibling DLL that exists
but cannot load does not trigger this fallback. Dependency lookup excludes
the current directory and PATH. A custom deployment can keep matching
runtime DLLs beside the executable in a protected application directory.

From an elevated PowerShell 7.3 or later terminal, or an account with the
required HKLM write access, save a configuration:

.. code:: powershell

   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   & $Switch -service 'TCP Pipe Relay' -in tcp://127.0.0.1:5555 -out npipe://Sink -buffer-size 4096 -buffer-count 8

With any port options, ``-service`` validates the topology, replaces the
saved configuration with recovery protection, and exits. It does not install
or start a service. Invalid configuration leaves the previous values intact.
Replacing a configuration does not reload a running service; restart it.

Install and start an own-process service separately. For example:

.. code:: powershell

   $PSNativeCommandArgumentPassing = 'Standard'
   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   $Image = '"{0}" -service "TCP Pipe Relay"' -f $Switch
   sc.exe create 'TCP Pipe Relay' type= own start= demand displayName= 'LwMQ Network Switch Service' binPath= $Image
   sc.exe start 'TCP Pipe Relay'
   sc.exe query 'TCP Pipe Relay'
   sc.exe stop 'TCP Pipe Relay'

Select the service account and permissions for your deployment. It must be
able to read its configuration and use the selected transports. Protect the
application directory and registry key from untrusted writes. The default
account selected by ``sc.exe create`` is LocalSystem.

``-service "Service Name"`` without ports loads the saved configuration
through the Windows Service Control Manager (SCM). A missing or empty
configuration is an error. Buffer options without ports are rejected; save
a complete replacement instead. Launching this form from a console is an
error because it cannot connect to SCM. The service accepts stop and system
shutdown controls. A startup or shutdown timeout is reported as an error.

Listener Ports
==============

A listener port admits several peers on one endpoint. Each admitted peer
becomes a port of the switch, with the direction, buffer size and buffer
count of the listener port, and leaves when its connection ends. Put
``-admit`` or ``-admit-any`` before a listening port to make it a
listener. A peer whose address matches no admit value is refused; there is
no default admission. The value names the kind of address that the
transport of the port presents:

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Transport
     - Admit value
   * - ``tcp://``, ``tcp+rio://``, ``tls://``, ``tls+rio://``, ``quic://``, ``rdma://``
     - An IPv4 or IPv6 address or prefix, such as ``10.1.0.0/16`` or ``fe80::/10``. An IPv4 value also matches an IPv4-mapped IPv6 address.
   * - ``hvsocket://``
     - The braced GUID of a virtual machine.
   * - ``npipe://``, ``ipc://``
     - The SID of the client's user account.

Other transports have no listeners. Each listener port applies its own
admit list. ``-admit-any`` admits every peer and the switch logs a
warning when it starts.

A buffer from an admitted peer goes to every other writable port and to
every other admitted peer, never back to its sender. With the ``drop``
policy, an admitted peer that stops reading misses buffers and does not
slow the other ports. Static ports wait for buffers as before. The 1 GiB
budget counts ``-max-peers`` admitted peers on the listener port with the
most buffer data, in addition to the static ports.

.. code:: text

   LmqSwitch -in tcp://127.0.0.1:5555 -listen -admit 10.1.0.0/16 -out tcp://10.1.0.10:6000

This command forwards the buffers of one producer to every consumer of the
10.1.0.0/16 network that connects to port 6000.

TLS Ports
=========

``tls://``, ``tls+rio://``, ``quic://``, and ``wss://`` ports use TLS. Put
these modifiers before the port, like a role modifier:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Effect
   * - ``-certificate CERT``
     - The server certificate of the next listening TLS port.
   * - ``-tls-name NAME``
     - The server name that the next connecting TLS port validates, at most 127 characters. Default: the numeric address of the descriptor.

CERT is ``[LOCATION\][STORE\]THUMBPRINT``:

* LOCATION is ``CurrentUser`` (the default) or ``LocalMachine``.
* STORE is a system certificate store name, ``My`` by default.
* THUMBPRINT is the 40 hexadecimal digits of the SHA-1 thumbprint.

The account that runs the switch needs read access to the private key of
the certificate. A listening TLS port needs ``-certificate``; the open
fails when the store does not hold the certificate. ``-certificate`` on a
connecting port or on a port without TLS is an error, and so is
``-tls-name`` on a listening port.

A connecting TLS port validates the certificate chain, the server name,
and the revocation status that the system policy requires. The switch
stops when validation fails. The tool validates certificates according to the
selected options.

.. code:: text

   LmqSwitch -certificate LocalMachine\My\0123456789ABCDEF0123456789ABCDEF01234567 -in tls://*:5556 -out npipe://Sink
   LmqSwitch -in npipe://Source -tls-name hub.example.com -out tls://10.1.0.10:5556

Balancing
=========

A balancing switch gives each buffer of its ``-in`` ports to one READY
instance of a service that the locator lists, and a copy of the buffer to
each ``-out`` port:

.. code:: text

   LmqSwitch -balance {SERVICE-GUID} [-locator ENDPOINT] [-namespace {NAMESPACE-GUID}]
       -in URI [-in URI ...] [-out URI ...] [-max-workers COUNT]
       [-balance-policy drop|block] [-worker-tls-name NAME] [options]

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Effect
   * - ``-balance SERVICE``
     - The braced GUID of the service whose instances receive the buffers.
   * - ``-locator ENDPOINT``
     - The endpoint of the local locator, at most 53 characters. Default: the installed locator.
   * - ``-namespace GUID``
     - The locator namespace of the instances. Default: the first namespace of the locator.
   * - ``-max-workers COUNT``
     - Instances that the switch dials, 1 to 64. Default 16.
   * - ``-balance-policy drop`` or ``block``
     - When no instance has a free buffer: drop the buffer, or wait for one (``block``, the default).
   * - ``-worker-tls-name NAME``
     - The server name that TLS, TLS+RIO, QUIC and WSS instances are validated against, at most 127 characters. Default: the numeric address of each instance endpoint.

A balancing switch takes ``-in`` ports, static or listener ports, and
``-out`` ports. One ``-in`` port is enough. ``-inout`` ports and ``-out``
listener ports are errors.

The switch dials the endpoint of each READY instance of the service as a
send-only client, with the buffer size and the buffer count of the switch.
Once a second, it reads the directory generation and lists the instances
again when the generation changed: it dials the new instances and
disconnects the instances that the locator no longer lists as READY. A
dial that fails is tried again after one second; the interval doubles up
to 30 seconds. An instance whose connection is lost connects again.

Once a second, the switch also reads the load factor of the node that hosts
each instance (``LmqLocatorQueryNode()``; see :doc:`locator`). Each buffer
goes to the connected instance on the least loaded node that has a free
send buffer. Instances on nodes with the same load take turns. An instance
whose node the directory no longer holds comes last.

Each ``-out`` port receives a copy of every buffer before an instance does.
With the ``block`` policy, the switch waits for a free buffer of each copy
port and of an instance; while it waits, it does not read its ``-in``
ports, and the producers wait for their send buffers. With the ``drop``
policy, a buffer that no instance can take, and a copy that a copy port
cannot take, is dropped and counted.

The switch needs its locator to start, and fails when it cannot connect.
When the locator stops answering later, the switch keeps the instances
that it has and their last loads, and connects again once a second. The
locator connection needs no elevation: an authenticated local account can
query services.

A buffer is delivered whole to one instance, or lost: an instance that
fails after it took a buffer loses that buffer. The 1 GiB budget counts
``-max-workers`` instances with the buffer count of the switch each.

.. code:: text

   LmqSwitch -balance {6B29FC40-CA47-1067-B31D-00DD010662DA} -in tcp://*:7000 -out npipe://Audit

This command gives the buffers that producers send to TCP port 7000 to the
instances of the service, and a copy of each buffer to a named-pipe peer.
The ``BalancedWorkers`` sample (see :doc:`samples`) runs two workers and a
producer with a balancing switch.

Tap Ports and Plug-Ins
======================

A tap port adds a send-only branch to a mirroring, balancing, or directed
switch. For each buffer allowed by the screening hook, the switch attempts
one copy per tap port, regardless of how many ordinary egress ports get the
buffer. Use ``-tap URI`` once per collector. The switch connects to the
collector using any supported transport that can act as a send-only client.
Start the collector as the receive-side listener. A disconnected or slow
collector can miss copies. The switch does not wait for the tap collector. The ``-listen``, ``-admit``,
``-admit-any``, and ``-origins`` options do not apply to tap ports.
The switch sends the tap copies of a buffer before the other copies. The
``Tap Copies Dropped`` performance counter of a mirroring or balancing
switch counts the missed copies. The stop summary of the switch gives the
sent and missed copies in every mode.

On the tap connection, the switch sends complete buffers. When the source
uses LwMQ message channels, those buffers contain messages packed in the
LwMQ :doc:`message wire format <../transports/wire-format>`. A compatible LwMQ receive-only message channel
decodes the buffers and delivers messages and frames to the audit application.
A raw-channel collector can read the bytes directly. Configure collectors
for the actual buffer format, including any application-specific data or
directed routing envelope.

A plug-in runs in the LmqSwitch process under the switch account. A
screening plug-in can implement an antivirus inspection step or another
real-time policy. The screen callback receives a read-only pointer and byte
length for each buffer the switch accepts for forwarding. A plug-in can decode
the bytes if it knows the buffer's wire format. Only ``LMQ_SWITCH_SCREENACTION_ALLOW``
permits fan-out. A drop or any unrecognized result discards the entire
buffer before ordinary egress and external tap delivery. The optional
in-process tap callback runs before the screen callback and can observe
buffers that the screener later drops. A directed switch validates the
route and advances the hop index before these callbacks.

.. mermaid::

   flowchart LR
       I["Ingress buffer"] --> T["In-process tap callback (optional)"]
       T --> S{"In-process screen callback (optional)"}
       S -->|"Allow or no screener"| F["Fan-out"]
       S -->|"Drop"| D["Discard entire buffer"]
       F --> E["Forwarding destination(s)"]
       F -->|"Send-only tap: encoded buffer"| L["Audit listener: decode and log messages"]

Use the :ref:`LwMQ dissector for Wireshark <lwmq-wireshark>` to inspect a
packet capture of a supported switch link, such as a TCP tap connection.
The audit collector remains the receive-side endpoint for that tap.

Plug-in Loading
---------------

Specify one ``-plugin PATH``. Use an absolute path for a service. Relative
paths resolve from the current directory. A plug-in can reside on a local
drive or a share. The switch expands the path to its long form, which
requires access to list the containing folders. The file name must end
in ``.lmq``. The DLL needs a trusted Authenticode signature and a version
resource with the exact ``Comments`` value
``LwMQ Switch Plug-In Interface v1.0.0.0``.

The switch verifies the signature and reads the interface marker from the
verified file before running plug-in code. It holds the file open for
read-only sharing through the load. Dependency search is limited to the
plug-in folder and System32. Restrict write access to the plug-in and
dependency folders to trusted administrators or deployment accounts.

Windows checks revocation for the signing chain using available network
or cached data. With the default Windows Authenticode policy, an otherwise
trusted signature can be accepted when revocation data is unavailable.
The check runs at startup and can wait for network responses. The distributed switch reports a generic startup failure for an invalid
extension or interface marker.

The switch writes an information event that names the plug-in when the
plug-in is loaded and initialized. When the plug-in does not load, the
switch does not start, and writes an error event that names the plug-in.
A service writes these events to the Application event log with source
**LmqSwitch**.

Plug-In Callbacks
-----------------

The SDK header ``api-lwmq-switch-plugin.h`` declares these entry points.

.. list-table::
   :header-rows: 1
   :widths: 40 60

   * - Entry point
     - Description
   * - ``LmqSwitchPluginInitialize``
     - Required. Called once before the channel opens. The DLL writes its
       opaque context pointer. Return failure to abort startup.
   * - ``LmqSwitchPluginUninitialize``
     - Required. Called once after the channel closes.
   * - ``LmqSwitchPluginPeerEvent``
     - Optional. Called by a mirroring or balancing switch when a peer
       that a port admitted with ``-admit`` or ``-admit-any`` arrives or
       leaves. The event is ``LMQ_PEEREVENT_ARRIVE`` or
       ``LMQ_PEEREVENT_LEAVE``. A peer that is connected when the switch
       stops gets no ``LEAVE`` event. The buffer entry points can name a
       peer after its ``LEAVE`` event: the switch still delivers the
       buffers that it received from the peer before the peer left.
   * - ``LmqSwitchPluginTapBuffer``
     - Observes each accepted buffer before screening, including buffers
       that the screener later drops. The read-only pointer and byte
       length are valid for the duration of the call.
   * - ``LmqSwitchPluginScreenBuffer``
     - Receives a read-only pointer and byte length. A plug-in can decode
       the bytes using the applicable wire format. Called after ``TapBuffer``. Return
       ``LMQ_SWITCH_SCREENACTION_ALLOW`` to forward the buffer or
       ``LMQ_SWITCH_SCREENACTION_DROP`` to discard it. Any value
       other than ``ALLOW`` discards the buffer (fail-closed). A
       dropped buffer reaches no egress port and no tap port.

The switch emits one ``ScreenDecision`` ETW event for each screening
decision through provider ``ARSD.LwMQ.Switch``
(``{58e4dea8-bb15-5619-8096-23f58ff9cfb6}``). ``IngressPort`` is the
zero-based index of the incoming port in configuration order. Preceding
tap ports count toward this index. ``Verdict`` is 0 for allow and 1 for
drop. The plug-in supplies integer ``RuleId`` and ``PolicyVersion``
values, or zero if unavailable. The event includes
no buffer payload. A dropped buffer produces a decision event when the
provider is enabled. Capture it in an ETW session to retain decisions.
ETW can lose events under load.

A plug-in that exports only ``LmqSwitchPluginTapBuffer`` produces no
``ScreenDecision`` events.

``LmqSwitchPluginInitialize``, ``LmqSwitchPluginUninitialize``, and at
least one of ``LmqSwitchPluginTapBuffer`` and
``LmqSwitchPluginScreenBuffer`` must be present. Buffer callbacks are
called on the forwarding thread and must not block or propagate C++
exceptions. For asynchronous logging, copy the bytes during the callback
and process the copy on a separate thread.

The switch calls each plug-in entry point, and loads and unloads the
plug-in DLL, inside a structured exception handler. When an exception
escapes the plug-in, the switch writes an error event that names the
plug-in, the entry point, and the exception code, and then stops the
process with a fail-fast exit. The switch does not call the plug-in
again.

Capture Screening Decisions
---------------------------

Run these commands in PowerShell with permission to control ETW sessions.
Performance Log Users membership or delegated access can provide that right.
If session creation is denied, use **Run as administrator**; Windows protects
control of trace sessions. Start the trace before sending traffic through a
switch with a screening plug-in:

.. code-block:: powershell

   $Session = "LmqSwitchScreen-$([guid]::NewGuid().ToString('N'))"
   $Trace = Join-Path $env:TEMP "$Session.etl"
   $Decoded = Join-Path $env:TEMP "$Session.xml"
   $Logman = Join-Path $env:SystemRoot 'System32\logman.exe'
   & $Logman create trace $Session -p '{58e4dea8-bb15-5619-8096-23f58ff9cfb6}' 0xFFFFFFFF 5 -o $Trace -ets

   # Send screened traffic, then stop and decode the trace.
   & $Logman stop $Session -ets
   & "$env:SystemRoot\System32\tracerpt.exe" $Trace -o $Decoded -of XML

The decoded XML names each ``ScreenDecision`` field. Count ``Verdict`` 0 for
screening allows and 1 for screening drops. For example:

.. code-block:: powershell

   [xml]$Events = Get-Content -LiteralPath $Decoded -Raw
   $Events.Events.Event |
       Where-Object { $_.RenderingInfo.Task -eq 'ScreenDecision' } |
       ForEach-Object { ($_.EventData.Data | Where-Object Name -eq 'Verdict').InnerText.Trim() } |
       Group-Object

ETW capture is best effort. Lost trace events make these counts incomplete.

Tap and Screen Example
----------------------

Start a receive-only LwMQ listener on ``npipe://Audit`` and the destination
listener on ``npipe://Consumer``. Run the peers under the switch account for
this named-pipe example. Then start the switch and connect a message
producer to TCP port 5555. Use 4,096-byte buffers at every endpoint.

.. code-block:: powershell

   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   & $Switch -in 'tcp://127.0.0.1:5555' -out 'npipe://Consumer' `
       -tap 'npipe://Audit' -plugin 'C:\Program Files\Vendor\Screen.lmq' `
       -buffer-size 4096 -buffer-count 8

See :ref:`sample-switch-tap` for a message producer, listening collector,
plug-in build instructions, and a screening check.

.. _lmqswitch-screened-vm:

Screen and Audit a VM Without Guest Networking
==============================================

Run the agent in a Hyper-V VM with no virtual network adapter. Configure
its LwMQ application to listen on a dedicated Hyper-V socket service.
Register the service GUID on the host as described in
:doc:`../transports/hvsocket`, and run the host switch with a duplex
connection to the guest's specific VM GUID. HvSocket uses VMBus,
independently of guest networking. Put the screening DLL and audit
listener on the host partition and restrict access to the registered
endpoint and host configuration. Keep alternate guest communication paths
disabled wherever policy requires this switch to mediate the traffic.

.. mermaid::

   flowchart LR
       subgraph VM["Hyper-V VM with no network adapter"]
           A["Agent"]
       end
       subgraph HOST["Hyper-V host partition"]
           S["LmqSwitch with in-process screener"]
           L["Host audit listener"]
           S -->|"Send-only tap"| L
       end
       subgraph REMOTE["Another node"]
           R["LmqSwitch with its own screener (optional)"]
           Q["Remote audit listener (optional)"]
           E["Application or next hop"]
           R -->|"Send-only tap"| Q
           R <--> E
       end
       A <-->|"HvSocket over VMBus"| S
       S <-->|"LwMQ RDMA or another supported transport"| R

On the host, set the guest VM GUID and the registered service GUID:

.. code-block:: powershell

   $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitch.exe'
   $GuestVm = '<GUEST-VM-GUID>'
   $ServiceId = '<SERVICE-GUID>'
   $GuestEndpoint = 'hvsocket://{0}:{1}' -f $GuestVm, $ServiceId
   & $Switch -connect -inout $GuestEndpoint -connect -inout 'rdma://192.0.2.20:5555' `
       -tap 'npipe://Audit' -plugin 'C:\Program Files\Vendor\Screen.lmq' `
       -buffer-size 4096 -buffer-count 8

Replace the example RDMA address with the remote listener's address. Use
RDMA-capable hardware and providers on the host and remote node, or
configure both ends for another supported transport. Start both the remote
listener and the audit collector. Use the same compatible buffer format and
capacity on the data path.

The host switch applies its screen to accepted traffic in both directions.
The host can inspect or drop a buffer before it reaches the opposite
partition or the remote link. Each downstream switch can apply its own
screening and tap policy. The deployment depends on keeping the switch on
every permitted data path. The tap is best effort.
``ScreenDecision`` ETW events record screening verdicts, including drops,
without buffer payloads.

Registry Format
===============

Configuration is stored in the 64-bit registry view at:

.. code:: text

   HKEY_LOCAL_MACHINE\Software\ARSD\LwMQ\LmqSwitch\<Service Name>

The service name is one nonempty key component, up to 255 UTF-16 code units.
It cannot contain a slash, backslash, or control character.

Each URI is a ``REG_SZ`` value named ``in0``, ``in1``, ``out0``, ``out1``,
``inout0``, ``tap0``, ``tap1``, and so on. Indices within each group are
contiguous from zero.
Each entry has a ``<entry>.Role`` ``REG_DWORD``: 1 means connect (client),
and 2 means listen (server). The tool also writes these metadata values:

.. list-table::
   :header-rows: 1
   :widths: 25 25 50

   * - Value
     - Registry type
     - Contents
   * - ``Version``
     - ``REG_DWORD``
     - Schema version, currently 1.
   * - ``BufferSize``
     - ``REG_QWORD``
     - Common buffer capacity in bytes.
   * - ``BufferCount``
     - ``REG_DWORD``
     - Buffer count per enabled direction.
   * - ``PortOrder``
     - ``REG_MULTI_SZ``
     - Port value names in command-line order.
   * - ``<entry>.Admit``
     - ``REG_MULTI_SZ``
     - The admit values of a listener port; ``*`` for ``-admit-any``.
   * - ``MaxPeers``
     - ``REG_DWORD``
     - With a listener port only: ``-max-peers``.
   * - ``PeerPolicy``
     - ``REG_DWORD``
     - With a listener port only: 0 for drop, 1 for block.
   * - ``<entry>.Certificate``
     - ``REG_SZ``
     - Optional. ``-certificate`` of a listening TLS port.
   * - ``<entry>.TlsName``
     - ``REG_SZ``
     - Optional. ``-tls-name`` of a connecting TLS port.
   * - ``BalanceService``
     - ``REG_SZ``
     - Optional. ``-balance``: the braced service GUID.
   * - ``BalanceNamespace``
     - ``REG_SZ``
     - Optional, with ``BalanceService``. ``-namespace``.
   * - ``BalanceLocator``
     - ``REG_SZ``
     - Optional, with ``BalanceService``. ``-locator``.
   * - ``BalanceTlsName``
     - ``REG_SZ``
     - Optional, with ``BalanceService``. ``-worker-tls-name``.
   * - ``BalanceMaxWorkers``
     - ``REG_DWORD``
     - With ``BalanceService``: ``-max-workers``.
   * - ``BalancePolicy``
     - ``REG_DWORD``
     - With ``BalanceService``: 0 for drop, 1 for block.
   * - ``tap0``, ``tap1``, ...
     - ``REG_SZ``
     - Tap port URIs in command-line order. A tap port dials its collector.
   * - ``Plugin``
     - ``REG_SZ``
     - Optional. ``-plugin``: the path of the plug-in DLL.

Use ``LmqSwitch -service`` with a complete set of ports to maintain saved
configuration. Do not edit the key by hand or modify recovery metadata.
The tool validates saved values when loading them. Malformed configuration
is an error; there is no per-user configuration fallback.

Saving works with or without Windows registry transaction support. If a save
is
interrupted, the tool can load the previous valid configuration and log a
warning. An interrupted first save, with no prior valid configuration,
cannot start a service. Invalid recovery data is an error. Review warnings
and save the intended configuration again before restarting the service.

Errors and Delivery
===================

Console errors include a status code and a diagnostic. Service errors go
to the Windows Application event log with source ``LmqSwitch``. The runtime
MSI registers that source and its embedded message resource. For a custom
deployment, an administrator can register ``EventMessageFile`` with the
executable's absolute path. The diagnostic insertion text is also present
in the event when the source has not been registered.

A permanent transport failure stops the tool with a nonzero exit code, also
when only one port fails. After a normal peer disconnection, the port can
wait for reconnection according to the rules of the transport. A slow
destination can apply backpressure to other destinations. Stop cancels
pending work. Expect undelivered traffic during shutdown.

Performance counters
--------------------

The runtime and SDK installers register the ``LwMQ Switch`` counter set.
Each host publishes an instance identified by its configured name and process ID.
Cumulative totals start at zero in each process. Windows calculates rates from
successive samples. Values can have small collection-time skews.

The PerfLib provider GUID is ``{2e30acf5-7834-489c-a18c-ed820e7a8791}``;
it is separate from the ``ScreenDecision`` ETW provider.

Switch totals count valid ingress buffers and accepted egress submissions.
Each destination copy adds to the egress totals. Byte counters measure raw buffer
contents. Transport acceptance and peer delivery follow the selected protocol.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Counter
     - Meaning
   * - ``Buffers Sent``
     - Egress buffer submissions accepted by transports. Each destination copy is counted.
   * - ``Buffers Sent/sec``
     - Accepted egress buffer submissions per second.
   * - ``Bytes Sent``
     - Buffer payload bytes accepted by egress transports, including destination copies.
   * - ``Bytes Sent/sec``
     - Accepted egress buffer payload bytes per second.
   * - ``Buffers Received``
     - Ingress buffers with valid contents after disposal.
   * - ``Buffers Received/sec``
     - Valid ingress buffers per second.
   * - ``Bytes Received``
     - Valid ingress buffer payload bytes.
   * - ``Bytes Received/sec``
     - Valid ingress buffer payload bytes per second.
   * - ``Ingress Transports``
     - Configured receive-capable transports.
   * - ``Egress Transports``
     - Configured send-capable transports.
   * - ``Failed Sending Transports``
     - Permanently failed sending directions since channel open.
   * - ``Failed Receiving Transports``
     - Permanently failed receiving directions since channel open.
   * - ``Uptime``
     - Seconds since forwarding started.
   * - ``Process ID``
     - Process identifier of this switch instance.
   * - ``Peers Admitted``
     - Peers that listener ports admitted.
   * - ``Peers Denied``
     - Peers that listener ports refused because their address matched no admit value.
   * - ``Peers Refused``
     - Peers that listener ports refused because the switch had ``-max-peers`` admitted peers.
   * - ``Peers Left``
     - Admitted peers that left.
   * - ``Buffers Dropped``
     - Buffers that an admitted peer missed because it had no free buffer (``drop`` policy).
   * - ``Balanced Instances``
     - Instances of the ``-balance`` service that the switch had connected at its last refresh.
   * - ``Buffers Balanced``
     - Buffers that the balancing switch gave to an instance.
   * - ``Buffers Balanced/sec``
     - Buffers given to an instance per second.
   * - ``Buffers Without Instance``
     - Buffers that the balancing switch dropped because no instance had a free buffer (``drop`` balance policy).
   * - ``Copies Dropped``
     - Copies that the balancing switch dropped because a copy port had no free buffer (``drop`` balance policy).
   * - ``Instances Dialed``
     - Instances that the balancing switch dialed.
   * - ``Instances Removed``
     - Instances that the balancing switch disconnected because the locator no longer listed them as READY.
   * - ``Buffers Rejected``
     - Received buffers that the balancing switch discarded: larger than the buffer size, or from a discarded IPC window.
   * - ``Tap Copies Dropped``
     - Copies that a tap port missed because it had no free buffer or no connection.

There is no performance counter for screening allows or drops. ``Buffers
Sent`` counts accepted egress copies, so one allowed buffer can add more
than one. ``Buffers Dropped`` counts a peer that had no free buffer;
``Buffers Without Instance``, ``Copies Dropped``, ``Buffers Rejected``, and
``Tap Copies Dropped`` describe other failures. None counts screening verdicts. Use captured
``ScreenDecision`` events for that breakdown.

The balancing counters are zero for a switch without ``-balance``. A
balancing switch counts its buffers in ``Buffers Received`` and ``Buffers
Sent`` too: each buffer given to an instance and each copy sent to an
``-out`` port is one buffer sent, and ``Egress Transports`` counts the
``-out`` ports and the connected instances.

Collect samples from PowerShell::

    Get-Counter '\LwMQ Switch(*)\Buffers Sent/sec' -SampleInterval 1 -MaxSamples 10

For manual deployment, put ``LmqSwitchCounters.man`` beside ``LmqSwitch.exe``.
Use elevated 64-bit PowerShell to register its counter descriptions::

    $Manifest = Join-Path $env:SystemRoot 'System32\LwMQ\LmqSwitchCounters.man'
    & "$env:SystemRoot\System32\lodctr.exe" "/m:$Manifest"

This command changes the protected Windows performance-counter catalog under
HKLM. Use **Run as administrator**. Host execution after registration uses its
ordinary account permissions. Counter access follows Windows performance-data
permissions. Before removing a manual deployment, unregister the manifest::

    & "$env:SystemRoot\System32\unlodctr.exe" "/m:$Manifest"

The MSI manages registration and removal for its installed files.
