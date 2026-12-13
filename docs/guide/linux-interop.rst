##############################
Linux Interoperability Samples
##############################

The ``Native/Messaging/Interop/Posix`` sample provides a minimal C peer for message
exchange with LwMQ on Windows. ``lwmq-posix-peer`` implements the published
transport framing and message encoding. It decodes multipart messages and
sends replies. Use it as a sample and as a starting point for an
application-specific Linux bridge.

The sample has one peer, blocking sockets, and a finite request/reply exchange.
Its scope is the wire protocol. The LwMQ runtime, queue APIs, Locator, and
Switch run on Windows. The sample supplies neither a Linux runtime API nor
the native runtime's performance characteristics.

Source and license:

* `POSIX sample directory`_: program, wire helpers, Makefile, and commands.
* `SwitchMessages`_: the Windows peer used by the exchange.
* `Sample MIT license`_: covers the first-party sample source. The native
  runtime and SDK have their own license terms.

Protocol and platform choices
=============================

.. list-table::
   :header-rows: 1
   :widths: 24 30 46

   * - Deployment
     - Sample connection
     - Requirements
   * - Linux machine and Windows machine
     - ``tcp://`` or ``udp://``
     - Reachable server address and firewall permission for the selected port
   * - Linux in WSL 2 and its Windows host
     - ``tcp://`` or ``udp://``; Linux ``vsock://`` to Windows ``hvsocket://``
     - Addresses and firewall policy appropriate to NAT or mirrored networking;
       for VSOCK, host service registration and the WSL VM GUID
   * - Linux guest and Windows Hyper-V host
     - Linux ``vsock://`` to Windows ``hvsocket://``
     - Linux ``hv_sock`` support, host service registration, and endpoint access
   * - Windows guest and Linux host
     - ``tcp://`` or ``udp://``
     - Virtual-network connectivity supplied by the hypervisor

The ``inproc://`` transport works in one process. The ``ipc://`` and
``ipc+direct://`` transports use Windows shared memory on one machine. A
Linux peer uses a compatible wire transport.
Linux ``AF_VSOCK`` selects a transport supplied by the running hypervisor.
With Hyper-V, the Linux ``hv_sock`` driver maps that interface to Hyper-V
sockets. The mapping depends on the hypervisor and its drivers. A Windows VM
on a Linux hypervisor uses the network paths in this sample.

The sample's ``vsock://`` spelling is its own command-line descriptor. The
matching Windows LwMQ descriptor is ``hvsocket://``. See
:doc:`../transports/hvsocket` and `Microsoft's Hyper-V socket guide`_ for
service GUID registration and the numeric VSOCK port mapping.

Build and exchange messages
===========================

In Visual Studio, open ``LwMQ.Samples.sln`` and expand **Messaging /
Interop / Posix** to browse the sources, build file, guide, and
license. Build the peer on Linux with a C99 compiler and Make:

.. code:: sh

   cd samples/Native/Messaging/Interop/Posix
   make

The peer uses the C library and socket interfaces. The VSOCK mode also uses
``linux/vm_sockets.h``. Install and build the Windows ``SwitchMessages``
sample with the LwMQ SDK as described in :doc:`samples`.

Start a Windows server:

.. code:: text

   SwitchMessages.exe server tcp://*:5555

Connect from Linux, using the server's reachable address:

.. code:: sh

   ./lwmq-posix-peer client tcp://192.168.1.10:5555

The reverse roles use a Linux server and a Windows client:

.. code:: sh

   ./lwmq-posix-peer server 'tcp://*:5555'

.. code:: text

   SwitchMessages.exe client tcp://192.168.1.20:5555

Replace the example addresses with your endpoints. Use ``udp://`` on both
sides for the UDP exchange. Start the server first. The client sends 100
requests by default, and the server replies to each request. Both peers
check the sequence number, text frame, and frame timestamps. A failed check
produces an error and a nonzero process exit code.

``-quiet`` prints the result without per-message details. ``-count N`` changes
the POSIX peer's exchange count; keep 100 when using the unmodified Windows
``SwitchMessages`` sample.

.. figure:: /diagrams/guide-linux-interop-01.svg
   :alt: Build and exchange messages. The Linux peer exchanges a two-frame request and reply with the Windows sample over the LwMQ TCP or UDP wire format.
   :width: 558px
   :figclass: lwmq-diagram

WSL networking and permissions
==============================

With WSL 2 NAT networking, use ``hostname -I`` in Linux to obtain its
addresses. ``ip route show default`` identifies the Windows-side gateway
address for the usual NAT configuration. A Windows server must listen on
an address reachable from the WSL guest. With mirrored networking, Windows
and Linux can use ``127.0.0.1`` for host/guest connections. See
`Microsoft's WSL networking guide`_ for the selected mode.

Permit the server's port in the applicable firewall. Windows host inbound
rules protect a Windows listener. Hyper-V firewall rules can also govern
traffic to or from the WSL VM. Apply the rule to the intended endpoint and
direction, and restrict the remote address where possible. Creating or
changing protected Windows firewall rules requires an elevated PowerShell
terminal: use **Run as administrator**. Ordinary permitted TCP/UDP exchanges
use the current user's network access.

WSL VSOCK endpoints
-------------------

WSL 2 can also use the Hyper-V socket path when its kernel provides
``hv_sock``. Obtain its current VM GUID inside Linux:

.. code:: sh

   wslinfo --vm-id

Register port 5000 on Windows as described below. Bind the Windows listener
to that WSL VM GUID, then connect from Linux. A listener on
``hvsocket://children:5000`` or ``hvsocket://*:5000`` does not receive the
connection of the WSL VM:

.. code:: text

   SwitchMessages.exe server hvsocket://<wsl-vm-guid>:5000

.. code:: sh

   ./lwmq-posix-peer client vsock://host:5000

For the reverse roles, start the Linux server on ``vsock://any:5000`` and
connect the Windows client to ``hvsocket://<wsl-vm-guid>:5000``. Read the VM
GUID again after the WSL VM restarts. This path uses VMBus and host service
access permissions. IP firewall rules apply to the separate TCP/UDP paths.

Linux guest over Hyper-V sockets
================================

The Hyper-V socket path carries the exchange over VMBus. The Linux guest
can operate without a virtual network adapter or an IP address.

For port 5000, register service GUID
``00001388-facb-11e6-bd58-64006a7986d3`` on the Windows host as described in
:doc:`../transports/hvsocket`. Registration writes protected ``HKLM``
configuration and normally requires **Run as administrator**. Endpoint
access permissions also apply.

Start the host server, then the Linux guest client:

.. code:: text

   SwitchMessages.exe server hvsocket://children:5000

.. code:: sh

   ./lwmq-posix-peer client vsock://host:5000

For the other roles, the Linux guest listens on ``vsock://any:5000`` and
the Windows host connects to ``hvsocket://<vm-guid>:5000``. Use the GUID of
that Hyper-V VM. TCP/UDP through the virtual network is another option for
the same guest.

.. figure:: /diagrams/guide-linux-interop-02.svg
   :alt: Linux guest over Hyper-V sockets. A Windows host application exchanges LwMQ data with an AF_VSOCK peer in a Linux guest through VMBus.
   :width: 348px
   :figclass: lwmq-diagram

Connect a Linux peer through a Windows switch
=============================================

A Windows LmqSwitch can carry the peer's message buffers to an existing
Windows application over another compatible transport. The switch forwards
opaque buffers; endpoints handle the message frames. Keep switch port
capacities equal. The unmodified ``SwitchMessages`` peer uses 256-byte
buffers.

For a TCP-to-IPC request/reply path, start these Windows processes under the
same account, beginning with ``SwitchMessages``:

.. code:: text

   SwitchMessages.exe server ipc://PosixInterop
   lwmq-switch.exe -listen -inout tcp://*:5555 -connect -inout ipc://PosixInterop -buffer-size 256 -buffer-count 8

Then run the Linux client:

.. code:: sh

   ./lwmq-posix-peer client tcp://192.168.1.10:5555

.. figure:: /diagrams/guide-linux-interop-03.svg
   :alt: Connect a Linux peer through a Windows switch. A Linux POSIX peer connects to a Windows switch over TCP. The Windows sample connects to the same switch over IPC under the same Windows account.
   :width: 917px
   :figclass: lwmq-diagram

The Linux endpoint uses its explicit server address. Locator queries and
service registration can be handled by a Windows application gateway when
the wider system needs discovery. See :doc:`locator-switch-scenarios` for
Windows gateway and routing patterns.

Sample limits and adaptation
============================

The peer accepts transport buffers up to 65,536 bytes and decodes up to 16
frames per message. Stream framing advertises receive capacity. UDP buffers
must fit the configured capacity of the Windows endpoint and the datagram
transport limit. ``SwitchMessages`` exchanges small, fixed two-frame messages;
its 256-byte buffer is sufficient for that exchange.

UDP can lose, duplicate, or reorder datagrams. The sample implements the
UDP control handshake and peer-liveness messages; it does not retransmit
lost application data. A lost exchange ends with an error. TCP and UDP
traffic in this sample has no encryption or peer authentication. Use a
controlled test network and apply endpoint access policy.

The program exits after its finite exchange or a connection failure. Its
decoder supports the documented message segments, multiple messages per
transport buffer, and frame timestamps. ``lwmq-wire.h`` provides the wire
helpers for an application-specific peer. Add the application's payload
handling, reply behavior, deadlines, and security requirements around those
helpers. The sample's protocol subset covers TCP, UDP, and Hyper-V-framed
VSOCK streams; the Windows transport catalog describes the full platform.

For an independently implemented peer, use :doc:`../transports/wire-format`
and :doc:`../transports/transport-protocols` as the interoperability contracts.

.. _POSIX sample directory: https://github.com/axelriet/LwMQ.net/tree/main/samples/Native/Messaging/Interop/Posix
.. _SwitchMessages: https://github.com/axelriet/LwMQ.net/blob/main/samples/Native/Messaging/Advanced/SwitchMessages/SwitchMessages.cpp
.. _Sample MIT license: https://github.com/axelriet/LwMQ.net/blob/main/samples/LICENSE
.. _Microsoft's Hyper-V socket guide: https://learn.microsoft.com/en-us/windows-server/virtualization/hyper-v/make-integration-service
.. _Microsoft's WSL networking guide: https://learn.microsoft.com/en-us/windows/wsl/networking

.. seealso::

   * :doc:`../transports/wireshark`
     for inspecting the supported packet formats during interoperability tests.
