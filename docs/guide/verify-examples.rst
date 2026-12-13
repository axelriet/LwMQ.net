Verify the Tutorial Examples
============================

Run the examples with the SDK and runtime artifacts your application
will use. Keep repeatable sample checks separate from checks that need
your service accounts, VMs, network, or certificates. A sample check
proves the behavior of its test path.

Run the Workstation Checks
--------------------------

Install the matching SDK on a Windows x64 test machine. Build the native
samples as described in :doc:`samples`, using x64 Release. Create the
Python environment in :doc:`getting-started`. Run the script from the
repository root.

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\verify_tutorials.py

The script runs eight native samples and two Python examples. It checks the
exit code and expected output for each. These checks cover frame
boundaries, receive-queue overflow, cache callbacks and expiry,
compression round trips, and rejection of a modified payload. The
:doc:`barrier-tutorials` checks cover local handoff, one-shot and periodic
timers, callback execution, and release across two send queues. A missing
sample, timeout, failed result, or missing expected output makes the
script exit with a nonzero code.

Pass ``-bin`` if your build uses a different sample output root. Keep the
``NAME\x64\Release\NAME.exe`` layout below that root. The examples use the
runtime that the application and projection load on the test machine.

Run the Loopback Checks
-----------------------

Use a Windows lab machine with firewall listener notifications disabled
on enabled profiles. The verification script checks this setting before
opening a TCP test endpoint and leaves the policy in place.

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\samples\verify_tutorials.py -suite all

Use ``-suite loopback`` to run only the Python TCP test. The script chooses
a loopback port for that run. It starts two peers and requires both to
report ``PASS 16 exchanges``. Those peers check the received bytes,
frame count, and timestamp. The script stops its server process if the
client or the verification fails.

Run the Advanced Barrier Labs
-----------------------------

On a host with a Direct3D 12 adapter, run the three scenarios in
:doc:`barrier-labs`. The suite requires the GPU fence and readback, verified
file bytes and a write failure, and checkpoint release across two worker
processes.

.. code-block:: powershell

   .\.venv\Scripts\python.exe .\sampleserify_tutorials.py -suite barrier-labs

The lab suite uses in-process and same-host IPC channels. Use
``-suite all`` for the workstation and TCP loopback checks.

Verify the Deployment
---------------------

Run the checks that apply to your deployment after installation or
upgrade. Repeat them after rollback. Record the result from the final
receiver or application as well as the sender's local status.

.. list-table::
   :header-rows: 1
   :widths: 32 68

   * - Path
     - Evidence to keep
   * - :ref:`deploy-windows-relay`
     - SCM state, service account, both configured ports, 100 verified
       buffers at the receiver, and the stopped-service and restart results.
   * - :ref:`deploy-hyperv-loopback`
     - Verified buffer counts before and after restarting the receiver,
       plus the timeout result with the listener closed.
   * - :ref:`deploy-isolated-worker`
     - Host and VM identifiers, test service GUID, guest adapter check,
       100 verified buffers in the guest, and the timeout and recovery
       results.
   * - :ref:`deploy-mqtt-route`
     - Gateway and signed adapter versions, broker topic, the gateway's
       publication outcome, and the subscriber's received reading.
   * - :ref:`peer-recovery-exercise`
     - Initial and recovered receipt checks, the resume time, and the
       count of posts from the disconnect period that reached the peer.

For a release record, include the runtime and SDK package versions,
sample source revision, projection versions in use, Windows version,
test commands, and output. Record which paths you exercised. Store
diagnostic data under the deployment's data-handling rules.
