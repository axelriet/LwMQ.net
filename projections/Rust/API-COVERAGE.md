# API coverage

`lwmq-sys` declares the exported functions for the native modules listed
below. Its manifest records the header hashes and the component of each
function. The ownership wrappers provide the application interfaces described
in the workspace README.

| Published header | Rust access |
| --- | --- |
| `api-lwmq-common.h` | Native scalar aliases, GUID/key representations, and constants |
| `api-lwmq-hash.h` | `hashing`, aligned values, and all raw hash/encoding/key functions |
| `api-lwmq-cache.h` | Byte cache plus raw COM/callback/advanced allocation APIs |
| `api-lwmq-segmented-cache.h` | Segmented byte cache plus raw callback/segment/allocation APIs |
| `api-lwmq-storage.h` | Persistent store, compression workspace/blob, and all raw functions |
| `api-lwmq-files.h` | Cleanup, file size, file hash, and all raw functions |
| `api-lwmq-gateway-plugin.h` | Gateway adapter layer interface layouts, callbacks, constants, and entry-point name, in `sys` |
| `api-lwmq-time.h` | Tick/FILETIME wrappers and all raw functions |
| `api-lwmq-messaging.h` | Channels, queues, messages, raw buffers, and all raw functions |
| `api-lwmq-messaging-wireformat.h` | Wire headers, bit-field accessors, and constants |
| `api-lwmq-locator.h` | `locator::Locator`, `Route`, `ServiceQuery`, and all raw locator functions |
| `api-lwmq-routing.h` | Routes, routing envelopes, routed messages, and all raw routing functions |

The locator and routing headers define the locator client, query, route, and
envelope APIs in `api-lwmq-locator-1-0.dll`. Their C contracts and Windows
metadata are documented in the
[locator reference](https://www.lwmq.net/docs/api/locator.html).

The raw interface retains the A/W functions. Generic Unicode aliases select W
functions. Base64 sizing macros become checked functions returning `Option`.
The compressed-data pointer helper performs only a cast and does not validate a
blob. Native `SIZE_T` and pointer-width integer aliases map to `usize`/`isize`;
this preserves their Windows x64 ABI and makes Rust slice lengths usable.

The ownership wrappers cover common byte-oriented calls. Use `sys` for advanced
COM ownership, cache fill/eviction callbacks, cache-allocator transfer, custom
segment selection, static/external frames, native message references, message
barriers, APC dispatch, work-item callbacks, and transport controls. These APIs
need explicit lifetime, callback, or threading confirmations and remain unsafe. No
callback supplied to native code may unwind. Raw buffers have no message model;
forwarding channels keep the native buffer-level routing behavior.
