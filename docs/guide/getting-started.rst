################
Getting Started
################

Send a two-frame message on one Windows machine. First run an in-process
example that prints the received frames. Then run a TCP exchange that
checks the bytes and timestamps at both ends. Choose Python for a
command-line walkthrough or build the native C++ sample.

.. contents:: On this page
   :local:
   :depth: 1

Before You Start
================

* Check the :doc:`Windows and hardware requirements <requirements>`.
* Install the :doc:`LwMQ SDK <sdk>`. It includes the runtime. Open a new
  terminal after installation.
* Clone the sample repository and run the commands from its root.

  .. code-block:: powershell

     git clone https://github.com/axelriet/LwMQ.net.git
     Set-Location LwMQ.net

Receive Two Frames in Python
============================

Use x64 CPython 3.13 or later. Install the projection in a virtual
environment so its dependencies stay with the example.

.. code-block:: powershell

   python -m venv .venv
   .\.venv\Scripts\python.exe -m pip install .\projections\Python
   .\.venv\Scripts\python.exe .\samples\Python\messages.py

Look for these lines:

.. code-block:: text

   image-viewer 42
   show image 42 0

The first frame contains the text ``image-viewer`` and the timestamp
value 42. The second contains ``show image 42`` and uses 0 for no
timestamp. The example uses two channels in one process. The receiver
opens first. Both channels use the same ``inproc://`` descriptor.
Each context manager releases its resource when the block ends.

.. figure:: /diagrams/guide-getting-started-first-message.svg
   :alt: Install the SDK, configure matching endpoints, then open the channels and exchange a message.
   :width: 267px
   :figclass: lwmq-diagram

Exchange Messages over TCP
==========================

Run the Python peer example in two PowerShell windows. Use the repository
root and the virtual environment from the previous step in both windows.
Choose a free loopback port. This example uses port 5555.

1. Start the server and wait for ``READY``.

   .. code-block:: powershell

      .\.venv\Scripts\python.exe .\samples\Python\peer.py server tcp://127.0.0.1:5555 messages

2. Start the client in the second window.

   .. code-block:: powershell

      .\.venv\Scripts\python.exe .\samples\Python\peer.py client tcp://127.0.0.1:5555 messages

3. Check for ``PASS 16 exchanges`` in both windows. The client sends two
   frames per request. The server checks the bytes and metadata and sends
   the message back. The client checks the reply. Both programs exit when
   the exchange is complete.

If the server cannot bind, try an unused port and change it in both
commands. If a receive times out, check that both windows used the same
address, port, and ``messages`` mode. A queued message and a complete
reply confirm different steps. See :doc:`reliability` for delivery and
recovery.

Run the Native Sample
=====================

Use the Visual Studio and WIL prerequisites in :doc:`samples`. Open
``samples/LwMQ.Samples.sln``, select **Release** and **x64**, and build the
``MultipartMessages`` project. From the repository root, run:

.. code-block:: powershell

   .\samples\bin\MultipartMessages\x64\Release\MultipartMessages.exe

The program prints two messages. Each has two frames and 42 payload bytes.

.. code-block:: text

   Message 1: 2 frames, 42 payload bytes.
     Frame 0: 8 bytes.
     Frame 1: 34 bytes.
   Message 2: 2 frames, 42 payload bytes.
     Frame 0: 8 bytes.
     Frame 1: 34 bytes.

The first frame contains a sequence number. The second refers to static
text. The sample posts the original message and a reference to it. The
receiver disposes of each received message after reading its frames.
Follow :doc:`tutorial-buffers-and-frames` to build a multipart exchange
and size its buffers.

Use the API in Your Program
===========================

For C or C++, add ``%LMQ_SDK_INCLUDE%`` to the compiler's include path and
``%LMQ_SDK_LIB%`` to the linker's library path. Include
``api-lwmq-messaging.h`` and link ``api-lwmq-messaging-1-0.lib``. Install the
matching :doc:`runtime <installation>` on each target machine.

Call :c:func:`LmqInitialize` before creating channels. Configure transports
and queue policies, then open the channels. Check each ``HRESULT``. A
successful post transfers the supplied message reference to the channel.
Release received messages after use. Close and destroy the channels, then
call :c:func:`LmqTerminate`.

.. seealso::

   * :doc:`messaging-lifecycle` for ownership, timeouts, and shutdown.
   * :doc:`channel-types` for choosing how many local ports to use.
   * :doc:`../transports/index` for choosing the communication path.
   * :doc:`coding-assistants` for complete examples by task.
