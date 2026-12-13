##############
LwMQ SDK Tools
##############

See :doc:`lmqgateway` for protocol integration with a signed adapter.

Use the command-line tools to check connectivity, measure messaging
performance, and test the runtime. The SDK installs the messaging
performance tools below. See ``Tools.txt`` and ``RunningTests.txt`` in the
SDK's ``tools`` folder for the files included with your SDK version.
Use the :doc:`LwMQ dissector for Wireshark <../transports/wireshark>` to
inspect packet captures of supported transports.

Messaging Performance Tools
===========================

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Tool
     - Purpose
   * - ``server_thr.exe``
     - Receives a fixed number of messages and reports throughput.
   * - ``client_thr.exe``
     - Sends messages to ``server_thr`` and reports throughput.
   * - ``server_lat.exe``
     - Sends each received message back to ``client_lat``.
   * - ``client_lat.exe``
     - Measures round-trip latency and reports half the round-trip time as
       an estimate of one-way latency, with its distribution.
   * - ``raw_lat.exe``
     - Exchanges raw buffers, validates their bytes and case identity, and
       reports round-trip latency without message encoding.
   * - ``inproc_thr.exe``
     - Measures throughput between two threads in one process.
   * - ``inproc_lat.exe``
     - Measures latency between two threads in one process.

Run a tool without arguments to see its syntax, transport options, and
examples. See :doc:`permissions` before running a protected operation;
ordinary TCP, UDP, and in-process tool runs need no general elevation.
Message sizes are in bytes. Use positive message sizes and counts.
The two tools in a pair must use the same message size and count.

.. code:: text

   server_thr <bind-to> <message-size> <message-count> [options]
   client_thr <connect-to> <message-size> <message-count> [options]
   server_lat <bind-to> <message-size> <roundtrip-count> [options]
   client_lat <connect-to> <message-size> <roundtrip-count> [options]
   raw_lat <server|client> <uri> <buffer-size> <payload-size> <roundtrip-count> [options]
   inproc_thr <message-size> <message-count>
   inproc_lat <message-size> <roundtrip-count>

For example, run these commands in separate prompts on the same machine:

.. code:: text

   server_thr tcp://127.0.0.1:5555 64 1000000
   client_thr tcp://127.0.0.1:5555 64 1000000

To measure the in-process transport, run one command:

.. code:: text

   inproc_thr 64 1000000
   inproc_lat 64 100000

Use **Release** builds for performance measurements. Results depend on the
CPU, payload, queue configuration, contention, transport, and network. The
latency tool estimates one-way latency from round trips.

Raw Buffer Latency
------------------

``raw_lat`` uses explicit, matching buffer capacities at both peers. It uses
64 send and 64 receive buffers, performs 1,000 warmup exchanges, then measures
the requested number of round trips. Payloads must contain at least 16 bytes
for a sequence number and case identity. Every payload byte is checked.

For example, run the server and client separately::

   raw_lat server tcp://127.0.0.1:5555 4096 256 10000
   raw_lat client tcp://127.0.0.1:5555 4096 256 10000

Use the same ``-case-id`` value at both ends when comparing several cases.
It is 16 hexadecimal digits; the default is zero. A mismatched case identity
causes the test to fail.

The client timer includes send-buffer acquisition, fill, send, and reply
arrival. It excludes client reply validation and buffer disposal after the
receive timestamp. Server reply handling is inside the round trip. Results
include the average and p50/p95/p99 RTTs. RTT/2 estimates one-way latency
under the assumption of similar paths in each direction.

Use this tool for a direct path and a path through ``LmqSwitch`` with equal
buffer capacities and comparable settings. The difference includes extra
transport hops, copies, and scheduling as well as switch forwarding. The
switch copies opaque raw buffers without decoding and re-encoding messages.
See :doc:`lmqswitch` and :doc:`switch-graphs` for forwarding and graph rules.

Transport Selection
-------------------

The client/server tools support IPC, ALPC, named pipes, Unix domain sockets,
TCP, TCP+RIO, TLS, TLS+RIO, QUIC, WS, WSS, UDP, UDP+RIO, XDP, Hyper-V sockets,
RDMA, and LLDP. For ``inproc://``, use the in-process tools. The
client/server tools need two-way communication. So they do not support
the one-way ``mudp://``, ``mudp+rio://``, and ``pgm://`` transports. They do
not support ``ipc+direct://``, because IPC Direct needs its own channel type.
The help text lists the schemes and these limits. Use the WebSocket adapters
to connect to WebSocket peers for integration. Select a path for performance
from measurements of your workload.

Use descriptors that identify the two endpoints correctly:

- For TCP, TLS, QUIC, UDP, and RDMA, the server binds to a local address.
  The client uses the address of that server. A server wildcard, such as
  ``tcp://*:5555``, is not a client destination.
- For IPC, ALPC, and local named pipes, both sides use the same name.
- For Unix domain sockets, both sides use the same absolute socket path.
  Its parent directory must exist.
- For Hyper-V sockets, the descriptors depend on the roles. For example,
  a host server can use ``hvsocket://children:5555`` and a VM client can
  use ``hvsocket://parent:5555``.
- For LLDP, each side names its own local adapter GUID and uses the same
  logical port. The adapter GUIDs normally differ.

Check the :doc:`../transports/index` pages for limits and prerequisites.
IPC peers use the same Windows account at medium integrity or higher.
XDP needs the XDP for Windows driver;
LLDP needs the LwMQ LLDP driver and a suitable Ethernet link. Their default
driver access policy requires SYSTEM or an elevated administrator token.
Explicit device/socket access can permit another account. RDMA needs a
NetworkDirect v2 provider and an RDMA-capable network path.

A message, including its encoding overhead, must fit in one transport buffer.
This is particularly important for ALPC, UDP, XDP, and LLDP. The tools check
message sizes against the selected transport's limits. Packet loss can stall
a fixed-count UDP or LLDP test because those transports do not retransmit.

TLS and QUIC Certificates
-------------------------

A TLS or QUIC server needs a certificate with an accessible private key.
``-cert`` selects its 40-digit SHA-1 thumbprint in ``CurrentUser\My``.
Add ``-machine`` to use ``LocalMachine\My``. On the client, use
``-servername`` to specify the name to validate against the certificate:

.. code:: text

   server_lat tls://*:5555 64 100000 -cert <thumbprint>
   client_lat tls://server.example.com:5555 64 100000 -servername server.example.com

Use ``tls+rio://`` in place of ``tls://`` for TLS with Registered I/O,
``wss://server.example.com:5555/path`` for WebSocket over TLS, or
``quic://`` for QUIC. Both WebSocket peers must use the same path. The client option
``-novalidate`` accepts any server certificate. Use it only for tests.
See :ref:`transport-certificates` for certificate setup and error codes.

LLDP Driver Probe
=================

``lldpprobe.exe`` is built from ``tools\lldpprobe`` in the source tree.
The SDK installer does not install it. It tests the LLDP driver directly,
without the LwMQ messaging layer.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Command
     - Purpose
   * - ``version``
     - Shows the driver's interface version and limits.
   * - ``list``
     - Lists bound adapters, GUIDs, MTUs, and frame limits.
   * - ``recv``
     - Receives and decodes LLDP frames.
   * - ``send``
     - Sends probe frames.
   * - ``selftest``
     - Checks the driver interface. Add ``-w`` to send frames too.
   * - ``framecheck``
     - Checks the probe frame builder and decoder without a driver.

Run driver commands from an elevated prompt with the default device ACL:
that ACL permits SYSTEM and Administrators. An explicitly configured device
ACL can permit another account. ``framecheck`` and help do not open the
driver and need no elevation. Querying the driver
service with ``sc.exe query LwMqLldp`` also normally needs no elevation.
Use ``list`` to select an
adapter, then use ``-a`` with its interface index, GUID, MAC address, or a
part of its name. Run ``lldpprobe`` without arguments for all options.

For example, receive for 60 seconds and decode the TLVs:

.. code:: text

   lldpprobe list
   lldpprobe recv -a 12 -v -t 60

On the peer, select its own adapter and send 1,000 frames at 10 ms intervals:

.. code:: text

   lldpprobe send -a 7 -s max -i 10 -c 1000

``-s`` includes the 14-byte Ethernet header. Sends are not looped back to the
same host. Use two hosts or two suitably connected ports. Most switches do
not forward the nearest-bridge LLDP group. Probe frames use a different
format from the ``lldp://`` transport; use the probe to test the driver,
not as a messaging peer.

File and Cache Tools
====================

The separate X-Utils installer contains ``xdel.exe``, ``xff.exe``, and
``xhash.exe``. The messaging SDK tool set ships separately.
``xff`` searches for files that match a pattern. ``xhash`` computes file
checksums or hashes; use ``-sha256`` to select SHA-256, for example:

.. code:: text

   xff C:\Windows\Temp\*.log
   xhash -sha256 C:\Data\*.bin

Run a file utility with ``-?`` for its options. The source tree also contains
``Cache.Tester`` and ``Cache.Stress`` under ``tools\testers``. They are
separate from the installed messaging performance tools. Use Release builds
for performance measurements.

``xdel.exe`` deletes files through ``LmqCleanupFiles()``. By default, it
leaves directory junctions, directory symbolic links, and volume mount
points in place and does not access their targets. The ``-f`` option follows
them (``LMQ_CLEANUPFILES_FOLLOW_REPARSE_POINTS``), which can delete files
outside the selected folder. Neither ``-x`` nor ``-z`` implies ``-f``.
Run ``xdel -?`` for all options.

Buffer Switch Command
=====================

``lwmq-switch.exe`` forwards opaque buffers from a console or an own-process
Windows service. Use ``-in``, ``-out``, and ``-inout`` to define its ports.

The runtime and SDK installers place ``lwmq-switch.exe`` and its
``LmqSwitch.md`` guide together in ``%SystemRoot%\System32\LwMQ``. They
register the Application Event Log source. Use the TransportSwitch example to
create a switch service and its saved topology.

See :doc:`lmqswitch` for role defaults, buffer limits, saved configuration,
service deployment, and flow diagrams. Its examples include a host IPC
control channel connected to isolated VMs through Hyper-V sockets; those
VMs do not need IP networking for the channel.

Service Discovery
=================

``lwmq-locator.exe`` hosts a replicated service directory in a console or as
a Windows service. Its client commands register an instance, query services,
and print route monikers. The runtime installs the executable and its
``LmqLocator.md`` guide in ``%SystemRoot%\System32\LwMQ``. See
:doc:`locator` for mesh links, VMs, containers, access, and deployment.

.. seealso::

   * :doc:`performance`
     for a repeatable measurement procedure and interpretation of results.
