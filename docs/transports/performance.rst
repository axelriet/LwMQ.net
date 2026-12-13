****************************
Transport Performance Tuning
****************************

Choose settings for the application's payloads, traffic pattern, and resource
budget. Measure in Release. Keep a record of the configuration and change one
setting at a time. Compare throughput, latency distribution, CPU use, memory,
errors, and loss under steady traffic, bursts, idle periods, and slow receivers.

Application Settings
====================

* Query ``LmqQueryTransportBufferLimits()`` before selecting buffer sizes and
  counts. Keep space for message and transport metadata. Give receivers
  capacity for the buffers that senders use.
* Experiment with send and receive buffer counts. More buffers can absorb
  bursts and keep work in flight. They also consume memory and can increase
  queued work. RIO and RDMA paths have registration and provider resource costs.
* Select send-queue capacity, producer type, tags, and priority for each traffic
  class. Use bounded policies when the application needs a defined queue limit.
  Track payload memory as well as entry counts. See :doc:`../guide/queues`.
* Compare small messages with application-level batches where latency permits.
  Measure complete application work. ``LmqFlushChannel()`` waits for local
  handover to transports; use application replies to measure peer processing.
* Return raw buffers promptly and check disposal results. Follow the IPC
  validity rules when disposal returns ``S_FALSE``. See :doc:`../api/messaging`.
* Compare channel worker placement with the default scheduler behavior when
  CPU or NUMA placement affects the workload. ``LmqChannelControl()`` exposes
  service-thread ideal-processor and group-affinity controls. Include other
  applications and VM workloads in the assessment.

.. _tcp-dctcp-tuning:

TCP, DCTCP, and ECN
===================

Data Center TCP (DCTCP) uses Explicit Congestion Notification (ECN) feedback to
adjust TCP sending under congestion. On a configured data-center path, it can
reduce queueing delay. Configure compatible endpoints and ECN marking on the
network switches along that path. Coordinate marking thresholds and traffic
classes with the network operator. RFC 8257 describes DCTCP deployment and
traffic-separation requirements; include competing flows in the assessment.

This tuning applies to :doc:`tcp`, :doc:`tcp+rio`, :doc:`tls`, :doc:`tls+rio`,
:doc:`ws`, and :doc:`wss`. These transports use Windows TCP. RIO changes
the I/O API. The connection continues to use the TCP stack.

First inspect the local settings and existing filters:

.. code:: powershell

   Get-NetTCPSetting -SettingName Datacenter |
       Select-Object SettingName, CongestionProvider, EcnCapability
   Get-NetTransportFilter

The template name selects a set of settings. Check that its congestion provider
is DCTCP and that ECN is enabled. Windows versions and administrator policies
can supply different defaults, including CUBIC. The fields that can be changed
also depend on the Windows version. ``Set-NetTCPSetting`` documents those limits.
On systems that permit these changes, an administrator can prepare a custom
template with:

.. code:: powershell

   Set-NetTCPSetting -SettingName DatacenterCustom `
       -CongestionProvider DCTCP -EcnCapability Enabled

Run configuration commands from PowerShell with **Run as administrator**.
They change protected, machine-wide TCP policy. Record the prior template
settings before changing them. Coordinate changes with the network operator.

For example, after verifying the ``Datacenter`` template, this filter selects
it for connections to peers in ``10.0.0.0/24``:

.. code:: powershell

   $LwMqTcpFilter = New-NetTransportFilter -SettingName Datacenter `
       -DestinationPrefix 10.0.0.0/24 -ErrorAction Stop

Use ``-SettingName DatacenterCustom`` when selecting the prepared custom
template. Inspect existing filters first and choose a scope that matches the
test. Port-range parameters can narrow that scope. The filter affects matching
TCP applications on the machine. Reconnect the test endpoints to assess new
connections. Verify the effective connection settings and ECN behavior with
Windows diagnostics or packet capture.

After the experiment, remove the filter created in that PowerShell session:

.. code:: powershell

   if ($null -ne $LwMqTcpFilter) {
       $LwMqTcpFilter | Remove-NetTransportFilter -Confirm:$false -ErrorAction Stop
   }

Restore any template settings that the experiment changed. Retain existing
filters owned by other applications or administrators.

See `New-NetTransportFilter`_, `Set-NetTCPSetting`_,
`Remove-NetTransportFilter`_, and `RFC 8257`_.

Network Adapter and Fabric Settings
===================================

For network transports, assess the settings that the selected adapter, driver,
and Windows version support:

* Receive Side Scaling (RSS), receive-queue count, and processor placement.
* Interrupt moderation: compare its CPU cost and latency under the target load.
* Checksum and segmentation offloads, using the vendor's recommended baseline.
* Receive resources and ring sizes. Monitor drops and memory use.
* MTU, with the same value along the path. UDP payloads that need IP
  fragmentation increase the risk of loss. Query adapter limits and keep
  space for all headers.
* NIC, CPU, and memory placement on NUMA systems, including VM placement.

Use `Microsoft's network adapter tuning guide`_ and the hardware vendor's
instructions. Retain a known working configuration and compare each change
under load. Administrator rights are needed to change protected adapter,
driver, QoS, and switch configuration. Such changes can interrupt other traffic.

Data Center Bridging and RDMA
=============================

Data Center Bridging (DCB) supplies Ethernet traffic-class controls. Priority-based
Flow Control (PFC) pauses traffic by priority. Enhanced Transmission Selection
(ETS) allocates link bandwidth among traffic classes. DCB Exchange (DCBX)
exchanges configuration between adjacent devices. These controls can help manage
shared Ethernet fabrics, especially RoCE deployments that use them.

For RoCEv2, follow the congestion-control and flow-control instructions of
the adapter and switch vendors. ECN and Data Center Quantized Congestion
Notification (DCQCN) can control RoCE sending when congestion occurs.
Apply the same priority mappings and any necessary PFC/ETS settings on all
endpoints and on the fabric. Monitor congestion, pause, discard, and retry
counters when you test mixed traffic. Pause traffic and bandwidth
allocation have an effect on other users of the same links.

For iWARP, use the adapter/provider's TCP and RDMA settings. For InfiniBand,
use its fabric-management and congestion controls. Verify the scope of Windows
TCP settings with the RDMA vendor; hardware-offloaded paths have their own
configuration. The selected provider determines the effective RDMA path.

DCB configuration belongs to the network administrator's Windows, adapter, and
switch tools. The LwMQ LLDP transport carries application traffic through its
separate driver; use the network vendor's tools to administer DCBX.

See `Microsoft's DCB overview`_ and `NVIDIA's Ethernet and RoCE configuration guide`_.

.. _New-NetTransportFilter: https://learn.microsoft.com/en-us/powershell/module/nettcpip/new-nettransportfilter
.. _Set-NetTCPSetting: https://learn.microsoft.com/en-us/powershell/module/nettcpip/set-nettcpsetting
.. _Remove-NetTransportFilter: https://learn.microsoft.com/en-us/powershell/module/nettcpip/remove-nettransportfilter
.. _RFC 8257: https://datatracker.ietf.org/doc/html/rfc8257
.. _Microsoft's network adapter tuning guide: https://learn.microsoft.com/en-us/windows-server/networking/technologies/network-subsystem/net-sub-performance-tuning-nics
.. _Microsoft's DCB overview: https://learn.microsoft.com/en-us/windows-hardware/drivers/network/overview-of-data-center-bridging
.. _NVIDIA's Ethernet and RoCE configuration guide: https://networking-docs.nvidia.com/winof2driverum/251050020/ethernet-network

.. seealso::

   * :doc:`../guide/performance`
     for choosing what to measure before tuning an adapter or transport.
