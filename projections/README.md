# LwMQ language projections

- [C++20](Cpp/README.md): header-only projection of the published SDK.
- [Rust](Rust/README.md): native API bindings and Rust ownership wrappers.
- [Python](Python/README.md): ctypes bindings, ownership wrappers, examples, and tests.
- [C#](CSharp/README.md): .NET bindings, ownership wrappers, examples, and tests.

Each projection uses the LwMQ native runtime. See its README for build, runtime,
and platform requirements. The examples are grouped by language under
[`samples`](../samples).

## IPC Direct examples

Use matching native DLLs from the IPC Direct SDK. Run both peers under the same
Windows account in a trusted Windows session. Start the second peer within
15 seconds and give both peers the same unused endpoint name.

| Projection | Example command prefix |
| --- | --- |
| C++20 | `CppProjection.exe` |
| C# | `LwMQ.Examples.exe ipc_direct` |
| Rust | `cargo run --manifest-path samples/Rust/Cargo.toml --release --example ipc_direct --` |
| Python | `python samples/Python/ipc_direct.py` |

Run the Rust and Python command prefixes from the repository root. Use these
arguments after the command prefix in separate terminals.

| Scenario | Receiver arguments | Sender arguments |
| --- | --- | --- |
| One producer | `-receive direct-one` | `-send direct-one` |
| Eight producer threads | `-receive-many direct-eight` | `-send-many direct-eight` |

The receiver validates 128 messages per producer, checks the sequence on each
queue, and acknowledges the total. The eight-thread run assigns one direct send
queue to each producer. The C++20, C#, and Python samples validate the payload
inside borrowed callbacks in both runs. See [IPC Direct](../docs/transports/ipc-direct.rst)
for the topology diagrams and endpoint requirements.

Licensing
=========

The projection source code, examples, and tests are open source under the
[MIT license](LICENSE). The [first-party native samples](../samples) are also
MIT licensed. Preserve separate third-party copyright and license notices.

The LwMQ native runtime and SDK are proprietary, copyrighted software. The
MIT license for the projections and samples does not license, redistribute,
or change the terms of the native runtime or SDK. Install those separately.
