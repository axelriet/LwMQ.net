##############
LwMQ for C++20
##############

The `C++ projection <https://github.com/axelriet/LwMQ.net/tree/main/projections/Cpp>`_
provides one header for each published LwMQ SDK header, except the plug-in
header ``api-lwmq-gateway-plugin.h``, which
plug-in DLLs include directly. Add ``projections/Cpp/include`` and the installed SDK include directory to the
include path. Add the matching native import libraries to the library
search path and use the matching runtime DLLs. The SDK headers select
the import libraries.

The x64 ``CppProjection`` project in :doc:`samples` builds the samples
with MSVC v145 and code analysis. Its files are in ``samples/Cpp``.

Functions and Ownership
=======================

Each ``.hpp`` includes the matching ``.h``. In the subject namespace,
call the function name without its ``Lmq`` prefix. For example,
``lwmq::messaging::PostMessage`` takes the native parameters. HRESULT
adapters throw ``lwmq::Error`` on failure. ``Error::Status()`` returns the
original HRESULT. Success values such as ``S_FALSE`` are preserved.
BOOL, numeric, and void functions retain their native results.

.. figure:: /diagrams/guide-cpp-01.svg
   :alt: Functions and Ownership. A C++20 application calls the published C declarations through wrapper objects. The projection exposes results as statuses or exceptions.
   :width: 1136px
   :figclass: lwmq-diagram

Use move-only owners for native handles. ``Get()`` borrows the handle.
``Put()`` closes the current resource and supplies an output pointer for
a new resource. ``Release()`` transfers cleanup to the caller. Use explicit
close or disposal when the application must check the result. A destructor
reports cleanup failures to the Windows debug output.

Create a messaging ``Runtime`` before channels and messages. Owners retain
the runtime reference. Senders, transports, and raw buffers keep their
channel alive. Use one receive thread per IPC Direct channel and one send
queue per producer thread. Keep channel operations outside its IPC Direct
visitor. A visitor's span is valid during the call. A received message's
frame spans are valid while the message remains owned.

A successful post transfers its message or barrier. A failed post leaves
ownership with the caller. Complete raw buffer operations before explicitly
closing a channel. Check the result of disposing a received raw IPC buffer
before using data derived from it. See :doc:`../api/messaging`.

Headers and Samples
===================

.. list-table::
   :header-rows: 1

   * - Projection header
     - Namespace
     - Sample
   * - ``api-lwmq-common.hpp``
     - ``lwmq``
     - HRESULT exceptions and handle ownership.
   * - ``api-lwmq-cache.hpp``
     - ``lwmq::cache``
     - Insert and read a byte cache entry.
   * - ``api-lwmq-segmented-cache.hpp``
     - ``lwmq::segmented_cache``
     - Insert and read an entry in a four-segment cache.
   * - ``api-lwmq-files.hpp``
     - ``lwmq::files``
     - Query an existing file's size.
   * - ``api-lwmq-hash.hpp``
     - ``lwmq::hash``
     - Generate a key, compute CRC-32, and verify authentication.
   * - ``api-lwmq-storage.hpp``
     - ``lwmq::storage``
     - Compress bytes and reopen a key-value store.
   * - ``api-lwmq-time.hpp``
     - ``lwmq::time``
     - Report elapsed time as a C++ duration.
   * - ``api-lwmq-messaging.hpp``
     - ``lwmq::messaging``
     - In-process multipart messages, named-pipe raw buffers, and IPC Direct.
   * - ``api-lwmq-messaging-wireformat.hpp``
     - ``lwmq::wire``
     - Identify a published message-segment type.
   * - ``api-lwmq-routing.hpp``
     - ``lwmq::routing``
     - Build a routing envelope with the published layout.
   * - ``api-lwmq-locator.hpp``
     - ``lwmq::locator``
     - Parse a route envelope or query a running locator.

Run ``CppProjection.exe`` without arguments for the self-contained samples.
Use these modes to supply an existing file, a writable store path, or the
local endpoint of a running locator.

.. code:: powershell

   .\CppProjection.exe -file C:\data\input.bin
   .\CppProjection.exe -store C:\data\sample.lmdb
   .\CppProjection.exe -locator LwMQ.Locator

The store example adds an entry to the selected store. The locator example
lists a service count from a snapshot. See :doc:`locator` for setup.

Run the IPC Direct peers in separate terminals under the same Windows account
and session. Start the second peer within 15 seconds. The
:doc:`../transports/ipc-direct` guide shows both topologies.

.. code:: powershell

   .\CppProjection.exe -receive direct-one
   .\CppProjection.exe -send direct-one

Use ``-receive-many direct-eight`` and ``-send-many direct-eight`` for eight
producer threads. The receiver checks 128 messages per producer in queue
order and acknowledges the total.

.. seealso::

   * :doc:`getting-started`
     for the native SDK, headers, and import libraries that the projection
     uses.
   * :doc:`messaging-lifecycle`
     for the native ownership rules that the wrapper follows.
