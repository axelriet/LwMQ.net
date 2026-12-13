Compatibility, Upgrades, and Rollback
=====================================

Record the versions and prerequisites for the application on each machine.
Use the package and projection versions from the deployment. A transport
descriptor selects a path. It does not select a runtime version.

.. contents:: On this page
   :local:
   :depth: 1

Select a Supported Baseline
---------------------------

.. list-table::
   :header-rows: 1
   :widths: 25 40 35

   * - Layer
     - Baseline
     - What to check
   * - Windows and processor
     - The current x64 packages target Windows 10, Windows 11, Windows
       Server 2022, and Windows Server 2025. Use AVX2 and AES-NI.
     - Check the specific Windows feature, driver, or network provider
       required by the transport. See :doc:`requirements`.
   * - Native SDK and runtime
     - Use the SDK and runtime from the same release as the initial
       application baseline.
     - Build against that SDK's headers and import libraries. Install
       the matching signed runtime package on each target.
   * - C++ projection
     - C++20 and the corresponding native SDK.
     - Check the projection's API surface and build instructions.
       See :doc:`cpp`.
   * - Python projection
     - x64 CPython 3.13 or later on Windows and the matching native runtime.
     - Verify the wrapper methods used by the application against the
       checked-out projection. See :doc:`python`.
   * - C# projection
     - .NET 8 or later on Windows x64 and the matching native runtime.
     - Check the projection and the deployment's native DLL discovery.
       See :doc:`csharp`.
   * - Rust projection
     - Rust 1.85 or later with the ``x86_64-pc-windows-msvc`` target and
       the SDK.
     - Check the crate's enabled features and API coverage.
       See :doc:`rust`.
   * - Transport peers
     - Compatible wire framing, directions, buffer sizes, and security
       settings for the selected path.
     - Check :doc:`../transports/transport-protocols` and the guide for
       that transport. Verify every pair of versions that will
       communicate during an upgrade.
   * - Gateway or switch plug-ins
     - A plug-in for the interface version that its host accepts.
     - Check interface, signature, allowed signer, and dependencies.
       See :doc:`lmqgateway` or :doc:`lmqswitch`.

Use the installed headers for native declarations and the corresponding
projection source for wrapper coverage. Use :doc:`../api/index` for
ownership and results. Check the selected package contents for tools and
adapters used by a deployment.

Record the Installed Versions
-----------------------------

Record the SDK and runtime MSI versions in your installation record.
On each target, record the messaging DLL version and the service
executable versions that the deployment uses. Use the following command
to read the version from the default messaging DLL location.

.. code-block:: powershell

   $MessagingDll = Join-Path $env:SystemRoot 'System32\api-lwmq-messaging-1-0.dll'
   (Get-Item -LiteralPath $MessagingDll -ErrorAction Stop).VersionInfo |
       Select-Object FileVersion, ProductVersion

If the application loads the runtime from a deployment-specific path,
record that path and version too. Record the projection release or source
revision that produced the application build.

Plan a Mixed-Version Window
---------------------------

List every pair of peers that can communicate during the change. Include
the reverse direction if clients and servers can upgrade in either
order. Check both the transport framing and the application payload.
For a locator or switch deployment, check directory links and payload
paths independently.

In staging, exercise each pair with the messages and options the
application uses. Verify a successful exchange, a peer disconnect and
reconnect, and any route or service registration on which the application
depends. Check that the older application can still read any persistent
data it must use after a rollback. Keep a backup of that data before
running the newer application against it.

If you cannot verify a mixed-version pair, schedule a coordinated
change for the affected path. Drain requests or stop accepting work
before you take it out of service.

Upgrade and Verify
------------------

1. Record the current package versions, application build, projection
   revision, service identities, and endpoint configuration. Keep the
   signed installers and application artifacts needed for recovery.
   Back up application data and service configuration under your
   deployment's access controls.
2. Rehearse the upgrade and rollback on a staging machine with the
   production prerequisites. Save the successful request and reply
   evidence for the original and replacement configurations.
3. Stop configured services and close applications that load the runtime.
   Apply the signed runtime installer on each target. Use the
   machine-specific installation rules in :doc:`installation`.
4. Start the services and applications. Check package and binary versions,
   endpoint access, and expected service registrations. Run the acceptance
   checks from :doc:`verify-examples` for the installed path.
5. Confirm that error and discard counters are consistent with the test.
   Resume traffic after the application exchange meets its acceptance
   criteria.

Roll Back a Failed Upgrade
--------------------------

Stop the affected clients and services. Use the package recovery procedure
that you verified in staging. Restore the prior application and compatible
configuration. Use the saved data if the older application needs the prior
data format. The runtime is shared, so check that the previous package can
serve every other application that shares it before removing or replacing
the installed runtime.

Repeat the request/reply test, discovery checks, and route checks with the
restored versions. Confirm that clients can resume work and that the
operator can account for requests interrupted by the change.
