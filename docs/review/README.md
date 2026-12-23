# Review findings

These reports are the known-defect backlog of the runtime, produced by a full review of commit `435832d` (nine
independent reviewers, one per area, each checking its findings with probes against real .NET 8/10/11, ASan, UBSan,
TSan, valgrind and callgrind on Linux x86-64, `-m32`, and mingw i686/x86_64 under wine). Each finding is marked
CONFIRMED (reproduced) or PLAUSIBLE (strong code evidence, not reproduced). Big-endian findings come from code reading
and a freestanding model under `qemu-m68k`, because no big-endian libc sysroot was available.

The reports are kept as the current list of known defects, not as history. When a change fixes a finding, the same
change deletes that finding from its report (or marks the remaining part); a report whose findings are all fixed is
deleted. Line numbers refer to `435832d` and drift as the code changes; the descriptions and repro shapes stay valid.
The staged plan that addresses them is [docs/roadmap.md](../roadmap.md).

| Area | Report | Scope |
| --- | --- | --- |
| PE and metadata | [pe-metadata.md](pe-metadata.md) | `src/pe`, `src/metadata`, signature decoding |
| Interpreter semantics | [interpreter-semantics.md](interpreter-semantics.md) | `src/runtime/exec.c`, run loop, IL semantics |
| Type system | [type-system.md](type-system.md) | loader files of `src/runtime/loader.h`, loading, layout, dispatch, generics |
| GC and memory | [gc-memory.md](gc-memory.md) | `src/gc`, `src/core/memory.c`, rooting |
| Threading and platform | [threading-platform.md](threading-platform.md) | monitors, `src/platform` backends, `src/core/platform.c` |
| Native corlib | [native-corlib.md](native-corlib.md) | `src/corlib/*.c`, internal call binding, `src/main.c` |
| Managed corlib | [managed-corlib.md](managed-corlib.md) | `corlib/**/*.cs`, `tools/ApiAudit`, `tools/ConformanceHost` |
| Interpreter performance | [perf-interpreter.md](perf-interpreter.md) | benchmarks, profiles, target interpreter design |
| Build and portability | [portability.md](portability.md) | CMake, tests, CI, endianness/alignment/UB audit |

## Cross-cutting picture

Worth keeping, according to the reviewers of each area: the metadata parsers (byte-wise little-endian,
alignment-safe; the metadata root, stream headers, `#~` header, row sizes and heap accessors survived 4,000
mutations, and the PE header checks, method-body parser and signature walkers are now bounded too), the integer/float
arithmetic and conversion bodies of the interpreter (a differential test against .NET
matched), the `memcpy`-based field access, the platform backend split, and several careful managed ports (`List<T>`,
`Queue<T>`, `Stack<T>`, `HashSet<T>`, `ReadOnlyCollection<T>`, `AggregateException`, cancellation registration). Those
ports were written while consulting dotnet/runtime sources and carry no origin or license header; whether they contain
copied code is not recorded.

To be rewritten, according to the reviewers of each area: the execution core (frames, value representation, dispatch,
call path, exception unwinding), the type loader's identity and load ordering, the GC, the threading model, internal
call binding, and the Task/scheduling layer of the corlib.

Most severe findings, grouped by the defect they share (CONFIRMED unless marked otherwise):

| Defect | Effect | Reports |
| --- | --- | --- |
| Managed calls recurse on the C stack and keep their arguments on a 16,384-slot evaluation stack | Recursion ends with `Stack overflow.` after a few thousand frames (Release: a one-argument method between 3,000 and 3,600, a six-argument one between 2,300 and 2,400); no `tail.` | interpreter-semantics, perf-interpreter |
| Virtual and interface dispatch by name and signature, no method tables | Slow first call per (type, method); no accessibility or default interface method rules | type-system, interpreter-semantics, perf-interpreter |
| Type identity keyed by display names | Distinct types alias (partially loaded nested types, generic parameter names) | type-system |
| Generic constraints validated before the instantiation cache lookup | CRTP constraints (`where T : Base<T>`) overflow the native stack | type-system |
| GC: byref and pointer roots resolved by walking the object list, recursive mark, finalizers inline in the collector | Collection cost grows with byref roots times heap size; stack overflow at 30k-node lists; finalizers run inside the collection | gc-memory |
| One global execution lock, handed over every 4,096 instructions | No parallelism; threads run one at a time | threading-platform, gc-memory, interpreter-semantics |
| No thread pool: one OS thread per `await`, `Task.Run`, `Delay`, `CancelAfter` | Async programs hang or die after a few hundred suspensions | managed-corlib, threading-platform, gc-memory |
| Static constructors run only on static field access | Missing initialization (no run on static method calls or `newobj`) | type-system, interpreter-semantics, threading-platform |
| MemberRef signatures matched by simple type names | The wrong overload is called when two parameter types share a simple name | type-system, pe-metadata |
| No assembly binding (`AssemblyRef`, `ExportedType` never read) | No program with a dependency runs | type-system, pe-metadata |
| No method preparation: IL decoded and dispatched per instruction | Hundreds of native instructions per IL op | perf-interpreter, type-system |
| Value types are separate GC objects on the evaluation stack | 7 allocations per struct copy chain; async state machines pay it | perf-interpreter, gc-memory |
| Native-int arithmetic, float-to-int UB | Wrong values on every platform | portability, interpreter-semantics |
| Byrefs to sub-int32 locals point at the start of a 32-bit slot (PLAUSIBLE: code reading and a freestanding model only) | Wrong byte read on big-endian | portability, interpreter-semantics, perf-interpreter |
