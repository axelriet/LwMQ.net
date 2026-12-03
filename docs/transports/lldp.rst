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

.. mermaid::

   flowchart LR
       A["Process on host A<br/>lldp://"] --> DA["LwMQ LLDP driver"]
       DA <-->|"Ethernet link<br/>nearest-bridge group"| DB["LwMQ LLDP driver"]
       DB --> B["Process on host B<br/>lldp://"]

Each host sends and receives Ethernet frames through the LwMQ LLDP driver. The
path carries LwMQ buffers in Ethernet frames.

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
not split across several frames.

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
