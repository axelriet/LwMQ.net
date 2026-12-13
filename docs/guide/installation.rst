############
Installation
############

LwMQ provides Windows Installer (MSI) packages for the SDK and runtime.
Use an elevated installation process or the organization's deployment system.

Installers
""""""""""

.. figure:: /diagrams/guide-installation-sdk-and-runtime.svg
   :alt: SDK and runtime installation. The development machine needs the SDK, which includes the runtime. A target machine uses the runtime MSI with the application.
   :width: 492px
   :figclass: lwmq-diagram

LwMQ has two MSIs: one for the SDK, and one for the redistributable
runtime components.

.. table::
   :width: 95%
   :widths: 33, 66
   :align: left

   ==================  =============================================
   Package Name        Description
   ==================  =============================================
   lwmq.sdk.setup.msi  Development files for applications using LwMQ
   ==================  =============================================

This MSI installation database deploys the development files (headers,
import libraries, Windows metadata, debug symbols, tests, and tools).
Get the MIT-licensed samples and language projections from the
`public repository <https://github.com/axelriet/LwMQ.net>`_.

The SDK *also* deploys the runtime components. As a result, the SDK alone
is sufficient for development and CI/CD build machines. Do not deploy the
SDK on production systems.

The SDK also includes the redistributable **lwmq.setup.msi** package.
The application, and in particular its setup system, can reference the
runtime from a well-known location and include it with the application.

.. table::
   :width: 95%
   :widths: 33, 66
   :align: left

   ==============  ==============================================
   Package Name    Description
   ==============  ==============================================
   lwmq.setup.msi  Runtime components for applications using LwMQ
   ==============  ==============================================

The runtime MSI installs the LwMQ runtime DLLs, the transport adapters for
QUIC, XDP, and LLDP (see :ref:`external-transport-adapters`), and the private
MsQuic DLL used by QUIC. Include the appropriate runtime version in the application's
deployment process. The SDK installer also installs these runtime components
on development machines.

Both packages place ``lwmq-switch.exe``, ``lwmq-locator.exe``, their guides, and
counter manifests in ``%SystemRoot%\System32\LwMQ``. They register the
hosts' Application Event Log sources and performance-counter descriptions.
Administrators create each required service and supply its deployment
configuration. See :doc:`lmqswitch` and :doc:`locator` for the SCM commands.
Stop configured services before replacing or removing these executables.

Windows Installer manages installed products, components, repair, and
upgrades. Do not assume that installing the runtime MSI records a dependency
for each application that uses it. The application's deployment system must
manage that dependency. Remove the shared runtime only when no installed
application needs it.

The XDP for Windows driver and the LwMQ LLDP protocol driver are separate
prerequisites. The runtime and SDK installers do not install them. The LLDP
kernel driver remains a separate driver installation. See :doc:`../transports/xdp`
and :doc:`../transports/lldp` for setup. TLS and QUIC servers also need a
certificate and access to its private key.

System administrators can also deploy the runtime package with their
standard fleet update and maintenance process, for example with
`Microsoft Configuration Manager`_ or another endpoint management system
that runs the installer on each target machine. A system image or
application layer that contains the runtime must follow the rules in
:ref:`machine-specific-installation`.

.. _Microsoft Configuration Manager: https://learn.microsoft.com/en-us/intune/configmgr/

Check the package's digital signature and publisher before installation.

.. _machine-specific-installation:

Machine-specific installation
"""""""""""""""""""""""""""""

.. important::

   The runtime installer performs a machine-specific installation: it adapts
   the installed LwMQ binaries to the processor of the target machine. The
   SDK installer installs the runtime components in the same way.

   Do not copy the installed LwMQ binaries to other machines, and do not
   redistribute them. Always deploy the LwMQ runtime with the official,
   digitally signed runtime installer, **lwmq.setup.msi**.

Run the runtime installer on each target machine. This is the preferred
deployment method in all cases.

There is one exception. An OS image that is deployed only on machines with
one processor family can get its runtime layer from one machine of that
family: run the runtime installer on that machine, produce the baseline
layer of the image from it, and replicate the image only to machines that
have identical processors. Do not deploy such an image on machines with
other processors. When the target machines do not all have identical
processors, run the runtime installer on each target machine.

The installer adapts the binaries when it installs or reinstalls them. A
machine can lose processor features after the installation, for example a
virtual machine that moves to a host with an older processor. On such a
machine, a normal repair keeps the installed binaries. Run a full repair,
which reinstalls all files, to adapt the binaries to the new processor:

.. code-block:: powershell

   msiexec.exe /fa lwmq.setup.msi

.. seealso::

   * :doc:`compatibility` for choosing versions and planning upgrade or rollback.
   * :doc:`deployment-labs` for verifying an installed path with test traffic.
   * :doc:`requirements` for the Windows and hardware prerequisites.
   * :doc:`permissions`
     for installation rights and the rights of the account that runs the
     service.
