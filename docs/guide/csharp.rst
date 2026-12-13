##############
LwMQ from C#
##############

The C# projection provides .NET ownership wrappers and unsafe bindings for
messaging, cache, storage/compression, hashing, files, and time. It targets
.NET 8 or later on Windows x64. Install the LwMQ SDK to build and run the
samples. The SDK installs the native runtime. Use the matching LwMQ runtime
installer on application target systems.

Projection source, build instructions, and tests are in
`projections/CSharp <https://github.com/axelriet/LwMQ.net/tree/main/projections/CSharp>`_.
Reference ``src/LwMQ/LwMQ.csproj`` or build a local NuGet package. Use an x64
application and a verified 64-bit MSBuild process. Keep analyzers enabled.
Windows finds the installed runtime in its system directory.
See :doc:`requirements` for deployment.

The ``LwMQ`` namespace covers messaging, raw buffers, caches, persistent
storage, compression, checksums, keys, authentication, file utilities, and
timing. ``LwMQ.Interop.NativeMethods`` exposes the native declarations included
for these modules, including advanced callbacks, barriers, and control functions.
Match those declarations to the SDK version in use. Unsafe calls retain
the native alignment, callback-lifetime, ownership, and capacity contracts.

Use ``using`` or ``Dispose`` for deterministic cleanup. Owned native handles
use matching release functions. Channels and messages retain native runtime
initialization for their lifetime. Successful posting transfers a message;
failed posting leaves it owned. Received frames are copied into managed
arrays before native disposal. Raw buffer guards expose checked copy methods.
``LwMQException.HResult`` preserves the native failure code. ``Status``
retains successful native results such as ``S_FALSE``.

For :doc:`../transports/ipc-direct`, use ``ChannelType.IpcDirectOneToOne``,
``AddIpcDirectTransport``, and one ``AddIpcDirectSender`` per producer
thread. Use one receiving thread. ``VisitIpcDirect`` passes a scoped
``ReadOnlySpan<byte>`` and a timestamp to a synchronous callback. Read the
span inside the callback. Keep channel operations outside the callback.
``ReadIpcDirect`` returns a managed copy. The transport guide lists the
sample commands.

The sample project is in ``samples/CSharp/LwMQ.Examples``. Build the
x64 ``LwMQ.Samples.sln`` solution. Set ``LwMQ.Examples`` as the startup
project. Select ``Messages``, ``IPC Direct - 1 Sender``, or
``IPC Direct - 8 Senders`` in the launch profile list. Press F5.
The Release executable is in
``samples/bin/LwMQ.Examples/x64/Release/net8.0-windows``.

The examples cover eight API areas and include a two-process peer for
messages or raw buffers. The peer can communicate with the Python peer
through a compatible transport. File hashing can reuse an owned provider
or borrow an existing compatible CryptoAPI provider without releasing it.

The dependency-free test executable checks layouts, exports, callback ABI,
resource ownership, concurrency, data operations, and raw buffers.
The projection README gives the developer test commands.
A failure produces a nonzero exit code. The projection, examples, and tests use the MIT license;
the native runtime and SDK retain their proprietary terms. See :doc:`licensing`.

.. seealso::

   * :doc:`installation` for deploying the native runtime on target machines.
   * :doc:`messaging-lifecycle` for message ownership and channel shutdown.
