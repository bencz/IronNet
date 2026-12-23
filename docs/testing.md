# Testing

How the runtime is tested and compared with .NET. Build commands are in [README.md](../README.md); planned changes to
the test system are in [roadmap.md](roadmap.md) (Stage 0), and its known gaps in
[review/portability.md](review/portability.md).

## What CTest runs

`ctest --preset <preset>` runs, for the build of that preset:

- `iron.unit`: the native unit tests in `tests/test_main.c` (45 cases: platform helpers such as the local UTC offset,
  allocators, the hash map, threads, a GC copy and a few interpreter control-flow paths). They load no PE file.
- `managed.<Example>`: each program in `examples/`, run by `ironnet`. It passes when the program exits with code 0 and
  its standard output equals `examples/expected/<Example>.out`.
- `managed.stress.<Example>`: the same program and expected output under `--gc-stress`, which runs a collection before
  every allocation, so a managed reference that native code holds without a root shows up as a crash or wrong output.
- `managed.old.<Example>`: the same program on the old interpreter alone (`--engine old`), while it coexists with
  IronIR ([design/ironir.md](design/ironir.md), section 14). `IRON_IR_ONLY_EXAMPLES` in `cmake/IronManaged.cmake` lists
  the examples of behavior only IronIR has (deep recursion), which have no old run. The
  `managed.` and `managed.stress.` runs use the default engine, IronIR wherever its translator supports a method.
- `managed.fatal.<Example>`: each program in `examples/fatal/`, which must end the process the way .NET does (stack
  overflow, an unhandled exception on the main or a worker thread). It passes when the program exits with a non-zero
  code, prints the expected standard output, and writes the first line .NET wrote to stderr
  (`examples/expected/fatal/<Example>.err`) as a line of its stderr.
- `iron.images`: `tests/test_images.c` loads `RethrowTest.exe` beside the corlib, then copies of it with PE headers,
  method headers and exception sections corrupted, with every byte changed in turn, and with cyclic type metadata
  (types extending or enclosing themselves or each other, a self-scoped TypeRef, no `#Strings` heap). It also changes
  every byte of `GenericTest.exe`'s metadata tables in turn and resolves every type, TypeSpec and MemberRef of each
  copy. Each copy must be rejected with an error or read within bounds; under the `asan` preset an out-of-bounds read or
  a leak fails the test. It also compares `iron_metadata_list_owner` and `iron_metadata_key_rows` with a brute-force
  scan and checks that a `FieldList` column that decreases or points past the Field table is rejected. Last, it runs
  `ValueTypeTest.exe` with each type's `FieldList` moved one field back (still non-decreasing, so the image loads):
  field accesses through objects, byrefs and pointers must stay inside the storage they reach, which `asan` checks. It
  takes a few seconds on the `default` preset and about 20 seconds under `asan`.
- `iron.ir-check`: `tests/test_ir_check.c` runs the IronIR front end over every method body of the corlib and of the
  examples (none may be rejected but the methods its table of expected findings lists, such as those of
  `ExpandingGenericTest`, whose tokens name a type the loader refuses), translates every accepted body and prints how
  many methods each reason leaves to the old interpreter (a method kept out by an instruction the translator does not
  handle at all is counted under that instruction's IL name), the coverage figure reported with each IronIR step;
  every method of an `Ir*` example except `Main`, constructors and
  methods named `Old*` must translate. It also checks hand-written bodies against the validation rules, two large
  bodies whose check once took memory or time out of proportion (blocks entered with a deep `max_stack`, 2,000 nested
  `finally` clauses), and mutated copies of short corlib bodies, which the `asan` preset checks for out-of-bounds
  reads.
- `iron.type-system`: `tests/test_type_system.c` loads `MethodTableTest.exe` beside the corlib and asks the loader's
  method tables and interface maps (`iron_type_find_implementation`) which method a virtual or interface call runs on
  each of the program's types: the same questions the program answers on .NET in
  `examples/expected/MethodTableTest.out`.
- `iron.contexts`: `tests/test_contexts.c` runs `FinalizerTest.exe` in two execution contexts created and destroyed in
  turn in one process; each must have run its finalizers on its finalizer thread and stopped and joined that thread.
- `managed.internal-calls`: `ironnet --verify-internal-calls`, which checks that every `InternalCall` method of
  `corlib.dll` has a native implementation in the table of `src/corlib/corlib_main.c` and that every entry of the table
  has a method, binding by the exact signature as the runtime does.

An example runs with the command-line arguments listed in `examples/<Example>.args`, one per line, when that file
exists; empty lines are skipped. `examples/lib/*.cs` are libraries, each compiled to `<Name>.dll` beside the programs;
an example that lists library names, one per line, in `examples/<Example>.refs` is compiled against them and loads them
at run time through assembly binding. It reads `examples/<Example>.stdin` as standard input when that file exists, and
the null device otherwise; the reference outputs from .NET are produced with the same input.

`cmake/IronManaged.cmake` compiles `corlib.dll` and the examples with the `csc.dll` of the newest installed .NET SDK
(`-warnaserror+`) and registers the tests; `cmake/IronRunExample.cmake` runs one example and reports the first line
that differs. `corlib/corlib.csproj` builds the same sources for IDEs and for `tools/ApiAudit`; the CMake build is the
one the tests use.

## Expected outputs come from .NET

The files in `examples/expected/` are the output of the same programs on real .NET, never IronNet's own output. The
`iron_reference_outputs` target regenerates them:

```sh
cmake --build --preset default --target iron_reference_outputs
```

It compiles each example against the reference assemblies of .NET `IRON_REFERENCE_DOTNET_VERSION` (a cache variable,
default `10.0`), runs it there, and fails if a program does not exit with code 0 on .NET (or, for `examples/fatal/`,
does not fail). Behavior differs between
.NET versions (for example the default message of `AggregateException`, or `Queue<T>.Enumerator.Current` before
`MoveNext`), so the version is fixed and changing it means regenerating and reviewing every expected file.

An example prints only what is deterministic on .NET: no timings, memory sizes, hash codes or thread interleavings.
Where the exact exception or value is part of the behavior under test, the example prints it rather than asserting it,
so the comparison with the expected output checks it.

## Known failures

`examples/expected/known-failures.cmake` lists the examples that do not pass yet, each with the review finding that
explains it:

- `IRON_KNOWN_FAILING_EXAMPLES`: output differs from .NET. Both runs of the example are marked `WILL_FAIL`.
- `IRON_KNOWN_FAILING_STRESS_EXAMPLES`: passes normally, fails deterministically under `--gc-stress`. The stress run
  is marked `WILL_FAIL`.
- `IRON_UNSTABLE_STRESS_EXAMPLES`: fails only sometimes under `--gc-stress` (a thread race). The stress run is
  `DISABLED`, and CTest lists it as not run.

`WILL_FAIL` turns a fix into a test failure, so the change that fixes a defect also removes its entry. It also accepts
any failure, a crash included, so a known failure that starts crashing goes unnoticed.

## Running a program by hand

`ironnet --help` lists the host options. Unhandled exceptions and load errors are printed on stderr; `--debug-level
error` adds the runtime's own diagnostics, such as the token an instruction could not resolve. `--gc-stress` and
`--gc-threshold <bytes>` control collections. `--engine old` runs every method on the old interpreter; the default,
`--engine ir`, runs each method on IronIR when its translator supports it (`--debug-level trace --debug-components exec`
names the methods it leaves to the old interpreter and why).

## Comparison with .NET for a single program

`tools/ConformanceHost` compiles one example for .NET 10, the version the expected outputs record:

```sh
dotnet run --project tools/ConformanceHost -p:TestSource=../../examples/ValueCopyTest.cs
```

It writes `tools/ConformanceHost/bin/` and `obj/` (ignored by git). To check binding against the official contract,
compile an example with `csc -nostdlib -reference:<path>/netstandard.dll` (the `NETStandard.Library` 2.0.3 reference
assembly, see `tools/ApiAudit/README.md`) and run the result on IronNet with our corlib.

## API inventory

`tools/ApiAudit` lists the public and protected types and member signatures of the .NET Standard 2.0 reference that the
corlib does not declare; [API-INVENTORY.md](API-INVENTORY.md) holds its last summary. It compares one direction only
and does not check base types, interfaces, member flags or behavior. Its `--notices` option regenerates the list of
imported corlib files in `THIRD-PARTY-NOTICES.md` (see `tools/ApiAudit/README.md`).

## Benchmarks

`benchmarks/` holds managed benchmark programs, built only when `IRON_BUILD_BENCHMARKS` is on (with the managed build).
`cmake --build <dir> --target iron_run_benchmarks` runs each program `IRON_BENCHMARK_REPEAT` times (default 3) with the
scale factor `IRON_BENCHMARK_SCALE` (default 1), checks its output against `benchmarks/expected/<Name>.out` and prints
the best wall time; `iron_benchmark_reference_outputs` writes those expected outputs with real .NET. Performance numbers
come from a `release` build; the measured baseline is in [review/perf-interpreter.md](review/perf-interpreter.md).

## Presets and targets

| Preset | Build | State |
| --- | --- | --- |
| `default` | Debug, host compiler | all tests pass or are listed as known failures |
| `release` | Release with link-time optimization | same as `default` |
| `shared` | `iron` as a shared library | same as `default` |
| `asan` | Clang, AddressSanitizer and UndefinedBehaviorSanitizer | same as `default` |
| `tsan` | Clang, ThreadSanitizer | same as `default`, with no race reported |
| `m32` | GCC `-m32 -msse2 -mfpmath=sse` | same as `default` |
| `nogoto` | Debug, `IRON_ENABLE_COMPUTED_GOTO=OFF`: the IronIR loop dispatches with its `switch` | same as `default` |
| `cross-ppc64le`, `cross-ppc64`, `cross-s390x`, `cross-m68k`, `cross-aarch64` | GCC cross compiler for Linux on that CPU, tests under QEMU user emulation | not built yet: no target C library installed |
| `cross-windows-x86_64`, `cross-windows-i686` | mingw-w64 cross compiler for Windows, tests under Wine | builds without warnings; under Wine every test passes on x86-64, see below |

AddressSanitizer cannot run under an address-space limit (`ulimit -v`); bound it with
`ASAN_OPTIONS=hard_rss_limit_mb=...` and a timeout instead.

Clang builds the 32-bit x86 target too (`-m32`, i386) without warnings and without libatomic, and passes the tests.
MSVC, macOS and big-endian targets have not been built and run.

### Windows builds under Wine

The `cross-windows-*` presets use `cmake/toolchains/windows-mingw-x86_64.cmake` and `windows-mingw-i686.cmake`: the
mingw-w64 compiler `<triple>-gcc` (`x86_64-w64-mingw32`, `i686-w64-mingw32`), its headers and libraries from
`IRON_CROSS_SYSROOT` (default `/usr/<triple>/sys-root/mingw`, the Fedora mingw packages), and `wine` as
`CMAKE_CROSSCOMPILING_EMULATOR`, in front of the native tests and of `ironnet.exe`. Wine uses its default prefix
unless `WINEPREFIX` names another one. The corlib and the examples are built by the host's .NET SDK.

State: both presets build the runtime, the host, the native tests, the corlib and the examples without warnings.
Under Wine every CTest test passes on x86-64; on i686 the number, `Math` and stack-guard examples and the
internal-call check pass, and the full suite has not been rerun since they were fixed. The transcendental functions of
`Math` come from the platform's C library, on .NET too, so `MathFamilyTest` prints them with 15 significant digits.
The native unit tests pass on both; Wine reserves at least 1 MiB for a thread's stack, whatever smaller size
`CreateThread` asks for. The Windows backend has not run on real Windows, and MSVC has not built it.

### Cross builds under QEMU

The `cross-*` presets use the toolchain files of `cmake/toolchains`: the GNU cross compiler `<triple>-gcc`
(`powerpc64le-linux-gnu`, `powerpc64-linux-gnu`, `s390x-linux-gnu`, `m68k-linux-gnu`, `aarch64-linux-gnu`), the
target's C library from a sysroot, and `qemu-<cpu>` (or `qemu-<cpu>-static`) as `CMAKE_CROSSCOMPILING_EMULATOR`, which
CTest puts in front of the native tests and `cmake/IronRunExample.cmake` in front of `ironnet`. The corlib and the
examples are built by the host's .NET SDK, as on the host.

```sh
cmake --preset cross-s390x -DIRON_CROSS_SYSROOT=/path/to/s390x/sysroot
cmake --build --preset cross-s390x
ctest --preset cross-s390x
```

`IRON_CROSS_SYSROOT` defaults to `/usr/<triple>/sys-root`, where the Fedora cross packages install; it must hold the
target's glibc (headers, `crt1.o`, `libc`, `libpthread`, `libm`, `libatomic`), which QEMU also uses to run the
programs (`-L`). m68k runs as a 68040 (`-cpu m68040`); its 64-bit atomics come from libatomic.

State: with the cross compilers and QEMU installed but no target C library, the toolchain files configure up to the
compiler check, which fails to link (`cannot find crt1.o`); nothing has been built or run for these targets. The
examples whose results depend on byte order inside the runtime, and which are the first to run when a sysroot exists,
are `ByteOrderTest.cs` and `SmallRefTest.cs` (managed pointers to `bool`, `byte`, `sbyte`, `short`, `ushort` and
`char` locals and arguments in both engines).
