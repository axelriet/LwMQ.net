################
LwMQ from Python
################

The Python projection provides ownership wrappers and ``ctypes`` bindings
for messaging, cache, storage/compression, hashing, files, and time. It loads
the native LwMQ runtime on Windows x64. Use 64-bit CPython 3.13 or later.
Install the LwMQ SDK to run the samples. The SDK installs the native
runtime. Use the matching LwMQ runtime installer on application target
systems.

Projection source, installation steps, and tests are in
`projections/Python <https://github.com/axelriet/LwMQ.net/tree/main/projections/Python>`_.
Install that directory with ``python -m pip install .``. Windows finds the
installed runtime in its system directory. See :doc:`requirements` and
:doc:`../transports/index` for deployment rules.

The modules cover messaging, raw buffers, caching, segmented caching,
persistent storage, compression, checksums, keys, authentication, file
utilities, and timing. ``lwmq.raw.NativeLibrary`` exposes the native declarations
included for these modules, including advanced callbacks, barriers, and control
functions. Match the projection's declarations to the SDK version in use.

Use context managers to close resources. A successful post transfers an
outgoing message; a failed post retains caller ownership. Received frames
are copied into Python-owned bytes before their native message is disposed.
Raw guards provide checked copy methods and return their native buffers
through the matching API. Native HRESULT failures raise ``LwMQError``;
successful statuses retain the distinction between ``S_OK`` and ``S_FALSE``.

For :doc:`../transports/ipc-direct`, use
``ChannelType.IPC_DIRECT_ONE_TO_ONE``, ``add_ipc_direct_transport``, and
one ``add_ipc_direct_sender`` per producer thread. Use one receiving
thread. ``visit_ipc_direct`` passes a read-only view and a timestamp to a
synchronous callback. Read bytes by index or decode fields with
``payload.unpack_from(format, offset)``. The view expires when the
callback returns and has no buffer interface. Keep channel operations
outside the callback. ``read_ipc_direct`` returns Python-owned bytes.
The transport guide lists the sample commands.

Open ``samples/LwMQ.Samples.sln`` with the Visual Studio Python workload.
Set ``LwMQ.Python.Samples`` as the startup project and select an x64
CPython 3.13 or later environment. The project starts ``messages.py``
with the local projection on its search path. To run IPC Direct,
right-click ``ipc_direct_one_sender.py`` or
``ipc_direct_eight_senders.py`` in Solution Explorer. Select
**Set as Startup Item** or **Set as Startup File**. Clear **Script
Arguments** in the project debug settings and press F5.

Run the in-process and two-process TCP examples in :doc:`getting-started`
to verify the projection and runtime. The :doc:`lmqgateway` tutorial uses
a separate send-only sample to publish one reading to a test MQTT broker.

Examples include in-process messages, raw TCP buffers, caches, persistent
values, compression, hashes, reusable or caller-owned CryptoAPI providers,
and elapsed intervals. The peer example exchanges messages or raw buffers
with another Python or C# process using a compatible transport.

The projection README gives the developer test commands for value layouts
and native operations.
The projection and its examples/tests use the MIT license. The native runtime
and SDK retain their proprietary terms; see :doc:`licensing`.

.. seealso::

   * :doc:`installation`
     for installing the Windows runtime used by the Python package.
   * :doc:`tutorial-buffers-and-frames`
     for the underlying message, frame, and buffer contracts.
