# IronNet review: gc-memory

Scope: `src/gc/gc.c`, `include/iron/gc.h`, `src/core/memory.c`, `include/iron/memory.h`, `src/corlib/gc.c`, plus root
registration and allocation sites in `src/runtime/exec.c`, the type loader (`src/runtime/statics.c`, `generics.c`,
`constructed_types.c`), `src/runtime/monitor.c`, `src/corlib/*.c`. Method: code reading, C# probes on the prebuilt
`build/review` binary, and scratch builds of an unmodified copy of the tree (clang ASan/UBSan, TSan, `-O3` release). The
scratch copy had two env-gated additions in `gc.c` only: a working GC threshold override (the CLI option was not wired
at the time) and an experimental fix used to validate C1. All timings are from the `-O3` build on x86-64.

## 1. Summary

The GC is a stop-the-world mark-sweep, serialized by a global interpreter lock, over a chunked heap
([design/gc.md](../design/gc.md) steps 5b and 5c): objects up to 8 KiB in size-class cells, up to 256 KiB in page
spans, larger ones in reservations of their own, each behind a two-word header, with marks in side bitmaps. It does
not scale to large heaps and is not memory-safe today.

- **Rooting is by convention**: native code keeps managed references alive by leaving them on the evaluation stack, in a
  GC handle, or by allocating without a collection; `--gc-stress` (a collection before every allocation, run on every
  example by CTest) is what finds the places that forget.
- **Marking cost**: the trigger adapts (the next collection waits until the heap is twice what survived, at least the
  configured threshold), a marked reference is validated through the chunk map, and objects and arrays that hold no
  references are not scanned. A pointer, byref or typed-reference root or a pending copy source is resolved in O(1)
  through the chunk map. Marking is iterative and scans objects through per-type GC
  descriptors; finalizers come from the `Object.Finalize` vtable slot ([design/gc.md](../design/gc.md), step 1).
- **Value types are heap objects**: every struct on the eval stack or in a local is its own GC allocation with an object
  header.
- **Finalizers run on a finalizer thread** after the collection ([design/gc.md](../design/gc.md) section 8); no
  managed code runs inside the collector.
- **Threading**: finished threads keep their contexts (not their `Thread` objects).
- `memory.c`: dynamic-array data is misaligned for 8-byte elements on 32-bit targets (M2), and the interner ignores its
  length argument (L1).

Recommendation: replace `gc.c` rather than patch it (section 4). A handful of small fixes (section 5, step 1) make the
current collector safe enough to keep developing against in the meantime.

## 2. Findings

### [medium] H4. The execution lock is not a safepoint protocol
- Category: concurrency. `exec_method.c` (`iron_exec_method`), `exec.c` (`iron_exec_yield_execution`). By reading.
- One mutex serializes all managed execution and every collection. A thread hands it to a waiting thread after each
  batch of `IRON_EXECUTION_QUANTUM` (4,096) instructions, in any frame (`examples/ThreadHandOverTest.cs`), and releases
  it in `Sleep`, `Join`, monitor waits and console reads. There is no parallel execution and the hand-over is not FIFO
  (threading-platform.md).
- Fix: section 4.7 (cooperative safepoints at back-edges, calls and allocation slow paths; SAFE state around blocking
  calls).

### [medium] H5. Finished threads keep their contexts
- Category: leak. `exec.c` (`iron_thread_destroy` is reached only from `iron_exec_destroy` and one failure path).
  CONFIRMED.
- Each thread context stays in `ctx->threads` after the thread exits. A finished thread releases its start delegate,
  parameter, pending exception, evaluation stack, frame memory and thread statics. Its `Thread` object is no longer
  a root: `gc_mark_thread_roots` skips the `managed_thread` of a stopped context, and `gc_forget_dead_threads` clears
  that pointer when the object dies, so a later object at the same address is never taken for it
  (`examples/ThreadContextReleaseTest.cs`). What leaks is the context structure itself, one per thread ever started.
- Tasks and await continuations run on the corlib's thread pool (threading-platform.md), so a context leaks per pool
  worker or timer thread that ends, not per continuation.
- Fix: free a stopped context once its native thread is joined or detached and no Thread object refers to it; this
  needs the join protocol of threading-platform.md (an exit event), so that no joiner still reads the context.

### [high] H8. Every value type on the eval stack or in a local is a separate GC object
- Category: design/performance. `exec.c:2653-2731`, `2217-2232`; `iron_stack_value_t` at `types.h:537`. CONFIRMED.
- `IRON_VAL_VALUETYPE` slots point at a heap object with its own header. Every `ldloc`, `ldfld`, `ldelem`, return or
  `newobj` of a struct allocates.
- `acc = acc.Add(one)` on an 8-byte struct allocates on every call, return and assignment.
- This is also the root cause of the C3 `ldfld` bug and makes async state machines, enumerators, `KeyValuePair` and
  `Nullable<T>` pathological.
- Fix: inline value types in frame slots (section 4.3).

### [high] H9. Heap limit is a fixed 256 MB
- Category: correctness. `gc.h` (`IRON_GC_DEFAULT_CONFIG`). CONFIRMED.
- `new byte[300000000]`, or 100 × `new byte[10000000]`, raises `OutOfMemoryException` where .NET succeeds. The host
  offers no option for `max_heap_size` (embedders can set it in `iron_exec_config_t`). The exception object itself is
  allocated, so it fails when not even it fits.
- Fix: a default of unlimited or a fraction of physical memory, a host option, and a preallocated
  `OutOfMemoryException`.

### [medium] H10. `System.Type` objects have no object header
- Category: memory-safety. `gc.h` (`iron_gc_get_type`, `iron_gc_get_size`, `IRON_GC_HEADER`). By reading.
- Type objects are raw `iron_runtime_type_t` descriptors, not heap objects: the header accessors applied to one read
  the memory in front of it (for TypeDef types, the end of the previous descriptor in `assembly->types[]`). Every
  reader that may receive a `System.Type` tests `iron_domain_is_type_descriptor` first:
  `iron_managed_reference_get_type` (`callvirt`, `ldvirtftn`, casts), the IR's `stelem.ref` for values whose static type
  can hold a `Type`, and the monitor.
- The monitor of a descriptor (`lock (typeof(T))`) is a field of the descriptor (`monitor.c`), so locking a type no
  longer overwrites the previous type's `type_initializer` (`examples/TypeLockTest.cs`, run under ASan by the `asan`
  preset); the domain lists the locked types and their monitors are destroyed with the context.
- The descriptor test is an inline lookup in a pointer set (`iron_pointer_set_t`, at most half full), about 20
  instructions per test; a `lock` on an ordinary object pays it on every monitor call (+0.9% on a loop of 200,000
  `lock` statements, Release, callgrind).
- `iron_gc_get_size` reads the type through the header (step 5c), so given a descriptor it would follow a pointer
  read from the previous descriptor's memory. `Object.MemberwiseClone` gets `this`, and reflection can make that a
  descriptor (`MemberwiseClone` invoked on `typeof(int)`), which crashes as it did before step 5c, when the allocation
  read the same pointer; no corlib `Type` code calls it.
- Fix: make `RuntimeType` a real managed object (header plus descriptor pointer) cached on the descriptor, or test
  "outside the heap" with the chunk map (`iron_gc_is_heap_object`) where a value is known to be a managed reference
  (design/gc.md section 3.1; requested from the execution core and the corlib engineer).

### [medium] M2. Dynamic-array and pool alignment; 32-bit strict-alignment hazard
- Category: portability. `memory.c:542-604` (dynamic arrays), `370-425` (pool), `88-99` (`sys_alloc`). By reading.
- `iron_array_header_t` is three words (12 bytes on 32-bit), so `iron_array_create(T)` data for an 8-byte-aligned `T`
  is misaligned there. The pool rounds its object size to the pointer size only. `sys_alloc` ignores `align` (no
  caller asks for more than pointer alignment today).
- The arena is not affected: it aligns the absolute address, block data starts at a 16-aligned offset, and a new block
  reserves `align - 1` bytes of slack for C libraries whose `malloc` returns 8-aligned memory.
- Fix: round the dynamic-array header up to 16 bytes and honour `align` in the system allocator (the pool goes away,
  section 4.10).

### [low] M3. Provisional layouts are recomputed at allocation
- Category: performance/concurrency. `gc_alloc_object` (`gc.c`); `layout.c`.
- An allocation reads `instance_size` of a loaded type. It lays the type out again only while the layout is
  provisional: computed while a base or value-type field type was still loading (`layout_is_final`), or for a type
  that has not loaded. That recomputation rewrites shared type metadata, safe only under the execution lock.
- Static storage is laid out and allocated once, at the first static access (`iron_field_get_address`,
  `compute_static_field_layout`); allocation does not touch it.
- Fix: finish provisional layouts when the type they wait for completes, under a type-load lock.

### [low] M5. Array payload headers are large, and `newobj` clears objects twice
- Category: performance. `src/gc/array_layout.h` (`iron_array_payload_t`), `exec.c` (`newobj`). By reading.
- The object header is two words since step 5c (16 bytes on 64-bit targets, 8 on 32-bit ones; a boxed `int` takes a
  24-byte cell on 64-bit targets), and the sweep takes `thread_lock` only for a dead object that has a monitor.
- Arrays add a 40-byte payload header (24 bytes on 32-bit targets) plus 8 per dimension, so an empty `int[0]` takes a
  64-byte cell on 64-bit targets.
- Zeroing: the heap hands out cleared memory (memory never handed out since it was committed is not cleared again);
  the old interpreter's `newobj` clears the object once more.
- Fix: the array layout of design/gc.md section 3.4 when the corlib's mirror is revised; no second clear in `newobj`
  (execution core).

### [low] L1. `memory.c` hash map, interner and string builder
- Category: correctness/performance. `memory.c:775-1108`, `542-604`. Interner miss CONFIRMED by harness; the rest by
  reading.
- Hash map: no locking, although the type caches are shared (they are used under the execution lock).
- `iron_intern(str, len)` hashes and compares with `strlen` and ignores `len`: interning `("abcdef", 3)` then
  `("abcdefg", 3)` returns two different pointers, and a non-terminated input would be read out of bounds. Latent (only
  `iron_intern_cstr` is called today).
- `iron_array_create_`/`grow_` do not check `elem_size * capacity` for overflow. `iron_pool_t` is unused.

### [low] L2. Dead or misleading GC API surface
- Category: design. `gc.h`, `gc.c:592-611`, `995-1017`, `1039-1053`. By reading.
- `initial_heap_size` (only logged) and the `scan_roots` hook are unused. The handle table has weak and pinned kinds
  (design/gc.md section 6.4) but no managed API reaches them yet.
- `iron_gc_write_barrier*` are plain stores, and most heap writes (struct `memcpy`, `MemberwiseClone`, Interlocked)
  bypass them, so they cannot serve as a real barrier.
- `Object.GetHashCode` is the object address truncated to 32 bits (`corlib/object.c:72`): low bits are always zero and
  it rules out any moving collector.
- Debug stats underflow (`gc.c:998-1000` printed "Freed: 18446744073709550566 bytes").

## 3. Missing features (verified absent)

- **System.GC**: `CollectionCount`, `Collect(int, GCCollectionMode[, bool])`,
  `AddMemoryPressure`/`RemoveMemoryPressure`, `TryStartNoGCRegion`/`EndNoGCRegion`, full-GC notification APIs,
  `GCSettings`. `GC.cs` has only `Collect`, `Collect(int)`, `GetTotalMemory`, `SuppressFinalize`,
  `ReRegisterForFinalize`, `WaitForPendingFinalizers`, `KeepAlive`, `GetGeneration(object)`,
  `GetGeneration(WeakReference)`, `MaxGeneration`.
- **Handles and weak references**: `ConditionalWeakTable<,>` (needs dependent handles). `GCHandle`, `GCHandleType`,
  `WeakReference` and `WeakReference<T>` exist over the handle table ([design/gc.md](../design/gc.md) section 6.4).
- **Finalization**: `CriticalFinalizerObject`/`SafeHandle` ordering.
- **Statics**: `ThreadLocal<T>`. The blocks of `[ThreadStatic]` fields are marked as roots of their thread
  (`gc_mark_thread_statics`).
- **Strings**: literal interning, `String.Intern`, `String.IsInterned`.
- **Runtime**: a host option for the heap size, memory statistics that include native overhead.

## 4. Redesign recommendations

Keep: the allocator vtable idea, the arena, the tagged eval-stack concept as a debugging aid, and the
weak-short / finalize / weak-long ordering in `iron_gc_collect`. Rewrite: `gc.c` entirely, root registration, value-type
representation in frames. Delete: `iron_pool_t`, the per-object `next` and `mark` words.

### 4.1 Object header (two words)
```c
typedef struct iron_object_header {
    iron_method_table_t *mt;   /* low 2 bits free: used only inside STW phases */
    iron_uword sync;           /* thin lock | hash code | inflated monitor index */
} iron_object_header_t;        /* 16 bytes on 64-bit, 8 on 32-bit */
```
- `sync` layout (32 bits used on all targets): 2 state bits (unlocked / thin / hashed / inflated), then either a 16-bit
  owner id plus 8-bit recursion count, a 26-bit hash, or an index into a monitor table. `Monitor.Enter` on an
  uncontended object is one CAS; inflate on contention, `Wait`, or hash plus lock.
- Hash codes come from a per-thread xorshift generator stored in the header, not from the address.
- Arrays: `{header, u32 length, u32 pad-or-bounds-ref}`, data 8-aligned on every target. Multi-dimensional bounds follow
  the length. Strings: `{header, i32 length, chars..., NUL}`.
- `iron_method_table_t` carries a precomputed GC descriptor built once at layout time: `instance_size`, flags
  (`NO_REFS`, `HAS_FINALIZER`, `ARRAY_OF_REFS`, `ARRAY_OF_STRUCTS`), and a reference bitmap (one bit per pointer-sized
  word; inline `uintptr_t` when the object is at most 64 words, otherwise a pointer to a run list). The marker never
  looks at field metadata.
- Size and mark state leave the header: size comes from the size class or method table, marks from side bitmaps.

### 4.2 Heap: non-moving, segregated size classes, thread-local allocation
- Reserve the heap in 1 MB aligned chunks (`mmap`/`VirtualAlloc`; fallback `posix_memalign` or over-allocating
  `malloc`). Each chunk is split into 64 KB blocks; a block holds one size class (16, 24, 32, 48, 64, 96, 128, ... 8 KB;
  about 40 classes at 12.5% granularity).
- Block header: size class, free list, mark bitmap, and a flag byte per chunk page for the card table.
- Address to object in O(1): `chunk = p & ~(1MB-1)`; block index from the offset; object index by reciprocal multiply
  with the class size. This one function replaces `gc_find_object_header` and `iron_gc_find_containing_object` and gives
  precise validation of byrefs and native pointers.
- Large objects (over 8 KB): page-granular spans in a large-object space, found through a two-level page map; freed
  eagerly at sweep.
- Thread-local allocation: each thread owns one current block per size class. Fast path:
```c
static IRON_INLINE void *iron_alloc_small(iron_thread_t *t, unsigned cls, iron_method_table_t *mt) {
    void *p = t->free[cls];
    if (IRON_UNLIKELY(!p)) return iron_alloc_slow(t, cls, mt);
    t->free[cls] = *(void **)p; *(void **)p = NULL;     /* rest is already zero */
    ((iron_object_header_t *)p)->mt = mt;
    t->allocated += iron_class_size[cls];
    return p;
}
```
  Fresh blocks use bump allocation (`ptr += size; if (ptr > limit) slow`). Free cells are zeroed when swept, so
  allocation never memsets. The slow path takes the heap lock, picks or lazily sweeps a block, and is the allocation
  safepoint.
- Why non-moving first: the interpreter and dozens of native call sites keep raw object pointers in C locals; pinning
  and `fixed` become free; nothing depends on endianness or pointer tagging; it is plain C99 with a `malloc` fallback.

### 4.3 Roots: precise frames, inline value types, handle scopes
- Frames: replace `malloc`ed `iron_stack_value_t` arrays with one growable segmented stack per thread. A frame is `args
  | locals | maxstack` slots, sized when the method is first prepared.
- Value types are stored inline in consecutive slots (size known from the signature). Struct loads, stores and returns
  become `memcpy` between slots with no allocation. This removes H8 and the C3 `ldfld` class of bug, and fixes H11
  because depth is checked once per call.
- Precision: per method, compute once a reference bitmap for args and locals (expanding struct field bitmaps). For the
  operand stack keep a parallel one-byte tag array (ref / byref / non-ref) that the interpreter already maintains
  logically; a verifier-derived stack map per call site and back-edge can replace it later.
- Byrefs are tagged and resolved through the O(1) lookup in 4.2; byrefs to frame slots or statics are recognized by
  address range and ignored.
- Native code: shadow-stack handle scopes instead of heap handles.
```c
typedef struct iron_gc_frame { struct iron_gc_frame *prev; iron_u32 count; void **slots[1]; } iron_gc_frame_t;
#define IRON_GC_ROOT2(thread, a, b)  /* declares a frame holding &a,&b and links it into thread->gc_frames */
#define IRON_GC_UNROOT(thread)       /* pops it */
```
  Internal calls keep receiving their arguments as a pointer into the caller's evaluation stack, where they stay
  rooted for the whole call.
- Statics: allocate every type's static storage, including generic instantiations and per-thread statics, from a statics
  arena whose blocks are registered with a reference bitmap. The marker walks that list instead of the type tables.
- Handle table: chunked arrays per kind (strong, pinned, weak-short, weak-long, dependent) with a free list; `GCHandle`
  is `(chunk, index)`. O(1) alloc and free; a mutex in the slow path only.

### 4.4 Marking
- Explicit mark stack (growable array). On allocation failure set an overflow flag and rescan marked-but-unscanned
  blocks. Large reference arrays are pushed as `(array, start)` chunks of 1,024 elements to bound stack growth.
- Scanning is bitmap-driven: `for (bits = mt->ref_bitmap; bits; bits &= bits - 1) push(field[ctz(bits)])`, with a
  portable `ctz` fallback. `NO_REFS` objects are marked and never scanned.
- Mark bits live in the block bitmap (one bit per minimum cell). Test-and-set is a plain store in stop-the-world mode
  and an atomic OR when marking in parallel.
- Parallel marking (optional, `IRON_GC_PARALLEL`): N helper threads with per-thread mark stacks and a shared overflow
  queue under a mutex. That is portable; work-stealing deques are a later refinement.

### 4.5 Sweeping and pacing
- Lazy sweep: after marking, blocks are only flagged "needs sweep". The allocator's slow path sweeps a block of the
  wanted class when it needs one, rebuilding the free list from the mark bitmap and zeroing freed cells. Fully empty
  blocks return to the chunk pool.
- Pacing: `next_gc = max(4 MB, live_after_mark × growth)` with growth 2.0 by default, scaled down as the configured
  limit approaches. Large-object bytes count toward the budget. `GC.Collect()` forces a full cycle with an eager sweep.
- OOM: on failure run a full collection, retry, then throw a preallocated `OutOfMemoryException` from every allocation
  path.

### 4.6 Generations: sticky mark bits first, nursery later
- Phase A (no object movement): a minor collection keeps the mark bits from the previous cycle, so "old" means marked.
  It traces only from roots plus dirty cards.
- Write barrier for every reference store into the heap: `card_table[(uintptr_t)obj >> 9] = 1` (unconditional byte
  store; the table is indexed relative to the chunk base, so it works on 32-bit and big-endian).
- This needs all heap reference writes to go through three primitives: `iron_store_ref(obj, slot, v)`,
  `iron_copy_struct(obj, dst, src, mt)`, `iron_array_copy_refs(...)`. That is a mechanical audit of `stfld`, `stelem`,
  `stobj`, `cpobj`, `MemberwiseClone`, `Array.Copy`, `Interlocked.*` and the reflection setters.
- Short-lived Task and continuation garbage is then reclaimed in time proportional to survivors plus dirty cards, not to
  heap size.
- Phase B (optional): a bump-pointer nursery with mostly-copying promotion; objects referenced from handle scopes or the
  tag-ambiguous part of a frame are pinned in place. Only worth doing once all internal calls use handle scopes.

### 4.7 Safepoints and thread suspension without signals
- Per-thread `state` (RUNNING, SAFE, BLOCKED) and a global `safepoint_requested` flag, both accessed through the
  existing `iron_atomic_*` wrappers.
- The interpreter polls at backward branches, calls/returns and the allocation slow path, not per instruction: `if
  (IRON_UNLIKELY(ctx->safepoint_requested)) iron_safepoint(thread);`.
- Blocking internal calls (monitor wait, sleep, join, I/O) switch to SAFE before blocking and re-check on return. A SAFE
  thread's frames are stable and can be scanned by the collector.
- Stop-the-world: set the flag, wait on a condition variable until every thread is SAFE or parked, collect, broadcast.
  Mutex, condvar and atomics only, so it works on Windows, POSIX and RTOS ports alike.
- Stepping stone in place while runtime metadata is not thread-safe: one execution lock, handed to a waiting thread
  after every 4,096 instructions in any frame. The polls above replace it once the collector can stop threads at
  safepoints.

### 4.8 Finalization and weak references
- Objects whose method table has `HAS_FINALIZER` are appended to a finalizable list at allocation (chunked array;
  `SuppressFinalize` and `ReRegisterForFinalize` toggle a header bit).
- Collection order: mark from roots; clear short weak handles; move unmarked finalizable objects to the ready queue and
  mark through them; resolve dependent handles to a fixpoint; clear long weak handles; sweep.
- A dedicated finalizer thread drains the ready queue in managed code with its own exception policy.
  `GC.WaitForPendingFinalizers` waits on a condition variable. No managed code ever runs inside the collector.
  Implemented except dependent handles (design/gc.md section 8).

### 4.9 Async and Task workloads
- Inline value types (4.3) keep `AsyncTaskMethodBuilder<T>` and the state-machine struct in the frame until the first
  await that actually suspends; box once at that point.
- Completed tasks are cached in the corlib (`corlib/System/Threading/Tasks/TaskCache.cs`): `Task.CompletedTask`,
  `Task<bool>` true and false, `Task<int>` for -1..8 and the null of a reference type. Still to do: the `default(T)` of
  other value types.
- The `MoveNext` delegate of the state-machine box is created once per method; each suspension still allocates one
  `AsyncContinuation` (managed-corlib section 2).
- A runtime thread pool (global queue under a mutex first, per-worker deques later) in place of the corlib's managed
  one, and thread contexts released on exit (H5).
- With thread-local size-class free lists, a 32 to 96 byte Task or continuation costs a few instructions to allocate;
  sticky-mark minor collections (4.6) reclaim it cheaply.
- Pooling: `ValueTask` with a pooled `IValueTaskSource` for the common internal awaitables (`Task.Yield`, `Task.Delay`).

### 4.10 `memory.c`
- System allocator: use `calloc`, honour `align`.
- Arena: use it for metadata and type descriptors instead of thousands of individual `malloc`s.
- Hash map: length-aware string keys.
- Delete the pool allocator.

## 5. Suggested order of work

1. **Safety patches in the current collector**: done (finalizers from the method table, H3).
2. **Stop the quadratic behaviour**: O(1) interior-pointer lookup (done), explicit mark stack (H6, done), finish
   provisional layouts once (M3).
3. **New heap**: two-word header, size-class blocks with side mark bitmaps, thread-local free lists, large-object space,
   lazy sweep, pacing, managed OOM (4.1, 4.2, 4.5; H9, M5).
4. **Frames and roots**: segmented per-thread stack with inline value types and reference maps, handle scopes for
   internal calls, statics arena, real `RuntimeType` objects, `ConditionalWeakTable` (4.3; H8, H10, H11). The
   statics registry, the handle table, `GCHandle` and `WeakReference` are done.
5. **Finalizer thread and weak semantics** (4.8): done except dependent handles; string interning (M4).
6. **Safepoint protocol** replacing the batch hand-over of the execution lock (4.7), then the runtime thread pool and
   async fast paths (4.9).
7. **Generational sticky-mark collection** with the card-marking barrier (4.6); parallel marking; optional nursery.
8. **`memory.c` cleanup** (4.10) alongside steps 2 and 3, since the hash map and allocators sit under type loading and
   the interner.

The design that implements sections 4 and 5 is [design/gc.md](../design/gc.md) (reviewed; migration steps 1 to 4,
5a, 5b and 5c implemented).

## 6. Measured costs

Benchmarks of `benchmarks/` on a Release build (`-DIRON_BUILD_BENCHMARKS=ON`, GCC 16, x86-64 Linux), tree of
2026-12-23. Instruction counts from `valgrind --tool=callgrind` (exact); wall times are the best of six runs on a
machine shared with other builds (load average 43 to 52 on 16 cores) and are only indicative.

| Benchmark | Instructions | Allocation path | Collections | Collection count | Wall time |
| --- | --- | --- | --- | --- | --- |
| `Allocation` | 3,040 M | 261 M (8.6%) | 620 M (20.4%) | 73 | 0.57 s |
| `Collections` | 7,970 M | 315 M (4.0%) | 1,186 M (14.9%) | 57 | 1.79 s |
| `Structs` | 6,949 M | 1,402 M (20.2%) | 1,712 M (24.6%) | 352 | 1.92 s |
| `Strings` | 2,506 M | 10 M (0.4%) | 44 M (1.7%) | 4 | 0.59 s |

- "Allocation path": `gc_alloc_object` without the collections it starts, about 430 instructions per object.
- "Collections": `iron_gc_collect`, about 900 instructions per dead object. In a Debug build of `Allocation`, 60% of it
  is `gc_run_finalizers` (H3: a name comparison over every method of every dead object's type), 38% `gc_sweep` (`free`,
  a `live_objects` removal and a monitor check per dead object), about 2% marking and roots.

After migration step 1 of design/gc.md (descriptors, explicit mark stack, finalizers from the method table), measured
the same way against a build of the same tree without it:

| Benchmark | Instructions before | after | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- | --- | --- |
| `Allocation` | 3,017 M | 2,685 M (-11%) | 597 M | 249 M (-58%) | 261 M | 265 M (+2%) |
| `Collections` | 7,919 M | 7,138 M (-10%) | 1,122 M | 309 M (-72%) | 315 M | 324 M (+3%) |
| `Structs` | 6,878 M | 6,682 M (-3%) | 1,640 M | 1,408 M (-14%) | 1,403 M | 1,424 M (+2%) |

The finalizer lookup by name is gone from collections; what remains is mostly the sweep (`free`, the `live_objects`
removal and the monitor check per dead object), which the new heap replaces. The allocation path gained the check
that the type is prepared (its descriptor and finalizer known).

After migration step 2 (statics registry, handle table), measured the same way against a build of the tree before it.
Other areas changed the interpreter in between, so only the collector's own counts compare:

| Benchmark | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- |
| `Allocation` | 248 M | 244 M (-1.5%) | 266 M | 266 M (0%) |
| `Collections` | 309 M | 308 M (-0.4%) | 324 M | 324 M (0%) |
| `Structs` | 1,448 M | 1,373 M (-5.2%) | 1,423 M | 1,424 M (0%) |

`Strings` collects too rarely to show either. A collection no longer walks every type of every assembly and every
constructed type for statics; the gain grows with the number of loaded types.

After migration step 3 (finalizer thread), measured the same way against the step 2 build. `Collections` itself
changed in between (it allocates 200,110 objects instead of 734,110), so only `Allocation` and `Structs` compare;
their allocation counts are unchanged:

| Benchmark | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- |
| `Allocation` | 244 M | 231 M (-5.4%) | 266 M | 269 M (+1.0%) |
| `Structs` | 1,373 M | 1,294 M (-5.8%) | 1,424 M | 1,437 M (+0.9%) |

A collection no longer marks the roots a second time after running finalizers. Allocation reads whether the type is
finalizable from the descriptor it already checks, about four instructions per object.

After migration step 4, `live_objects` and the domain's set of type descriptors moved from the generic hash map to a
pointer set (`iron_pointer_set_t`: an inline lookup, linear probing, at most half full). Measured the same way against
a build of the same tree without that change; every count is lower:

| Benchmark | Instructions before | after | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- | --- | --- |
| `Allocation` | 2,234 M | 2,141 M (-4.1%) | 231 M | 188 M (-18.6%) | 269 M | 220 M (-18.3%) |
| `Collections` | 5,781 M | 5,737 M (-0.8%) | 76 M | 63 M (-17.4%) | 96 M | 78 M (-18.8%) |
| `Structs` | 6,569 M | 5,929 M (-9.7%) | 1,294 M | 1,055 M (-18.4%) | 1,437 M | 1,168 M (-18.7%) |
| `Strings` | 1,500 M | 1,497 M (-0.2%) | | | | |

Step 5b.1 (objects up to 8 KiB in the cells of the small-object heap instead of one `malloc` each, `src/gc/heap.c`),
measured the same way against the same tree with the heap's size limit set to 0, so every object takes the old path
(that build still pays one chunk-map miss per lookup); outputs equal the expected ones:

| Benchmark | Instructions before | after | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- | --- | --- |
| `Allocation` | 573 M | 311 M (-45.7%) | 190 M | 74 M (-61.1%) | 409 M | 147 M (-64.0%) |
| `Collections` | 3,607 M | 3,518 M (-2.5%) | 63 M | 22 M (-65.2%) | 141 M | 52 M (-63.2%) |
| `Structs` | 6,019 M | 4,599 M (-23.6%) | 1,063 M | 379 M (-64.3%) | 2,227 M | 780 M (-65.0%) |
| `Strings` | 632 M | 626 M (-1.0%) | | | 10.8 M | 5.7 M (-47.0%) |

The review of step 5b.1 made the heap limit charge a cell's size, not the object's (`gc_charge` in `gc.c`), and moved
the size limit test out of `iron_gc_heap_alloc`. Measured on one fixed tree against the code before that review, the
allocation path of `Allocation` grows from 147.1 M to 149.5 M instructions for the same 600,338 allocations (+1.6%,
about 4 instructions each; `Collections` +1.6%); outputs equal the expected ones. Variants that pass the size class in
or test the limit inside the heap measured between 149.3 M and 155.9 M, so the difference is code generation.

Step 5b.2 (page spans up to 256 KiB, reservations of their own above, empty chunks given back; `all_objects` and
`live_objects` deleted), measured the same way against a build of the tree before it (Release, GCC 16 with link-time
optimization); "Allocation path" is `gc_alloc_object` without the collections it starts. Outputs equal the expected
ones:

| Benchmark | Instructions before | after | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- | --- | --- |
| `Allocation` | 311.6 M | 310.3 M (-0.4%) | 74.1 M | 74.2 M (0%) | 75.7 M | 74.4 M (-1.8%) |
| `Collections` | 1,604.1 M | 1,601.0 M (-0.2%) | 22.2 M | 22.5 M (+1.1%) | 30.6 M | 28.4 M (-7.1%) |
| `Structs` | 254.8 M | 254.9 M (0%) | | | 1.4 M | 1.5 M |
| `Strings` | 622.0 M | 620.2 M (-0.3%) | 0.7 M | 0.7 M | 5.0 M | 3.2 M (-37%) |

The allocation path of `Allocation` costs 124 instructions per object instead of 126. The first version of the step
cost 8 more than before: link-time optimization inlined the new slow paths (refilling a size class, allocating spans,
the collection and retry) into `gc_alloc_object`, which then spilled registers on its fast path; `IRON_NOINLINE` keeps
them out of line. Objects above 8 KiB no longer cost a `malloc`, a clearing `memset` of the whole object and a pointer
set insertion (`Strings`). A collection walks the arenas' chunk descriptors and the list of large objects instead of the
list of objects above 8 KiB (`Collections` +1.1%). `Structs` pays the clearing of the first arena's 64 chunk
descriptors once.

Step 5c (two-word header, free cells told by a NULL type, marks in side bitmaps, the size taken from the type,
`iron_monitor_destroy_object` called only for objects with a monitor), measured the same way against a build of the
tree before it. Outputs equal the expected ones:

| Benchmark | Instructions before | after | Collections before | after | Allocation path before | after |
| --- | --- | --- | --- | --- | --- | --- |
| `Allocation` | 310.3 M | 257.6 M (-17.0%) | 74.2 M (80) | 23.3 M (37) | 74.4 M | 73.0 M (-1.8%) |
| `Collections` | 1,601.0 M | 1,584.7 M (-1.0%) | 22.5 M (18) | 6.1 M (9) | 28.4 M | 28.9 M (+1.8%) |
| `Structs` | 254.9 M | 254.9 M (0%) | | | | |
| `Strings` | 620.2 M | 619.1 M (-0.2%) | | | | |

The counts in parentheses are collections. Before the step, `iron_monitor_destroy_object` ran for every dead object,
taking `thread_lock` each time: 50.4 M instructions for 592,698 dead objects in `Allocation` (85 each), 16.4 M in
`Collections`; now no benchmark has a dead object with a monitor, so it never runs. The smaller header halves the
number of collections; a collection of `Allocation` costs 629 K instructions instead of 927 K.

The review of step 5b.2 asked for a bound on placing spans: the first fit walked the 256 pages of every paged chunk
with enough free pages. A program that leaves 50 paged chunks with 130 free pages each, in runs of 3, before the one
chunk with room, then allocates 600 spans of 40 pages (one collection after each 6), measured with callgrind on the
allocations only: placing a span cost 41.5 K instructions and costs 2.1 K now, as the chunks too fragmented are passed
over by their longest free run. Clearing the reused pages (164 K instructions per span) is unchanged.
