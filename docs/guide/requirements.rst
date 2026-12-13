####################
Runtime Requirements
####################

The current runtime packages contain x64 binaries for Windows 10,
Windows 11, Windows Server 2022, and Windows Server 2025. Use an x64
CPU and an operating system that support AVX2 and AES-NI.

Applications configure library channels through the API. The installer
registers the installed packages with Windows Installer. LmqSwitch and
LmqLocator use their documented service and mesh configuration. Some
transports need additional Windows features, drivers, certificates,
permissions, or network configuration.

.. list-table::
   :header-rows: 1
   :widths: 25 75

   * - Feature
     - Additional requirement
   * - IPC
     - Both endpoints use the same Windows account at medium integrity or
       higher, including across sessions.
   * - Unix domain sockets
     - Windows 10 version 1803 or later; an existing socket directory.
   * - TLS, TLS+RIO, WSS
     - Windows 10 version 1809 or Windows Server 2019, or later, and a server
       certificate. TLS 1.3 needs Windows 11 or Windows Server 2022, or later.
   * - Registered I/O adapters
     - A Winsock provider with RIO support for TCP+RIO, TLS+RIO, UDP+RIO,
       and MUDP+RIO. An unsupported provider causes an error; these variants
       do not select a non-RIO transport automatically.
   * - WebSocket
     - A compatible binary WebSocket peer and matching request target.
       WSS also needs the TLS requirements above.
   * - QUIC
     - Windows 11 or Windows Server 2022, or later; ``msquic.dll``; and a
       server certificate. The bundled Schannel build needs TLS 1.3, which
       is unsupported on Windows 10.
   * - Hyper-V sockets
     - Hyper-V socket support and, for host/VM communication, service
       registration on the host.
   * - PGM
     - MSMQ Multicasting Support Windows feature, which an elevated
       ``Enable-WindowsOptionalFeature`` command installs; elevation for
       senders. See :doc:`../transports/pgm`.
   * - MSMQ
     - Message Queuing (MSMQ) Windows feature, which an elevated
       ``Enable-WindowsOptionalFeature`` command installs, and its running
       service. See :doc:`../transports/msmq`.
   * - UDP multicast
     - A multicast-capable interface and network path.
   * - RDMA
     - A suitable adapter, a NetworkDirect v2 provider, and an RDMA-enabled
       network path.
   * - XDP
     - XDP for Windows, a suitable interface, and socket access. The default
       access policy requires SYSTEM or an elevated administrator token.
   * - LLDP
     - The LwMQ LLDP driver bound to the local adapter, device access, and
       a link that carries LLDP frames to the peer. The default device ACL
       requires SYSTEM or an elevated administrator token.

See :doc:`../transports/index` for the requirements of each transport.
See :doc:`permissions` for the operations that need elevation, the reason
for each requirement, and alternatives based on explicit access rights.
Installed sizes depend on the version and optional components. The SDK
also needs disk space for headers, libraries, symbols, and test tools.

.. seealso::

   * :doc:`installation`
     for installing the runtime and optional transport components.
