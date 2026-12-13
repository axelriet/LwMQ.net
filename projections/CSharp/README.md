# LwMQ for C#

This projection provides .NET ownership wrappers and source-generated P/Invoke
for messaging, cache, storage/compression, hashing, files, and time. It loads
the installed LwMQ runtime.

## Requirements and build

Use .NET 8 or later on Windows x64. Install the LwMQ SDK to build and run the
samples. The SDK installs the native runtime. Use the matching LwMQ runtime
installer on application target systems. See the [public documentation](https://www.lwmq.net)
for OS, transport, and deployment requirements. The library has no NuGet
dependencies.

From this directory, select the explicit 64-bit MSBuild installed with Visual
Studio or Build Tools. Verify the executable's architecture before using it;
the project also checks that the running MSBuild process is 64-bit.

```powershell
$MSBuild64 = 'C:\Program Files\Microsoft Visual Studio\18\Community\MSBuild\Current\Bin\amd64\MSBuild.exe'
& $MSBuild64 ..\..\samples\CSharp\LwMQ.Examples\LwMQ.Examples.csproj -restore -p:Configuration=Release -p:Platform=x64 -p:PreferredToolArchitecture=x64
& ..\..\samples\bin\LwMQ.Examples\x64\Release\net8.0-windows\LwMQ.Examples.exe messages
```

Adjust the Visual Studio installation path when needed. Keep analyzers enabled;
the projects treat warnings as errors. Reference `src/LwMQ/LwMQ.csproj` from your
application, or pack it into a local NuGet package. Use an x64 application process.

Windows finds the installed runtime in its system directory.
Missing components, dependencies, or exports raise load errors. Only components
used by the application are loaded. Keep native modules loaded for the process
lifetime. Consumer builds do not need the native headers, Clang, or Rust.

## API areas

| Namespace / type | Purpose |
| --- | --- |
| `LwMQ.MessagingRuntime`, `Channel`, `Message`, `Sender` | Message channels and native initialization |
| `Transport`, `RawBuffer` | Raw buffer access with checked copy methods |
| `Cache`, `CacheOptions` | Single and RFC 4122 segmented byte caches |
| `Store` | Persistent key-value storage |
| `CompressedData`, `CompressionWorkspace` | Native-created blobs and bounded compression buffers |
| `Hashing`, `Key`, `ProtectedKey`, `HmacContext` | Checksums, encodings, keys, and authentication |
| `Files`, `CryptoProvider` | File size, cleanup, and hashes |
| `Timing` | Native ticks and elapsed intervals |
| `Locator`, `ServiceQuery`, `Route`, `ServiceInfo` | Locator connections, service registrations and queries, routes, routing envelopes, and routed messages |
| `LwMQ.Interop` | All published native exports, constants, layouts, callbacks, and checked helpers |

Eight channel types express 1:1, 1:n, n:1, and n:m for messages and raw buffers.
Transports on one channel can use different protocols or the same protocol.
The native API checks cardinality, equal buffer requirements, and queue policy
at open. Configure transports and queues first. Direction is relative to the
channel; a per-transport role can override the channel role.

```csharp
using LwMQ;

using var runtime = new MessagingRuntime();
using var listener = new Channel(runtime);
using var client = new Channel(runtime);
listener.AddTransport("inproc://image-viewer", TransportOptions.InProcess(Direction.Receive));
client.AddTransport("inproc://image-viewer", TransportOptions.InProcess(Direction.Send));
Sender sender = client.AddSender();
listener.Open(Role.Server);
client.Open(Role.Client, receive: false);
using var command = new Message(runtime);
command.Append("viewer-42"u8);
command.Append("show image 123"u8);
sender.Post(command);
client.Flush(TimeSpan.FromSeconds(5));
ReceivedMessage received = listener.Receive(TimeSpan.FromSeconds(5));
Console.WriteLine(System.Text.Encoding.UTF8.GetString(received.Frames[1].Data));
```

## IPC Direct

Create a `Channel` with `ChannelType.IpcDirectOneToOne`. Use
`AddIpcDirectTransport` with a trusted peer and add one `AddIpcDirectSender`
per producer thread. `IpcDirectSender.Write` publishes one frame
synchronously. `Channel.VisitIpcDirect` passes a scoped `ReadOnlySpan<byte>`
and timestamp to a synchronous visitor. Read the span inside the visitor.
Keep channel operations outside the visitor. `Channel.ReadIpcDirect` and
`Channel.Receive` return managed copies. Use one receive thread per
IPC Direct channel.

Use the [one- and eight-producer run commands](../README.md#ipc-direct-examples)
with the `ipc_direct` example mode.

## Ownership, concurrency, and errors

- Use `using`/`Dispose`. Matching native release functions back owned handles.
  SafeHandle cleanup is a fallback. Channels and unposted messages retain native
  runtime initialization after their `MessagingRuntime` owner is disposed.
- Append copies frame bytes. A successful post transfers ownership and invalidates
  the outgoing message. A failed post leaves it owned and retryable. `Receive`
  copies frames into managed arrays and disposes the native received message
  before returning. `ToMessage(runtime)` makes a new outgoing copy.
- `RawBuffer.Write` and `Read` copy data; unmanaged spans do not escape the guard.
  Send accepts only initialized bytes. `Read` returns the native buffer and rejects
  its bytes if disposal reports `S_FALSE`. `Close` retains that status. Return all
  guards before closing the channel. Send and receive access have separate guards
  per transport, so duplex operations can proceed independently.
- Send queues are multiproducer. Wrapper cache, store, receive, workspace, key,
  and authentication calls serialize operations where needed. Close rejects active
  channel calls or outstanding raw buffers. Use finite timeouts and join workers
  before disposing their channel.
- `TimeSpan.Zero` polls; nullable timeouts accept `null` for INFINITE. Unbounded
  and discard send queues require a zero timeout. Bounded send queues without a
  discard policy can wait for capacity. Bounded receive queues need a discard policy.
- `LwMQException.HResult` preserves the native HRESULT. `IsTimeout` identifies
  the native wait timeout. `Status` retains `S_OK` versus `S_FALSE`. .NET argument
  and disposal exceptions report wrapper precondition errors.
- Native key, entropy, hash, and authentication pointers use aligned native heap
  storage in the wrappers. Protected storage is erased on disposal. Managed key
  copies cannot be reliably erased. The native HMAC-named API uses LwMQ
  authentication, **not standard HMAC**.

File hashes can use a reusable owned `CryptoProvider`, a temporary provider,
or a compatible caller-owned CryptoAPI `HCRYPTPROV`:

```csharp
using var provider = new CryptoProvider();
FileDigest first = provider.HashFile("frame.bin");
FileDigest second = Files.HashFile("frame.bin", provider); // Existing owned provider.
FileDigest third = Files.HashFile("frame.bin"); // Temporary provider.
// Files.HashFile("frame.bin", existingHcryptprov) borrows a nuint handle;
// the caller keeps it live for the whole call and remains responsible for release.
```

`LwMQ.Interop.NativeMethods` is unsafe and retains native names and status values.
It includes advanced cache allocation, callbacks, COM caches, external/static
frames, barriers, APCs, and controls. Raw callers must follow the native contracts,
retain callback contexts and data for their complete native lifetime, catch all
exceptions inside unmanaged callbacks, and provide valid pointers and capacities.
Native structs have explicit layouts. The higher-level wrappers provide the
16-byte-aligned storage required by the corresponding native pointers. Low-level
callers provide that alignment and dispose received messages with the received-message
API. Create an outgoing message with `LmqCreateMessage` before posting.

Transport prerequisites apply. IPC peers use the same Windows account at medium
integrity or higher, PGM needs Windows Reliable Multicast and sender access, and LLDP needs
its separately installed driver and device access. Prefer delegated permissions
where available. Configure the required device, driver, certificate, and provider.

## Examples and tests

The [sample project](../../samples/CSharp/LwMQ.Examples) builds as part of
`LwMQ.Samples.sln`. Its `Messages` launch profile runs the in-process example.

The example executable accepts `messages`, `raw_buffers`, `cache`, `storage`,
`compression`, `hashing`, `files`, and `timing`. Its
`peer server|client scheme://uri messages|raw` command exchanges data with another
C# or Python peer. Use compatible protocols and matching transport buffer sizes.

```powershell
& ..\..\samples\bin\LwMQ.Examples\x64\Release\net8.0-windows\LwMQ.Examples.exe peer server tcp://127.0.0.1:33042 messages
```

The test project is a dependency-free console runner. It checks native layouts,
constants, all exports, callback ABI, authentication, providers, persistence,
message ownership, concurrency, and raw buffer return. It exits nonzero on failure.

```powershell
& $MSBuild64 .\tests\LwMQ.Tests\LwMQ.Tests.csproj -restore -p:Configuration=Release -p:Platform=x64 -p:PreferredToolArchitecture=x64
$env:LWMQ_DLL_DIR = 'C:\path\to\trusted\LwMQ\bin'
& .\tests\LwMQ.Tests\bin\x64\Release\net8.0-windows\LwMQ.Tests.exe
```

The test runner uses `LWMQ_DLL_DIR` to select the exact native build to test.
Use a trusted absolute path. The runner reports missing DLLs and load failures. `../tests/cross_language.py` tests both peer directions
and both payload modes. Maintainers can check ABI files against installed headers:

```powershell
py -3.13 ..\tools\generate.py --check --sdk-include 'C:\path\to\SDK\include'
& $MSBuild64 .\src\LwMQ\LwMQ.csproj -restore -t:Pack -p:Configuration=Release -p:Platform=x64 -p:PreferredToolArchitecture=x64
```

## License

Projection source, examples, and tests use the [MIT license](LICENSE).
The LwMQ native runtime and SDK remain proprietary, copyrighted software under
their own terms. This license does not grant redistribution rights to those
native components. No native DLLs or SDK binaries are included in the NuGet package.
