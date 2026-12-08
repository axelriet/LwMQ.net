# LwMQ for Python

This projection provides Python ownership wrappers and `ctypes` bindings for
messaging, cache, storage/compression, hashing, files, and time. It loads the
installed LwMQ runtime.

## Requirements and installation

Use 64-bit CPython 3.13 or later on Windows x64. Install the LwMQ SDK to run
the samples. The SDK installs the native runtime. Use the matching LwMQ runtime
installer on application target systems. See the [public documentation](https://www.lwmq.net)
for OS and transport requirements. This package has no third-party runtime
Python dependencies. Building the package uses setuptools.

From this folder:

```powershell
py -3.13 -m pip install .
py -3.13 ..\..\samples\Python\messages.py
```

Windows finds the installed runtime in its system directory. The projection
loads only the components used by the application. A missing DLL, dependency,
or export raises an error. To test a specific native build, pass its trusted
absolute directory to `raw.NativeLibrary(directory)` and pass the resulting
library to a wrapper with `library=`.

## API areas

| Module | Python interface |
| --- | --- |
| `messaging` | `Runtime`, `Channel`, `Message`, `Sender`, raw `Transport` and `RawBuffer` |
| `cache` | `Cache`, `SegmentedCache`, `CacheOptions` |
| `storage` | `Store`, `StoreOptions` |
| `compression` | `CompressedData`, `Workspace`, bounded `decompress` |
| `hashing` | CRCs, hashes, encodings, keys, `ProtectedKey`, `HmacContext` |
| `files` | file size, cleanup, file hashes, `CryptoProvider` |
| `time` | native ticks and elapsed intervals |
| `locator` | `Locator`, `ServiceQuery`, `Route`, `ServiceInfo`, `Guid`: connections, registrations, queries, routes, routing envelopes, and routed messages |
| `raw` | all published native exports, constants, layouts, callbacks, and checked sizing helpers |

Channel types represent 1:1, 1:n, n:1, and n:m for messages and raw buffers.
Channels can combine different transport protocols or multiple instances of the
same protocol. The native API checks topology and transport constraints at open.
Configure all transports and queues before opening a channel. A transport role
can override the channel's connection role. Directions refer to the channel.

```python
from lwmq.messaging import Channel, Direction, Message, Role, Runtime, TransportOptions

with Runtime() as runtime, Channel(runtime) as listener, Channel(runtime) as client:
    uri = "inproc://image-viewer"
    listener.add_transport(uri, TransportOptions.in_process(Direction.RECEIVE))
    client.add_transport(uri, TransportOptions.in_process(Direction.SEND))
    sender = client.add_sender()
    listener.open(Role.SERVER)
    client.open(Role.CLIENT, receive=False)
    with Message(runtime) as command:
        command.append(b"viewer-42")
        command.append(b"show image 123")
        sender.post(command)
    client.flush(5)
    print(listener.receive(5).frames[1].data)
```

## IPC Direct

Create a `Channel` with `ChannelType.IPC_DIRECT_ONE_TO_ONE`. Use
`add_ipc_direct_transport` with a trusted peer and call
`add_ipc_direct_sender` once per producing thread. `IpcDirectSender.write`
publishes one frame synchronously. `Channel.visit_ipc_direct` passes a
read-only `BorrowedIpcDirectPayload` and timestamp to a synchronous visitor.
Use `len(payload)`, integer indexing, or `payload.unpack_from(format, offset)`
to inspect the shared payload. The view expires when the visitor returns
and has no buffer interface. Use `bytes(payload)` inside the visitor to keep
a copy. Keep channel operations outside the visitor.
`Channel.read_ipc_direct` and `Channel.receive` return owned copies.
Use one receive thread per IPC Direct channel.

See the [one- and eight-producer run commands](../README.md#ipc-direct-examples).

## Ownership, concurrency, and errors

- Use context managers or `close()`. Finalizers provide fallback cleanup; they
  do not replace orderly shutdown. Channels and unposted messages retain native
  runtime initialization even after their `Runtime` owner is closed.
- Append copies input bytes. A successful post transfers the native message;
  subsequent use raises an error. A failed post leaves it owned and retryable.
  Received frames are Python-owned `bytes`; the native receive allocation is
  disposed before `receive()` returns. `to_message(runtime)` creates an outgoing copy.
- Raw guards use `write()` and `read()` copies. No unmanaged memoryview escapes
  a guard. Only initialized bytes can be sent. Return every guard before closing
  its channel. Send and receive access are serialized separately per transport.
  `read()` disposes the receive buffer and rejects bytes if native disposal
  reports `S_FALSE`. `close()` returns that status for callers that need it.
- Cache handles and multiproducer send queues can be shared by threads. Receive,
  store, compression workspace, key, and authentication operations are serialized
  where needed. Closing an object with an active native call raises an error.
  Use finite timeouts and join worker threads before closing their channel.
- Timeouts are seconds: `0` polls; `None` requests the native infinite wait.
  A bounded send queue without a discard policy can wait for capacity. Unbounded
  or discard send queues require `timeout=0`. Bounded receive queues need an
  explicit discard policy.
- `LwMQError.hresult` retains the unsigned native HRESULT. `is_timeout` identifies
  the native wait timeout. Successful statuses retain `S_OK` versus `S_FALSE`.
  Python validation errors use `ValueError` or `OverflowError`.
- Keys and native authentication contexts use explicitly aligned native storage.
  Protected storage is erased on close. Managed key copies cannot be reliably
  erased. The native HMAC-named API uses LwMQ authentication, **not standard HMAC**.

File hashes can use an owned reusable provider or an existing compatible
caller-owned CryptoAPI provider. Passing a numeric `HCRYPTPROV` borrows it and
never releases it; the caller must keep it live for the whole call.

```python
from lwmq.files import CryptoProvider, hash_file

with CryptoProvider() as provider:
    digest, size = provider.hash("frame.bin")
    other, _ = hash_file("frame.bin", provider=provider)
    borrowed, _ = hash_file("frame.bin", provider=provider.handle)
    assert other == borrowed == digest
```

The raw interface retains C names and HRESULTs and does not enforce native
preconditions. It includes advanced cache allocation and callbacks, COM caches,
static/external frames, barriers, APCs, and control APIs. Keep callbacks and
contexts alive for their complete native lifetime, catch exceptions inside each
callback, and supply valid capacities and aligned pointers. `raw.aligned_value`
allocates aligned value storage; a direct ctypes instance is not sufficient to
establish pointer alignment. Raw key/hash/entropy/tag types use a flat 16-byte
ABI view; the corresponding union view types remain separately available.
Do not unload native components while the process uses the API.

Transport deployment rules apply to this projection. IPC peers use the same
Windows account at medium integrity or higher, PGM senders need access to Windows
Reliable Multicast, and LLDP needs its separately installed driver and device
access. Use delegated permissions where available. Elevation does not supply a
missing driver, device, certificate, or provider. A successful local send is not
an application acknowledgment.

## Examples and tests

[`samples/Python`](../../samples/Python) contains runnable `messages.py`, `raw_buffers.py`, `cache.py`,
`storage.py`, `compression_example.py`, `hashing.py`, `files.py`, and `timing.py`.
`peer.py server|client scheme://uri messages|raw` runs a two-process echo exchange
and can communicate with the C# peer example. Run both peers with compatible
transports, matching buffers, and the required endpoint configuration.

```powershell
py -3.13 ..\..\samples\Python\peer.py server tcp://127.0.0.1:33042 messages
# In another terminal, run the C# peer client or this Python client:
py -3.13 ..\..\samples\Python\peer.py client tcp://127.0.0.1:33042 messages
```

For projection tests, use `LWMQ_DLL_DIR` to select the exact native build with
a trusted absolute path.

```powershell
$env:LWMQ_DLL_DIR = 'C:\path\to\trusted\LwMQ\bin'
py -3.13 -m unittest discover -s tests -v
```

The test suite always runs value and ABI layout checks. It runs the native
integration tests when you select a build. Load and native operation errors
fail those tests. The suite covers ownership, aligned values, callback ABI,
concurrency, raw buffer return, persistent storage, and caller-owned providers.
See `../tests/cross_language.py` for the Python/C# two-process test runner.

Maintainers can check declarations against an installed SDK:

```powershell
py -3.13 ..\tools\generate.py --check --sdk-include 'C:\path\to\SDK\include'
```

Bindings and ABI metadata are checked in. Consumer installs do not need Rust,
Clang, native headers, or a C compiler. `python -m build` creates a wheel and
source archive when the Python build frontend is installed.

## License

Projection source, examples, and tests use the [MIT license](LICENSE).
The LwMQ native runtime and SDK remain proprietary, copyrighted software under
their own terms. This license does not grant redistribution rights to those
native components. No native DLLs or SDK binaries are included in this package.
