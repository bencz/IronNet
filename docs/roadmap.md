# Roadmap

Everything in this document is **planned**; the current state of each area, with its known defects, is in
[docs/review](review/README.md). The goal is an ECMA-335 virtual execution system that runs programs compiled against
the official .NET Standard 2.0 reference assemblies with the same observable behavior as .NET, fast, on Windows, Linux,
macOS and other POSIX systems, on 32- and 64-bit, little- and big-endian CPUs.

## Decisions

- Native code is **C11 with fallbacks** (rules in AGENTS.md, Working rules); the build already uses C11, and the
  portability wrappers move from compiler builtins to `<stdatomic.h>` with per-compiler fallbacks.
- Managed code from dotnet/runtime under the **MIT license may be imported** into the corlib (rules in AGENTS.md, hard
  rule 9).
- The interpreter executes a **prepared internal representation**, never raw IL: each method is translated once into
  typed instructions with resolved operands. Computed-goto dispatch is optional, behind a CMake feature check, with a
  `switch` fallback; the prototype measured only a 0-25% difference between the two.
- The first new GC is **non-moving** (size-class blocks, thread-local allocation, side mark bitmaps). Generational
  collection comes later as sticky mark bits with a card-marking write barrier; a copying nursery is optional after
  that.
- Threads become parallel in steps: a fair global lock handed over at safepoints, then a safepoint stop-the-world
  protocol, then removal of the global lock once the loader, caches and GC are thread-safe.

## Stage 0: a safe base to develop on

Each item lands with its regression test. Reports referenced: [portability](review/portability.md),
[interpreter-semantics](review/interpreter-semantics.md), [gc-memory](review/gc-memory.md),
[threading-platform](review/threading-platform.md), [native-corlib](review/native-corlib.md),
[pe-metadata](review/pe-metadata.md).

1. Tests: a big-endian toolchain (zig or a cross sysroot) with the suite under qemu (s390x, ppc64); a mingw preset; CI
   running the presets.
2. Hostile input: one validation pass over the metadata tables at load (row counts and heap indexes; list columns are
   checked already); bounds for field access through byrefs and pointers; fuzz targets for the PE loader, metadata
   tables, signatures and method bodies beside the malformed-image test.
3. Provenance and licensing: check the managed ports written while consulting dotnet/runtime (`List<T>`, `Queue<T>`,
   `Stack<T>`, `HashSet<T>`, `ReadOnlyCollection<T>`, `AggregateException`, cancellation registration, `Array`) and give
   any file that contains copied code its MIT header, origin and notice entry; choose the project's own license (there
   is no `LICENSE` file).

## Stage 0b: code organization

Behavior-preserving changes that make the tree easier to work on; each keeps the suite green on every preset.

1. Public and internal headers: `include/iron/` keeps only the embedding API (`iron.h` and what it needs); the
   interpreter, GC, loader and thread headers move to internal headers under `src/`.
2. Named constants: the remaining raw ECMA-335 flag values (`attrs & 0x...`) become the enums of `types.h` and
   `metadata.h`; a table of well-known corlib types in the domain replaces `iron_domain_find_type(..., "System.X")`.
   Done in the type loader (`src/runtime/well_known.c`: `iron_type_is_well_known`, `iron_domain_well_known_type`,
   `iron_domain_primitive_type`). Remaining: the lookups by name in `exec.c` and `src/corlib`, then the
   `domain->type_*` fields they still read; the raw flag in `src/disasm/disasm.c`.
3. Split the monoliths by topic. Done for the type loader: `runtime.c` became `domain.c`, `assembly.c`,
   `type_loader.c`, `well_known.c`, `constructed_types.c`, `generics.c`, `signature.c`, `methods.c`, `fields.c`,
   `properties.c`, `method_table.c`, `type_relations.c`, `type_names.c`, `layout.c`, `statics.c` and `exec_method.c`
   (`iron_exec_method` and its frame setup), sharing `src/runtime/loader.h`. Remaining: `exec.c` into calls,
   exceptions, delegates, internal-call binding and value operations; its dispatch switch stays until Stage 2
   replaces it.
4. `.clang-format` matching the code, applied to the files a change touches.

## Stage 1: type system core

Reports: [type-system](review/type-system.md), [pe-metadata](review/pe-metadata.md).

1. Structural type identity (definition or element pointer plus arguments), names built only for reflection in .NET
   syntax.
2. Load levels (identity, hierarchy, layout, method table, initialized, failed) so recursive generics and CRTP
   constraints load; layout computed once; failures latched and raised as managed exceptions.
3. Method tables per ECMA-335 II.10.3 and interface maps per II.12.2 (newslot, final, MethodImpl, variance, default
   interface methods, array interfaces); `callvirt` by slot.
4. Static initialization: precise and `beforefieldinit` triggers, a parked cross-thread wait instead of the yield
   loop; thread statics; RVA statics aliasing the image. Done in the loader: the triggers (`iron_type_init_required`),
   the parked wait, RVA statics, and per-thread storage of `[ThreadStatic]` fields
   (`iron_field_get_thread_static_address`, marked by the GC); both engines run the triggers at calls and `newobj`;
   the old interpreter and reflection reach thread statics through that address (IronIR does not translate static
   field accesses yet). Remaining: a wait record per type.
5. Metadata access: schema-driven inline column getters, binary search over the sorted tables not covered yet
   (FieldLayout, DeclSecurity, FieldMarshal, ImplMap), a type-name hash per assembly, per-row token caches, one
   depth-limited signature module replacing the five walkers, and
   MemberRef signatures matched on resolved types rather than simple names. Done: the sorted-table searches, the
   type-name index, the per-method token caches, MemberRef matching on resolved types for methods and fields, and the
   loader's signature module (`signature.c`). Remaining: the resolvers of `exec.c` that duplicate it
   (type-system.md, Duplicated resolvers), function-pointer types, and the column getters.
6. Assembly binding: AssemblyRef resolution through facades, loaded assemblies and probe paths; ExportedType
   forwarding; one startup path shared by `src/iron.c` and `src/main.c`. Done, with CoreCLR's culture and version
   checks and a binder for `Assembly.Load` (`iron_domain_bind_assembly`). Remaining: multi-module assemblies.
7. Managed `RuntimeType` objects instead of raw descriptors.
8. Value model fixes that do not wait for Stage 2: one native-int representation, saturating float-to-int conversion,
   64-bit indices and lengths, `constrained.` boxing rule. Done: saturating conversions in both engines
   (`src/runtime/ir/ir_arith.h`, `examples/ConversionSaturationTest.cs`).

## Stage 2: execution core

Reports: [perf-interpreter](review/perf-interpreter.md), sections 4 and 5;
[interpreter-semantics](review/interpreter-semantics.md), section 4. Design: [design/ironir.md](design/ironir.md),
which also gives the migration order. State: migration steps 1 and 2, the object-reference, managed-pointer and
value-type parts of step 3 and step 4 are in (the front end, the translator, the loop, the frame stack, the two-pass
exception dispatcher and the precise root maps, for static and instance methods over numbers, object references,
managed pointers and value types, with or without exception clauses, beside the old interpreter, selected with
`--engine`); items 1 to 3 below are done for that subset only. Next is the rest of step 3 (delegates, thread
statics), then step 5.

1. Preparation pass: basic blocks, abstract stack typing, validation (operands, branch targets, stack depth, value
   categories, entry into exception regions, prefix combinations, `InvalidProgramException`), resolved operands
   (field offsets, method pointers, type handles, vtable slots, interned strings), class-init guards that rewrite
   themselves, exception clauses and GC reference maps per safepoint.
2. Register-based internal representation with 16-bit opcodes, typed operations, untagged 8-byte slots, value types
   inline in frames, locals and arguments stored at their real width (fixes byrefs on big-endian).
3. One contiguous growable stack per thread; managed calls without C recursion; `tail.` and `jmp` by frame reuse;
   stack overflow detected at call time; `calli` (managed and unmanaged), varargs with `ArgIterator`, and the
   `readonly.`, `unaligned.` and `volatile.` prefixes on every instruction they apply to.
4. Two-pass exception handling (filters before inner `finally` blocks).
5. Inline caches for interface calls, intrinsics (`String.Length`, `get_Chars`, `Array.Length`, `Math`, `Span`,
   `Unsafe`, `Interlocked`, `Volatile`), superinstructions, shared code for reference-type generic instantiations.
6. Internal calls bound once per method from one generated table, receiving argument slots directly; shadow-stack
   handle scopes for native code that holds managed references.

Expected effect (measured on a prototype): 20-50x on arithmetic loops and calls; far more on corlib-heavy code once
token resolution leaves the hot path.

## Stage 3: memory manager

Report: [gc-memory](review/gc-memory.md), sections 4 and 5. Design: [design/gc.md](design/gc.md) (reviewed;
steps 1 to 4, 5a, 5b and 5c implemented), which also gives the migration order.

1. Two-word object header (method table, sync word with thin lock, hash or monitor index); precomputed GC descriptors.
   The two-word header (type and a sync word holding the monitor and the `NO_FINALIZE` flag) and the GC descriptors
   are implemented; the thin lock and the hash code in the sync word are not.
2. Size-class heap in aligned chunks, thread-local allocation, O(1) address-to-object lookup, large-object space,
   explicit mark stack, lazy sweep, adaptive pacing, catchable `OutOfMemoryException`.
3. Precise roots from the Stage 2 frame maps; statics registry; handle table with `GCHandle`, `WeakReference`,
   `ConditionalWeakTable`. The statics registry, the handle table, `GCHandle` and `WeakReference` are implemented.
4. Finalizer thread with a ready queue and `GC.WaitForPendingFinalizers`; no managed code inside the collector.
5. Sticky-mark generational collection with a card-marking barrier; parallel marking.

## Stage 4: threads and async

Reports: [threading-platform](review/threading-platform.md), [managed-corlib](review/managed-corlib.md).

1. Fair global lock with handoff at safepoints; blocking calls marked GC-safe; then the safepoint stop-the-world
   protocol; then removal of the global lock (loader lock, per-type init locks, thread-safe caches, memory-model
   mapping of `volatile.` and `Interlocked`).
2. Thread lifecycle: background threads, unhandled exception policy, join through an exit event, cleanup at exit.
3. Monitors: thin locks, inflation to fat monitors with FIFO queues, one park object per thread, monotonic timeouts;
   `WaitAny`/`WaitAll`, `Interrupt`.
4. Runtime thread pool with work-stealing queues, one timer queue, an I/O poller (epoll, kqueue, IOCP, poll fallback).
5. Task layer on the pool. Done: the state-machine box is the task, cached completed tasks, the first await
   continuation run inline behind a stack guard, `Timer`, `SemaphoreSlim`, `ExecutionContext` and `AsyncLocal<T>`
   (managed-corlib section 2), and dotnet/runtime's TPL: `TaskScheduler`, `TaskFactory`, continuation options,
   attached children, `UnobservedTaskException`. Planned: `Parallel`, `ConcurrentExclusiveSchedulerPair`, the other
   `*Slim` primitives.

## Stage 5: corlib

Report: [managed-corlib](review/managed-corlib.md), sections 3 to 5; [native-corlib](review/native-corlib.md).

1. Contract-shape fixes that unblock netstandard2.0 binaries. Done: `Chars` indexers, dictionary enumerator structs,
   `Interlocked.CompareExchange<T>`, exception constructors, primitives' `Equals`/`GetHashCode`/`IFormattable`,
   delegate equality, `Task.Result`, `IConvertible`, `Decimal`, the reflection equality operators and the members of
   `examples/ContractOperatorsTest.cs`. Remaining: `Type : MemberInfo` (needs a managed
   `RuntimeType` from the VM).
2. Assembly split: `System.Private.CoreLib` for what the VM knows; generated forwarder facades for `netstandard`,
   `mscorlib`, `System.Runtime` and the other contract assemblies.
3. Imports from dotnet/runtime (MIT) for code that is not coupled to the VM. Done, from tag `v10.0.0` adapted to the
   VM (`THIRD-PARTY-NOTICES.md`): number formatting and parsing, strings, `StringBuilder`, encodings, invariant-mode
   globalization, text readers and writers, date and time formatting, `System.Linq.Enumerable`, the generic and
   non-generic collections, `System.Collections.ObjectModel`, the default comparers, `Debug`, `Version`, `Decimal`,
   `Convert`, `BitConverter`, `Enum`, tuples, `Lazy<T>`, `Random`, `Guid`. Next: concurrent collections, the TPL,
   thread pool and timer queue; then the larger namespaces (`System.Xml`, `System.Net`, `System.Data`, ...) as
   separate assemblies.
4. Native bulk primitives for loops over raw memory. Done: string search, compare, hash, copy and fill
   (`SpanHelpers`), the ASCII runs of ignore-case comparison and case mapping, number digit loops. Next: transcoding,
   array fast paths; `Span<T>` first in its portable form, then with byref fields.
5. Reflection beyond member lookup. Done: `MethodBase.Invoke` argument rules with `TargetInvocationException`,
   `Delegate.CreateDelegate` over `iron_delegate_bind`, `DynamicInvoke`. Next: `ReflectedType`, custom attribute
   decoding, a `Binder`, manifest resources, serialization support, and the `System.Reflection.Emit` surface of the
   contract.
6. ApiAudit reverse diff (extra members, base types, interfaces, flags) and three-way differential tests (our corlib,
   real .NET, the netstandard reference) in CTest.

## Stage 6: platform completion

1. P/Invoke and marshalling (native library loader, calling conventions, structs, strings, callbacks, last error).
2. File system, sockets, processes, time zones, environment, console through the platform backends.
3. macOS, BSD, AIX backends verified; CI matrix covering Windows MSVC x64/x86, Linux GCC/Clang x64/i686,
   macOS arm64, and big-endian s390x/ppc64 under qemu.
4. A conformance map of ECMA-335 by partition and section (CTS/CLS, metadata, IL, libraries and profiles, debug
   interchange), each section with the tests that demonstrate it. Support for a section, an API family or a platform is
   claimed only once contracts, binary execution and the platform matrix demonstrate it.

## Order and dependencies

Stage 0 comes first and is short. Stage 1 items 1-4 and Stage 5 item 1 can proceed in parallel. Stage 2 depends on
Stage 1 (method tables, token caches). Stage 3 needs the frame maps of Stage 2, though its allocator and header work can
start earlier. Stage 4 item 1 needs Stages 2 and 3 for the final step (no global lock). The corlib imports in Stage 5
item 3 need Stage 1 binding and the runtime features listed in the managed-corlib report.
