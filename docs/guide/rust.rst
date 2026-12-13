###############
LwMQ from Rust
###############

The `Rust projection <https://github.com/axelriet/LwMQ.net/tree/main/projections/Rust>`_
uses the native LwMQ runtime. It provides an ownership-oriented ``lwmq`` crate and
a ``lwmq-sys`` crate for the messaging, cache, storage/compression, hashing,
files, and time C APIs. The raw crate retains native names, constants,
structures, wire headers, callbacks, and HRESULT values.

Use Rust 1.85 or later with the ``x86_64-pc-windows-msvc`` target, the x64 MSVC
linker, and matching x64 LwMQ SDK import libraries and runtime DLLs. Bindings are
included in the repository, so consumer builds do not need Clang or the C headers.
See :doc:`sdk` for the SDK and :doc:`requirements` for runtime requirements.

The workspace README explains library and DLL discovery, Cargo features,
ownership, errors, and unsafe native calls. The examples cover messages, raw
buffers, byte and segmented caches, storage, compression, hashing, file hashes,
and time utilities. The file-hash API can reuse an owned CryptoAPI provider or
borrow a provider that the application already owns.

For :doc:`../transports/ipc-direct`, use ``ChannelType::IpcDirectOneToOne``
and one ``IpcDirectSender`` per producer thread. The unsafe transport
configuration requires a trusted peer. Use one receiver. Its
``read_ipc_direct`` visitor borrows the payload until the visitor returns.
The transport guide lists the commands.

The examples have a Cargo package under ``samples/Rust``. From that
directory, with the SDK and runtime paths configured, run:

.. code-block:: powershell

   cargo run --release --example messages
   cargo run --release --example raw_buffers

Run the projection tests from ``projections/Rust``:

.. code-block:: powershell

   cargo test --workspace --release
   cargo test --workspace --all-features --release

The ``runtime-tests`` feature turns on the native integration tests.
``--all-features`` includes it. These checks use local InProc, TCP, and
named-pipe paths. They do not cover every transport. Other transports keep
their Windows feature, driver, hardware, and access requirements. See
:doc:`permissions`.

Messages and raw buffers use separate ownership types. Posting consumes an
outgoing message on success. A posting error returns the message to the caller.
Received frame slices borrow their message. Raw-buffer guards borrow their
transport and return the buffer when disposed or dropped. Forwarding channels
retain the buffer-level routing described in :doc:`channel-types` and
:doc:`switch`.

Advanced callbacks, native allocation transfer, COM entries, static/external
frames, barriers, and transport controls are available through the unsafe raw
API. Follow the native lifetime and threading contracts. A Rust callback must
not unwind into native code.

Licensing
=========

The projection, examples, and tests use the MIT license. Both Rust crates
include the license text. The native runtime and SDK remain proprietary
and are installed separately. See :doc:`licensing`.

.. seealso::

   * :doc:`messaging-lifecycle`
     for the native resource and lifetime contracts behind the ownership
     wrappers.
