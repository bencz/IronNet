# The memory manager

Status: **migration step 1 is implemented** (section 13): `src/gc/gc.c` scans objects through per-type GC
descriptors from an explicit mark stack and takes finalizers from the `Object.Finalize` vtable slot. Everything else
is **planned**; the rest of today's collector is described in [review/gc-memory.md](../review/gc-memory.md) (one list
of `malloc`ed objects with 48-byte headers, finalizers run inside the collection). This is the design of Stage 3 of
the [roadmap](../roadmap.md), items 1 to 4: the first new collector, what it replaces, and the order in which it lands.
It was reviewed once; section 15 records the decisions of that review. When a part is implemented, the text
describing it becomes the description of the code and loses the "planned" label.

".NET" means .NET 10 on x86-64 Linux, the version the expected outputs record.

## 1. Goals and constraints

- **Decisions of the roadmap**: the first new collector is **non-moving**, with **size-class blocks**, **thread-local
  allocation** and **side mark bitmaps**. Generational collection comes later as sticky mark bits with a card-marking
  write barrier; a copying nursery is optional after that.
- **Precise roots, no conservative scanning.** The C stack is never scanned. Managed frames are scanned through the
  IronIR frame maps (`iron_ir_enumerate_roots`, [ironir.md](ironir.md) section 4.4) and the tagged values of the old
  interpreter; native code keeps references alive through the evaluation stack, GC handles or the shadow-stack frames
  of section 6.5.
- **No managed code and no allocation inside the collector.** Finalizers run on a finalizer thread (section 8); what
  the marker needs (descriptors, finalizers, list capacity) is prepared before a collection starts.
- **Behavior on every target CPU**: x86, x86-64, AArch64, ppc64le (little-endian), ppc64 and s390x (big-endian, 64-bit),
  m68k (big-endian, 32-bit, 2-byte ABI alignment of `int32` and pointers, no 64-bit compare-and-swap). Section 11 lists
  what each property changes.
- **Pure C11**, platform code only in the backends (`src/platform/posix`, `src/platform/windows`), atomics only through
  `iron/atomic.h`, no environment variables: heap limits, statistics and stress mode are host options and fields of
  `iron_gc_config_t`.
- **Performance**: allocation is a few instructions on its fast path, takes no lock and no hash lookup; marking costs
  in proportion to the live data and the roots, and a dead object costs a bit in a bitmap scan, not a call into the C
  allocator; an address resolves to its object in O(1).
- **Every step keeps the suite green** on `default`, `asan`, `m32` and `tsan`, including the `--gc-stress` runs that
  collect before every allocation (section 13).

## 2. Today's costs

The measurements are in [review/gc-memory.md](../review/gc-memory.md), section 6 (callgrind instruction counts of
`benchmarks/` on a Release build, before and after each step). Before step 1 they said:

- In the allocation-heavy programs a fifth to almost half of all instructions are memory management: `Structs` 45%,
  because every struct on the old interpreter's stack is a heap object (H8); `Allocation` 29%; `Collections` 19%.
- An allocation costs about 430 instructions (`calloc`, a `live_objects` insertion, a list insertion, and clearing
  the object again).
- A collection costs about 900 instructions **per dead object** and little per live one: the cost follows the garbage,
  not the live data. Nearly all of it was the finalizer lookup by name (fixed by step 1) and the per-object `free`,
  hash map removal and monitor check of the sweep.

The new collector removes each of these costs: allocation from thread-local free lists (section 4.5), a finalizer
taken once per type from the method table and a finalizable list (sections 3.3 and 8), and a sweep that rebuilds free
lists from mark bitmaps without touching the C allocator or a hash map (section 4.7). The design review measured
prototypes of the planned paths: an allocation fast path of 29 to 37 instructions (11 with bump allocation in fresh
blocks, section 4.5), about 17 instructions per dead cell for the eager sweep, about 41 per reference marked, and byte
offsets within 3% of word bitmaps for scanning.

## 3. Objects

### 3.1 Header

Every object is preceded by a two-word header; an object reference points at the first byte after it, as today, so
field offsets (`layout.c`) keep their arithmetic:

```c
typedef struct iron_object_header {
    iron_runtime_type_t *type;   /* the exact type; NULL only in a free cell (section 4.3) */
    uintptr_t sync;              /* monitor pointer and flag bits (section 3.2) */
} iron_object_header_t;          /* 16 bytes on 64-bit targets, 8 on 32-bit ones */
_Static_assert(sizeof(iron_object_header_t) % 8 == 0, "payloads start 8-aligned");
```

- The payload starts 8-aligned on every target: cells are 8-aligned and the header size is a multiple of 8.
- `size`, `mark`, `next` and `flags` of today's header (48 bytes on 64-bit, 24 on 32-bit) leave it. The size comes from
  the type (`instance_size`) or, for arrays and strings, from the length; the mark is a bit in the block's bitmap
  (section 4.3); the object list is replaced by the blocks themselves.
- Readers go through accessors (`iron_gc_get_type`, `iron_gc_get_size`) instead of `IRON_GC_HEADER(obj)->size`; the
  type read stays a single load. The users of the header outside `src/gc` (`exec.c`, `monitor.c`, `corlib/object.c`,
  `main.c`) move to the accessors before the header shrinks (section 13, step 4).
- **`System.Type` objects** (finding H10) are today the loader's `iron_runtime_type_t` descriptors, which have no
  header: the 48-byte header that `IRON_GC_HEADER` reads in front of one is the previous descriptor's memory, and a
  two-word header there would be just as false. Before the header shrinks (step 5c), either the managed `RuntimeType`
  of roadmap Stage 1 item 7 exists, so every reference has a heap header, or every header accessor and the monitor
  reject a reference outside the heap through the chunk map (section 4.2). The chunk-map test also replaces
  `iron_domain_is_type_descriptor`, the hash lookup that `callvirt` and casts pay today.

### 3.2 The sync word

- Bits 0 and 1 are flags, `FINALIZE_SUPPRESSED` (`GC.SuppressFinalize`) and `FINALIZER_RAN`; bit 2 is reserved;
  the remaining bits hold the object's monitor (`iron_object_monitor_t *`), or 0 before the object is first locked.
  `monitor.c` then allocates monitors 8-aligned through the aligned allocator, not relying on the C library's
  guarantee. Updates happen under the execution lock today; when it goes away (roadmap Stage 4) they become
  compare-and-swap loops on the pointer-sized word, which every target has (no 64-bit atomics are needed on 32-bit
  targets, m68k included).
- The sweep calls `iron_monitor_destroy_object` only for a dead object that has a monitor: today it is called for every
  dead object and takes `thread_lock` each time.
- The thin lock and hash-code states of roadmap Stage 4 item 3 extend this word later; the collector reads only the two
  flags and whether a monitor is present.
- `Object.GetHashCode` stays the address: the collector never moves an object. Its low bits are always zero (cells are
  8-aligned); the hash code is mixed from the address (corlib), which needs no header bits.

### 3.3 Type descriptors for the collector

Implemented (step 1). Each type gets, once its layout is final, a **GC descriptor** that the marker reads instead of
the field metadata (`struct iron_gc_descriptor`, private to `gc.c`, pointed to by `iron_runtime_type_t.gc_descriptor`):

```c
struct iron_gc_descriptor {
    iron_u32 flags;                     /* ARRAY_OF_REFERENCES, ARRAY_OF_VALUES, FINALIZER_KNOWN */
    iron_u32 reference_count;           /* entries of offsets */
    iron_runtime_method_t *finalizer;   /* the override of Object.Finalize, NULL when the type has none */
    iron_u32 offsets[];                 /* byte offsets of the reference slots of an instance or of one value */
};
```

- The offsets list every reference slot, those inside value-type fields flattened in. A list of byte offsets, read
  with `memcpy`, also covers references a packed layout leaves misaligned. The design review measured it within 3% of
  a bitmap of words; an "all aligned" flag, letting the marker read aligned slots directly, is added with the new heap.
- **Built outside collections**: `iron_gc_type_prepare(allocator, type)` builds the descriptor with the domain's
  allocator, and those of the value types the type contains, once `layout_computed` is set and the type has loaded;
  the first allocation of a type calls it (`gc_prepare_allocation`), static layout calls it for the types of
  value-type statics (`statics.c`), and the execution core is to call it for the value types its frames hold. A
  failure is reported as out of memory where it happens. A type whose layout is still provisional (M3) gets no
  descriptor, and the marker scans it through its field metadata (`gc_mark_fields`), which allocates nothing.
- **The marker never allocates** except to grow its mark stack (section 3.5), and never skips an object: without a
  descriptor it walks the fields.
- **Finalizer**: the first allocation of a class forces its method table (`iron_type_load_method_table`) and records
  the method in the vtable slot of `Object.Finalize` (found once in the corlib's `Object`), unless that is
  `Object.Finalize` itself; inherited finalizers count (fixes H3, `examples/InheritedFinalizerTest.cs`). The sweep
  only reads what allocation recorded, or a vtable already built (`iron_type_method_table_built`).
- The descriptor replaces `gc_reference_state`, `gc_type_has_references`, `gc_mark_value_fields` and the per-object
  finalizer search by name; it is freed with the type (`iron_gc_type_release`).

### 3.4 Arrays and strings

Arrays keep their payload header (`iron_array_payload_t`: length, rank, element size and type, data offset) until the
array layout of the corlib's native mirror is revised; only the object header in front of it changes. Elements stay
8-aligned. An array's descriptor holds no offsets: `ARRAY_OF_REFERENCES`, or `ARRAY_OF_VALUES` with the element
type's descriptor. Strings keep their layout. The layout is declared in the private header `src/gc/array_layout.h`,
which the execution core may include to read the length (`iron_array_length_inline`) and a vector's elements
(`IRON_VECTOR_DATA_OFFSET`, `iron_vector_data_inline`) inline; `_Static_assert`s keep the elements 8-aligned.

### 3.5 Marking

Implemented (step 1). Marking is iterative: an object is marked when first reached and pushed on a growable mark
stack (`iron_gc_t.mark_stack`), and `gc_drain` pops and scans until the stack is empty. Arrays are scanned 1,024
elements at a time, the rest pushed back, so one large array does not grow the stack by its length. When the stack
cannot grow, the object stays marked but unscanned and the drain rescans every marked object afterwards. This fixes
H6 (marking recursed once per reference and overflowed the C stack on long lists; `iron.unit` marks a chain of
1,000,000 arrays). Until H10 is fixed, every reference the marker follows is still validated in the `live_objects`
hash map; the new heap replaces that by the exact check of section 4.4.

## 4. The heap

### 4.1 Chunks and arenas

The heap is made of **chunks** of 1 MiB (`IRON_GC_CHUNK_SIZE`), each aligned to its size, on every target. Chunks are
carved from **arenas**: address ranges of several chunks (64 MiB on 64-bit targets, 16 MiB on 32-bit ones, the
size a configuration field) reserved from the platform backend at once and committed chunk by chunk, so aligning a
chunk costs nothing and a 32-bit address space is not fragmented by per-chunk over-reservation:

```c
/* src/platform/<backend>: posix uses mmap (reserve PROT_NONE, commit with mprotect, decommit with madvise); windows
 * VirtualAlloc reserve and commit, VirtualFree decommit; the fallback chosen by cmake/IronPlatform.cmake where neither
 * exists uses aligned_alloc and clears what it hands out. */
IRON_API void *iron_platform_reserve(iron_size size, iron_size alignment);
IRON_API iron_bool iron_platform_commit(void *memory, iron_size size);
IRON_API void iron_platform_decommit(void *memory, iron_size size);
IRON_API void iron_platform_release(void *memory, iron_size size);
```

- Windows cannot trim a reservation, which is why arenas, not trimmed over-reservations, give the alignment.
- Committed memory from the backend is zero. Each block keeps a `zeroed` flag: a fresh block needs no clearing, a
  reused one clears cells at allocation (section 4.5).
- 1 MiB is a multiple of the page sizes of the targets (4 KiB to 64 KiB, depending on the CPU and the kernel
  configuration).
- Empty chunks are decommitted after a collection, keeping `iron_gc_config_t.retained_chunks` (default 4) committed to
  avoid churn; an arena whose chunks are all decommitted is released.

### 4.2 The chunk map

A table maps a chunk number (`address >> 20`) to its descriptor. On 32-bit targets it is one flat array of 4096
entries. On 64-bit targets it has a fixed top level sized from the address width CMake chooses for the target (48 bits
on x86-64 and AArch64; 57 where five-level paging is configured) and second-level arrays of 4096 entries allocated when
a chunk in their range is first mapped; the top level is never reallocated. A target whose address width does not fit
a two-level table of reasonable size uses a three-level one (the fallback, chosen at configure time). Reading the map
takes two loads and no lock: entries are written under the heap lock before the chunk is used and cleared after its
last object is dead.

```c
typedef struct iron_gc_chunk {
    iron_u8 *base;
    iron_u8 kind;                                       /* SMALL, PAGED or LARGE (sections 4.3 and 4.6) */
    union {
        iron_gc_block_t blocks[IRON_GC_BLOCKS_PER_CHUNK];   /* SMALL: 16 blocks of 64 KiB */
        iron_u16 span_start[IRON_GC_PAGES_PER_CHUNK];       /* PAGED: the first page of the span covering each page */
        struct iron_gc_large_object *large;                 /* LARGE: the object whose span covers this chunk */
    } u;
} iron_gc_chunk_t;
```

The heap's internals (chunk and block structures, the inline allocation fast path, the barrier) live in a private
header under `src/gc`; the embedding API (`include/iron/gc.h`) keeps opaque types only, `iron_gc_handle_t` included.

### 4.3 Blocks, size classes and cells

A small chunk is cut into 16 **blocks** of 64 KiB; a block holds cells of one **size class**. A cell is the header plus
the payload, rounded up to the class size.

- Size classes, header included: 16 (32-bit only), 24, 32, 40, 48, 56, 64, then four classes per power of two (80,
  96, 112, 128, 160, 192, 224, 256, 320, ...) up to 8 KiB: 34 classes on 64-bit targets, 35 on 32-bit ones. A request
  just above a class boundary wastes up to 24.8% of its cell (65 bytes in an 80-byte cell, plus the header rounding);
  the average measured over the suite is part of step 5b's report. The class table and the size-to-class table (one
  byte per 8 bytes of size up to 8 KiB) are constant data in `src/gc/size_classes.c`.
- Block metadata, in the chunk descriptor: class, cell size, cell count, the free list head, the bump pointer and
  limit of a fresh block, the `zeroed` flag, a **mark bitmap** (one bit per cell, at most 64 KiB / 16 / 8 = 512 bytes)
  and the owning thread while a thread allocates from it.
- A **free cell** has `type == NULL`; its free-list link is stored in its `sync` word. A live cell has its type. So the
  marker, the sweep and the lookups tell live objects from free cells without an allocation bitmap.
- The bitmap is an array of `uintptr_t` addressed by cell index (`index / bits`, `index % bits`), so its meaning does
  not depend on the host's byte order.

### 4.4 Address to object in O(1)

Two lookups, both through the chunk map, replace `iron_gc_find_containing_object` (a walk of every object),
`gc_find_object_header` (a hash lookup in `live_objects`) and `iron_gc_object_containing`:

- **`iron_gc_object_start(gc, reference)`**, for every reference the marker follows and every validation: true only
  when the chunk exists, the address is a cell start plus the header size, and the cell's type is not NULL. A
  reference that fails it (a corrupted slot) is reported in debug builds and ignored.
- **`iron_gc_object_at(gc, address)`**, for managed pointers (byrefs, typed references, `iron_gc_alloc_copy` sources,
  the IR's interior roots):
  1. `chunk = map[address >> 20]`; NULL means the address is not in the heap (a frame slot, a static, native memory).
  2. Small chunk: `block = (address - base) >> 16`; `cell = (address - block_start) / cell_size`, the division a
     multiply with the class's precomputed reciprocal (`(offset * magic) >> 32` with `magic = 2^32 / cell_size + 1`
     in 64-bit arithmetic: exact because offset and cell size are both below 2^16).
  3. **End pointers**: when the offset of the address in its cell is below the header size, the address may be the
     end of the previous cell's object (a pointer just past the last element of an exact-fit array: `int[4]` is an
     80-byte cell on 64-bit targets, a 6-character string a 32-byte one), and `address - 1` is looked up instead. An
     address in the padding after a payload belongs to that object. Native tests cover both exact-fit cases.
  4. Paged chunk: the span that covers the page (`span_start[(address - base) >> 12]`); large chunk: the object of the
     span. The same end-pointer rule applies at span ends.

`live_objects` and `all_objects` are deleted with the new heap (step 5b).

### 4.5 Thread-local allocation

Each thread owns, per size class, at most one **current block** and allocates from it without a lock:

```c
static inline void *iron_gc_alloc_small(iron_gc_thread_t *t, iron_runtime_type_t *type)
{
    unsigned size_class = type->gc_allocation_class;           /* 0: this type takes the slow path */
    iron_gc_alloc_cursor_t *cursor = &t->cursor[size_class];  /* cursor[0] is always empty */
    iron_object_header_t *cell = (iron_object_header_t *)cursor->bump;

    if ((iron_size)(cursor->limit - cursor->bump) < iron_gc_class_size[size_class]) {
        return iron_gc_alloc_slow(t, type);
    }
    cursor->bump += iron_gc_class_size[size_class];            /* fresh blocks: memory already zero */
    cell->type = type;
    return cell + 1;
}
```

- **Per-type allocation class**: `iron_runtime_type_t.gc_allocation_class`, a byte set by `iron_gc_type_prepare`: the
  size class of an instance, or 0 for types that must take the slow path (finalizable, large, provisional layout, no
  descriptor yet). The fast path then needs no size computation and no type test.
- **Bump allocation in fresh blocks** (the review's 11-instruction path), free-list allocation in swept blocks with
  clearing of the cell; untouched tails of fresh blocks stay out of the resident set.
- **Budget per block**: a thread is charged a block's size when it takes the block (signed counter, decremented before
  the slow path decides), so the fast path has no budget arithmetic. Under `--gc-stress` the slow path collects every
  time and hands out one cell at a time, so the stress mode keeps its meaning.
- `iron_gc_thread_t` hangs off the thread context (`iron_thread_context_t.gc`, a field the execution core adds), and
  the allocation entry points take the thread; `iron_gc_alloc_object(gc, ...)` keeps working for callers that do not
  have it (it finds the current thread), so call sites move at their owners' pace.
- **Zeroing once**: callers stop clearing objects again (today `sys_alloc`, `iron_gc_alloc_object` and `newobj` each
  zero the object: M5).
- The slow path takes the **heap lock** (one `iron_mutex_t`), retires the exhausted block, takes a swept block of that
  class or a new one from a chunk, and is the allocation safepoint. Today the execution lock serializes threads, so the
  heap lock is never contended; debug builds assert there that the execution lock is held, until Stage 4.
- At the start of a collection every thread's current blocks are retired, so the sweep sees every block in the same
  state.

### 4.6 Large objects

Objects above 8 KiB (header included) are not in size classes:

- **Medium objects** (above 8 KiB, up to 256 KiB) take a span of 4 KiB pages in a **paged chunk**; page rounding
  wastes up to a third of a span just above 8 KiB (an 8,193-byte object in 12 KiB), less for larger ones. The chunk
  descriptor keeps, per page, the first page of the span that covers it, so the lookup finds the object start with one
  more load. Free page runs are reused first fit.
- **Large objects** (above 256 KiB) get a span of whole chunks for that object alone, registered in the chunk map for
  each chunk it covers; the tail beyond the object, rounded up to pages, is decommitted. A `byte[]` of 300 MB is one
  span; H9 is about the heap limit (section 7), not about the allocator.
- Both are charged to the budget at their page-rounded size, kept in a list, and freed as soon as a collection finds
  them dead.

### 4.7 Sweep

- **Eager** (decision of the review): after marking, each small block's free list is rebuilt from its mark bitmap:
  unmarked cells with a type are dead, their type is cleared and they are linked; a dead object with a monitor gets
  `iron_monitor_destroy_object`. The review measured about 17 instructions per dead cell. A block with no live cell
  returns to its chunk's free blocks; a chunk with no live block is decommitted (beyond the retained reserve).
- Lazy sweeping is adopted only if pause measurements on large heaps demand it.
- Mark bits are cleared per block when it is swept. Nothing allocates managed objects during a collection
  (finalizers run on their own thread afterwards, section 8), so no block is born with marks to fix.

## 5. Allocation API

| Function | Notes |
| --- | --- |
| `iron_gc_alloc_object(gc, type, size)`, `iron_gc_alloc_array_raw`, `iron_gc_alloc_mdarray_raw`, `iron_gc_alloc_copy` | kept, same contracts; return zeroed memory |
| `iron_gc_alloc_object_on(thread, type, size)` (new) | the fast path for callers that have the thread (the interpreters, `newobj`, boxing) |
| `iron_gc_type_prepare(allocator, type)` (step 1) | section 3.3 |
| `iron_gc_get_type(obj)`, `iron_gc_get_size(obj)` | the only readers of the header outside `src/gc` |
| `iron_gc_object_at(gc, address)`, `iron_gc_object_start(gc, reference)` (new) | section 4.4 |
| `iron_gc_store_ref(owner, slot, value)` (new) | section 9; the C form of the IR's `IR_STORE_REF` |

## 6. Roots

### 6.1 Frames of the IronIR engine

`gc_mark_thread_roots` calls `iron_ir_enumerate_roots(thread, visitor)` for each thread; the IR walks its frame
records and reports, from each method's frame descriptor and the stack shape at the frame's saved safepoint
([ironir.md](ironir.md) section 4.4), the slots that hold references. The visitor grows from one callback (object
references only, as today) to three; the signature changes in one change with the execution core:

```c
typedef struct iron_gc_root_visitor {
    void (*reference)(void *context, void **slot);                          /* an object reference */
    void (*interior)(void *context, void *address);                         /* a managed pointer */
    void (*value)(void *context, void *storage, iron_runtime_type_t *type); /* value-type storage with references */
    void *context;
} iron_gc_root_visitor_t;
```

`reference` receives the slot's address, not its value, so a moving nursery can update it later. `interior` resolves
the address with `iron_gc_object_at` and ignores addresses outside the heap (frame slots, statics). `value` marks
through the type's descriptor, or its fields when it has none.

### 6.2 Frames of the old interpreter

The old interpreter's values are tagged (`iron_stack_value_t`), so its roots are already precise: evaluation stack,
arguments, locals, filter and catch exceptions, `finally` continuations, as `gc_mark_thread_roots` scans them today.
What changes is the cost of its pointer, byref and typed-reference roots: each resolves through section 4.4 in O(1)
instead of walking every object (C2). Nothing is scanned conservatively at any step; the old interpreter's loops are
deleted with it (IronIR migration plan, step 9).

### 6.3 Statics

- Each type's `static_data` and each thread's blocks of thread statics are scanned through a **static descriptor**
  (the offsets of the static reference slots, built from the static layout of `statics.c` when the storage is laid
  out, as section 3.3 does for instances).
- Types register with the collector when their static storage is allocated and has references
  (`iron_gc_register_statics(gc, type)`), so a collection walks a list of registered types instead of every field of
  every type of every assembly and every constructed type (`gc_mark_type_statics` today). That walk is cheap now (most
  types have no static data, about 18,000 instructions per collection in `Allocation`), but it grows with every
  loaded type. Thread statics are marked per thread through `domain->thread_static_types`, as now
  (`gc_mark_thread_statics`).

### 6.4 Handles

A **handle table** per execution context replaces the linked list of handles: chunked arrays of slots per kind with a
free list, so allocation and release are O(1). `iron_gc_handle_t` becomes opaque in the embedding API. Kinds:

| Kind | Meaning | Used by |
| --- | --- | --- |
| strong | keeps the target alive | interned strings, type initializer exceptions, `GCHandle.Alloc`, embedders |
| pinned | strong; the target does not move (every object, while the collector is non-moving) | `GCHandleType.Pinned`, `AddrOfPinnedObject` |
| weak short | cleared when the target is found dead, before finalization | `WeakReference`, `GCHandleType.Weak` |
| weak long | cleared only when the target is dead after finalization | `WeakReference(target, true)`, `GCHandleType.WeakTrackResurrection` |
| dependent | keeps its secondary alive while its primary is alive (later, for `ConditionalWeakTable`) | not in the first version |

### 6.5 Native code

Internal calls keep their arguments on the caller's evaluation stack or IR frame, where they stay rooted for the whole
call. Native code that holds a reference across an allocation uses either a strong handle (rare paths) or a
**shadow-stack frame** on the thread:

```c
typedef struct iron_gc_frame { struct iron_gc_frame *previous; iron_u32 count; void **slots[4]; } iron_gc_frame_t;
#define IRON_GC_PROTECT(thread, frame, ...)  /* links frame (holding the addresses of the locals given) into thread */
#define IRON_GC_UNPROTECT(thread, frame)     /* unlinks it, in reverse order */
```

The collector marks every slot of every linked frame. Debug builds check that frames are unlinked in reverse order and
that none is left linked when an internal call returns. This replaces `copy_sources`, `iron_gc_alloc_copy`'s special
case and the habit of leaving a value on the evaluation stack to root it; each internal call moves to it when its owner
touches it, checked under `--gc-stress`.

### 6.6 Other roots

The managed `Thread` objects, start delegates and parameters, pending exceptions, the assemblies' managed objects, the
finalizer ready queue (section 8) and the preallocated `OutOfMemoryException` (section 7) are marked as roots.

## 7. Pacing, limits, statistics and out of memory

- **Trigger**: a collection starts when the bytes allocated since the last one exceed `max(threshold, live × growth)`,
  with `threshold` from `--gc-threshold` (today 512 KiB; the default is chosen by measurement in step 8) and `growth`
  2.0, so the heap peaks near three times the live data (live, plus twice it allocated before the next collection):
  the intent is a collection cost per allocated byte that stays constant as the live data grows. The budget is handed
  to threads per block (section 4.5).
- **Heap limit**: `--gc-heap-limit <bytes>` (host option) and `iron_gc_config_t.max_heap_size`; 0, the new default,
  means no limit beyond what the platform gives (.NET has no default hard limit; H9). Near the limit the growth factor
  shrinks so the collector runs before the limit is reached.
- **Out of memory**: when a chunk or span cannot be committed, or the limit would be exceeded, the allocator runs a
  full collection and retries once; then it throws an `OutOfMemoryException` preallocated per execution context at
  startup, so throwing it needs no allocation.
- **Statistics**: `iron_gc_stats_t` gains the collection count, bytes allocated, bytes live after the last collection,
  committed bytes, and the total and longest pause (from `iron_platform_monotonic_milliseconds`). Byte counters are
  `iron_u64` on every target, updated under the heap or execution lock, so 32-bit targets need no 64-bit atomics. The
  host option `--gc-stats` prints them on standard error at exit; `GC.CollectionCount`, `GC.GetTotalMemory` and
  `GC.GetTotalAllocatedBytes` read them (corlib).
- No setting is read from the environment.

## 8. Finalization

- **Registration**: an object whose type has a finalizer (section 3.3) is appended to the finalizable list when it is
  allocated (a chunked array of object pointers, grown in the allocation slow path). `GC.SuppressFinalize` sets
  `FINALIZE_SUPPRESSED`; `GC.ReRegisterForFinalize` clears it and appends the object again if it already ran.
- **Capacity first**: before marking, the ready queue reserves room for every entry of the finalizable list, so moving
  objects to it during the collection never allocates.
- **Collection order**:
  1. mark from the roots, the ready queue included: an object stays there, strongly rooted, until its finalizer ran;
  2. clear the weak-short handles whose target is unmarked;
  3. walk the finalizable list: an unmarked entry with `FINALIZE_SUPPRESSED` is removed (it dies without finalization);
     every other unmarked entry moves to the ready queue and is marked from (its fields stay alive for its finalizer);
  4. clear the weak-long handles whose target is still unmarked;
  5. sweep.
- **Finalizer thread**: a runtime thread created with the execution context, not a managed `Thread`: it is not in the
  list `iron_exec_wait_foreground_threads` waits for, and it never makes a run abandon its context. It waits on a
  condition until the ready queue is not empty and runs each finalizer as managed code under the execution lock. An
  exception escaping a finalizer ends the process as an unhandled exception does on .NET.
- **Shutdown**: `iron_exec_destroy` sets the finalizer thread's stop flag, signals it, and joins it once it is idle; the
  host abandons the context (`iron_exec_abandon`) only when a finalizer is still running then. Pending finalizers are
  not run at exit, as on .NET. A native test creates and destroys an execution context twice in one process.
- **`GC.WaitForPendingFinalizers`**: suspends execution (gives up the execution lock) and waits on a second condition
  until the queue is empty and the finalizer thread is idle; called on the finalizer thread itself, it returns at once
  (the behavior of .NET is checked by a probe before this lands). The corlib's version is empty today because
  finalizers run inside the collection.
- **Effects**: no managed code runs inside the collector (removes H2 and the translation re-entrancy of
  [ironir.md](ironir.md) section 3); a blocking finalizer delays only other finalizers; L3 (objects born during a
  collection) disappears because nothing allocates during one.

## 9. The write barrier hook

Every store of a reference into the heap goes through one primitive, so a card-marking barrier can be added in one
place when generational collection comes (roadmap Stage 3 item 5):

- IronIR: `IR_STORE_REF(owner, address, value)` ([ironir.md](ironir.md) section 4.4).
- C: `iron_gc_store_ref(owner, slot, value)` (inline, in the private `src/gc` header), plus
  `iron_gc_copy_value(owner, destination, source, type)` for value-type copies with references and
  `iron_gc_copy_references(owner, destination, source, count)` for array copies. `iron_gc_write_barrier` and
  `iron_gc_write_barrier_value` are replaced by them.
- In the first version they are plain stores and `memcpy`. The card table (one byte per 512 bytes of heap, a byte
  store whose meaning does not depend on byte order or word size) is designed with the generational step, including
  where it lives.
- The audit of stores that bypass them (struct `memcpy` in the old interpreter, `MemberwiseClone`, `Array.Copy`,
  `Interlocked`, reflection setters; gc-memory.md L2) is part of the generational step, not of this one.

## 10. Threads and safepoints

- A collection runs on the thread whose allocation triggered it (or that called `GC.Collect`), holding the execution
  lock: no other thread runs managed code then, which is the stop-the-world of this version. Threads blocked in
  internal calls (`Sleep`, `Join`, monitor waits, console reads) have given up the lock and their frames are stable;
  their arguments stay rooted in their frames, and since no object moves, native code that reads or fills object data
  meanwhile (a console read into a `char[]`) is unaffected; it never stores references without the lock.
- The collector touches each thread's roots and its `iron_gc_thread_t` (current blocks); no atomics are needed for the
  mark bits or free lists while the lock serializes everything.
- When Stage 4 removes the global lock, the slow path and the IR's back-edge polls become the safepoints where a
  thread stops for a collection; the heap lock already protects block hand-out; the mark bits stay plain stores while
  marking is single-threaded.
- A thread that ends retires its current blocks and frees its thread statics; its context is destroyed later, as
  today.

## 11. Target CPUs

| Property | Targets | What it changes |
| --- | --- | --- |
| 32-bit pointers | x86, m68k (and `m32`) | 8-byte header; 16-byte smallest class; a flat chunk map of 4096 entries; 16 MiB arenas; 64-bit statistics counters updated under a lock |
| big-endian | ppc64, s390x, m68k | nothing: bitmaps and card bytes are indexed arrays, the header is two native words read as such, object data is in host order; the assembly-format readers are unaffected |
| 2-byte ABI alignment of `int32` and pointers | m68k | the collector places headers and payloads at 8-aligned addresses itself; `_Static_assert`s check the header size; no structure is laid over object memory with the C compiler's alignment assumptions |
| no 64-bit compare-and-swap | m68k, some 32-bit CPUs | none used: the sync word is pointer-sized and the counters are lock-protected |
| libatomic | 32-bit targets whose 64-bit atomics are library calls | not needed by the collector |
| page size | 4 KiB to 64 KiB | chunks of 1 MiB are a multiple; the 4 KiB pages of paged chunks are the collector's own unit; decommit works on whole system pages |
| address width | 48 bits on most 64-bit systems (57 with five-level paging), 32 bits | the chunk map's top level is sized at configure time; a three-level map is the fallback |
| no virtual memory API | other POSIX systems, embedded | the `aligned_alloc` fallback of section 4.1 |

## 12. Debugging aids

- `--gc-stress` collects before every allocation (section 4.5).
- Debug builds verify the heap after marking: every reference slot of every marked object (from its descriptor) holds
  NULL or a reference `iron_gc_object_start` accepts; a failure names the object's type and the slot's offset. The
  IR's own check of its frame maps under `--gc-stress` ([ironir.md](ironir.md) section 4.4) uses the same function.
- **Explicit layouts**: a type whose explicit layout makes a reference overlap a non-reference field, or misaligns a
  reference, is rejected at load with `TypeLoadException`, as CoreCLR does ("contains an object field at offset ...
  that is incorrectly aligned or overlapped by a non-object field"); the exact rule is checked against ECMA-335
  II.10.7 and CoreCLR's class loader before it lands, so the verification above never sees such a slot.
- AddressSanitizer: chunks come from the backend, not from `malloc`, so ASan does not see individual cells. Debug and
  sanitizer builds poison free cells with the ASan interface when the compiler backend reports it available
  (`iron/compiler.h`, a feature macro chosen at configure time) and have a standard no-op fallback.

## 13. Migration plan

Each step lands with its tests, keeps `default`, `asan`, `m32` and `tsan` green (normal and `--gc-stress` runs),
updates this document and gc-memory.md, and reports benchmark numbers before and after on a Release build.

1. **Descriptors, an explicit mark stack and finalizers from the method table** in today's collector (sections 3.3
   and 3.5). Done: `iron.unit` marks a chain of 1,000,000 arrays (H6), `examples/InheritedFinalizerTest.cs` (H3).
2. **Statics registry** (section 6.3) and the handle table (section 6.4) with weak-short and weak-long semantics;
   the corlib's `WeakReference`, `WeakReference<T>` and `GCHandle` on top of it (corlib engineer), each with
   examples from .NET.
3. **Finalizer thread** (section 8) with its shutdown protocol and `GC.WaitForPendingFinalizers`;
   `examples/FinalizerTest.cs` keeps passing, new examples cover resurrection, `ReRegisterForFinalize`, finalizers
   that allocate, and a finalizer that blocks; a native test creates and destroys a context twice.
4. **Header accessors**: every reader of `IRON_GC_HEADER` outside `src/gc` moves to `iron_gc_get_type` and
   `iron_gc_get_size` (requests to the execution core and the corlib engineer); no behavior change.
5. **The new heap**, in three changes:
   a. the platform functions of section 4.1 in both backends and the fallback, with native tests;
   b. arenas, chunk map, size classes, blocks with side mark bits, eager sweep, paged and large chunks, both lookups of
      section 4.4 (with native tests of the end-pointer cases against a brute-force scan), keeping today's header
      fields; `all_objects` deleted;
   c. after step 4 and H10 (managed `RuntimeType`, or accessors and the monitor rejecting non-heap references, section
      3.1): the two-word header, `live_objects` deleted, `iron_domain_is_type_descriptor` replaced by the chunk map.
6. **Thread-local allocation** (section 4.5) with `iron_gc_thread_t` on the thread context (execution core), the
   per-type allocation class, and the `_on(thread)` entry points used by the interpreters' allocation sites.
7. **Precise IR roots**: the three-callback visitor (section 6.1), as IronIR translates methods with reference
   slots (IronIR migration plan, step 3 onwards).
8. **Limits, statistics and out of memory** (section 7): host options `--gc-heap-limit` and `--gc-stats`, the
   preallocated `OutOfMemoryException`, the new default threshold; `examples/LargeAllocationTest.cs` (H9) from .NET.
9. **Shadow-stack frames** (section 6.5) replacing `copy_sources`, internal call by internal call; the explicit-layout
   check of section 12.

Generational collection (sticky mark bits and the card table of section 9), parallel marking and an optional nursery
are later steps (roadmap Stage 3 item 5) with their own design update.

## 14. Dependencies on other areas

Requests go through the coordinator.

- **Execution core**: `iron_gc_thread_t *gc` in `iron_thread_context_t`; the three-callback visitor of
  `iron_ir_enumerate_roots` (section 6.1), switched in one change with the collector; `iron_gc_type_prepare` for the
  value types IR frames hold, at translation; allocation sites moved to the `_on(thread)` entry points; the header
  accessors in `exec.c` (step 4); `IR_STORE_REF` kept as the single store path; no extra clearing of objects after
  allocation (`newobj`); inline array access through the private array header (section 3.4).
- **Corlib**: `GC.WaitForPendingFinalizers`, `GC.CollectionCount`, `GC.GetTotalAllocatedBytes`, `WeakReference`,
  `WeakReference<T>`, `GCHandle` over the internal calls this design adds; the header accessors in
  `src/corlib/object.c`; `Object.GetHashCode` mixed from the address; a managed `RuntimeType` (H10).
- **Platform** (this area): the functions of section 4.1 in both backends and the fallback, chosen by
  `cmake/IronPlatform.cmake`.

## 15. Decisions of the design review

- Chunks of 1 MiB and blocks of 64 KiB on every target; a flat 4096-entry chunk map on 32-bit targets (section 4.2).
- Eager sweep; lazy only if pause measurements on large heaps demand it (section 4.7).
- Byte offsets in descriptors, plus an "all aligned" flag (section 3.3).
- Descriptors and finalizers are prepared outside collections; the marker never allocates for them and never skips an
  object (sections 3.3 and 3.5).
- An exact object-start check for every reference followed, separate from the interior lookup; end pointers of
  exact-fit cells (section 4.4).
- H10 is a prerequisite of the header shrink (sections 3.1 and 13, step 5c).
- Finalization lists without allocation during a collection, suppressed entries removed, the ready queue a root, and
  a finalizer thread that does not keep a process from exiting (section 8).
- Per-type allocation class, budget per block, bump allocation in fresh blocks (section 4.5); arenas instead of
  per-chunk over-reservation (section 4.1); page-rounded charging and decommitted tails for large objects (section
  4.6); a fixed chunk-map top level with a three-level fallback (section 4.2); heap internals in a private header
  (section 4.2); 64-bit statistics counters (section 7); step 5 split in three (section 13).
