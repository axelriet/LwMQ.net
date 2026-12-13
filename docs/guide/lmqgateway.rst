####################
LmqGateway Command
####################

``lwmq-gateway.exe`` connects LwMQ channels to an external protocol. A signed
adapter DLL carries the protocol. The program runs in a console or as an
own-process Windows service. One process serves one route with one adapter
instance. Run several processes for several routes.

A route has one or two LwMQ ports. Each port uses a one-to-one channel.

* ``-in`` receives LwMQ messages and passes them to the adapter, which sends
  them to the external side.
* ``-out`` sends the messages that the adapter receives from the external
  side to LwMQ peers.
* ``-inout`` serves both directions on one port.

Why a Gateway?
==============

.. figure:: /diagrams/guide-lmqgateway-route-directions.svg
   :alt: Gateway route directions. The input port sends LwMQ messages to the adapter. The output port carries data the adapter receives. A capable adapter can use both directions on one inout port.
   :width: 398px
   :figclass: lwmq-diagram

Use a gateway when an LwMQ application must exchange data with a system
that uses an external protocol. For example, a Windows test application can
publish measurements to an MQTT broker. The application uses its LwMQ
channel. The adapter handles the broker connection and maps the message to a
publication. A route adds one process to the message path.

Command-Line Options
====================

Use single-dash options. Quote a URI, a path, or a service name that contains
spaces. Use braced GUIDs.

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Option
     - Meaning
   * - ``-plugin PATH``
     - Path of the adapter DLL. See `Adapter DLL`_.
   * - ``-profile TEXT``
     - Text that describes the external side of the route. Each adapter
       defines its syntax.
   * - ``-in URI``
     - LwMQ port whose messages go to the adapter (receive only). Listens by
       default.
   * - ``-out URI``
     - LwMQ port that gets the messages from the adapter (send only). Listens
       by default.
   * - ``-inout URI``
     - One LwMQ port for both directions. Listens by default.
   * - ``-listen`` or ``-connect``
     - Override the role of the next port only.
   * - ``-keep LIST``
     - Frames of a message that the adapter gets: frame indexes from zero,
       separated by commas, in the order that the adapter gets them. The
       default is every frame. The gateway drops and counts the message if
       any listed index is outside its frame range.
   * - ``-insert INDEX VALUE``
     - Frame that the route puts in a message from the adapter, in front of
       frame INDEX. An index equal to the frame count puts the frame last.
       VALUE is ``text:CHARS`` or ``hex:DIGITS`` with at most 256 bytes.
       Repeat up to 8 times.
   * - ``-allow-peer VALUE``
     - External sender that the route accepts, as the adapter names it:
       ``text:CHARS`` or ``hex:DIGITS`` with 1 to 64 bytes. Repeat up to 16
       times. The route refuses a message from a sender that is not listed.
   * - ``-allow-any-peer``
     - Accept every external sender, also a message without a sender
       identity. A route with neither ``-allow-peer`` nor this option
       refuses every message from the adapter.
   * - ``-allow-offline-revocation``
     - Load the adapter DLL when the revocation status of the signing
       certificate chain cannot be determined. Without this option the
       gateway refuses the DLL.
   * - ``-max-payload BYTES``
     - Largest payload of a message in either direction. The default is the
       size of one LwMQ transport buffer (see ``-buffer-size``), reduced to
       what the transport of a port carries.
   * - ``-max-frames COUNT``
     - Largest frame count of a message, 1 to 64. The default is 16.
   * - ``-pending COUNT``
     - Messages that the adapter holds at a time, 1 to 64. The default is 1,
       which keeps the order strict.
   * - ``-queue COUNT``
     - Capacity of the LwMQ queues of the route. The default is 1024.
   * - ``-discard oldest|newest``
     - Message that a full receive queue of ``-in`` discards. The default is
       ``oldest``.
   * - ``-buffer-size BYTES``
     - Capacity of an LwMQ transport buffer. The default is 65536 bytes.
   * - ``-buffer-count COUNT``
     - Buffers of an LwMQ transport. The default is 8.
   * - ``-publish SERVICE-GUID``
     - Register the route with the locator as an instance of the service.
       See `Finding a Gateway`_.
   * - ``-locator ENDPOINT``
     - Locator endpoint. The default is the installed locator.
   * - ``-namespace GUID``
     - Locator namespace. The default is the first namespace of the locator.
   * - ``-service NAME``
     - With route options: save them as the configuration of the service
       NAME. Alone: run the service NAME with its saved configuration.
   * - ``-help``
     - Show the option list.

Use non-secret values in ``-profile``. Console runs expose the profile on
the command line. Service configuration stores the profile in the registry,
where accounts with read access to the key can see it.

A route needs ``-plugin`` and at least one of ``-in``, ``-out``, and
``-inout``. ``-keep`` applies to a route with ``-in`` or ``-inout``.
``-insert``, ``-allow-peer``, and ``-allow-any-peer`` apply to a route with
``-out`` or ``-inout``. A route that receives from the external side accepts a
sender only when ``-allow-peer`` lists it or ``-allow-any-peer`` is present.

Service Configuration
=====================

``LmqGateway -service "Name" -plugin PATH -in URI`` saves the route options in
``HKLM\Software\ARSD\LwMQ\LmqGateway\Name``. Writing the key needs an
elevated console (Run as administrator) or an account with write access to
the key. This step saves only the route configuration.

Register an own-process service with the Windows Service Control Manager.
Set its command line to the full path of ``lwmq-gateway.exe`` followed by
``-service "Name"``. Creating the service needs permission to create
services in the Service Control Manager. Use Run as administrator if
your account lacks delegated permission. The service account needs read
access to the registry key and access to the executable and adapter files.

Adapter DLL
===========

The adapter DLL has these properties:

* The file name extension is ``.dll``.
* The file carries a signature of LwMQ, or a counter-signature of LwMQ on a
  signature of the adapter author. The gateway accepts no other signer.
  A production gateway loads adapters from the ``LwMQ`` folder of the
  System32 folder only and requires a revocation result. The option
  ``-allow-offline-revocation`` permits an unavailable revocation result.
* The DLL imports only system DLLs. The gateway loads imports from the
  System32 folder only and checks the signature of the image again when it
  maps it.
* The Comments string of the version resource is ``LwMQ Gateway Adapter 1.0``. The
  gateway checks this string before it loads the DLL.
* The DLL exports ``LmqGetGatewayAdapter``.

The gateway refuses a DLL that does not meet one of these conditions and
reports the reason in the console. The header
``api-lwmq-gateway-plugin.h`` defines the adapter interface. It
compiles as C and as C++. The sample ``GatewayPlugin`` in the samples
repository writes a trace line for each call that the gateway makes and
serves as a test adapter. The ``-profile`` text of the sample selects the
trace file and the outcome that it reports.

Message Outcomes
================

For a message that goes to the adapter, the adapter reports one outcome:

.. list-table::
   :header-rows: 1
   :widths: 30 70

   * - Outcome
     - Meaning
   * - Local
     - The adapter accepted the message into its own queue.
   * - Protocol acknowledgement
     - The remote protocol confirmed the transfer.
   * - Application acknowledgement
     - The remote application confirmed the message.
   * - Retryable
     - The attempt failed for a temporary reason. The route submits the
       message again.
   * - Rejected
     - The message cannot be sent. The route counts and logs it and does not
       submit it again.
   * - Unknown
     - The adapter cannot tell the result. The route counts and logs it.

The adapter reports its state to the route as ready, recovering, or failed.
The route stops when the adapter reports failed. A failure inside an adapter
call that raises a structured exception makes the process stop with the
event ``0xC0001004`` of the source ``LmqGateway``.

Finding a Gateway
=================

An application finds a gateway as it finds any LwMQ service. A route started
with ``-publish SERVICE-GUID`` registers with the locator:

* The endpoint is the ``-in`` port, otherwise the ``-out`` port.
* Application flag bit 0 tells that the route accepts messages. Bit 1 tells
  that the route produces messages.
* The state is ready while the adapter is ready, draining while the adapter
  recovers, and stopped after a failure.

An application that sends to a protocol queries the locator for the service
GUID of that route, connects to the endpoint that the locator returns, and
posts messages. Gateways that share a service GUID form a pool. Registration
needs the publisher rights that the locator requires. See :doc:`locator`.

MQTT Publisher
==============

``lwmq-gateway-adapter-1-0-MQTT.dll`` publishes to an MQTT 3.1.1 broker over unencrypted
TCP. It sends no credentials. Use a trusted network with a broker endpoint
that accepts connections without credentials. Configure an ``-in`` port for
this adapter.

The adapter joins the bytes of the selected frames in order to form the
MQTT payload. Use ``-keep`` to select or reorder the frames. Define the
payload format with the subscriber.

Set the profile with semicolon-separated options:

.. list-table::
   :header-rows: 1

   * - Option
     - Meaning
   * - ``broker=HOST:PORT``
     - Required. Put brackets around a literal IPv6 address.
   * - ``topic=NAME``
     - Required. Use one topic name without wildcard characters.
   * - ``qos=0|1``
     - The default is 0. QoS 0 completes after the TCP write. QoS 1
       completes after the broker sends PUBACK. Use a separate application
       acknowledgement to confirm subscriber processing.
   * - ``retain``
     - Set the MQTT retain flag.
   * - ``client=ID``
     - Set a client identifier of 1 to 64 ASCII characters. By default the
       adapter generates an identifier for the route.
   * - ``keepalive=SEC``
     - Set the interval from 1 to 3600 seconds. The default is 60 seconds.

The adapter reconnects after a connection loss. A QoS 1 publication
awaiting PUBACK can complete with an unknown outcome if the connection ends.
A process restart clears pending publications.

.. _mqtt-broker-exercise:

Publish to an MQTT Broker
=========================

.. figure:: /diagrams/guide-lmqgateway-mqtt-publication.svg
   :alt: MQTT loopback tutorial. The LwMQ application sends a measurement to the gateway over local TCP. The adapter publishes it to the broker, and the subscriber displays the reading.
   :width: 251px
   :figclass: lwmq-diagram

Send one test reading from an LwMQ application to a local MQTT subscriber.
Use a fresh test broker or a topic with no retained publication. A
retained reading from an earlier run can appear when the subscriber
connects.

Obtain ``lwmq-gateway.exe`` and a signed ``lwmq-gateway-adapter-1-0-MQTT.dll`` from a build
or distribution that supplies both files. In the gateway directory,
check the adapter's signature in PowerShell:

.. code-block:: powershell

   Get-AuthenticodeSignature -LiteralPath .\lwmq-gateway-adapter-1-0-MQTT.dll |
       Select-Object Status, StatusMessage, SignerCertificate

Use a trusted signature and a signer allowed by the policy in
`Adapter DLL`_.

1. Start an MQTT 3.1.1 test broker on ``127.0.0.1:1883``. Allow connections
   without credentials on this loopback listener. Subscribe to
   ``lab/readings``. For example, use `mosquitto_sub <https://mosquitto.org/man/mosquitto_sub-1.html>`_:

   .. code-block:: console

      mosquitto_sub -h 127.0.0.1 -p 1883 -V mqttv311 -t lab/readings -q 1

2. From the directory with the gateway files, run this command in PowerShell.
   The example uses an available TCP port, ``5555``, for the LwMQ connection.

   .. code-block:: powershell

      .\lwmq-gateway.exe -plugin .\lwmq-gateway-adapter-1-0-MQTT.dll -in tcp://127.0.0.1:5555 -profile 'broker=127.0.0.1:1883;topic=lab/readings;qos=1'

3. Set up the Python projection as described in :doc:`getting-started`.
   Open a third PowerShell window at the sample repository root and run:

   .. code-block:: powershell

      .\.venv\Scripts\python.exe .\samples\Python\gateway_publish.py

   If you changed the gateway input port, pass ``-uri`` with the same
   endpoint. The sample opens a send-only channel with a 65536-byte
   transport buffer and posts a single UTF-8 frame.

4. Verify the publication in the subscriber window:

   .. code-block:: text

      temperature=23.5

   The sender reports when its LwMQ send queue drains. The subscriber's
   output confirms that it received the MQTT payload. The gateway's QoS 1
   result describes the broker's acknowledgment.

If the gateway reports ``0x800B0100``, check that you selected the signed
adapter file. For other signing errors, check the certificate settings in
`Adapter DLL`_. If the sender times out, check
that the gateway is listening on the same input URI. If the sender drains
and the subscriber prints nothing, check the broker address, gateway
diagnostics, and exact topic name.

Press Ctrl+C in the gateway window. In the route summary, look for
``1 protocol acknowledged`` if you sent one reading with QoS 1. Stop the
subscriber and the broker that you started for the exercise.

.. seealso::

   * :doc:`lmqswitch` for forwarding LwMQ buffers between transports.
   * :doc:`../transports/tcp` for the LwMQ side of the loopback MQTT example.
   * :ref:`deploy-mqtt-route` for a topic check and deployment evidence.
