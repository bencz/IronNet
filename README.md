# IronNet

IronNet is a Common Language Infrastructure (ECMA-335) runtime written in C. It loads .NET assemblies (PE/COFF images
with CLI metadata) and interprets their IL, with its own base class library (`corlib/`, written in C#) and internal
calls implemented in C.

The goal is to run programs compiled against the official .NET Standard 2.0 reference assemblies with the behavior of
.NET, fast, on Windows, Linux, macOS and other POSIX systems, on 32- and 64-bit, little- and big-endian CPUs. The
runtime is not there yet: [docs/review](docs/review/README.md) lists the known defects and
[docs/roadmap.md](docs/roadmap.md) the plan. Start with [docs/README.md](docs/README.md).

## Requirements

- CMake 3.21 or later and a C compiler: GCC, Clang or MSVC.
- The .NET SDK 8 or later, to compile the corlib and the example programs.

## Build and test

```sh
cmake --preset default
cmake --build --preset default
ctest --preset default
```

This builds into `build/default` (Debug): the `iron` static library, the `ironnet` host, the native unit tests, and,
when `dotnet` is found, `managed/corlib.dll` and one program per file in `examples/`. CTest runs the unit tests and
every example three times: normally, under `--gc-stress`, and on the old interpreter alone (`--engine old`; see
[docs/testing.md](docs/testing.md)). Other presets: `release`, `asan` (Address and UndefinedBehavior sanitizers,
Clang), `tsan` (ThreadSanitizer, Clang), `m32` (32-bit x86, GCC), `nogoto` (the IronIR loop's `switch` dispatch) and
`shared` (shared library). A plain `cmake -S . -B <dir>` builds RelWithDebInfo.

Options: `IRON_BUILD_SHARED` (shared library), `IRON_BUILD_CLI` (the host), `IRON_BUILD_TESTS` (unit tests),
`IRON_BUILD_MANAGED` (corlib, examples and their tests), `IRON_BUILD_BENCHMARKS` (the managed benchmarks of
`benchmarks/`, see [docs/testing.md](docs/testing.md)), `IRON_ENABLE_COMPUTED_GOTO` (computed-goto dispatch of the
IronIR loop where the compiler supports it, default on), `IRON_ENABLE_IPO` (link-time optimization in optimized
builds; a static `libiron` built with it holds compiler-specific objects, so link it with the same compiler),
`IRON_WARNINGS_AS_ERRORS`.

## Run a program

```sh
build/default/ironnet --corlib build/default/managed/corlib.dll build/default/managed/HelloWorld.exe
```

A program of your own is compiled against `corlib.dll` with the same `csc` options as the examples (see
`cmake/IronManaged.cmake`). Tests, failure diagnosis and comparison with .NET are described in
[docs/testing.md](docs/testing.md).

## Embedding

The public C API is in `include/iron/` (`iron/iron.h` is the entry point). `iron_host_start` takes an
`iron_host_config_t` (the corlib path, the application directory, assembly search paths, execution settings) and
creates the domain and its execution context, registers the internal calls and loads the corlib; load the program into
`host.domain` with `iron_domain_load_assembly`, run it with `iron_host_run`, and end with `iron_host_stop`.
`iron_run_assembly` and `iron_run_assembly_memory` do all of it for one program; `src/main.c` uses the same sequence.
