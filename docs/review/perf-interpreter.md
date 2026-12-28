# IronNet review: perf-interpreter

Scope: `src/runtime/exec.c`, `src/runtime/exec_method.c` (the run loop `iron_exec_method`), `include/iron/exec.h`,
`include/iron/types.h`, the loader's call and lookup paths (`src/runtime/method_table.c`, `methods.c`, `fields.c`, ...;
`runtime.c` at the review commit), `src/runtime/opcode_table.c`, `include/iron/opcodes.h`, plus whatever showed up hot.

Method: Release (`-O3`) and RelWithDebInfo builds at commit 435832d, GCC 16.2.1, i9-11900K, x86-64 Linux. `perf` could
not be used (perf_event_open is blocked in the sandbox), so all profiles are callgrind. Instruction counts (`Ir`) are
exact and are the primary metric; they are per loop iteration, obtained by differencing two runs of different N.
Wall-clock numbers are best-of-3 on a machine shared with other reviewers, so treat them as ±20%. IL instructions per
iteration were counted from `--trace` output.

## 1. Summary

- The interpreter executes about **240 native instructions per trivial IL instruction** (ldloc, add, blt) in a nested
  frame and **374 in the outermost frame**; that is 16-25 ns per IL op. A prototype of the proposed design does the same
  loop in 7.1 Ir per IL op (stack IR) or 3 Ir per original IL op (register IR), i.e. **34x to 78x fewer instructions,
  20x to 50x less time**.
- Nothing is resolved ahead of time; method, field and type tokens are resolved once per method object and cached
  (`src/runtime/token_cache.h`), TypeRefs once per assembly row. The numbers in this report were measured before those
  caches and the other changes listed in section 2.4.
- Value types on the evaluation stack are **heap-allocated GC objects**; `v = AddVec(v, d)` on a two-int struct does 7
  GC allocations and 17 `malloc`s per iteration (22,190 Ir).
- `callvirt` resolves through the loader's method tables, once per (type, method), cached in the type's
  `dispatch_cache`; at the review commit it searched names up the hierarchy and got `new`/`newslot` methods wrong.
- A **global lock** serializes all threads. It is handed to a waiting thread after each batch of 4,096 instructions, in
  any frame, so threads interleave but never run in parallel.
- **Recursion depth**: every managed call nests C calls, so the native stack bounds the depth (a one-argument method
  stops between 3,000 and 3,600 frames in a Release build on an 8 MB stack), and the 16,384-slot evaluation stack,
  which holds the arguments of every active call, stops a six-argument method between 2,300 and 2,400 frames.
- Small, low-risk changes prototyped in a scratch copy (build flags, no per-instruction lock, trace compiled out, three
  token caches, no heap scan, one dispatch cache) gave **2.7x to 27x** depending on the benchmark, with identical output
  on six of the seven example programs I compared. They are stopgaps; the architecture in section 4 is the real fix.

## 2. Benchmarks

One C# file, each case selected by argv, loops run inside a static method (`Run`) so they execute in a nested frame;
`mainloop` is the same integer loop placed directly in `Main`.

### 2.1 IronNet at the review commit

| Benchmark (loop body) | IL ops/iter | Ir/iter | Ir per IL op | ns/iter |
|---|---|---|---|---|
| `mainloop`: `s += i ^ (s >> 3)` in `Main` | 15 | 5,607 | 374 | 370-427 |
| `intloop`: same, nested frame | 15 | 3,605 | 240 | 242-290 |
| `longloop`: same with `long` | 17 | 4,105 | 241 | 302 |
| `dblloop`: `s = s * 0.5 + i` | 14 | 3,396 | 243 | 257 |
| `switch`: 5-way `switch (i & 7)` | 18 | 4,211 | 234 | 500 |
| `sfield`: static field read+write | 11 | 3,034 | 276 | 265 |
| `field`: instance field read/write x3 | 18 | 5,203 | 289 | 352 |
| `array`: `int[]` store + load | 23 | 5,681 | 247 | 535 |
| `arrayobj`: `object[]` store + load | 21 | 6,381 | 304 | 590 |
| `call1`: static `Inc(s)` | 14 | 4,390 | 314 | 342 |
| `call`: static `Add(s, i)` | 15 | 4,746 | 316 | 420 |
| `virt`: virtual call | 15 | 5,468 | 365 | 460 |
| `iface`: interface call | 15 | 5,366 | 358 | 685 |
| `delegate`: delegate invoke | 15 | 6,146 | 410 | 440 |
| `lambda`: closure `Func<int,int>` | 16 | 50,641 | 3,165 | 3,240 |
| `generic`: `Id<int>(i)` | 14 | 5,552 | 397 | 465 |
| `genericref`: `Id<string>(s).Length` | 15 | 14,370 | 958 | 1,755 |
| `strlen`: `t += s.Length` | 12 | 11,353 | 946 | 795 |
| `stridx`: `t += s[i % 11]` | 15 | 12,749 | 850 | 925 |
| `math`: `Math.Sqrt(i) + Math.Abs(-i)` | 18 | 31,615 | 1,756 | 2,640 |
| `box`: `o = i; s += (int)o` | 15 | 9,376 | 625 | 685 |
| `cast`: `castclass` + `isinst` | 23 | 5,991 | 260 | 455 |
| `tryfin`: try/finally, no throw | 18 | 4,463 | 248 | 315 |
| `exc`: throw + catch one frame up | 44 | 39,765 | 904 | 2,950 |
| `alloc`: `new Node(i)` + 2 field stores | 25 | 20,249 | 810 | 1,440 |
| `structlocal`: `v.X += i; v.Y += v.X` | 22 | 7,089 | 322 | 575 |
| `struct`: `v = AddVec(v, d)` (2-int struct) | 30 | 22,190 | 740 | 1,840 |
| `strconcat`: `s = s + "a"` | 15 | 29,963 | 1,998 | 2,260 |
| `sb`: `StringBuilder.Append(char)` | 50 | 45,392 | 908 | 3,460 |
| `foreach` over `List<int>` | 59 | 203,852 | 3,455 | 13,050 |
| `list`: `List<int>.Add` + indexer | 85 | 322,486 | 3,794 | 20,200 |
| `dict`: `Dictionary<int,int>` set + `TryGetValue` | 358 | 1,567,627 | 4,379 | 265,500 |

Derived single-operation costs (total minus 240 Ir for each other IL op):

| Operation | Ir | What a prepared interpreter needs |
|---|---|---|
| static call + ret | 1,500-1,600 | 15-25 |
| virtual / interface call + ret | 2,250-2,350 | 25-35 |
| `String.get_Length` (internal call via MemberRef) | 8,700 | 3-5 as intrinsic |
| `Math.Sqrt` / `Math.Abs` | about 13,900 each | 3-5 as intrinsic |
| `box` + `unbox.any` of `int` | 6,250 | about 60 (mostly allocation) |

Other measured facts:

- Startup: a program that does nothing but parse args and print one line executes **280 M instructions (about 22 ms)**
  before `Main` finishes; `HelloWorld` takes 10 ms. This is eager, name-based type loading (see finding on TypeRef
  resolution).
- Fib(22) (57,313 calls): 14-15 ms, about 250 ns per call.
- Exceptions: about 0.7 us per unwound frame on top of the base throw cost (depth 0: 40 us, depth 100: 109 us, depth
  200: 191 us in a `Main`-level loop where the heap scan dominates).
- `Dictionary` at 100,000 iterations took 33.6 s.

### 2.2 Where the time went at the review commit

`intloop`, per iteration (3,605 Ir, 15 IL ops):

| Ir | Function | Why |
|---|---|---|
| 1,581 | `iron_exec_instruction` | 105 per op: prologue, re-validation, 3 trace checks, giant shared ldloc/stloc case, epilogue |
| 255 | `pthread_getspecific` | TLS lookup of current thread, once per op |
| 210 + 105 | `iron_exec_enter_execution` / `leave` | per-instruction lock protocol |
| 195 + 105 | `iron_exec_get_current_thread`, `iron_tls_get` | same |
| 195 | `iron_exec_method` | per-instruction outer loop |
| 150 | `iron_opcode_info` | table lookup used only for trace text |
| 136 | `iron_debug_should_log` | 3 calls per op (trace disabled) |
| 144 + 132 + 72 | `iron_stack_pop` / `push` / `push_i32` | not inlined (see `-fPIC` finding) |
| 120 | `iron_opcode_is_prefix` | called after every op |
| 102 | `push_stack_value_copy` | value-type check on every ldloc |
| 75 | `iron_opcode_decode` | not inlined |

In the outermost frame add 114 Ir of `pthread_mutex_lock`/`unlock` per op (`mainloop`: 5,607).

`strlen` (one `s.Length` per iteration, 11,353 Ir): `iron_type_resolve_token` 1,404, `strcmp` 1,074,
`iron_assembly_find_type` 537, `iron_metadata_read_row` 380, `iron_hash_string` 350, `snprintf` internals about 950,
`find_member_reference_method` 271. All of it is re-resolving the same MemberRef token.

`dict` (1.57 M Ir): `iron_gc_find_containing_object` 672,882 (43%), `iron_metadata_read_row` 391,000 (5,121 row reads
per iteration), `iron_type_find_method_implementation` 47,127, `validate_generic_argument_set` 42,173, plus 131
`snprintf` calls and 125 `malloc`s per iteration.

`struct` (22,190 Ir): 7 `iron_gc_alloc_object`, 17 `malloc`/`free` pairs, 21 `compute_static_field_layout` calls, 7
mutex lock/unlock pairs, 3 GC handle alloc/free, 88 `iron_debug_should_log` calls.

`call1` per call: 3 `malloc`/`free`, 4 `strcmp`, 1 heap scan, 16 TLS lookups for 14 ops.
`alloc` per `new Node(i)`: 10 `malloc`s, 90 `strcmp`s, 2 GC handles, layout recomputed.

### 2.3 Prototypes (scratch copies, repository untouched)

Stopgap patches on the existing interpreter, cumulative. ns/iter, best of 3:

| Benchmark | base | P1 | P2 | P4 | base/P4 |
|---|---|---|---|---|---|
| `mainloop` | 427 | 100 | 102 | - | 4.2x |
| `intloop` | 290 | 105 | 100 | - | 2.9x |
| `call1` | 342 | 150 | 155 | - | 2.2x |
| `virt` | 460 | 215 | 205 | 167 | 2.8x |
| `array` | 535 | 152 | 147 | - | 3.6x |
| `strlen` | 795 | 575 | 110 | - | 7.2x |
| `math` | 2,640 | 1,730 | 200 | - | 13x |
| `box` | 685 | 430 | 215 | - | 3.2x |
| `alloc` | 1,440 | 970 | 510 | - | 2.8x |
| `sb` | 3,460 | 1,980 | 540 | 530 | 6.5x |
| `lambda` | 3,240 | 2,270 | 1,300 | 230 | 14x |
| `foreach` | 13,050 | 10,050 | 1,000 | 650 | 20x |
| `list` | 20,200 | 14,950 | 5,050 | 950 | 21x |
| `dict` | 265,500 | 240,000 | 220,500 | 9,650 | 27x |

- P1 = `-fno-semantic-interposition -flto`, trace macros compiled out, `iron_opcode_info`/`iron_opcode_is_prefix` calls
  removed, execution lock no longer cycled per instruction. Flags alone: `-fno-semantic-interposition` 14% faster, plus
  `-flto` 2.1x faster on `intloop`.
- P2 = P1 + three direct-mapped caches keyed by (current method, token) for method, type and field tokens (about 80
  lines).
- P3 = P2 + no heap scan for object arguments and for byrefs to frame slots. `dict` 220 us to 21 us; call cost no longer
  depends on heap size (4,000 live objects, 20,000 calls: 234 ms to 4 ms).
- P4 = P3 + a (receiver type, contract method) to implementation cache in `callvirt`.
- Output of HelloWorld, LinqTest, GenericTest, CollectionsCoreTest, PolymorphismTest, InterfaceTest was byte-identical
  to the baseline. TaskTest differed, expected because P1 removes the lock that currently serializes threads.

Target-design prototype: a 150-line standalone C interpreter with pre-decoded 16-bit IR, typed opcodes, untagged 8-byte
slots, one contiguous frame stack, calls without C recursion. Results verified equal to IronNet's (`r=1909978263` for
`intloop` 200,000; `r=-608837536` for `field`).

| Program | IronNet Ir/iter | stack IR, goto | stack IR, switch | register IR, goto | register IR, switch |
|---|---|---|---|---|---|
| `intloop` | 3,605 | 107 | 145 | 46 | 60 |
| `call1` | 4,390 | 114 | 149 | 51 | 63 |
| `field` | 5,203 | 139 | 185 | 60 | 76 |

| Program | IronNet ns/iter | stack IR, goto | stack IR, switch | register IR, goto | register IR, switch |
|---|---|---|---|---|---|
| `intloop` | 242-290 | 12.2 | 13.1 | 5.2 | 5.0 |
| `call1` | 342 | 10.4 | 12.6 | 6.5 | 6.6 |
| `field` | 352 | 13.4 | 16.2 | 5.8 | 6.6 |

Two things to take from this. The IR redesign is worth 20x to 60x; computed goto versus a portable switch is worth only
0% to 25% on this CPU, so the strict-C99 fallback costs little. Register IR with fused compare-and-branch is about 2.3x
better than a 1:1 stack IR.

### 2.4 Current state, measured on a Release build

What is in place now: the call path keeps its arguments on the evaluation stack (no heap scan, no handles, no copies
into a temporary array); method, field and type tokens are cached per method, TypeRefs per assembly row, and virtual
and interface implementations per (type, method) (`dispatch_cache`); the call kind (`method->call_flags`) and the
bound internal call (`method->internal_call`) are cached on the method; sorted metadata tables and list columns are
searched in O(log n); `iron_exec_instructions` runs up to `IRON_EXECUTION_QUANTUM` (4,096) instructions per call and the
execution lock is offered to a waiting thread only between such batches; the per-instruction trace checks are one
`iron_debug_should_log` call; `ldarg.0-3`, `ldloc.0-3` and `stloc.0-3` have their own cases; the hash map stores
entries inline; frames live in the thread's frame arena; the LE readers and GCC/Clang atomics are inline.

Best of three wall times of one benchmark program (Release, x86-64). "Before" is the tree without the GC's hash-map
object validation and adaptive trigger, the instruction batches with the lock hand-over, the cached call
classification and internal call, and the dispatch cache; "After" is the current tree (execution quantum 4,096; these
single-thread benchmarks never hand the lock over).

| Benchmark | Work | Before (s) | After (s) |
| --- | --- | --- | --- |
| loop | 3,000,000 iterations of `s += i ^ (i >> 3)` | 0.36 | 0.23 |
| calls | `Fib(30)` | 0.31 | 0.22 |
| arrays | 3,000 rounds over an `int[1024]` and a struct array of 256 | 0.66 | 0.48 |
| virtual | 5,000,000 iterations of a class virtual call plus an interface call | 2.52 | 1.86 |
| generic | 200,000 iterations of `Dictionary<int,int>` set and `TryGetValue` plus `List<int>.Add` | did not finish in 120 s | 1.12 |
| alloc | 2,000,000 allocations plus a string concatenation | 2.25 | 2.00 |

### 2.5 Benchmark programs in the repository

`benchmarks/` holds eleven C# programs (startup, arithmetic, calls, fields, arrays, virtual/interface/delegate dispatch,
generic collections, allocation and boxing, strings, exceptions, structs), built when CMake runs with
`-DIRON_BUILD_BENCHMARKS=ON` (default OFF). Each takes an optional scale factor as its first argument
(`IRON_BENCHMARK_SCALE`, default 1) and prints checksums. `cmake --build <dir> --target iron_run_benchmarks` runs each
program `IRON_BENCHMARK_REPEAT` times (default 3), fails when an output differs from `benchmarks/expected/<Name>.out`
(checked at scale 1 only), and prints the best wall time; `iron_benchmark_reference_outputs` regenerates the expected
files on .NET with `cmake/IronReferenceOutputs.cmake`. Measure on a Release build (`--preset release`).

Baseline of the current interpreter (Release, GCC 16.2.1, i9-11900K, best of 3, seconds): Empty 0.007, Arithmetic
0.623, Calls 0.425, Fields 1.291, Arrays 0.740, Dispatch 0.869, Collections 1.257, Allocation 0.480, Strings 0.357,
Exceptions 0.327, Structs 1.224. What each program runs is in [design/ironir.md](../design/ironir.md), section 2.1.

### 2.6 IronIR, migration steps 2 to 4

IronIR runs the static and instance methods over numbers, object references, managed pointers and value types, with
or without exception clauses (design/ironir.md, section 14, steps 2 to 4, step 3 without delegates and thread
statics); every other method stays on the old interpreter. Both engines are in one binary (`--engine old|ir`), so the
table compares them on the same build: Release, GCC 16.2.1, i9-11900K, computed-goto dispatch. User-mode instructions
(`perf stat -e instructions:u`, whole process, startup and the runtime's own threads included, the lower of two runs)
are the figure that counts; wall times on the shared machine varied by up to 50 percent. The columns "step 2 subset",
"step 3, objects", "step 3, pointers" and "step 3, value types" were measured on earlier trees (the step 2 subset
with reference homes turned off in the translator); the last three columns are the current tree.

| Benchmark | Step 2 subset (M) | Step 3, objects (M) | Step 3, pointers (M) | Step 3, value types (M) | Old engine (M) | IronIR (M) | IronIR / old |
| --- | --- | --- | --- | --- | --- | --- | --- |
| Empty | 17 | 18 | 18 | 19 | 18 | 19 | 1.06 |
| Arithmetic | 291 | 293 | 293 | 294 | 5,384 | 294 | 0.055 |
| Calls | 284 | 285 | 285 | 286 | 3,778 | 283 | 0.075 |
| Fields | 11,397 | 8,104 | 453 | 455 | 11,436 | 455 | 0.040 |
| Arrays | 6,017 | 6,002 | 436 | 434 | 6,107 | 434 | 0.071 |
| Dispatch | 6,383 | 5,419 | 5,241 | 5,378 | 6,325 | 5,474 | 0.87 |
| Collections | 7,133 | 6,263 | 3,590 | 1,593 | 6,539 | 477 | 0.073 |
| Allocation | 2,680 | 2,260 | 566 | 316 | 2,319 | 306 | 0.13 |
| Strings | 2,470 | 1,491 | 625 | 616 | 2,486 | 605 | 0.24 |
| Exceptions | 2,381 | 2,277 | 2,284 | 2,294 | 2,380 | 179 | 0.075 |
| Structs | 6,670 | 6,662 | 5,970 | 251 | 4,580 | 251 | 0.055 |

Arithmetic and Calls run their loops in translated methods since step 2. The object part of step 3 moved the corlib
methods over objects (`StringBuilder.Append`, linked lists, virtual and interface calls on classes) to IronIR; managed
pointers then moved every method whose frames hold one: `ldloca`/`ldarga`, `ldflda`, `ldelema`, instance methods of
value types (`Int32.ToString`, which the loops of Fields and Allocation call next to `ldflda`). Value types and
`constrained. callvirt` then moved the methods whose frames hold a struct or that call through a constrained receiver:
all of Structs, and the corlib methods of that kind that Collections and Allocation call. Step 4 moved the methods
with exception clauses: every `foreach` over a disposable enumerator and every `lock` (most of what was left of
Collections), and the throwing, filtering and unwinding methods of Exceptions, whose dispatch no longer re-walks the
stack from every frame (section 4). An activation entered from the old interpreter costs about 15 instructions more
since step 4 (the dispatch base and the re-entry check of `iron_ir_run`), which Dispatch, whose `Main` stays on the
old interpreter and enters one activation per virtual, interface and delegate call, shows as 5,417 M before and
5,474 M after when both are built from the same tree (the 5,378 of the previous column comes from an earlier tree).
The gains are bounded by the methods that still run on the old interpreter, chiefly the delegate calls of Dispatch
(`ldftn`). Each call across the engine boundary marshals its arguments through tagged values (a value type as a boxed
copy), which a loop that alternates between engines pays on every iteration; the internal calls `String.get_Length`
and `String.get_Chars` of Strings take that path as well (`call_slow`).
With the `switch` dispatch
(`IRON_ENABLE_COMPUTED_GOTO=OFF`) Arithmetic took 373 M and Calls 326 M instructions at step 2: computed goto saves 13
to 16 percent. Per loop iteration, `IntLoop` (`s += i ^ (s >> 3)`, five IR instructions) costs 52 instructions; a call
and return of `Fib` with its body, about 73.

A reference store into an array whose element type is not `System.Object` checks the value against the element type
(III.4.26). `STELEM_REF_HEAP`, used when the value's static type rules out a runtime type descriptor, compares the
object's exact type before the assignability walk: a loop of 20 million stores of a `string` into a `string[]` and of a
sealed class into its own array took 4,400 M instructions with the walk alone and 1,580 M with the comparison.

## 3. Findings

### [CRITICAL] Managed calls recurse on the C stack, which bounds the recursion depth
- Category: correctness, design
- `src/runtime/exec.c` (`call_method` calls `iron_exec_method`), `src/runtime/exec_method.c` (which calls
  `iron_exec_instructions`, which calls `call_method`)
- CONFIRMED. A one-argument recursive method stops between 3,000 and 3,600 frames in a Release build (`-O2`) on an 8 MB
  stack before the process ends with `Stack overflow.`; a 1 MB Windows main thread or musl's 128 KB thread stack holds
  proportionally fewer. At `-O3` the opcode switch's frame grows to 8.6 KB, which is why optimized builds use `-O2`.
- The thread's evaluation stack (`IRON_EVAL_STACK_CAPACITY`, 16,384 slots) is a second bound: the arguments of every
  active call stay on it, so a six-argument recursive method stops between 2,300 and 2,400 frames.
- Fix: one interpreter loop per thread that pushes and pops managed frames itself (section 4). C recursion only at
  genuine re-entry points (internal call invoking a delegate, static constructors, reflection invoke), guarded by a
  depth counter. Done for the methods IronIR runs (section 2.6): calls between them push records on the thread's
  frame stack; the old interpreter's calls are unchanged.

### [CRITICAL] No method preparation: every instruction re-decodes IL
- Category: performance, design
- Tokens are resolved on first execution and cached per method object (`token_cache.h`) and TypeRefs per assembly row,
  but every instruction is still decoded from IL bytes, operands are read and dispatched through one large switch, and
  `iron_assembly_find_type` remains a linear scan that loads every TypeDef it compares (its first miss loads all types
  of the corlib, about 0.6 G instructions).
- Fix: resolve at preparation time and embed pointers in the IR (section 4); a `(namespace, name)` hash per assembly
  that does not load types; pointer-tuple hashing for generic instances instead of display names. IronIR prepares the
  methods it runs (section 2.6); the rest still decode IL per instruction.

### [MEDIUM] Virtual dispatch costs a cache lookup per call
- Category: performance
- `src/runtime/exec.c` (`find_virtual_implementation`, the `callvirt` case)
- `callvirt` takes the implementation from the loader's method table and interface map (`iron_type_find_implementation`,
  `method_table.c`) and caches it per (type, method) in the type's `dispatch_cache` (`src/runtime/token_cache.h`, kind
  `IRON_TOKEN_CACHE_DISPATCH`), so every call pays one cache lookup and the first one per pair the method-table query.
  The name search this finding first reported, and its wrong answers for `new` and `new virtual` methods, are gone.
- CONFIRMED performance before the cache existed: after P3, `dict` still spent 177,000 Ir per iteration in
  `iron_metadata_read_row` under the old search. P4's prototype cache: `lambda` 1,300 to 230 ns, `list` 5,050 to 950
  ns, `dict` 21 to 9.6 us.
- Also: `iron_managed_reference_get_type` (`exec.c`) does a hash lookup on every `callvirt` to ask whether the
  receiver is a raw `iron_runtime_type_t` posing as a `System.Type` object.
- Fix: IronIR call sites embed the vtable slot (`type->vtable[method->slot]`) or an inline cache for interface calls
  (design/ironir.md, sections 7.2 and 7.3); give `System.Type` instances a normal object header.

### [MEDIUM] Global execution lock
- Category: performance, design
- `src/runtime/exec_method.c` (`iron_exec_method`) runs each frame in batches of up to `IRON_EXECUTION_QUANTUM` (4,096)
  instructions and calls `iron_exec_yield_execution` (`exec.c`) after each batch, in every frame. With no waiter that
  is one atomic load; with one, the thread unlocks and yields the processor until another thread has taken the lock.
  `examples/ThreadHandOverTest.cs` (two threads hand over 200 times, also while spinning in a called method) runs in
  about 0.01 s.
- Threads never run IL in parallel, and the hand-over spins on `iron_thread_yield`. Each hand-over costs enough that
  the quantum matters: with two busy threads, the pair runs 5.8 times slower than one thread with a quantum of 256
  instructions, 2.3 times with 4,096 and 2.1 times with 16,384 (Release, x86-64).
- Fix: no lock in the dispatch path. Safepoint polls (one load and branch of a per-thread flag) at backward branches and
  calls in every frame; the GC requests a stop by setting the flag.

### [HIGH] Value types are boxed on the evaluation stack
- Category: performance, design
- `include/iron/types.h` (`IRON_VAL_VALUETYPE` holds a pointer), `src/runtime/exec.c` (`store_stack_slot_value` calls
  `iron_gc_alloc_object`; `push_stack_value_copy` on every ldloc/ldarg/dup), `src/runtime/exec_method.c`
  (`enter_method_frame`: every struct local allocated at method entry)
- CONFIRMED: `v = AddVec(v, d)` does 7 GC allocations per iteration, each a `malloc` plus mutex plus list insert, and
  layout is recomputed 21 times. 22,190 Ir, 1.84 us.
- This is the dominant cost for `Nullable<T>`, `KeyValuePair`, enumerator structs, `Span`, `DateTime`, `ValueTask`,
  `TaskAwaiter` and compiler-generated async state machines, so it directly hurts the async/await goal: every await step
  allocates garbage for struct copies.
- Fix: value types stored inline in the frame, occupying `ceil(size/8)` slots; the preparation pass knows every stack
  slot's type and size, so copies are `memcpy` of a known length with no allocation.

### [HIGH] 24-byte tagged stack values and dynamic type dispatch in every arithmetic and compare op
- Category: performance, design
- `include/iron/types.h` (`iron_stack_value_t`); `src/runtime/exec.c` (the `add` case tests four tag combinations;
  the compare helpers convert through `i64`/`f64` by tag; every push does `memset` of 24 bytes)
- CONFIRMED: `sizeof(iron_stack_value_t) == 24`. Even after P1, a trivial op costs about 6 ns.
- Fix: untagged 8-byte slots and typed opcodes (`add.i4`, `add.i8`, `add.r8`, `clt.i4`, ...) selected by the preparation
  pass from verifier-style stack typing. The GC gets reference maps from the same pass instead of from tags.

### [HIGH] Large fixed overhead per IL instruction
- Category: performance
- `src/runtime/exec.c` (`iron_exec_instructions`): one call runs up to a budget of instructions (4,096 from the run
  loop; `iron_exec_instruction` is an inline wrapper with budget 1), but each instruction still reloads the frame,
  checks the IP, decodes the opcode with `iron_opcode_decode`, calls `iron_debug_should_log` once for the trace, and
  clears the prefix state when one is pending (`frame->prefix_pending`). `ldarg.0-3`, `ldloc.0-3` and `stloc.0-3` have
  their own cases; the long and short forms of the other load and store opcodes still share one case that re-derives
  argument/address/store/index. `include/iron/debug.h` keeps the trace macros compiled in.
- CONFIRMED at the review commit: 105 Ir per op exclusive in the per-instruction function, plus 150 `iron_opcode_info`,
  136 `iron_debug_should_log`, 120 `iron_opcode_is_prefix`, 75 `iron_opcode_decode` per 15-op iteration. Those
  `iron_opcode_info` and `iron_opcode_is_prefix` calls now run only when tracing or after a prefix.
- Fix: superseded by section 4. As a stopgap: compile trace out unless `IRON_ENABLE_TRACE`, one case per opcode, keep
  `ip`/`sp`/`fp` in locals.

### [HIGH] Per-call overhead: argument copy, frame setup
- Category: performance
- `call_method` (`exec.c`), `iron_exec_method` (`exec_method.c`). The arguments stay on the evaluation stack and the
  frame's arguments and locals come from the thread's frame arena, but each call still copies the arguments into the
  frame and initialises each local through `iron_stack_value_init_default`.
- The call kind (delegate constructor, delegate invoke, string constructor) is classified with name compares on the
  first call and cached in `method->call_flags`; the bound internal call is cached in `method->internal_call`.
- Fix: section 4 frame layout (zero copies).

### [HIGH] Field access resolves the token and then linearly searches the type's fields on every `ldfld`/`stfld`
- Category: performance
- `src/runtime/exec.c`: the `ldfld`/`ldflda`/`stfld` cases, `bind_runtime_field` (scans every field of every base type
  comparing tokens), `instance_field_fits_object` (recomputes the field size and bounds the access by the owning
  object)
- CONFIRMED at the review commit: about 290 Ir per IL op in `field` versus 240 baseline, growing with field count. The
  token itself is now resolved once per method (`token_cache`); the field scan still runs on every execution.
- The bound check no longer looks the owner up in the GC's object table for a pointer: `ldflda`, `ldelema` and pointer
  arithmetic store in an `IRON_VAL_PTR` only an owner that is a live object containing the address
  (`stack_value_owner`, `derived_pointer_owner`), so the GC keeps it alive and readers use it directly, and a byref to a
  value-type local uses the box its slot holds. A loop of two struct instance methods (2,000,000 iterations of
  `v.Bump(i); s += v.Sum();`) went from 11.45 G to 10.25 G instructions (perf stat, Release, -10.4%). In IronIR the
  check disappears (design/ironir.md, section 6.4).
- Fix: IR carries the byte offset and a typed opcode (`ldfld.i4 offset`): null check, one load.

### [MEDIUM] Hot helpers are out-of-line functions
- Category: performance (build)
- CONFIRMED: `objdump` of the Release binary showed 126 calls to `iron_stack_pop`, 32 to `iron_stack_push`, 151 to
  `iron_debug_should_log`. Release builds now use LTO and no forced PIC (measured 2.06x on a loop-and-call benchmark),
  but builds without LTO still pay these calls.
- Fix: hot helpers become `static inline` in headers so the gain does not depend on LTO.

### [LOW] `ldstr` looks its literal up per execution
- Category: performance
- `src/runtime/exec.c`, the `ldstr` case
- Literals are interned (III.4.16, `iron_exec_intern_string`) and cached per method by token, so the first execution
  allocates and later ones cost one token-cache lookup. Fix: resolve at preparation time and embed the object pointer in
  the IR (design/ironir.md, section 8).

### [MEDIUM] Exception dispatch is single-pass and re-walks the stack from every unwinding frame
- Category: correctness-noticed-in-passing, performance
- Scope: methods that run on the old interpreter. IronIR dispatches in two passes over its frame records, with catch
  types resolved at translation (design/ironir.md, section 9; Exceptions fell from 2,294 to 179 million instructions,
  section 2.6), but its pass 1 stops at an old-interpreter frame until step 6.
- `src/runtime/exec_method.c` (`iron_exec_method`), `src/runtime/exec.c` (`iron_find_exception_handler`,
  `exception_matches_catch`)
- CONFIRMED cost: about 0.7 us per unwound frame, slightly superlinear, because each frame calls
  `iron_find_exception_handler`, which walks all outer frames and discards the answer unless the handler is its own.
  Catch type tokens are resolved by name scan on each probe (`exc`: 8,910 Ir in `iron_type_resolve_token` per throw).
- PLAUSIBLE semantic gap (by reading, not tested): filters run when the unwinder reaches their frame, after inner
  `finally` blocks have already run. ECMA-335 I.12.4.2.5 specifies two passes: filters run first, then inner
  finally/fault handlers.
- Fix: with frames on one managed stack, implement the two-pass model directly; preparation pre-resolves catch types and
  sorts clauses by IR offset.

### [LOW] IL operands read without a bounds check
- Category: correctness-noticed-in-passing
- `src/runtime/exec.c`: the `ldc.*` and branch cases and most token-reading cases read 1-8 bytes at `code + ip` after
  checking only that the opcode byte is in range.
- PLAUSIBLE: a truncated or malicious method body reads up to 8 bytes past the code buffer. Fix: validate operand
  lengths and branch targets once in the preparation pass.

### Cross-reference for the GC reviewer (not analysed further here)
The collector paces itself (the next collection waits until the heap has doubled past what survived) and validates
references with a hash lookup, but every byref and pointer root still walks the object list once per collection
(gc-memory.md, C2).

## 4. Target interpreter architecture

Replace `iron_exec_instructions`, `iron_exec_method`'s execution half and `call_method`. Keep the IL decoder tables in
`opcode_table.c` for the preparation pass, disassembler and trace.

### 4.1 Method preparation pass (first call of each method instance)
A single linear pass over IL with an abstract evaluation stack, as in II.1.8 verification:

1. Find basic-block leaders (branch targets, handler starts); record stack depth and slot types at each; reject
   inconsistent merges with `InvalidProgramException`.
2. Track for each stack entry its kind (I4, I8, R4, R8, native int, object, byref, value type of class K) and frame
   offset.
3. Emit typed IR with every token resolved: field offsets, `iron_runtime_method_t*`, type handles, vtable slot numbers,
   interned string objects, static-field addresses plus a "class initialised" guard that the instruction rewrites away
   after first execution.
4. Validate operand lengths, branch targets, local/argument indices and stack depth once; the hot loop has no such
   checks left.
5. Produce side tables: IR-offset-to-IL-offset map (stack traces, debugger), exception clauses in IR offsets with
   pre-resolved catch types, and a GC reference map of the frame at each safepoint.

Cost is roughly one extra pass over the IL per method instance; keep the IR in a per-domain arena. Prepare lazily.

### 4.2 IR and frame layout
- 16-bit opcode and 16-bit operands in a `uint16_t` stream; 32/64-bit immediates and pointers live in a per-method
  constant table indexed by a 16-bit operand. This is alignment-safe on strict targets and endian-neutral because it is
  generated in memory, never read from the file.
- Untagged 8-byte slots (`union { i4; i8; r4; r8; ptr; }`); value types take `ceil(size/8)` slots inline. On 32-bit
  targets keep 8-byte slots so the IR is identical.
- One contiguous, growable stack per thread. Frame = `[args][locals][eval temporaries]`, all at fixed offsets from `fp`.
  The caller's outgoing arguments are the callee's incoming arguments: no copy, no `malloc`. A small frame record
  (method, return IP, caller `fp`) sits beside it.
- Calls and returns are handled inside the one interpreter function. Stack exhaustion is a pointer compare at call time
  and raises `StackOverflowException`.

### 4.3 Register IR
Recommended: treat every stack position as a frame-relative variable, so the IR is three-address (`add.i4 dst, a, b`).
The stack-to-register conversion falls out of the abstract stack in 4.1. A cheap copy-propagation step removes most
`ldloc`/`stloc` traffic. Measured above: 46 versus 107 Ir per iteration, 5.2 versus 12.2 ns. This is the design Mono's
interpreter moved to and it is also a much better starting point for a baseline JIT. If time is short, a typed stack IR
first is acceptable (already 20x), but the frame layout in 4.2 should be final from day one.

### 4.4 Dispatch
```c
#if defined(IRON_USE_COMPUTED_GOTO)   /* set by CMake after check_c_source_compiles */
#  define DISPATCH() goto *labels[*ip]
#else
#  define DISPATCH() continue           /* inside for(;;) switch (*ip) */
#endif
```
Selected at configure time, never by environment variable. Handlers are written once using `CASE(op)` macros. Measured
difference: 0-25%, so the portable path stays competitive. `ip`, `fp`, and the thread pointer are locals of the loop.

### 4.5 Superinstructions and specialisation
Emitted by a peephole in the preparation pass, in rough order of payoff:
- compare-and-branch (`blt.i4 a, b, target`), and with immediate (`blt.i4.imm`);
- arithmetic with immediate (`add.i4.imm`), covering `i++` in one instruction;
- `ldfld` on `this` (`ldfld.i4 dst, arg0, offset`) and array element load/store with the bounds check fused;
- `ldloca` + `call` on value-type receivers; `dup` + `brtrue` null-coalescing patterns.
Literature (Ertl and Gregg, Mono, wasm3) and the prototype agree on about 2x over a 1:1 IR for loop-heavy code.

### 4.6 Calls and inline caches
- `call`: IR holds the callee pointer. First execution prepares the callee, then rewrites the opcode to `call.prepared`
  (self-patching quickening, done with a single 16-bit atomic store so threads are safe).
- `callvirt` on a non-virtual or sealed target: null check plus direct call. On a virtual method:
  `obj->type->vtable[slot]`.
- Interface call: monomorphic inline cache in the constant table (expected type, target); on miss, a small polymorphic
  cache (4 entries), then the per-type interface map. P4 shows that even a crude global cache gives 5x on closure and
  collection code.
- Delegates: `Invoke` is its own opcode reading target and method pointer from the delegate object.
- Internal calls: typed C signature taking a pointer to the argument slots and a pointer to the result slot; no
  `iron_stack_value_t` array building, no result tag.

### 4.7 Intrinsics
Recognised by method identity during preparation and replaced by dedicated opcodes: `String.get_Length`,
`String.get_Chars`, `Array.get_Length`, `Math.Abs/Sqrt/Min/Max/Floor/Ceiling`, `Object..ctor` (deleted),
`RuntimeHelpers.InitializeArray`, `Span<T>`/`ReadOnlySpan<T>` indexer and `Length`, `Unsafe.*`, `Interlocked.*`,
`Volatile.*`, `EqualityComparer<T>.Default` for primitives. Today `s.Length` costs 8,700 Ir; as an opcode it is 3.

Second tier: native C implementations for hot corlib methods that are loops in IL today (`String.Equals`, `IndexOf`,
`Concat`, `Buffer.BlockCopy`/`Array.Copy`, `GetHashCode` for strings, UTF-8 transcoding).

### 4.8 Generics
Today every instantiation clones every method, which is simple and lets the IR embed exact types. Keep that for
value-type instantiations. For reference-type instantiations share one prepared IR per canonical form (all reference
arguments treated as `object`) with a per-instantiation dictionary for the few type-dependent instructions (`newobj T`,
`castclass T`, `ldtoken T`, static access). Without sharing, IR memory grows with every `List<SomeClass>`.

### 4.9 Exceptions
Per method: clause table in IR offsets, pre-resolved catch types. Throw runs pass 1 over the managed frame chain (plain
data on the thread stack) evaluating filters, then pass 2 runs finally/fault handlers and pops frames. `leave` to a
statically known target through known finallys is compiled into explicit `call.finally` sequences, removing the
`iron_finally_continuation_t` allocation.

### 4.10 Safepoints and GC interface
One per-thread `poll` flag tested at backward branches, calls and allocation slow paths. At a safepoint the frame's
reference map (from 4.1) tells the GC exactly which slots hold references; this replaces per-slot tags, per-call handle
rooting and `iron_gc_find_containing_object`. It also makes a moving or generational collector possible later.

### 4.11 Baseline JIT readiness
Register IR with resolved operands, explicit frame offsets, GC maps and inline-cache slots is already the input a
template JIT needs. Nothing in this design has to be redone.

### 4.12 Expected gains

| Workload | Today | After stages 0-1 (measured by prototype) | After full design (prototype / estimate) |
|---|---|---|---|
| Arithmetic loops | 240-374 Ir/op | 2.7-4.2x | 34-78x fewer Ir, 20-50x time (measured) |
| Static calls | 1,500 Ir | 2.2x | about 50x (51-114 Ir per iteration measured for loop + call) |
| Virtual / interface calls | 2,300 Ir | 2.8x | 50-80x (estimate: vtable load + call path above) |
| Corlib property / icall | 8,700-13,900 Ir | 7-13x | over 1,000x for intrinsics |
| Generic collections | 3,500-4,400 Ir/op | 20-27x | 100-300x (estimate: per-op cost converges to the non-generic figure) |
| Struct-heavy code | 7 allocations per copy chain | 1.3x | 30-100x (estimate: allocation removed entirely) |

## 5. Suggested order of work

Stage 0, days, independent of everything else:
1. Fix the evaluation-stack overflow (bounds check and growth) and add a managed call-depth limit that throws
   `StackOverflowException`.
2. Build flags: PIC only for shared builds, hidden visibility, IPO in Release, trace macros behind a compile-time
   option.

Stage 1, about one to two weeks, still the old loop, and all of it is reused later:
3. `(namespace, name)` type hash, pointer-keyed generic instance table.
4. Real vtables and interface maps at type load; fixes the `new`/`newslot` bugs.
5. `ldstr` interning.

Stage 2, the rewrite (several weeks):
6. Preparation pass with stack typing, validation, resolved operands, side tables.
7. New frame layout and single-function interpreter loop with typed opcodes, switch and computed-goto dispatch behind
   one macro set; unboxed value types.
8. Port opcode groups in this order, running the existing example suite after each:
    constants/locals/arithmetic/branches, calls, fields/arrays, object model, exceptions, then the rare opcodes.
9. Precise GC maps and safepoint polls (coordinate with the GC rewrite).

Stage 3, tuning:
10. Register conversion and copy propagation if stage 2 started as stack IR; superinstructions; inline caches;
    intrinsics; shared generics.
11. Native implementations for hot corlib loops; then evaluate a baseline JIT.

Keep the micro-benchmark set from section 2 in the repository with `Ir/iter` budgets checked in CI (callgrind is
deterministic), so regressions are caught without timing noise.
