# Documentation

Start here. Find the task, read the doc it points to, then read the code. Each review report maps its area's code
(files, functions, line references) and lists the area's known defects; it is the area's reference until a dedicated
design doc replaces it.

| Task | Read |
| --- | --- |
| Build, run, test, compare with .NET | [testing.md](testing.md) |
| What is planned, in which order, and why | [roadmap.md](roadmap.md) |
| Known defects across the runtime | [review/README.md](review/README.md) |
| PE images, metadata tables, heaps, signatures, method bodies | [review/pe-metadata.md](review/pe-metadata.md) |
| IL semantics, opcodes, prefixes, exception handling, the run loop | [review/interpreter-semantics.md](review/interpreter-semantics.md) |
| Interpreter speed, call path, dispatch, benchmarks | [review/perf-interpreter.md](review/perf-interpreter.md) |
| IronIR, the prepared internal representation that will replace the IL loop (planned) | [design/ironir.md](design/ironir.md) |
| Type loading, identity, layout, generics, vtables, statics, assembly binding | [review/type-system.md](review/type-system.md) |
| GC, allocation, roots, finalization, handles, `src/core/memory.c` | [review/gc-memory.md](review/gc-memory.md) |
| The new memory manager: heap, allocation, roots, finalization (planned) | [design/gc.md](design/gc.md) |
| Threads, monitors, atomics, execution lock, platform backends | [review/threading-platform.md](review/threading-platform.md) |
| Internal calls, reflection, strings, formatting, console, the `ironnet` host | [review/native-corlib.md](review/native-corlib.md) |
| Managed corlib (`corlib/`), async/Task, collections, LINQ, contract fidelity | [review/managed-corlib.md](review/managed-corlib.md) |
| .NET Standard 2.0 API coverage | [API-INVENTORY.md](API-INVENTORY.md) and `tools/ApiAudit/README.md` |
| Build system, warnings, CI, endianness, alignment, undefined behavior | [review/portability.md](review/portability.md) |

When a subsystem is rewritten (see the roadmap), its change adds a design doc here describing the new code.
