Deployment Tutorials
====================

Use a disposable lab to verify the route before you configure application
traffic. Install the signed runtime MSI on each Windows machine that runs
an endpoint. See :doc:`installation` and :doc:`compatibility`. Build the
samples with the matching SDK. See :doc:`samples`.

.. contents:: On this page
   :local:
   :depth: 1

.. _deploy-usb4-rdma:

Verify a USB4 RDMA Link for Local AI
------------------------------------

Use two Windows PCs to verify the raw-buffer path before you send tensor
data or other payloads between inference workers. A compatible inference
framework can split a model across the PCs and use their combined memory
and GPU compute.

1. Follow :ref:`rdma-over-usb4` to configure the Windows preview and
   NetworkDirect v2 provider on both PCs. Connect them with a USB4 cable,
   assign static IPv4 addresses on the same subnet, and verify the link
   with ``ndping``. This example uses ``192.168.10.1/30`` on the receiver
   and ``192.168.10.2/30`` on the sender.

2. Build ``TransportSwitch`` in x64 Release. On the receiver, use its
   USB4 interface address and a free port. Check that the Windows
   Firewall policy permits the connection on the USB4 interfaces.
   From the sample output directory, start the receiver first.

   .. code-block:: powershell

      .\TransportSwitch.exe -receive 'rdma://192.168.10.1:5613'

3. From the sample output directory on the sender, connect to the same
   address and port.

   .. code-block:: powershell

      .\TransportSwitch.exe -send 'rdma://192.168.10.1:5613'

4. Wait for ``100 buffers received and verified.`` on the receiver.
   Press Enter on the sender to close the connection.

Use that same descriptor with message channels when the workload needs
send queues and priorities. For example, put inference control messages
in a higher-priority queue than bulk payload messages. See :doc:`queues`
for the queue options and :doc:`tutorial-buffers-and-frames` for buffer
limits and ownership.

.. _deploy-windows-relay:

Run a Windows Service and Client
--------------------------------

Use LmqSwitch as a Windows service. One client sends 100 numbered raw
buffers to the service. A receiver checks the size and sequence number
of every buffer. Both TCP connections bind to loopback.

Use two free ports. The example uses 5611 for ingress and 5612 for
egress. Build ``TransportSwitch`` in the x64 Release configuration.
Run peer commands from its output directory in separate PowerShell
windows. Keep the service setup window open for cleanup.

1. Open PowerShell as administrator. This step creates an SCM service
   and writes its configuration under HKLM. Use a unique lab name.

   .. code-block:: powershell

      $Service = 'LwMQDocRelay-' + [guid]::NewGuid().ToString('N')
      $Switch = Join-Path $env:SystemRoot 'System32\LwMQ\lwmq-switch.exe'
      Get-Item -LiteralPath $Switch -ErrorAction Stop | Out-Null
      $Ingress = 'tcp://127.0.0.1:5611'
      $Egress = 'tcp://127.0.0.1:5612'
      & $Switch -service $Service -in $Ingress -out $Egress -buffer-size 256 -buffer-count 4
      if ($LASTEXITCODE -ne 0) { throw 'Failed to save the relay configuration.' }
      $Image = '"{0}" -service {1}' -f $Switch, $Service
      New-Service -Name $Service -BinaryPathName $Image -StartupType Manual -ErrorAction Stop

   This lab service uses the default LocalSystem account. For an
   application deployment, select a service account with access to the
   configuration and ports. See :doc:`permissions`.

2. Start the receiver in a peer window before you start the sender.

   .. code-block:: powershell

      .\TransportSwitch.exe -receive 'tcp://127.0.0.1:5612'

3. Start the service in the administrator window. Confirm that its
   status is Running.

   .. code-block:: powershell

      Start-Service -Name $Service -ErrorAction Stop
      Get-Service -Name $Service

4. Start the sender in the other peer window.

   .. code-block:: powershell

      .\TransportSwitch.exe -send 'tcp://127.0.0.1:5611'

   Wait for ``100 buffers received and verified.`` in the receiver
   window. Then press Enter in the sender window. The sender count
   reports its local sends. The receiver verifies the relay path.

5. Stop the service. Run the receiver again. It opens the egress listener,
   then reports ``Operation failed: 0x80070102`` after 30 seconds with
   no connection. Start the service and run both peers again to confirm
   recovery on the same configured endpoints.

   .. code-block:: powershell

      Stop-Service -Name $Service -ErrorAction Stop
      Get-Service -Name $Service

6. When the lab is complete, close the peers and remove the service and
   its saved configuration from the administrator window.

   .. code-block:: powershell

      Stop-Service -Name $Service -ErrorAction Stop
      sc.exe delete $Service
      if ($LASTEXITCODE -ne 0) { throw 'Failed to remove the lab service.' }
      $Config = Join-Path 'HKLM:\Software\ARSD\LwMQ\LmqSwitch' $Service
      Remove-Item -LiteralPath $Config -Recurse -ErrorAction Stop

   Run cleanup with the ``$Service`` variable from step 1. If SCM reports
   that the service is marked for deletion, close any Services window
   that holds it open.

For the port roles and service configuration contract, see
:doc:`lmqswitch`. If SCM reports a start failure or the receiver times out,
use :doc:`troubleshooting`.

.. _deploy-hyperv-loopback:

Verify Hyper-V Socket Loopback
------------------------------

Use a Windows host with working Hyper-V sockets. Build
``TransportSwitch`` as for the relay exercise. Run both peers from the
sample output directory in separate PowerShell windows. This path uses
one partition and needs no service registration.

1. In the receiver window, generate a service GUID, print the descriptor,
   and start the receiver:

   .. code-block:: powershell

      $LoopEndpoint = 'hvsocket://loopback:{0}' -f [guid]::NewGuid().ToString('B')
      $LoopEndpoint
      .\TransportSwitch.exe -receive $LoopEndpoint

2. In the sender window, set ``$LoopEndpoint`` to the exact descriptor
   that the receiver printed. Start the sender:

   .. code-block:: powershell

      .\TransportSwitch.exe -send $LoopEndpoint

   Check ``100 buffers received and verified.`` in the receiver window.
   Then press Enter in the sender window.

3. With the receiver closed, run the sender again. It exits with a
   failure after the buffer wait times out. Check for
   ``Operation failed: 0x80070102`` (``WAIT_TIMEOUT``).

4. Start the receiver again with the same descriptor and repeat the send.
   Check for all 100 buffers in the receiver window. Press Enter in the
   sender window once the receiver finishes.

Use the guest exercise to verify host registration, VM addressing, and
exchange across the VM boundary.

.. _deploy-isolated-worker:

Reach an Isolated Hyper-V Worker
--------------------------------

Send 100 numbered buffers from a Windows host to one Windows guest over
VMBus. Use a disposable guest that already has the runtime installed and
has no virtual network adapter. Use the Hyper-V console for guest access.
Copy the built ``TransportSwitch.exe`` sample into the lab guest through
your approved transfer path. Install the matching runtime on the guest
with its own MSI.

1. Open one host PowerShell window for the host steps. Use an account
   with Hyper-V management rights and permission to register the service
   in step 2. Use Run as administrator if that registry permission has
   not been delegated. Substitute your lab VM name.

   .. code-block:: powershell

      $VmName = 'LwMQLabWorker'
      $VmId = (Get-VM -Name $VmName -ErrorAction Stop).Id
      Get-VMNetworkAdapter -VMName $VmName

   For this exercise, the adapter query has no results. If it reports
   an adapter, select a guest prepared for the lab.

2. Use an elevated host PowerShell window, or an account with write
   access to the protected Hyper-V service registration key. Create a
   GUID for this exercise and register it.

   .. code-block:: powershell

      $LabService = [guid]::NewGuid().ToString('B')
      $GuestServices = 'HKLM:\SOFTWARE\Microsoft\Windows NT\CurrentVersion\Virtualization\GuestCommunicationServices'
      $LabKey = Join-Path $GuestServices $LabService
      New-Item -Path $LabKey -ErrorAction Stop | Out-Null
      New-ItemProperty -LiteralPath $LabKey -Name ElementName -PropertyType String -Value 'LwMQ documentation worker lab' -ErrorAction Stop | Out-Null
      $LabService

3. In the guest console, assign the printed GUID to ``$LabService``,
   including its braces. Start the listener from the sample directory.

   .. code-block:: powershell

      .\TransportSwitch.exe -receive ("hvsocket://*:{0}" -f $LabService)

4. On the host, use the same PowerShell window as steps 1 and 2. Change
   to the sample directory and start the sender.

   .. code-block:: powershell

      .\TransportSwitch.exe -send ("hvsocket://{0}:{1}" -f $VmId, $LabService)

   Check ``100 buffers received and verified.`` in the guest. Press
   Enter on the host after the guest finishes. The guest's result and
   its adapter configuration show that this exchange used the VMBus
   path. An application uses its own access controls and response
   protocol for work requests.

5. With the guest listener closed, start the host sender again. It
   reports a wait timeout if no matching peer opens within 30 seconds.
   Restart the guest listener and repeat step 4 to verify recovery.
   For a deployment, use a timeout appropriate to the workload and
   define the action to take when a worker fails to respond.

6. Close both peers. Remove only the registration created in step 2
   from the same authorized host window.

   .. code-block:: powershell

      Remove-Item -LiteralPath $LabKey -ErrorAction Stop

See :doc:`../transports/hvsocket` for the registered service and partition
address rules. To add fan-out from one host endpoint to several guests,
use :ref:`switch-ipc-vm-control`.

.. _deploy-mqtt-route:

Publish a Reading to MQTT
-------------------------

Follow :ref:`mqtt-broker-exercise` through the subscriber check. Use a
trusted signed adapter and a fresh topic or broker. The sender posts one
reading. The subscriber must print ``temperature=23.5`` for that run.
Keep the gateway and broker running for the topic check. Record the
artifact versions, broker topic, and subscriber output.

Change the subscriber to a different topic and repeat. The sender can
still drain its queue. Restore the configured topic and verify receipt
again. This exercise distinguishes local completion from the result the
subscriber observes. Stop the gateway and record the protocol
acknowledgment count from its route summary. The summary totals the
publications from the run. Stop the subscriber and test broker.

Record the Result
-----------------

For each lab, capture the runtime and SDK versions, the sample revision,
the endpoints and roles, the command output, and the result of the
failure and recovery steps. Keep credentials outside this record. Use
:doc:`verify-examples` for repeatable sample checks and a deployment
evidence checklist.
