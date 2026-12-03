# LwMQ for C++20

Include this folder's `include` directory and the matching LwMQ SDK include
directory. The `.hpp` names match the published `.h` names. The projection
uses the SDK's import libraries and runtime DLLs.

For example, `api-lwmq-messaging.hpp` provides `lwmq::messaging::Channel`
and checked calls to the published messaging API. HRESULT adapters throw
`lwmq::Error` on failure and preserve successful status values.
`Error::Status()` returns the original HRESULT.

The [C++20 guide](../../docs/guide/cpp.rst) lists each header, ownership rules,
and run commands. The [samples](../../samples/Cpp) build under `Cpp` in the
sample solution. Projection source uses the [MIT license](../LICENSE).
The SDK and runtime retain their own license terms.
