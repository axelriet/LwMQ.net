# Working with the LwMQ public repository

This repository contains public RST documentation, native samples, and Rust,
Python, and C# projections. The native runtime and SDK are installed separately.

## Find application contracts and examples

1. Start with [llms.txt](llms.txt) and the
   [coding-assistant task map](docs/guide/coding-assistants.rst).
2. Use [the native sample index](samples/README.md) for complete programs and
   [the projection index](projections/README.md) for language-specific APIs,
   examples, tests, and coverage.
3. Check the installed SDK headers and matching runtime version for declarations,
   ABI, constants, callbacks, and annotations. The
   [API reference](docs/api/index.rst) describes ownership and results.
4. Read the selected transport's page under `docs/transports` and the
   [channel compatibility examples](docs/api/messaging.rst) before selecting
   directions, buffers, and topology.

For locator, routing, and switch deployments, use the
[topology brief](docs/guide/coding-assistants.rst#program-and-plan-a-routed-deployment)
and [two-host example](docs/guide/locator-switch-scenarios.rst#directed-switch-two-hosts).
Document the directory and data connections separately. Map link GUIDs to
egress ports and state the reply and verification rules.

Use documented API names and projection interfaces. Preserve ownership on success
and failure, buffer limits, queue concurrency, callback lifetimes, and cleanup.
Check HRESULTs with SUCCEEDED/FAILED and interpret S_FALSE from the function's
contract. Configure privileges and dependencies described in the transport guide.

## Make changes in this repository

- Preserve concurrent edits. Keep changes within the requested task.
- Follow the ambient comment, brace, alignment, and blank-line style. Use CRLF
  and remove trailing whitespace in first-party source and documentation.
- Native samples use Windows types, WIL error macros, StrSafe strings, PathCch
  paths, and IntSafe overflow checks. Use native allocation and checked cleanup;
  preserve their exception-free, STL-free design.
- Follow the language conventions and ownership wrappers in each projection.
- Keep native sample analysis enabled, use explicitly selected 64-bit MSBuild,
  and measure performance in Release. See `docs/guide/samples.rst` for setup.
- Document application behavior, prerequisites, ownership, and operational limits
  in direct technical language. Put complete runnable examples in samples or
  projection examples and link them from the guide.
- Keep interoperability byte layouts and protocol limits accurate. Keep sample
  and projection MIT licenses and native runtime/SDK license terms distinct.
