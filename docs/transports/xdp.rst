******************
LwMQ XDP Transport
******************

The XDP transport connects LwMQ endpoints over UDP using
`XDP for Windows <https://github.com/microsoft/xdp-for-windows>`_.
It supports message channels and raw buffer access. An XDP endpoint can
be a peer of :doc:`udp` or :doc:`udp+rio` within its packet limits.

XDP does not add retransmission, ordering, encryption, or authentication
to UDP.

.. mermaid::

   flowchart LR
       A["Process<br/>xdp://"] --> X["XDP for Windows"]
       X --> NIC["Ethernet adapter"]
       NIC <-->|"UDP packets"| P["Peer<br/>udp://, udp+rio://, or xdp://"]

XDP for Windows sends and receives the UDP packets at the adapter. The peer
can use UDP, UDP+RIO, or XDP.

Requirements
============

Install and start the XDP for Windows runtime, version 1.4 or later.
The adapter needs an Ethernet-like interface with a 6-byte MAC address.
Native XDP mode requires support in that interface's driver; generic mode
has different driver requirements. ``xdpapi.dll`` is not required by LwMQ.

With the default XDP security policy, socket access needs SYSTEM or an
elevated administrator token. A configured policy can grant another
account access. The actual socket-open check determines access; a filtered
administrator token is insufficient under the default policy. See
:doc:`../guide/permissions`.

Driver Installation
===================

From an elevated terminal, install an
`XDP for Windows release <https://github.com/microsoft/xdp-for-windows/releases>`_
or use the setup script in the XDP runtime package:

.. code:: text

   powershell -ExecutionPolicy Bypass -File xdp-setup.ps1 -Install xdp

Querying state does not normally require elevation: ``sc query xdp``.
Starting the service, installing or removing the driver, and opening its
socket under the default policy are separate protected operations.
Use the package's uninstall procedure when removing it.

URI and Interface Selection
===========================

Use ``xdp://address:port``. IP address and port syntax follow :doc:`udp`.
A server uses a local unicast address. A wildcard server must select an
interface with ``LMQ_TRANSPORTCONTROL_SETINTERFACE``. A client uses routing
to reach the peer; the interface control can constrain that choice.

Use explicit local addresses when checking a particular adapter. Ordinary
same-machine loopback tests use ``udp://``. Each endpoint needs a port not used by another application on that
interface.

Buffers and Packet Limits
=========================

Query ``LmqQueryTransportBufferLimits()`` with the intended address and
interface. A transport buffer must fit in one Ethernet frame within the
selected interface's MTU, after IP, UDP, and transport overhead. The query
describes the selected interface. Check downstream MTUs to avoid packet drops.

XDP does not accept IP fragments, VLAN-tagged frames, IPv4 options, or
IPv6 extension headers. Multicast and broadcast are not supported. Disable
UDP receive offload features that combine datagrams before XDP receives
them; such combined input is rejected.

Control Codes
=============

Set options before opening; query an open transport:

- ``LMQ_TRANSPORTCONTROL_SETCLIENTCONNECTIONRETRYINTERVALMS`` (``ULONG``):
  client retry interval in milliseconds; at least 1.
- ``LMQ_TRANSPORTCONTROL_SETHEARTBEATINTERVALMS`` (``ULONG``): heartbeat
  interval in milliseconds.
- ``LMQ_TRANSPORTCONTROL_SETPEERTIMEOUTMS`` (``ULONG``): peer timeout in
  milliseconds.
- ``LMQ_TRANSPORTCONTROL_GETSERVICETHREAD`` (``HANDLE``): I/O service thread.
- ``LMQ_TRANSPORTCONTROL_GETLOCALADDRESS`` (``LMQ_ADDRESSINFO``): bound
  address and assigned port.
- ``LMQ_TRANSPORTCONTROL_GETSTATISTICS`` (``UINT64[8]``): transport counters.

Heartbeat and peer-timeout values range from 1 to 86,400,000 milliseconds.
The heartbeat interval must be smaller than the peer timeout. If it is not,
``LmqOpenChannel()`` fails with ``E_INVALIDARG``. Make the timeout longer
than several heartbeat intervals and the scheduling or network pauses that
you expect.

XDP also supports these ``ULONG`` inputs before opening:

- ``LMQ_TRANSPORTCONTROL_SETINTERFACE``: interface index; zero permits
  address and route selection.
- ``LMQ_TRANSPORTCONTROL_SETXDPMODE``: ``LMQ_XDPMODE_AUTO``,
  ``LMQ_XDPMODE_GENERIC``, or ``LMQ_XDPMODE_NATIVE``. AUTO selects native
  support when available, otherwise generic mode.

Statistics report received data buffers, sent data buffers, invalid input,
foreign input, receive-capacity drops, send errors, estimated losses, and
peer connection activity, in that order.

Peer and Interface Loss
=======================

The transport waits for a peer at startup and after peer loss. A timeout
can indicate a stopped peer, interrupted network, or delayed traffic.
Receive and raw-buffer waits honor the caller's timeout.

A server accepts the most recent client handshake: a new client replaces
the current peer, and the previous session ends. The handshake is not
authenticated; restrict the server port to trusted senders with firewall
policy.

UDP does not provide flow control or retransmission. Input can be lost when
the network drops it or receive resources are unavailable. Complete buffers
already received can remain queued. Delivery follows receive-queue order;
late or duplicate datagrams are not reordered or suppressed. Loss counters
are estimates. Use application sequence checks to detect gaps. Reconnection does not
replay lost data.

The transport can retry a temporarily unavailable interface. Removal from
the system can fail it with ``HRESULT_FROM_WIN32(ERROR_DEV_NOT_EXIST)``.
Recreate the transport with the new address or interface if the replacement
adapter is different. Test device removal and power transitions on the
intended deployment hardware.

See :doc:`addressing` for host-name retries, address changes, certificate
names, and the listener or adapter limits that apply during recovery.

Performance Tips
================

* Compare ``AUTO``, ``NATIVE``, and ``GENERIC`` XDP modes where the selected
  driver supports them. Use the same interface, payloads, send rate, and CPU budget.
* Query buffer limits for that interface and keep datagrams within the path MTU
  where practical. Account for transport and packet headers.
* Experiment with buffer counts and receiver processing capacity. Track
  receive-capacity drops, errors, and application sequence gaps under bursts.

See :doc:`performance` for assessment methods and shared tuning guidance.
