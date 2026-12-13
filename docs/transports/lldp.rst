*******************
LwMQ LLDP Transport
*******************

The LLDP transport connects hosts over a Layer 2 link through the LwMQ
LLDP driver (``api-lwmq-lldp-1-0.sys``). It runs on Ethernet frames.
Message channels and raw buffer access are supported.

LLDP uses the nearest-bridge multicast group. Compliant bridges normally
terminate this traffic. Use a direct link or a network
that explicitly forwards the group. This transport does not retransmit
lost data, encrypt it, or authenticate senders.

.. figure:: /diagrams/transports-lldp-01.svg
   :alt: LwMQ LLDP Transport. LLDP data crosses the local Ethernet link using the LwMQ driver and the nearest-bridge multicast address.
   :width: 1050px
   :figclass: lwmq-diagram

Each host sends and receives Ethernet frames through the LwMQ LLDP driver. The
path carries LwMQ buffers in Ethernet frames.

.. list-table::
   :widths: 22 78

   * - Implementation
     - External transport adapter (:ref:`external-transport-adapters`)
   * - Adapter file
     - ``lwmq-transport-adapter-1-0-LLDP.dll``
   * - Location
     - ``%SystemRoot%\System32\LwMQ``

Why LLDP?
=========

LLDP (Link Layer Discovery Protocol, IEEE 802.1AB) is the protocol that
switches and devices use to announce themselves to the neighbor at the
other end of a cable. It works at Layer 2: its frames are Ethernet frames
with EtherType 0x88CC, sent to the nearest-bridge multicast address.
Bridges consume these frames, so a frame reaches only the host at the other
end of one link.

The LwMQ transport sends its buffers in such frames. It needs no IP
address, no DHCP, no routing, and no firewall rule. Two hosts that share a
cable can exchange messages when the link is up.

**Use it when**

- A device has no IP address yet: provisioning and bring-up of devices, such
  as an embedded board that a host configures over a cable.
- Discovery, heartbeats, and control messages travel on one link: a host and
  an embedded device, or two redundant nodes with a direct connection.
- An isolated Layer 2 segment, in a lab or on a production line, has no IP
  configuration to manage.
- The deployment does not permit open IP ports.

**Strengths**

- No IP configuration. The transport works as soon as the link is up.
- The traffic is not routed, so it stays on the link.
- A signed driver with a device ACL for SYSTEM and Administrators, and
  counters for received, sent, invalid, and dropped frames.

**Limits**

- It stops at the first compliant bridge. Use a direct link or a network
  that forwards the nearest-bridge group.
- One buffer is one Ethernet frame, within the adapter MTU. The transport
  does not split a larger buffer.
- No retransmission, no ordering guarantee, no encryption, and no
  authentication. Every device on the link can send frames, so treat
  every received frame as untrusted input.
- Frames that do not carry LwMQ buffers are counted as invalid input.
- A separate driver installation, Windows 10 version 2004 or later, an
  Ethernet adapter, and an elevated token under the default ACL.

**Compare**

- :doc:`udp`: needs IP addresses, and crosses routers.
- :doc:`xdp`: IP traffic at very high packet rates, with a driver and
  elevation.
- :doc:`hvsocket`: a link between a host and its virtual machines.
- :doc:`mudp`: multicast on an IP network, with many receivers.
- :doc:`tcp`: reliable and routable, and it needs IP configuration.

Requirements
============

The driver requires Windows 10 version 2004 (build 19041) or later. It is
a separate installation from Windows, the LwMQ runtime, and the SDK.
Install it separately. Driver distribution requires the
applicable Microsoft signing. SDK scenarios skip with a message if the
driver is absent.

The ``LwMqLldp`` service must be running and the protocol bound to the
selected Ethernet adapter. Install the driver and set its bindings separately.
The default device ACL permits SYSTEM and Administrators; use
an elevated token with that ACL. A configured ACL can grant another
account access. See :doc:`../guide/permissions` for setup and device-access
requirements.

Driver Installation and Probe
=============================

Place the signed ``api-lwmq-lldp-1-0.inf``, ``api-lwmq-lldp-1-0.sys``,
and ``api-lwmq-lldp-1-0.cat`` together. From an elevated terminal in that
directory, install the network protocol:

.. code:: text

   netcfg -l api-lwmq-lldp-1-0.inf -c p -i LwMQ_Lldp

This binds it to Ethernet adapters. Inspect bindings with:

.. code:: powershell

   Get-NetAdapterBinding -ComponentID LwMQ_Lldp

Querying service state does not normally require elevation:

.. code:: text

   sc query LwMqLldp

Use ``lldpprobe list`` to list bound adapters, GUIDs, and MTUs. Device
access requires elevation with the default ACL. The probe can also test
the driver independently of the messaging runtime. To uninstall from an
elevated terminal, use ``netcfg -u LwMQ_Lldp``.

URI and Buffer Configuration
============================

Use ``lldp://{adapter-guid}:port``. Each endpoint names its own local
adapter GUID, in braces. The logical port ranges from
1 to 65,535 and must match at both ends. Client and server roles have the
same link behavior; creation flags select send, receive, or both.

Examples: ``lldp://{01234567-89ab-cdef-0123-456789abcdef}:5555``.

.. code:: cpp

   HRESULT hr = LmqAddTransport(Channel,
                                L"lldp://{01234567-89ab-cdef-0123-456789abcdef}:5555",
                                1400,
                                8,
                                8,
                                LMQ_TRANSPORTCREATIONFLAGS_SENDRECEIVE,
                                nullptr);

Query ``LmqQueryTransportBufferLimits()`` for the selected adapter. A buffer
must fit in one LLDP frame, including the transport's overhead. The usable
capacity depends on the adapter MTU and driver limits. A larger buffer is
not split across several frames. When the adapter or the driver is not there
yet, the query reports the limit of a standard Ethernet frame (1500 bytes of
MTU).

Delivery and Adapter Lifecycle
==============================

A sender does not wait for listeners or confirm receipt. Frames are not
looped back to the sending machine. Several local handles can receive on
the same logical port. Frames can be lost when receive capacity is
exhausted, the link is down, or the adapter changes power state.

The transport retries transient adapter-unavailable results after pause
or a power transition. Removal invalidates the open device endpoint; the
transport retries the same adapter GUID. A replacement adapter with another
GUID needs a new descriptor. The ``lldpprobe recv`` command instead exits
on removal; run it again after the adapter returns.

Do not assume that a sleep, hibernation, or removal transition preserves
traffic in flight. Verify the intended adapter and driver configuration
under the deployment's power and device lifecycle.

Control Codes
=============

Set options before opening the channel. Query an open transport with
``LmqTransportControl()``:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval, in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): local
  endpoint. Available as soon as the transport is open, for both roles.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

For this transport, the retry control selects how often to reopen an
unavailable adapter. The local-address query returns the adapter GUID in
``Name`` and logical port in ``Port``. Statistics report received buffers,
sent frames, invalid or oversized frames, receive-capacity drops, receive
errors, send errors, received payload bytes, and adapter opens.

Performance Tips
================

* Query limits for the selected NIC. Keep each buffer within the usable
  frame capacity, including the transport's overhead.
* Try different receive-buffer counts and consumer speeds. Monitor
  receive-capacity drops and errors. Use a send rate that is correct for
  the link and the other traffic on it.
* Compare NIC power settings and recovery behavior under the deployment's
  device lifecycle. Use vendor network tools for fabric and DCB configuration.

See :doc:`performance` for assessment methods and shared tuning guidance.

.. seealso::

   * :doc:`transport-protocols` for the LLDP envelope and private TLV layout.
   * :ref:`scenario-link-local-maintenance`
     for a maintenance application on a local Ethernet link.
