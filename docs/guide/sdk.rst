########
LwMQ SDK
########

The LwMQ SDK contains the files necessary for development.

Installation Folder
===================

By default, the SDK is installed in ``%ProgramFiles%\LwMQ.SDK``.

Environment Variables
=====================

The LwMQ SDK installer creates these environment variables:

.. table::
   :width: 95%
   :widths: 33, 66
   :align: left

   ================  ========================================================================
   Variable          Description
   ================  ========================================================================
   LMQ_SDK_ROOT      Points to the SDK's root folder
   ----------------  ------------------------------------------------------------------------
   LMQ_SDK_INCLUDE   Points to the C header files
   ----------------  ------------------------------------------------------------------------
   LMQ_SDK_LIB       Points to the import libraries
   ----------------  ------------------------------------------------------------------------
   LMQ_SDK_SYMBOLS   Points to the debug symbols (PDB)
   ----------------  ------------------------------------------------------------------------
   LMQ_SDK_WINMD     Points to the native API Windows metadata
   ================  ========================================================================

.. important::

   The SDK installer changes the environment variables.

   After the SDK installation, restart all command prompts
   and Visual Studio instances to see the new environment
   variables.

   The build files use the environment variables to find
   the ``inc`` and ``lib`` subfolders.

Subfolders
==========

The LwMQ SDK installer creates these subfolders in the SDK root:

.. table::
   :width: 95%
   :widths: 33, 66
   :align: left

   =============  ========================================================================
   Subfolder      Description
   =============  ========================================================================
   inc            Header files needed to develop applications
   -------------  ------------------------------------------------------------------------
   lib            Import libraries needed to link applications
   -------------  ------------------------------------------------------------------------
   licenses       Open-source licenses for third-party components used in LwMQ
   -------------  ------------------------------------------------------------------------
   pdb            Debug symbols
   -------------  ------------------------------------------------------------------------
   redist         Redistributable files (runtime installer)
   -------------  ------------------------------------------------------------------------
   tools          Command-line test tools, and unit + scenario tests
   -------------  ------------------------------------------------------------------------
   winmd          Windows metadata for the public native DLL APIs
   =============  ========================================================================

Windows Metadata
================

The ``winmd`` directory is a sibling of ``lib``. It contains one metadata
file for each public API DLL, with ``.winmd`` in place of ``.dll``, plus a
consumer README. These files describe the native C-style APIs for binding
generation. The locator metadata includes service discovery, route records,
and routed message and raw-buffer helpers.

Load the common types from the hashing metadata and the referenced Windows
Win32 metadata when generating a projection. The locator metadata also
references messaging types; supply both assemblies when generating locator
bindings. Follow the published headers for buffer alignment, ownership, and
callback lifetimes. Install the matching native runtime to execute the APIs.
The metadata is part of the proprietary SDK. The open-source language
projections have their own licenses.

Running Tests
=============

The SDK's ``tools`` directory includes ``lwmq-locator-scenariohost.exe`` for
multi-node locator scenarios. It simulates isolated test realms on one
Windows instance. The production locator serves one Windows realm; its
singleton scenario requires an idle realm and the matching runtime.

The SDK includes ``LwMQ.UnitTests.dll`` and ``LwMQ.ScenarioTests.dll`` in
its ``tools`` directory. Both use the x64 Test Authoring and Execution
Framework (TAEF). The unit suite covers individual APIs and contracts. The
scenario suite tests the public APIs end to end. It covers message and
raw-buffer exchange, mixed transports, switch chains and trees, idle
receivers, bursts, buffer pressure, reconnection, and shutdown.

Get the runner
--------------

Install the `Windows Driver Kit (WDK)
<https://learn.microsoft.com/windows-hardware/drivers/download-the-wdk>`_
to obtain TAEF. The usual x64 runner location is::

   C:\Program Files (x86)\Windows Kits\10\Testing\Runtimes\TAEF\x64\TE.exe

Keep the matching runtime files together, including ``TE.ProcessHost.exe``
and the framework DLLs. For a separate test machine, follow Microsoft's
`TAEF installation instructions
<https://learn.microsoft.com/windows-hardware/drivers/taef/getting-started>`_.
Run ``TE.exe`` directly from the complete x64 runtime using the current account.
Visual Studio Test Explorer requires a TAEF test adapter to run these DLLs.

Unattended test setup
---------------------

From the SDK's ``tools`` directory, run this once in PowerShell with
**Run as administrator**:

.. code-block:: powershell

   .\Configure-UnattendedTests.ps1 -InstallCertificate

The script saves the Windows Firewall notification flags and disables
listen notifications for all profiles. Windows protects these machine
settings. Packet filtering and network-access rules remain in effect.
A managed build agent can apply the equivalent notification policy.
Keep the printed backup path. To restore those flags, run:

.. code-block:: powershell

   .\Configure-UnattendedTests.ps1 -Restore -BackupFile <saved-json-path>

Both test modules check the active firewall notification policy before
execution. If that policy can display a prompt, module setup reports the
required configuration. To check all enabled profiles before a build job:

.. code-block:: powershell

   .\Configure-UnattendedTests.ps1 -Check

CRT diagnostics go to standard error and the TAEF log. Assertions and aborts
retain their failure results. Windows error reporting uses the process's
noninteractive reporting mode. Configure scoped firewall access rules for
external network peers separately.

The ``-InstallCertificate`` option creates or reuses one dedicated self-signed
ECDSA certificate with an exportable software key in ``CurrentUser\My``.
It sets ``LWMQ_TESTS_CERTIFICATE_SHA1`` for that terminal and prints the
thumbprint. For subsequent jobs, set it in the account that runs the tests:

.. code-block:: powershell

   $env:LWMQ_TESTS_CERTIFICATE_SHA1 = '<40-hex-digit-test-thumbprint>'

TLS and QUIC fixtures read the selected certificate and export in-memory
credentials. The installed certificate and its original key stay in place.
Keep this test certificate untrusted: the suite includes certificate-validation
rejection tests. Use a dedicated test account and keep its certificate separate
from production and EV signing identities.

Alternatively, ``LWMQ_TESTS_CREATE_CERTIFICATES=1`` selects temporary
in-memory credentials. Certificate-persistence regressions use ephemeral
keys. Transport imports can create owned temporary software-key
containers, and the tests also cover their cleanup. Fixture key acquisition
uses silent mode.

Discover and run
----------------

Open 64-bit PowerShell in the ``tools`` directory of the SDK. **For full
scenario coverage, use Run as administrator.** :doc:`permissions` lists the
protected operations and the necessary rights.

.. code:: powershell

   $Te = "${env:ProgramFiles(x86)}\Windows Kits\10\Testing\Runtimes\TAEF\x64\TE.exe"
   Remove-Item Env:TE_CMD -ErrorAction SilentlyContinue
   & $Te .\LwMQ.UnitTests.dll /list
   & $Te .\LwMQ.UnitTests.dll /logOutput:High
   & $Te .\LwMQ.ScenarioTests.dll /list
   & $Te .\LwMQ.ScenarioTests.dll /logOutput:High

``TE_CMD`` can append runner options. Clearing it selects the commands as
written. Discovery counts depend on the build: Debug builds include tests
for Debug-only APIs. Compare the summary with discovery from the same DLL.

To run selected scenarios, use a name filter::

   TE.exe LwMQ.ScenarioTests.dll /name:*Npipe*

To save output in a writable directory:

.. code:: powershell

   $Results = Join-Path $env:TEMP ('LwMQ-scenarios-' + [guid]::NewGuid().ToString('N'))
   New-Item -ItemType Directory -Path $Results | Out-Null
   & $Te .\LwMQ.ScenarioTests.dll /logOutput:High 2>&1 |
       Tee-Object -FilePath (Join-Path $Results 'scenarios.log')

Use ``/parallel`` to run eligible cases concurrently. Messaging tests use
per-test endpoints and method-level process isolation. Each peer pair shares
its selected address, including plain and RIO transport interoperability cases.

.. code-block:: powershell

   & $Te .\LwMQ.UnitTests.dll /parallel /logOutput:High
   & $Te .\LwMQ.ScenarioTests.dll /parallel /logOutput:High

Read the ``Total``, ``Passed``, ``Failed``, ``Blocked``, ``Not Run``, and
``Skipped`` counts. Each prerequisite skip includes its reason. Install or
configure the named prerequisite to exercise that path. For example, an
LLDP scenario reports a skip when its separately installed driver is absent.
The runtime and SDK installers leave LLDP driver installation to the operator.

Some scenarios launch an owned peer process, stop it, and start a replacement
to check recovery. Run the suite in a test environment and retain its logs
when investigating a failure. See the SDK's ``RunningTests.txt`` and
Microsoft's `TE.exe command options
<https://learn.microsoft.com/windows-hardware/drivers/taef/te-exe-command-line-parameters>`_
for more details. Use ``%LMQ_SDK_SYMBOLS%`` for the matching SDK PDBs, or the
symbol server at ``https://www.lwmq.net/symbols``.

QUIC certificate tests use the installed test certificate that
``LWMQ_TESTS_CERTIFICATE_SHA1`` selects, or the in-memory fixture that
``LWMQ_TESTS_CREATE_CERTIFICATES=1`` selects. Scenario tests report a skip
when this certificate prerequisite is missing.

Scenario prerequisites that are not met produce explicit skips with their
reasons. Some unit tests also print *INCONCLUSIVE* for an unavailable live
path. Check both test results and prerequisite messages before claiming full
transport coverage. In particular:

   - The PGM tests need the MSMQ *Multicasting Support* Windows feature, and the PGM sender tests need elevation.
   - The RDMA tests need an RDMA adapter with a NetworkDirect v2 provider.
   - The Hyper-V socket tests need Hyper-V sockets (``AF_HYPERV``) through the Hyper-V loopback.
   - The QUIC tests need ``msquic.dll``, which the LwMQ runtime setup installs (see :doc:`../transports/quic`), and Schannel with TLS 1.3. Select the dedicated test certificate or the in-memory fixture as described above.
   - The LLDP transport and probe need ``api-lwmq-lldp-1-0.sys`` installed and started: the ``lldp://`` transport, and the ``lldpprobe`` tool.
   - The ``xdp://`` transport needs the XDP for Windows runtime (the ``xdp`` driver) and administrator rights.

Language Projections
====================

See :doc:`rust`, :doc:`python`, and :doc:`csharp` for the language projections,
examples, ownership rules, and tests. Their source and the first-party
samples use the MIT license. The native runtime and SDK retain their
proprietary terms. See :doc:`licensing`.

.. seealso::

   * :doc:`getting-started` for compiling and running a first native program.
   * :doc:`cpp` for the C++20 wrappers that use the native SDK.
