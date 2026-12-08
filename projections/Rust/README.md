# LwMQ for Rust

This workspace provides two crates for the published LwMQ API on Windows:

- `lwmq`: Rust interfaces for messaging, raw buffers, caches, persistent storage,
  compression, hashing, authentication, file utilities, and time utilities.
- `lwmq-sys`: C bindings for the messaging, cache, storage/compression, hashing,
  files, and time modules, with native names, constants, callbacks, wire
  headers, structure layouts, handles, and HRESULTs. Calls are unsafe.

See [API coverage](API-COVERAGE.md) for the covered headers and native SDK
contracts.

The crates load the native LwMQ DLLs. The
[public API documentation](https://www.lwmq.net) defines transport behavior
and deployment requirements.

## Requirements

Use Rust 1.85 or later, the `x86_64-pc-windows-msvc` target, the x64 MSVC linker,
and matching x64 LwMQ SDK import libraries and runtime DLLs. Build from an x64
Native Tools command prompt or another shell with the x64 MSVC environment.
Bindings are checked in. Consumer builds do not need Clang, bindgen, or C headers.

Select the import-library directory through `LMQ_SDK_LIB`, set by the SDK
installer, or override it for this build:

```powershell
$env:LWMQ_LIB_DIR = 'C:\path\to\LwMQ\lib'
# Needed for a private runtime layout; use a trusted directory containing the
# matching LwMQ DLLs and their dependencies.
$env:PATH = 'C:\path\to\LwMQ\bin;' + $env:PATH
cargo test --workspace --release
cargo run --manifest-path ../../samples/Rust/Cargo.toml --release --example messages
```

The library directory is used at link time. The DLL directory must be available
through the Windows loader's search rules when the executable starts. A missing
runtime dependency can prevent startup before Rust can print an error. Deploy the
matching native runtime and its dependencies; do not mix SDK/runtime versions.

In an application outside this workspace:

```toml
[dependencies]
lwmq = { path = "path/to/LwMQ.net/projections/Rust/lwmq" }
```

To select only the required components:

```toml
[dependencies]
lwmq = { path = "path/to/LwMQ.net/projections/Rust/lwmq", default-features = false, features = ["messaging"] }
```

## Features and API areas

All component features are enabled by default. Enabling a component links its
native import library when that component is used. Cache and storage compression
use the native modules' own compression settings.

| Feature | Rust interface | Native library |
| --- | --- | --- |
| `messaging` | `messaging` | `api-lwmq-messaging-1-0` |
| `cache` | `cache::Cache`, `cache::SegmentedCache` | `api-lwmq-cache-1-0` |
| `storage` | `storage::Store` | `api-lwmq-storage-1-0` |
| `compression` | `compression::Workspace`, `compression::CompressedData` | `api-lwmq-storage-1-0` |
| `hash` | `hashing`, `Key`, `Hash`, `Entropy`, `HmacTag` | `api-lwmq-hash-1-0` |
| `files` | `files` | `api-lwmq-files-1-0` |
| `time` | `time` | `api-lwmq-time-1-0` |
| `locator` | `locator::Locator`, `locator::Route`, `locator::ServiceQuery` | `api-lwmq-locator-1-0` |

`cache`, `storage`, and `files` also enable `hash`. The `sys` re-export exposes
all enabled native functions, including advanced cache allocation, COM caches,
callbacks, static/external message frames, barriers, APCs, and transport controls.
See [API coverage](API-COVERAGE.md).

## IPC Direct

Create a `Channel` with `ChannelType::IpcDirectOneToOne`. The unsafe
`add_ipc_direct_transport` call requires a trusted endpoint. Move one
`IpcDirectSender` into each producing thread. `write` publishes one frame
with the timestamp supplied by the caller. Open the receiving endpoint
with `ReceiveQueue::Unbounded` to select the native single-consumer mode.
The receiver can use `read_ipc_direct` to borrow a frame inside a visitor
or `receive` to hold a native message until disposal. Keep channel calls
outside the visitor.

See the [one- and eight-producer run commands](../README.md#ipc-direct-examples).

## Ownership and errors

- `Runtime` balances native initialization and termination. Channels and owned
  messages retain a runtime reference, including when the application drops its
  original `Runtime` value.
- A `Channel` owns its native handle. Send queues, receivers, and transport tokens
  borrow the channel. Close needs a mutable channel borrow, so it cannot overlap
  these borrowed values. Channel configuration is serialized.
- `Sender` uses a native multiproducer queue and can be shared by scoped threads.
  `Message::append` copies frame data. Posting consumes the message on success.
  `PostError` returns the message to the caller on failure. Nonblocking queue
  policies require `Timeout::Poll`; `Bounded` and `TaggedBounded` can wait.
- Each channel has one Rust receiver lease. A received message borrows that lease,
  and its frame slices borrow the message. Dispose or drop it before receiving
  again. `to_message` copies its frames into an independent outgoing message.
  `Message::try_clone` also makes an independent copy.
- Raw buffers borrow a unique transport token. Drop returns an unused send buffer
  or a received buffer. The writable send slice is initialized before it is
  exposed. `send` selects the initialized prefix to transmit. `into_vec` copies
  received bytes and returns them only after disposal reports `S_OK`. If using a
  borrowed receive slice, inspect the disposal status before accepting its data;
  `S_FALSE` requires discarding data from the lost connection.
- Byte caches can be shared across threads and copy their input slices. Native compressed blobs and workspaces use
  their matching native free functions. Rust allocations stay Rust-owned.
- Explicit `close` and `dispose` methods report cleanup errors. Drop performs
  best-effort cleanup, because it cannot return an error.

`Error::hresult()` preserves the native error value. `Status` preserves successful
statuses, including the difference between `S_OK` and `S_FALSE`. Checked size and
time conversions return an error on overflow. Unicode descriptors and paths use
UTF-16; embedded null characters are rejected.

Raw `sys` calls retain the native contract. In particular, callbacks must not
unwind into Windows code. A raw handle borrowed through `as_raw` must not be
freed, closed, or mutated in ways that invalidate a live Rust owner or borrow.
Use the native documentation when working with callbacks, foreign allocations,
or static/external frame lifetimes.

## File hash providers

`files::hash` acquires and releases a temporary CryptoAPI RSA/AES provider.
`CryptoProvider` can reuse one provider for several files:

```rust,no_run
use lwmq::files::{CryptoProvider, HashAlgorithm};
let provider = CryptoProvider::new()?;
let (digest, size) = provider.hash("image.png", HashAlgorithm::Sha256)?;
provider.close()?;
# Ok::<(), lwmq::Error>(())
```

If the application already owns an `HCRYPTPROV`, pass it to the unsafe
`files::hash_with_provider` function. This borrows the handle for the call and
does not release it. The handle must remain valid and support the selected
algorithm. No persistent key container is created by `CryptoProvider::new`.

## Examples

From [`samples/Rust`](../../samples/Rust), run `cargo run --release --example <name>`.

| Example | Demonstrates | Arguments |
| --- | --- | --- |
| [messages](../../samples/Rust/examples/messages.rs) | Multipart InProc messages and receive ownership | none |
| [ipc_direct](../../samples/Rust/examples/ipc_direct.rs) | Cross-process IPC Direct, one or eight producer threads | role and endpoint |
| [raw_buffers](../../samples/Rust/examples/raw_buffers.rs) | Raw TCP buffer exchange | none |
| [cache](../../samples/Rust/examples/cache.rs) | Byte cache and segmented cache | none |
| [storage](../../samples/Rust/examples/storage.rs) | Open, write, read, and close a persistent store | a store path; adds or replaces the example key |
| [compression](../../samples/Rust/examples/compression.rs) | Native compressed blob and round trip | none |
| [hashing](../../samples/Rust/examples/hashing.rs) | Keys, authentication context, CRC, and Base64 | none |
| [file_hash](../../samples/Rust/examples/file_hash.rs) | SHA-256 file hashes with a reused provider | one or more file paths |
| [timing](../../samples/Rust/examples/timing.rs) | Tick and FILETIME interval conversion | none |

The InProc, named-pipe, and loopback TCP checks do not need elevation. Other
transports keep their native prerequisites. IPC peers use the same Windows
account at medium integrity or higher, PGM senders need elevation, and LLDP needs its
separately installed driver. Rust does not change those access requirements.

## Tests

```powershell
cargo fmt --all -- --check
cargo clippy --workspace --all-targets --all-features --release -- -D warnings
cargo test --workspace --release
cargo test --workspace --all-features --release
cargo doc --workspace --all-features --no-deps
```

`runtime-tests` enables the native integration tests and export-resolution test;
`--all-features` enables it. These tests need the matching DLLs and dependencies
on the loader path. The default test run checks value layouts, HRESULTs, checked
sizing, and compile-fail ownership examples. These checks do not claim coverage
of every transport.

The native integration tests cover cache eviction, encryption and entropy,
segmented caches, callback ABI/cookies, storage reopen, compression round trips,
Unicode file paths, caller-owned hash providers, and native time/hash functions.
Messaging tests exercise InProc and TCP multipart messages, posting failure and
retry, multithreaded senders, raw-buffer return, and routing between TCP and
named pipes. The routing checks include raw 1:n forwarding, n:m ingress
exclusion, and local broadcast. File tests use their own temporary directory and
remove only that directory's content.

The generated bindings contain compile-time size, alignment, and field-offset
checks. `tests/exports.rs` links every enabled published function. This checks
linkage and loading; it does not exercise every function's behavior.

## Maintaining bindings

The `lwmq-sys/api-surface.json` manifest records SDK header hashes, function
coverage, feature mapping, and pointer-width aliases. Check it against an SDK:

```powershell
python tools/check_api.py $env:LMQ_SDK_INCLUDE
```

To regenerate, use an x64 MSVC developer shell with Python, bindgen-cli 0.72.1,
rustfmt, and libclang available. Set `LIBCLANG_PATH` to the directory containing
`libclang.dll`. The shell's `INCLUDE` supplies the Windows SDK and MSVC headers.

```powershell
python tools/generate.py $env:LMQ_SDK_INCLUDE
python tools/generate.py $env:LMQ_SDK_INCLUDE --check
```

Regeneration retains bindgen diagnostics in `target/bindgen.log`. Review them,
the binding diff, the manifest, and the SDK ABI before accepting a changed
header/toolchain combination. Run the Rust checks and native integration tests.
Ordinary users build the checked-in bindings and do not run this generator.

LwMQ's HMAC-named functions use its own authentication construction. They are not
standard HMAC APIs. CRCs and noncryptographic hashes do not authenticate data.
Follow the public security documentation for key management and cache/storage
properties; the projection does not change the native algorithms.

## License

The projection source, examples, and tests use the [MIT license](LICENSE). Both
crates include a copy of that license. The LwMQ native runtime and SDK remain
proprietary, copyrighted software under their own terms and are installed
separately. No native binaries are included in the crates.
