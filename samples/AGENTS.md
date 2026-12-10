# Native sample rules

- Production examples follow the native implementation conventions: no STL use, C++ exceptions, or CRT allocation (`malloc`, `calloc`, `realloc`, `free`, `new`, `delete`). Console I/O and compiler runtime support are allowed. Test/benchmark harnesses and vendored frameworks may retain required C++ facilities.
- Prefer equivalent `Rtl*` and `Nt*` functions over Win32 wrappers where their semantics match.
- No naked string or path manipulation: use `strsafe.h` and `pathcch.h`. Use native bounded comparison/search operations where StrSafe has no corresponding operation. Use `intsafe.h` for overflow-sensitive sizes, counts, capacities, allocations, offsets, and time conversions. Bounded loop increments, atomic counters, and intentional wrapping arithmetic remain unchanged.
- Systematically propagate every HRESULT failure through a WIL return macro, including failures from string, path, and arithmetic helpers. Do not ignore HRESULTs or return failures through unchecked bare returns. Preserve prescribed Win32/NT callback return types at API boundaries and report failures with the corresponding WIL logging macros.
- Every C/C++ build in every configuration must enable code analysis and have zero warnings. Fix warnings or use narrowly documented, proven suppressions; never disable analysis or lower the ruleset.
- User-mode Release/Profile/Signed builds use `/MT`, exclude `libucrt.lib`, and add `ucrt.lib`. Debug and ASAN use `/MTd`, exclude `libucrtd.lib`, and add `ucrtd.lib`.
- In Windows native samples, include `<api-lwmq-samples-common.h>` first. If the sample uses a precompiled header, include the PCH first and the common header immediately after it. Keep LwMQ SDK headers explicit in each sample and group them without blank lines between the directives.
- Preserve ambient comments, spacing, blank lines, and concurrent edits. An invoked lambda in a brace initializer closes with `})};`, without an extra space before the final brace.
- Treat multiline calls as separate visual blocks: put one blank line between a multiline call statement and adjacent statements. Keep enclosing braces next to their first and last statements.
- Separate control-transfer statements (`return`, `break`, `continue`, `goto`, and `throw`) from preceding work with one blank line.
- Put control-block opening braces on the next line at the same indentation as their header (`if`, `else`, `for`, `while`, `switch`, and similar constructs); align the closing brace with the opening brace.
- In native declarations and definitions, put the return type, calling convention (such as `APIENTRY`, `NTAPI`, or `WINAPI`), and function name on separate lines. Use an explicit multiline `VOID` parameter for parameterless native functions; preserve calls and lambdas.
- Document every native function definition except `main` and `wmain` with a CNF block (`/*++` to `--*/`) between the signature and the opening brace. Leave one blank line on each side of the block and between its sections. Use `Routine Description:` and add `Arguments:` and `Return Value:` where applicable.
- Preserve compact or grouped arguments in SIMD lane constructors (such as `_mm_setr_epi8`), `DEFINE_GUID`, and equivalent fixed-layout constant declarations or packing macros.
- Preserve inline comments and their aligned continuation lines; use standalone `//` bookends only for standalone comment blocks.
- Options use single dashes (existing Windows slash forms are permitted). Every banner starts with a newline. Measure performance only in Release.
