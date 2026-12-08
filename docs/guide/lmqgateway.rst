####################
LmqGateway Command
####################

``LmqGateway.exe`` connects LwMQ channels to an external protocol. A signed
adapter DLL carries the protocol. The program runs in a console or as an
own-process Windows service. One process serves one route with one adapter
instance. Run several processes for several routes.

A route has one or two LwMQ ports:

* ``-in`` receives LwMQ messages and passes them to the adapter, which sends
  them to the external side.
* ``-out`` sends the messages that the adapter receives from the external
  side to LwMQ peers.
* ``-inout`` serves both directions on one port.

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
       default is every frame. A message that has none of the listed frames
       is dropped and counted.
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
   * - ``-allow-signer hex:SHA256``
     - Signing certificate that the adapter DLL may carry, as the SHA-256
       thumbprint (64 hexadecimal digits). Repeat up to 8 times. The
       signing certificate of ``LmqGateway.exe`` is allowed when the
       program is signed.
   * - ``-allow-any-signer``
     - Accept every trusted Authenticode signer of the adapter DLL.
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

The text of ``-profile`` is stored with the service configuration in the
registry, where every local account can read it, and appears on the command
line of a console run. Do not put a secret in it.

A route needs ``-plugin`` and at least one of ``-in``, ``-out``, and
``-inout``. ``-keep`` applies to a route with ``-in`` or ``-inout``.
``-insert``, ``-allow-peer``, and ``-allow-any-peer`` apply to a route with
``-out`` or ``-inout``. A route that receives from the external side accepts a
sender only when ``-allow-peer`` lists it or ``-allow-any-peer`` is present.

Service Configuration
=====================

``LmqGateway -service "Name" -plugin PATH -in URI`` saves the route options in
``HKLM\Software\ARSD\LwMQ\LmqGateway\Name``. Writing the key needs an
elevated console (Run as administrator) or an account that has write access to
the key. ``LmqGateway -service "Name"`` reads the key and runs the route. The
service account needs read access to the key.

Adapter DLL
===========

The adapter DLL has these properties:

* The file name extension is ``.lmq``.
* The file has an Authenticode signature with a trusted certificate chain.
  The revocation status of the chain must be available.
* The signing certificate is listed with ``-allow-signer`` or is the signing
  certificate of ``LmqGateway.exe``.
* The DLL imports only system DLLs. The gateway loads imports from the
  System32 folder only and checks the signature of the image again when it
  maps it.
* The Comments string of the version resource is
  ``LwMQ Gateway Plug-In Interface v1.0.0.0``.
* The DLL exports ``LmqGatewayGetAdapterApi``.

The gateway refuses a DLL that does not meet one of these conditions and
reports the reason in the console. The header
``api-lwmq-gateway-plugin.h`` of the SDK defines the adapter interface. It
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

Adapters in the SDK
===================

.. list-table::
   :header-rows: 1
   :widths: 20 80

   * - Adapter
     - Function
   * - ``LmqGatewayMqtt.lmq``
     - Publishes messages to an MQTT 3.1.1 broker over TCP with QoS 0 or 1.
       Profile: ``broker=HOST:PORT;topic=NAME;qos=0|1;retain;client=ID;keepalive=SEC``.
       The default client identifier is random for each route start.
       The adapter has no TLS support and sends no credentials.
