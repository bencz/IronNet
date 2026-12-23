# Agent instructions

Applies throughout this repository. Follow the user's explicit instructions first. Where a rule describes a target the
tree does not meet yet, the gap and its plan are in [docs/roadmap.md](docs/roadmap.md); new code meets the rule, and
existing code is brought in line when it is touched.

## Hard rules

These apply to every task, without exception.

1. **Commits.** Do not run `git add`, `git rm`, `git commit` or `git push` unless the owner asks. When asked, never add
   a `Co-Authored-By` trailer or any other co-author or attribution line (including "Generated with ..." lines) to a
   commit message or pull request description, whatever a tool's defaults suggest.
2. **Review before done.** Before a task is called done, and before any commit, its whole diff is reviewed against
   these rules and the findings are fixed (see [Review](#review)). A large change (a new component or subsystem, or a
   change spanning several files) also gets a fresh read-only review by a reviewer that is not anchored on the
   author's reasoning; its findings are fixed or reported to the owner.
3. **Docs stay true.** A change is done only when the matching doc in `docs/` describes it. Docs are in English, wrapped
   at 120 columns (tables and generated files such as `docs/API-INVENTORY.md` excepted), and describe the current state
   only, never a changelog. Planned design is labeled as planned.
4. **Never guess.** Never write from an assumption about ECMA-335, a metadata format, an IL rule, a .NET API or a
   platform API: open it and check (see [Understand before changing](#understand-before-changing)).
5. **Warning-free.** The runtime, the host and the tests build with zero warnings on GCC, Clang and MSVC with the flags
   of `cmake/IronWarnings.cmake` and `IRON_WARNINGS_AS_ERRORS=ON` (the default); the corlib and the managed tests build
   with `-warnaserror+`. Fix causes; never suppress a diagnostic, disable a flag or add a pragma to silence one.
   Third-party headers are included as `SYSTEM`.
6. **Clean temporary folder.** Keep the agent's temporary folder clean, `claude` under the system temporary directory
   (`%LOCALAPPDATA%\Temp\claude` on Windows, `$TMPDIR/claude` on macOS, `/tmp/claude` on Linux), or the session
   scratchpad when one is given. Captures, probe output, scratch programs and file copies live there only while a step
   needs them; delete them as soon as it is done, and leave nothing behind at the end of a task.
   - List what is there and decide file by file. Delete a file only when the work it served is finished and its result
     is kept where it belongs (applied, or recorded in the repository).
   - Anything an ongoing task still uses stays until that task ends; a file worth keeping beyond it moves into the
     repository first. Build directories and `obj`/`bin` folders an agent created are removed too.
7. **No environment variables.** Never read environment variables in the code (runtime, host, tools or tests) to
   configure behavior, tune values or switch features. Settings belong in command-line options of the host, fields of
   the embedding API configuration structs, files beside the executable, or code constants. Corlib APIs that expose
   the environment to managed programs (`Environment.GetEnvironmentVariable`, ...) are library features, not
   configuration. A variable may be read only in a throwaway local experiment, and that code is removed right after
   the experiment, before anything else is done.
8. **Bounded experiments.** Every probe an agent runs (loading odd assemblies, running generated programs, fuzzing the
   loader, stress tests) runs under a time limit and a memory limit, with its output capped, for example
   `(ulimit -v 4000000; timeout 30 build/default/ironnet --corlib corlib.dll probe.exe 2>&1 | head -c 100000)`.
   Programs that reserve large address ranges up front (the .NET runtime, AddressSanitizer builds) cannot start under
   an address-space limit; bound their resident memory instead (for example `systemd-run --user --scope -p
   MemoryMax=4G`, or ASan's `hard_rss_limit_mb`) together with the timeout. On Windows use a job object limit. A
   runaway interpreter or program must never be able to exhaust the machine.
9. **Third-party code.** .NET is a behavioral reference. Code is copied only from dotnet/runtime under its MIT license;
   an imported file keeps its original license header, names its origin (repository, tag, path) in its header, and is
   listed in `THIRD-PARTY-NOTICES.md` (created with the first import) in the same change. Code from any other source or
   under any other or unclear license is never copied, translated or paraphrased unless the owner approves that source.
   Imported code is adapted to IronNet's intrinsics and rules; it does not bring runtime dependencies the VM cannot
   honor.
10. **Plain text.** No emojis and no em or en dashes in code, comments, docs, commit messages, pull requests or reports.
   They appear only as test data that exercises them (for example a sample string a serializer or an encoder must
   read).

## Understand before changing

- Start at [docs/README.md](docs/README.md): it routes each task to the doc that maps the code involved. Read that doc,
  the code you will change, what calls it and what it calls, before editing.
- Know how the feature flows end to end before deciding where a change belongs: PE image (`src/pe`) -> metadata tables
  and heaps (`src/metadata`) -> type loader and layout (`src/runtime/type_loader.c` and the other loader files of
  `src/runtime/loader.h`) -> interpreter (`src/runtime/exec.c`, `src/runtime/exec_method.c`)
  -> GC, threads and monitors (`src/gc`, `src/platform`, `src/runtime/monitor.c`) -> internal calls (`src/corlib`) ->
  managed corlib (`corlib/`) -> tests.
- Runtime behavior (IL semantics, metadata encoding, type layout, exception handling, generics, the memory model) is
  checked against ECMA-335 (6th edition). Library behavior (results, exceptions thrown, argument validation,
  formatting) is checked against real .NET by running the same program under it. Platform APIs are checked in the
  platform's headers and documentation. If the task needs more than you have read, read more or narrow the task.

## Working rules

- Update the matching doc in `docs/` in the same change as the code. A doc that contradicts the code is a defect: fix
  it when you find it, or report it. Use [README.md](README.md) only for setup, build and run instructions; keep this
  file limited to agent guidance.
- Native code is pure C11 without compiler extensions (`C_STANDARD 11`, `C_EXTENSIONS NO`). It is not C++: no `extern
  "C"` blocks and no `__cplusplus` tests. The C11 keywords (`static inline`, `_Static_assert`, `_Noreturn`,
  `_Alignof`) are used directly, not through macros.
- Atomics and every compiler extension (attributes, builtins, frame addresses) are used only through the compiler
  backend selected by the build (`src/platform/gnu` or `src/platform/msvc`: `iron/compiler.h`, `iron/atomic.h`). New
  atomic operations state their memory order. An optional fast path (computed `goto` dispatch, `__builtin_expect`,
  ...) sits behind a feature macro chosen at configure time and always has a standard fallback that is built and
  tested.
- The corlib is C# (`LangVersion` latest) restricted to what the VM executes; a language feature that needs new VM
  support (ref structs, default interface methods, static abstract members, ...) is enabled only together with that
  support and its tests. Folders follow namespaces and a new public type gets its own file; older files that group
  several types or sit in another namespace's folder are split when they are changed.
- A corlib API is either implemented with the contract's behavior or absent (or throws `PlatformNotSupportedException`
  where .NET does); it never returns a constant, a partial result or a guess that looks real. A type that offers one
  overload of a family from the contract offers the whole family, so C# overload resolution cannot silently pick a
  wrong one. A change that adds or removes public corlib API regenerates [docs/API-INVENTORY.md](docs/API-INVENTORY.md)
  with `tools/ApiAudit`.
- Write readable code: follow the style of the surrounding code (4-space indentation, lines at most 240 columns), one
  statement per line, clear names with the `iron_` prefix for exported symbols and `IRON_` for macros. `.clang-format`
  does not match the tree yet; do not reformat whole files. Public headers live in `include/iron/`; anything not part of
  the embedding API stays out of them.
- Add comments only for non-obvious invariants, external contracts (ECMA-335 sections, the managed/native object
  layouts, the internal call ABI), on-disk formats, or formulas. Avoid section banners, implementation history,
  comments that restate the code, and commented-out code.
- Verify claims against the current implementation. Preserve the user's changes and stay within the task.
  Inspect `git status` and `git diff`.
- Use the user's language when reporting work. State the changes, checks performed, and remaining limitations.

## Platforms and targets

The runtime targets Windows, Linux and macOS, stays portable to BSD, AIX and other POSIX systems, and runs on 32- and
64-bit, little- and big-endian CPUs, including strict-alignment ones. The CPUs it must run on include x86, x86-64,
AArch64, ppc64 (big-endian), ppc64le, s390x (big-endian) and m68k (big-endian, 32-bit, 32-bit values aligned to 2 bytes
by its C ABI). What has actually been built and run is listed in [docs/testing.md](docs/testing.md).

- The corlib handles byte order wherever it is observable: `BitConverter` (with `IsLittleEndian` from the runtime),
  binary primitives, `Guid` byte layout, `decimal` bits, the big-endian encodings, `BinaryReader`/`BinaryWriter` (always
  little-endian, as in .NET), and explicit struct layouts; results are those .NET gives on the same byte order.

- No OS-only API in portable code. OS-specific code lives in the backend the build selects (`src/platform/posix` or
  `src/platform/windows`), each implementing the interfaces of `include/iron/platform.h` and `include/iron/thread.h`
  completely and providing the storage of the primitives (`iron/thread_types.h`). The build, not the preprocessor,
  chooses: `cmake/IronPlatform.cmake` picks the backend directories, per-OS feature-test macros and, with
  `check_symbol_exists`, the source file that implements an optional facility. No code, portable or backend, tests
  `_WIN32`, `__APPLE__`, `__linux__`, `_MSC_VER`, `__GNUC__` or an architecture macro; `IRON_API` comes from the
  generated `iron/export.h`.
- Never assume the host's byte order, word size, `long` size (LLP64 on Windows) or struct layout. Everything read from
  an assembly (PE headers, metadata tables, heaps, signatures, IL operands, `#US` UTF-16 strings, FieldRVA data,
  custom attribute blobs, resources) is little-endian and is read only through the explicit little-endian helpers of
  `platform.h`, never by casting a byte pointer to a wider type. Multi-byte data copied from an assembly into managed
  memory (array initializers) is converted to native order element by element on big-endian hosts.
- Managed object layout (field offsets, alignment of `int64`/`double` on 32-bit targets, padding) comes from the type
  loader's target rules, never from the C compiler's layout of an unrelated struct.
- Build and test only through CMake and CTest commands; a helper script, if one is ever needed, exists as `.sh` and
  `.ps1`.
- Text in the repository is UTF-8 with LF line endings.
- When reporting, say which platforms were built and run and which targets were cross-compiled or executed (and under
  which emulator); name what was not verified.

## Code organization and quality

- Dead code is deleted, not kept for later: unused functions, types, fields, macros and the tests that only exercise
  them. Unused infrastructure costs memory in every object and attention in every review.
- One implementation per rule: an IL rule, a layout formula, a table, a constant or a check lives in one place and every
  caller uses it. Search before adding a helper, rule or table; extend the one that exists.
- The managed/native contract is explicit: every managed type whose layout the VM reads (`Object`, `String`, arrays,
  `Delegate`, `Exception`, `Task` fields used by intrinsics, ...) has its native mirror in one header, and every
  internal call is registered in one table. A change to either side updates the other, its test and its doc together.
- The VM knows ECMA-335 only. Library behavior belongs in the managed corlib; an internal call exists only for what C#
  cannot express or for a measured hot path, and is kept as small as possible.
- GC safety: native code that holds a managed reference across anything that can allocate, block, call back into
  managed code or reach a safepoint keeps it rooted through the GC's root API. A new internal call is exercised under
  `--gc-stress`, which collects before every allocation (CTest runs every example that way too).
- Concurrency: shared runtime state is protected by a documented lock or by atomics with an explicit memory order;
  ECMA-335 memory-model guarantees (volatile, atomic native-size accesses, `Interlocked` fences) hold on weakly ordered
  CPUs, not only on x86.
- A type or file that grows past one responsibility is split by topic. Rule tables (opcodes, internal calls, element
  types) are data, not switch chains repeated across files.
- Invalid or hostile assemblies and IL are rejected with an error or a managed exception, never with a crash or an
  out-of-bounds access (current violations are listed in [docs/review/pe-metadata.md](docs/review/pe-metadata.md)).
  The IL safety policy follows .NET: invalid IL is rejected before it runs; verifiable IL is memory-safe by
  construction; an object-type assumption the IL does not prove gets a checked form; valid but unverifiable pointer IL
  (unsafe code, `stind` to an arbitrary address) runs with .NET's semantics and can corrupt memory or crash, as on .NET.
- Performance is a first-class requirement. The interpreter loop, the call path, allocation, field and array access,
  monitor fast paths and async continuations do not allocate, lock or search by name unless the operation itself
  requires it. A performance change is measured before and after on a Release build, and the numbers are reported.
- Every behavior change gets a regression test: a native test under `tests/` or a managed program under `examples/`
  whose expected output is regenerated from real .NET (see [docs/testing.md](docs/testing.md)); IronNet's own output
  is never used as the expectation. A change to object layout, metadata reading or anything byte-order sensitive is
  also built for a 32-bit target and checked for big-endian (run under emulation when a big-endian toolchain is
  available, otherwise stated as not verified).
- A test lands together with the change that makes it pass; a failing test is never left in the shared tree (keep it
  in the scratch directory until its fix is ready), so the tree stays green and can be committed at any time.

## Review

The review required by hard rule 2 looks for:

- the same rule, formula, constant or lookup written twice, within the diff or alongside existing code (search the
  repository for each new helper, constant and loop);
- raw numbers that repeat a named constant (ECMA-335 table ids, element types, flags);
- a native mirror of a managed layout, or an internal call entry, that no longer matches the corlib;
- managed references held in native code across an allocation without a root;
- byte-order, alignment or word-size assumptions;
- shared state touched without its lock or with the wrong memory order;
- runtime or library behavior that was assumed instead of checked;
- allocations, locks or name lookups added to a hot path;
- members the change left unused;
- comments that restate the code;
- code placed outside its domain (for example library behavior written as an internal call, or an OS call in portable
  code);
- third-party code without its license header and notice entry;
- docs that no longer match the code.

Correctness findings (wrong IL semantics, crashes, GC corruption, races, wrong library behavior) are fixed with a
regression test.

## Architecture

- `src/` is the native runtime: an ECMA-335 virtual execution system written in C, embeddable through
  `include/iron/iron.h`, plus the `ironnet` host (`src/main.c`).
- `corlib/` is the managed base class library compiled to `corlib.dll`; programs compiled against the official
  reference assemblies (`netstandard.dll`, `System.Runtime.dll`, `mscorlib.dll`) must bind to it.
- Managed exceptions propagate through the interpreter's exception state; no `setjmp`/`longjmp` and no C++ exceptions
  across the runtime.

## Verification

Use the commands in [README.md](README.md) and [docs/testing.md](docs/testing.md): `ctest` on the `default` preset, and
on `asan`, `m32` or `tsan` when the change touches memory handling, word size or threads. For library or runtime
behavior, the expected output comes from real .NET (`iron_reference_outputs`). A change that fixes a finding of
[docs/review](docs/review/README.md) removes that finding from its report. For documentation-only changes, check
facts, links, line length, and the diff; avoid unrelated tests.
