#########################
Permissions and Elevation
#########################

Most LwMQ applications can run from a normal terminal. The required rights
come from the selected operation, transport, and resource. An application
keeps its own rights after the runtime installs.

An administrator account can still run with a filtered, non-elevated token.
When a step below requires elevation, open the terminal with **Run as
administrator**, then run the command there. A UAC prompt can ask for
administrator credentials. Tools run with the rights of the terminal that
starts them.

Use an elevated terminal only for the steps that need it. A service uses
its configured service account; it does not inherit the account or token
of the terminal that ran ``sc.exe start``.

Transport Access
================

.. figure:: /diagrams/guide-permissions-endpoint-access.svg
   :alt: Check transport access. Identify the Windows resource and its required access rights before opening it. A normal or delegated account can proceed if it has access. Some operations require elevation.
   :width: 542px
   :figclass: lwmq-diagram

.. list-table::
   :header-rows: 1
   :widths: 25 40 35

   * - Transport or operation
     - Required rights and reason
     - What to run elevated
   * - ``ipc://``
     - Both endpoints use the same Windows account at medium integrity or
       higher. Cross-session communication is supported.
     - Ordinary desktop tokens can use IPC. A service and its IPC clients
       must use the same account. See :doc:`../transports/ipc`.
   * - ``ipc+direct://``
     - Use trusted peers in the same Windows session and under the same
       account. Windows object permissions control access.
     - Use ordinary desktop tokens. See :doc:`../transports/ipc-direct`.
   * - ``xdp://``
     - Opening an XDP socket normally requires administrator rights and a
       running XDP for Windows driver. Driver access policy also applies.
     - Run elevated or as SYSTEM, unless the driver explicitly permits
       the account access.
   * - ``pgm://`` sender
     - Windows can deny sender socket binding with ``WSAEACCES`` when the
       process is not elevated.
     - Run the sender and tests that create senders elevated. Receivers
       normally do not need elevation.
   * - ``hvsocket://`` name or index lookup
     - VM name/index resolution uses Host Compute Service (HCS), which
       requires administrator or Hyper-V Administrator access.
     - Use an authorized account, or use a known VM GUID to avoid this
       lookup. A GUID does not bypass endpoint permissions.
   * - ``hvsocket://`` host service registration
     - Writing ``GuestCommunicationServices`` changes protected HKLM data.
     - Register the service once from an elevated host terminal, or use
       an account with explicit write access to that key.
   * - ``bth://``
     - The radios must be paired in Windows. The transport opens an
       authenticated and encrypted RFCOMM link and does not start a pairing.
     - No LwMQ elevation requirement. Pair the radios in Windows settings
       before the connection.
   * - ``rdma://``
     - A suitable adapter, NetworkDirect v2 provider, and RDMA-enabled path
       must exist. Provider policy can add access requirements.
     - No general LwMQ elevation requirement.
   * - ``lldp://`` and LLDP probe driver commands
     - By default, the driver device permits SYSTEM and Administrators.
       A filtered administrator token normally cannot open it.
     - Run elevated or as SYSTEM, unless the device ACL explicitly grants
       the account access.
   * - Other transports
     - In-process, ALPC, named-pipe, Unix socket, TCP, TLS, QUIC, WebSocket,
       UDP, RIO, and UDP multicast operations use their normal resource
       permissions and prerequisites.
     - No general LwMQ elevation requirement. Check endpoint ACLs, paths,
       certificate keys, and provider or firewall policy when access fails.

Installing, starting, stopping, removing, or changing the bindings of the
LLDP or XDP driver normally requires an elevated terminal. Querying service
status with ``sc.exe query LwMqLldp`` or ``sc.exe query xdp`` normally does
not. The driver must be installed and running as well as accessible.

Hyper-V socket applications run over VMBus, and guest networking is optional.
Host service
registration and HCS lookup permissions still apply when the guest has no
network adapter. See :doc:`../transports/hvsocket`.

Tools and Services
==================

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Tool or step
     - Elevation requirement
   * - Messaging performance tools
     - Determined by the descriptor in the command. For example,
       ``tcp://`` can run normally; IPC requires the same account at both
       endpoints; LLDP and XDP need their device or socket access rights.
       Use Release builds for measurements.
   * - ``lldpprobe``
     - ``version``, ``list``, ``send``, ``recv``, and ``selftest`` open the
       protected driver device and need elevation or SYSTEM with its
       default ACL. Explicit device access can permit another account.
       ``framecheck`` and help do not open the device and need no elevation.
   * - ``LmqSwitch`` console mode
     - Determined by every selected port. A TCP-to-named-pipe switch needs
       no general elevation. LLDP and XDP ports add the access requirements
       above. IPC clients use the account of the switch process.
   * - ``LmqSwitch -service NAME`` with ports
     - Saves configuration under HKLM. Use an elevated terminal, or an
       account with the required write access to the configuration key.
       This command does not install or start a service.
   * - Create or change a Windows service
     - ``sc.exe create`` and configuration changes normally need an
       elevated terminal. Start, stop, and delete require the corresponding
       rights on that service. A status query normally does not.
   * - ``LmqSwitch -service NAME`` without ports
     - SCM must launch this form. Its service account needs
       configuration read access and the rights for each selected port.
   * - Register an Application Event Log source
     - Requires write access to the protected HKLM Event Log key, normally
       from an elevated installer or terminal. The LwMQ MSI does this for
       LmqSwitch; the running switch does not need to repeat it.
   * - File utilities and cache tools
     - No general elevation requirement. File access depends on the file
       and directory ACLs. Elevation does not grant access to every file.

See :doc:`lmqswitch` for service commands and configuration recovery, and
:doc:`tools` for tool syntax. Windows checks the SCM and service access
rights separately; see `Service security and access rights
<https://learn.microsoft.com/en-us/windows/win32/services/service-security-and-access-rights>`_.

Certificates and Protected Resources
====================================

TLS, TLS+RIO, QUIC, and WSS servers need access to the selected certificate's
private key. A certificate in ``LocalMachine\My`` does not by itself require
every server process to run elevated. Grant the server or service account
the required private-key access. Installing certificates or changing a
machine key's permissions can require an administrator.

The test setup script can create one dedicated software certificate in
``CurrentUser\My``. Select it with ``LWMQ_TESTS_CERTIFICATE_SHA1`` for reuse by
TLS and QUIC fixtures. The alternative ``LWMQ_TESTS_CREATE_CERTIFICATES=1``
fixture uses in-memory credentials. See :doc:`sdk` for unattended test setup,
including Windows Firewall notification policy. Changing that machine policy
requires an elevated terminal. See :ref:`transport-certificates` for application
certificate configuration. For certificate trust or name-validation errors,
check the certificate chain, expected server name, and trust settings.

Likewise, a named pipe, Unix socket path, file, or registry key can deny an
account even when it is elevated. Check the denied resource and its ACL.
Do not treat every ``E_ACCESSDENIED`` or ``WSAEACCES`` as confirmation that a UAC
restart will solve it.

Tests, Drivers, and VM Labs
===========================

The SDK ships the scenario suite as ``LwMQ.ScenarioTests.dll``. Run it from
an elevated terminal for the full suite; see :doc:`sdk` for discovery,
execution, and log-capture commands. Scenarios that need elevation skip with
an explanatory message in a normal terminal. Missing LLDP drivers also cause
an explicit skip, because the kernel driver is installed separately from
the runtime and SDK. Each skip identifies the prerequisite needed to exercise that path.

Run tests with the prerequisites of the paths they exercise. IPC peers use
the same account. PGM sender tests bind sender sockets. LLDP and XDP
live tests open protected driver devices. These paths need the rights in
the transport table; parser, frame-builder, and simulated tests can have
fewer requirements.

A test that prints *INCONCLUSIVE*, *unavailable*, or a similar environment
notice has not confirmed that hardware-dependent path, even if the framework
reports a pass. Check both the test summary and the notices. Missing
hardware, a missing driver, a stopped service, access denial, and a product
failure are different results. Record the unavailable path and its reason.

Hyper-V VM administration requires host administrator or Hyper-V
Administrator access, as permitted by the operation. Guest driver setup,
boot-policy changes, and ``powercfg`` changes require the appropriate rights
inside the guest as well. Host elevation does not automatically elevate a
program inside the VM. Do not send guest credentials through logs or chat.

For a live driver lifecycle test, keep the observer and its open driver
handle in the guest. Then, on the host, change the dedicated lab NIC or
resume the VM. Do guest sleep and hibernation through the guest OS. The
output of ``powercfg.exe /a`` in the guest shows the available power
states. Elevation cannot add a power state that the platform does not
support.

Performance Recording
=====================

WPR kernel and scheduler recording can require an elevated recorder because
it controls system tracing sessions. Open or analyze a saved trace in WPA
with normal rights when its file is accessible.

Keep the recorder and workload launch separate when possible: run WPR from
an elevated terminal, and launch the workload in its usual terminal. If the
selected transport needs elevation, use the same elevated workload context
for both the baseline and recorded runs. Changing the launch account,
elevation, affinity, or job can change the measurement.

See :doc:`tracelogging` for LwMQ tracing. Measure performance only in Release
builds.

.. seealso::

   * :doc:`installation`
     for installing the runtime and registering optional components.
