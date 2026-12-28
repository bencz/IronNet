# The memory manager

Status: **migration steps 1 to 4, 5a, 5b and 5c are implemented** (section 13): `src/gc/gc.c` scans objects
through per-type GC descriptors from an explicit mark stack and takes finalizers from the `Object.Finalize` vtable slot;
statics are scanned from a registry of the types whose static data holds references, handles live in a chunked handle
table (`src/gc/handles.c`), finalizers run on a finalizer thread (`src/gc/finalizer.c`, section 8), only `src/gc` reads
the object header (section 3.1), the platform backends reserve, commit, decommit and release virtual memory (section
4.1), and every object lives in the chunks of the heap (`src/gc/heap.c`): up to 8 KiB in the cells of small chunks,
up to 256 KiB in page spans of paged chunks, larger ones in reservations of their own, all found in O(1) through the
chunk map (sections 4.2 to 4.4, 4.6 and 4.7), with empty chunks given back to the system; objects have the two-word
header of section 3.1 and their marks are in side bitmaps (section 4.3). Everything else is **planned**; the rest of
today's collector is described in [review/gc-memory.md](../review/gc-memory.md). This is the design of Stage 3 of the
[roadmap](../roadmap.md), items 1 to 4: the first
new collector, what it replaces, and the order in which it lands.
It was reviewed twice; section 15 records the decisions of the reviews. When a part is implemented, the text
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
  the marker needs (descriptors, finalizers, list capacity) is prepared before a collection starts. The one exception
  is the mark stack, which grows during marking; when it cannot, marking falls back to rescanning the heap (section
  3.5). If the ready queue's capacity cannot be reserved before a collection, the collection treats every finalizable
  object as live, so no finalizer is lost (section 8).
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

Implemented (step 5c). Every object is preceded by a two-word header, `iron_gc_header_t` of `include/iron/gc.h`; an
object reference points at the first byte after it, so field offsets (`layout.c`) keep their arithmetic:

```c
typedef struct iron_gc_header {
    iron_runtime_type_t *type;   /* the exact type; NULL only in a free cell (section 4.3) */
    uintptr_t sync;              /* monitor pointer and flag bits (section 3.2) */
} iron_gc_header_t;              /* 16 bytes on 64-bit targets, 8 on 32-bit ones */
_Static_assert(sizeof(iron_gc_header_t) % 8 == 0, "object payloads must start 8-aligned");   /* array_layout.h */
```

- The payload starts 8-aligned on every target: cells are 8-aligned and the header size is a multiple of 8.
- An object always has a type: `iron_gc_alloc_object` refuses a NULL type, which marks a free cell.
- The size comes from the type (`iron_gc_get_size`, out of line in `gc.c`): for an array, its elements' offset plus
  length times element size (section 3.4); for a string (a type whose element type is `IRON_TYPE_STRING`), the larger
  of 4 + 2 x length and the instance size; for anything else, the instance size. So an object is never allocated
  before its type's layout is final (`iron_type_layout_is_final`, `layout.c`): `gc_alloc_object` computes it, and
  refuses the allocation when it is still provisional, as a later layout could make the object larger than its cell.
  A layout computed again after the types it waited for have loaded is final; only a type in the middle of its own
  load stays provisional, and the loader allocates no objects and runs no managed code, so only an embedder can pass
  one. That refusal, and a layout that fails for a reason other than memory, do not set `allocation_failed`, which
  stays the out-of-memory report (section 7).
  A request above the instance size gets a cell that large (the old interpreter's `newobj` passes an instance size it
  read before the layout became final, which can be the provisional, larger one); the object's size is still the
  type's.
- Readers go through the accessors of `gc.h` (`iron_gc_get_type`, inline and a single load, `iron_gc_get_size`, and
  `iron_gc_get_sync_block`/`iron_gc_set_sync_block` for the monitor). Only `src/gc` reads the header itself.
- **`System.Type` objects** (finding H10) are the loader's `iron_runtime_type_t` descriptors, which have no header:
  what `IRON_GC_HEADER` reads in front of one is the previous descriptor's memory. The monitor of a descriptor
  (`lock (typeof(T))` is legal) is a field of `iron_runtime_type_t`, and readers that may meet a `System.Type` test
  `iron_domain_is_type_descriptor`, an inline pointer-set lookup, before they read a header; `iron_gc_get_size` reads
  the type through the header, so it is never given one. Until the managed `RuntimeType` of roadmap Stage 1 item 7
  gives every reference a heap header, that test stays. **Planned** (requested from the execution core and the corlib
  engineer): where a value is known to be a managed reference (`iron_managed_reference_get_type` for `callvirt` and
  casts, the monitor of `monitor.c`, `GC.SuppressFinalize` and `GC.ReRegisterForFinalize` in `src/corlib/gc.c`), the
  chunk-map test `iron_gc_is_heap_object` replaces it.
  Where a pointer comes from managed code as a handle (`Type.GetTypeFromHandle` in `corlib/type.c`, and the handle
  checks of `array.c`, `runtime_helpers.c` and `reflection.c`), "outside the heap" does not prove "a type descriptor",
  so the exact registry test stays.

### 3.2 The sync word

Implemented (step 5c).

- Bit 0 is the `NO_FINALIZE` flag (`IRON_GC_SYNC_NO_FINALIZE`, `GC.SuppressFinalize`, section 8); the other bits hold
  the object's monitor (`iron_object_monitor_t *`), or 0 before the object is first locked. `monitor.c` allocates a
  monitor with `iron_alloc_aligned` at the alignment of its type, which holds pointers and so is at least 2 on every
  target (m68k aligns 32-bit values to 2), and a `_Static_assert` checks that this alignment leaves the flag bits
  clear. An embedder's allocator may ignore the alignment it is asked for: `iron_gc_set_sync_block` then refuses the
  monitor (it returns `IRON_FALSE` and stores nothing), and `Monitor.Enter` fails as when a monitor cannot be
  allocated, instead of the monitor pointer overwriting `NO_FINALIZE`. Bits 1 and 2 are reserved for the states below;
  using them needs monitors allocated 8-aligned.
- `iron_gc_set_sync_block` keeps the flag bits and `iron_gc_get_sync_block` masks them. Updates happen under the
  execution lock (a monitor is attached under `thread_lock` as well); when that lock goes away (roadmap Stage 4) they
  become compare-and-swap loops on the pointer-sized word, which every target has (no 64-bit atomics are needed on
  32-bit targets, m68k included).
- The sweep calls `iron_monitor_destroy_object`, which takes `thread_lock`, only for a dead object that has a monitor.
- The thin lock and hash-code states of roadmap Stage 4 item 3 extend this word later; the collector reads only the
  flag and whether a monitor is present.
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
- A descriptor is freed with its type (`iron_gc_type_release`).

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
1,000,000 arrays). Every reference the marker follows is validated by the exact check of section 4.4.

## 4. The heap

### 4.1 Chunks and arenas

The heap is made of **chunks** of 1 MiB (`IRON_GC_CHUNK_SIZE`), each aligned to its size, on every target. Chunks are
carved from **arenas**: address ranges of several chunks (64 MiB on 64-bit targets, 16 MiB on 32-bit ones; a constant,
`HEAP_ARENA_SIZE` in `src/gc/heap.c`, until it becomes a configuration field) reserved from the platform backend at once
and committed chunk by chunk, so aligning a chunk costs nothing and a 32-bit address space is not fragmented by
per-chunk over-reservation:

```c
/* include/iron/platform.h, implemented in src/platform/posix and src/platform/windows (step 5a). */
IRON_API void *iron_platform_reserve(iron_size size, iron_size alignment);
IRON_API iron_bool iron_platform_commit(void *memory, iron_size size);
IRON_API iron_bool iron_platform_decommit(void *memory, iron_size size);
IRON_API void iron_platform_release(void *memory, iron_size size);
```

- POSIX reserves with an inaccessible anonymous `mmap` (`PROT_NONE`, `MAP_ANONYMOUS`) of `size` plus
  `alignment` minus a page and unmaps the head and the tail around the aligned range; commit is `mprotect` to read
  and write; decommit maps a new inaccessible anonymous range over the old one (`MAP_FIXED`), which drops its pages on
  every POSIX system; release is `munmap`. `cmake/IronPlatform.cmake` stops with an error when `sys/mman.h` has no
  `MAP_ANONYMOUS`.
- Windows cannot trim a reservation (`VirtualFree` releases only a whole reservation from its base), which is why
  arenas, not per-chunk over-reservations, give the alignment: a larger reservation shows where an aligned range is
  free, is released, and the aligned range is reserved in its place, retried a few times when another thread takes
  it in between. Commit is `VirtualAlloc(MEM_COMMIT)`, decommit `VirtualFree(MEM_DECOMMIT)`, release
  `VirtualFree(MEM_RELEASE)`.
- **Committed memory reads as zero** on both backends: anonymous mappings are all bits zero (POSIX `mmap`), and
  `MEM_COMMIT` guarantees zero on first access (`VirtualAlloc`); committing a range that is already committed is
  outside the contract. A failed decommit leaves the range in an unknown state (a failed `MAP_FIXED` mapping may have
  unmapped part of it); the heap then only releases it with its arena. Each block keeps a `zeroed` flag for the
  blocks reused without a decommit (section 4.5).
- A system without a virtual memory API (no target of section 11 today) would get a planned fallback over
  `aligned_alloc` that cannot decommit and clears what it hands out.
- Reservations whose end lies above the address width the build assumes (section 4.2) are refused and released.
- 1 MiB is a multiple of the page sizes of the targets (4 KiB to 64 KiB, depending on the CPU and the kernel
  configuration).
- Empty chunks are decommitted after a collection, keeping `iron_gc_config_t.retained_chunks` (default 4) committed to
  avoid churn; an arena whose chunks are all decommitted is released. Implemented (step 5b.2, `iron_gc_heap_sweep`): a
  chunk that holds no object leaves the chunk map; the first `retained_chunks` of them, in arena order, stay committed
  (`EMPTY`) and are the first a new chunk is taken from, the others are decommitted (`FREE`); a chunk whose decommit
  fails (`LOST`) is never used again and goes with its arena. A new chunk comes from a retained chunk, then a
  decommitted one (committed again, so it reads as zero), then the next chunk never used of an arena, then a new
  arena. `iron_gc_stats_t.committed_heap_size` counts the committed chunks and large objects; a `LOST` chunk is no
  longer counted.

### 4.2 The chunk map

A table maps a chunk number (`address >> 20`) to its descriptor. On 32-bit targets it is one flat array of 4096
entries. On 64-bit targets it has a fixed top level sized from the address width CMake chooses for the target (48 bits
on x86-64 and AArch64; 57 where five-level paging is configured) and second-level arrays of 4096 entries allocated when
a chunk in their range is first mapped; the top level is never reallocated. A target whose address width does not fit
a two-level table of reasonable size (AArch64 with 52-bit addresses, s390x) uses a three-level one (the fallback,
chosen at configure time). A lookup first compares the address with the configured width (one compare), so an
address above it is "not in the heap" without touching the table. Reading the map takes two loads and no lock:
entries are written under the heap lock before the chunk is used and cleared after its last object is dead.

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
`iron_exec_context_t` embeds `iron_gc_t` by value and `iron_gc_init` is public today; the heap's state is already
private (`iron_gc_t.heap` points to the `struct iron_gc_heap` of `src/gc/heap.c`); later the context holds a pointer
to a GC state private to `src/gc` and `iron_gc_init` leaves the embedding API (planned).

Implemented (steps 5b.1 and 5b.2, `src/gc/heap.c`): the top level has 65,536 entries on 64-bit targets and one on
32-bit ones, from the platform (`iron_platform_reserve` and `iron_platform_commit`), so entries never written cost no
memory; the second-level tables are allocated when a chunk in their 4 GiB is first mapped. The address width is a
constant (48 bits on 64-bit targets), not a configure-time choice yet, and the three-level fallback does not exist:
memory reserved with an end above the width is released, and the allocation fails as out of memory. The descriptors
of an arena's chunks are an array in the arena's own descriptor; the descriptor of a large object is allocated with
it, and every chunk of its reservation maps to it. A descriptor holds the base, the kind (`SMALL`, `PAGED`, `LARGE`;
also `FREE`, `EMPTY` and `LOST` for the chunks of an arena that are not in the map, section 4.1) and, by kind, the 16
block descriptors, the page table of section 4.6 (`span_start`, plus each span's length in pages at its first page,
the count of free pages and the first page never handed out since the chunk was last zero), or the reserved and
committed sizes of a large object.

### 4.3 Blocks, size classes and cells

A small chunk is cut into 16 **blocks** of 64 KiB; a block holds cells of one **size class**. A cell is the header plus
the payload, rounded up to the class size.

- Size classes, header included: 16 (32-bit only), 24, 32, 40, 48, 56, 64, then four classes per power of two (80, 96,
  112, 128, 160, 192, 224, 256, 320, ...) up to 8 KiB: 34 classes on 64-bit targets, 35 on 32-bit ones. A request just
  above a class boundary above 64 bytes wastes just under 20% of its cell (65 bytes in an 80-byte cell waste 18.75%),
  about 25% of the request; below 64 bytes a cell wastes at most 7 bytes; the average measured over the suite is part of
  step 5b's report. The class table and the size-to-class table (one byte per 8 bytes of size up to 8 KiB) are constant
  data in `src/gc/size_classes.c`.
- Block metadata, in the chunk descriptor: class, cell size, cell count, the free list head, the bump pointer and
  limit of a fresh block, the `zeroed` flag, a **mark bitmap** (one bit per cell, at most 64 KiB / 16 / 8 = 512 bytes)
  and the owning thread while a thread allocates from it.
- A **free cell** has `type == NULL`; its free-list link is stored in its `sync` word. A live cell has its type. So the
  marker, the sweep and the lookups tell live objects from free cells without an allocation bitmap.
- The bitmap is an array of `uintptr_t` addressed by cell index (`index / bits`, `index % bits`), so its meaning does
  not depend on the host's byte order.
- Implemented (steps 5b.1 and 5c): the build has the tables of its pointer width (`iron_gc_class_sizes` and
  `iron_gc_size_classes`); a block descriptor keeps the class, cell size, reciprocal, cell count, the count of cells
  handed out from its start (the bump position), the free list, and its mark bits. The bits of a chunk's 16 blocks
  are one allocation, sized for the cells of the first class (`IRON_GC_MIN_CELL_SIZE`, which the class table starts
  with): 5,504 bytes on 64-bit targets (2,730 cells of 24 bytes, 43 words per block), 8 KiB on 32-bit ones (4,096 of
  16 bytes). It is made when the chunk first holds cells and kept with its descriptor until its arena is released; a
  chunk that cannot get it is not used for cells. Spans and large objects have one mark bit each (section 4.6). Marks
  are clear between collections: the marker sets them (`iron_gc_heap_mark`, one chunk-map lookup that validates and
  marks) and the sweep clears them. There is no thread ownership yet (section 4.5).
- `iron_gc_heap_alloc` takes a cell from the class's current block (its free list, else its next cell never handed out);
  making another block current (`heap_next_block`) and allocating spans (`iron_gc_heap_alloc_span`) are kept out of
  line with `IRON_NOINLINE` (`iron/compiler.h`), so link-time inlining does not grow the allocation path with them.

### 4.4 Address to object in O(1)

Two lookups, both through the chunk map, replace `iron_gc_find_containing_object` (a walk of every object),
`gc_find_object_header` (a lookup in the `live_objects` pointer set) and `iron_gc_object_containing`:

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
     80-byte cell on 64-bit targets, a 6-character string a 32-byte one), and `address - 1` is looked up instead. The
     same retry happens before step 1 concludes "not in the heap", for an object ending at the end of a chunk whose
     successor is not mapped. A block whose size is not a whole number of cells has a tail: only the position equal to
     the block's cell count (the first byte after the last cell) maps back to the last cell; other tail addresses are
     not objects. An address in the padding after a payload belongs to that object.
  4. Paged chunk: the span that covers the page (`span_start[(address - base) >> 12]`); large chunk: the object of the
     span. The same end-pointer rule applies at span ends.

Implemented (steps 5b.1 and 5b.2) as `iron_gc_heap_object_start` and `iron_gc_heap_object_at` in `src/gc/heap.c`, behind
`gc_find_object_header`, `iron_gc_is_heap_object` and `iron_gc_find_containing_object`. The retry at `address - 1`
accepts the last byte of a header, so the end pointer of an object with an empty payload (which equals its start) finds
it. `iron_gc_heap_object_start` locates the block from the header's last byte, so the payload of an empty object in the
last cell of a block that its cells fill exactly is found in its own block. In a paged chunk the span's start is one
more load (`span_start`); a large object is at the base of its reservation, and every address of the reservation past
its header belongs to it, up to the end of the reservation (the object's end pointer when it fills the reservation). A
type descriptor fails the exact check, as it is not in the heap.

`TEST(gc_heap_lookups)` checks, for 6,000 objects of exact-fit, padded and empty cells, of spans just above 8 KiB, of
several pages, of exactly and just above 256 KiB, and of large objects of one and of more than three chunks, that every
address from the payload to the end of the cell or span finds the object and no header address does; after a
collection, that no address of a dead object finds anything, that an end pointer whose cell is free finds nothing, and
that the memory handed out again comes back cleared with the same lookups. `TEST(gc_heap_span_reuse)` checks the end
pointer of a span that fills its pages exactly and is followed by another span.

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

- **Per-type allocation class**: `iron_runtime_type_t.gc_allocation_class`, a byte set at the type's first allocation
  once its descriptor exists and its finalizer is known (`FINALIZER_KNOWN`), never by the `iron_gc_type_prepare`
  call of static layout: the size class of an instance, or 0 for types that must take the slow path (finalizable,
  large, provisional layout, no descriptor). The fast path then needs no size computation and no type test.
- **The fast path only bumps**: the slow path gives a cursor a run of zeroed cells only. A fresh block with its
  `zeroed` flag set is handed over as it is; an empty block that is not zero is cleared (or decommitted and committed
  again when that reports zero) before it is handed over; a swept block with live cells is not given to a cursor:
  the slow path allocates from its free list itself, one cell at a time with clearing, until the block is full. This
  keeps the fast path at the review's 11 instructions, and untouched tails of fresh blocks out of the resident set.
- **Arrays and strings** take the slow path, which computes their size from the length; a later measured step may
  give small vectors their own cursor.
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
- **Large objects** (above 256 KiB) get a reservation of whole chunks of their own, aligned to a chunk (on Windows by
  over-reserving and releasing, as VirtualAlloc cannot trim), registered in the chunk map for each chunk it covers;
  only the object rounded up to the system's pages is committed, the rest of the reservation never is. A `byte[]` of
  300 MB is one reservation; H9 is about the heap limit (section 7), not about the allocator.
- Both are charged to the budget at their page-rounded size (4 KiB pages for spans, the system's pages for large
  objects) and freed as soon as a collection finds them dead: a span's pages return to its chunk, a large object's
  reservation is released.
- Implemented (steps 5b.2 and 5c, `src/gc/heap.c`). Spans are placed first fit in the first paged chunk whose longest
  run of free pages is long enough, or at the start of a new one; the chunk keeps that length (`longest_free`, found
  again by stepping over its spans after each placement and each sweep), so a chunk too fragmented for a request is
  passed over with one comparison instead of a walk of its 256 pages. A paged chunk keeps one mark bit per page, set at
  a span's first page; a large object's descriptor keeps its mark bit. Committed memory reads as zero, so a paged
  chunk records the first page never handed out since it was last zero, and a span clears only the bytes of its
  object below that page; a large object is never cleared. When a chunk, span or reservation cannot be had, the
  allocation runs a full collection and tries once more (section 7).

### 4.7 Sweep

- **Eager** (decision of the review): after marking, each small block's free list is rebuilt from its mark bitmap:
  unmarked cells with a type are dead, their type is cleared and they are linked; a dead object with a monitor gets
  `iron_monitor_destroy_object`. The review measured about 17 instructions per dead cell. A block with no live cell
  returns to its chunk's free blocks; a chunk with no live block is decommitted (beyond the retained reserve).
- Lazy sweeping is adopted only if pause measurements on large heaps demand it.
- Mark bits are cleared per block when it is swept. Nothing allocates managed objects during a collection
  (finalizers run on their own thread afterwards, section 8), so no block is born with marks to fix.
- Implemented (steps 5b.1 and 5c, `iron_gc_heap_sweep`): each block in use rebuilds its free list in address order
  from its mark bits and clears them, dead cells get a NULL type and are linked through their sync word, a block with
  no live cell goes back to the empty blocks, and a block with free cells to its class's available list. A dead object
  whose sync word holds a monitor gets `iron_monitor_destroy_object`.
  Dead spans and large objects are freed as section 4.6 says. A small or paged chunk left without a live object leaves
  the chunk map, and is retained or decommitted as section 4.1 says (step 5b.2).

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
([ironir.md](ironir.md) section 4.4), the slots that hold references. The visitor (`include/iron/gc.h`) has three
callbacks; the embedder's root scanner (`iron_gc_set_root_scanner`) reports through the same visitor:

```c
typedef struct iron_gc_root_visitor {
    void (*reference)(void *context, void **slot);                          /* an object reference */
    void (*interior)(void *context, void *address);                         /* a managed pointer */
    void (*value)(void *context, void *storage, iron_runtime_type_t *type); /* value-type storage with references */
    void *context;
} iron_gc_root_visitor_t;
```

`reference` receives the slot's address, not its value, so a moving nursery can update it later. `interior` resolves the
address to the object containing it, or to the array it ends (a managed pointer may hold the address just past an
array's last element, ECMA-335 II.14.4.2 and III.1.1.5.2), and ignores addresses outside the heap (frame slots, statics,
native memory). It resolves with `iron_gc_find_containing_object`, in O(1) through the chunk map (section 4.4).
`value` receives value-type storage whose type holds references and marks through the type's descriptor, or its fields
when it has none; the enumerator prepares the descriptor (`iron_gc_type_prepare`) when it translates the method. The
callbacks run only during a collection and never allocate. `iron.unit` drives the three through the root scanner.

### 6.2 Frames of the old interpreter

The old interpreter's values are tagged (`iron_stack_value_t`), so its roots are already precise: evaluation stack,
arguments, locals, filter and catch exceptions, `finally` continuations, as `gc_mark_thread_roots` scans them today.
What changes is the cost of its pointer, byref and typed-reference roots: each resolves through section 4.4 in O(1)
instead of walking every object (C2). Nothing is scanned conservatively at any step; the old interpreter's loops are
deleted with it (IronIR migration plan, step 9).

### 6.3 Statics

Implemented (step 2).

- Each type's `static_data` and each thread's blocks of thread statics are scanned through a **statics descriptor**
  (`struct iron_gc_statics_descriptor`, private to `gc.c`, pointed to by `iron_runtime_type_t.gc_statics_descriptor`):
  the byte offsets of the reference slots of the static data, then those of a block of thread statics, value-type
  fields flattened in through their instance descriptors. Static layout (`compute_static_field_layout` in
  `statics.c`) builds it with `iron_gc_type_prepare_statics` once the offsets are known, outside any collection. When
  a value-type static's type has a provisional layout, and so no descriptor, the type gets no statics descriptor and
  the marker walks its static fields' metadata, as for instances (section 3.3).
- The types whose static data may hold references (`iron_gc_statics_have_references`: the descriptor lists a shared
  slot, or there is no descriptor) are appended to the domain's `static_root_types` when the storage is allocated. The
  list belongs to the domain, as the static storage does (a domain serves one execution context); the room for the
  entry is reserved before the storage is allocated, so the append cannot fail. A collection walks that list instead
  of every type of every assembly and every constructed type. Thread statics are marked per thread through
  `domain->thread_static_types` (`gc_mark_thread_statics`).

### 6.4 Handles

Implemented (step 2), except the dependent kind. A **handle table** per execution context (`src/gc/handles.c`, created
with the first handle) holds handles in chunks of 256 slots; each chunk holds one kind, so marking walks only the
strong and pinned chunks and weak clearing only the chunks of its kind. Each kind has a free list threaded through
its free slots, so allocation and release are O(1) and never allocate managed memory; a new chunk is allocated when
a kind's list is empty. Chunks never move: a handle pointer, and the address of its target slot
(`iron_gc_handle_target_slot`, which native code may use as rooted storage), stay valid until the handle is freed.
`iron_gc_handle_t` is opaque in the embedding API. Every operation runs under the execution lock.

- Handles that managed code holds (`GCHandle`, `WeakReference`) are allocated with `iron_gc_handle_alloc_managed`,
  which marks the slot; the runtime's own handles (interned strings, monitor roots, type initializer exceptions,
  temporary roots of internal calls) are not marked.
- A slot's index (chunk number times 256 plus slot number) never changes, and its generation counter increments each
  time it is freed. The value that stands for a handle in managed code (`iron_gc_handle_to_value`) is
  `(index + 1) << G | generation`, with G 8 bits on 32-bit targets (24 bits of index) and 32 bits on 64-bit ones, so
  it fits an `IntPtr` and is never 0. `iron_gc_handle_from_value` checks a value from managed code in O(1): the chunk
  exists, the slot is allocated and marked managed, and the generations match. 0, a runtime handle's value, a freed
  handle's value (also once the slot is reused, until its counter wraps after 256 reuses on 32-bit targets) and any
  other number give NULL, so a stale or forged `GCHandle` never reaches a slot it does not own. On such a value the
  corlib's `GCHandle` throws `InvalidOperationException` from `Target` and `Free`, a documented divergence: on .NET
  using a freed handle is undefined (it may return null or free another handle).
- A free slot has a NULL target, so marking and clearing need no state test; freeing a handle twice is reported and
  ignored.
- A weak handle is cleared only when its target is a heap object the collection did not mark; a target outside the
  heap (a `System.Type`, which is a type descriptor, section 3.1) is never cleared, as no collection frees it.

Kinds:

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

The managed `Thread` objects of threads that have not stopped, start delegates and parameters, pending exceptions,
the assemblies' managed objects, the finalizer ready queue (section 8) and the preallocated `OutOfMemoryException`
(section 7) are marked as roots. A stopped thread's context does not keep its `Thread` alive, and forgets it when it
dies (review/gc-memory.md H5).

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
  startup, so throwing it needs no allocation. Implemented: the collection and the one retry (`gc_alloc_object` for the
  limit, `src/gc/heap.c` for chunks, spans and reservations, `TEST(gc_heap_retries_after_collecting)`); the exception
  is still allocated when it is thrown (H9). `iron_gc_stats_t.committed_heap_size` holds the committed bytes (step
  5b.2).
- **Statistics**: `iron_gc_stats_t` gains the collection count, bytes allocated, bytes live after the last collection,
  committed bytes, and the total and longest pause (from `iron_platform_monotonic_milliseconds`). Byte counters are
  `iron_u64` on every target, updated under the execution lock today and under the heap lock (one named lock) once
  Stage 4 removes it, so 32-bit targets need no 64-bit atomics. The host option `--gc-stats` prints them on standard
  error at exit; `GC.CollectionCount`, `GC.GetTotalMemory` and `GC.GetTotalAllocatedBytes` read them (corlib);
  `GC.GetTotalAllocatedBytes(true)` subtracts the unused space of the threads' cursors.
- No setting is read from the environment.

## 8. Finalization

Finalization follows CoreCLR, whose behavior `examples/FinalizerRegistrationTest.cs` and
`examples/FinalizerThreadTest.cs` record from .NET. The state is in `src/gc/finalizer.c`, created by `iron_gc_init`
when `enable_finalization` is set.

- **Registration**: an object whose type has a finalizer (section 3.3) gets one entry in the finalizable list when it
  is allocated; `gc_alloc_object` reserves the entry before it allocates, so registering never fails afterwards.
  `GC.SuppressFinalize` sets the object's `NO_FINALIZE` flag. `GC.ReRegisterForFinalize` clears the flag when it is
  set and otherwise adds one more entry, so a live object re-registered twice is finalized three times, as on .NET.
  When an entry comes due (in the collection's scan or on the finalizer thread), a set flag is consumed: the entry is
  dropped and the flag cleared. Both calls throw `ArgumentNullException` for null.
- **Capacity first**: before marking (`iron_gc_finalization_prepare`), the ready queue reserves room for every entry
  of the finalizable list, so moving objects to it during the collection never allocates. When that reservation
  fails, the collection marks every registered object and queues none (a warning is logged); no finalizer is lost.
- **Collection order** (`iron_gc_collect`):
  1. mark from the roots, the ready queue and the object being finalized included: an object stays queued, strongly
     rooted, until its finalizer ran;
  2. clear the weak-short handles whose target is unmarked;
  3. walk the finalizable list (`iron_gc_finalization_scan`): an unmarked entry whose object has `NO_FINALIZE` is
     dropped (the object dies without finalization); every other unmarked entry moves to the ready queue. All of them
     are queued before any is marked from, so objects reachable only from other finalizable objects are queued in the
     same collection; then the queued objects are marked from (their fields stay alive for their finalizers);
  4. clear the weak-long handles whose target is still unmarked;
  5. sweep.
- **Finalizer thread**: started lazily, by the first collection that queues an object, after that collection has
  finished and outside the marker (`iron_gc_finalization_after_collection`), through
  `iron_exec_start_runtime_thread`. A runtime thread is a background context in `ctx->threads`, so the collector scans
  its frames, flagged `runtime_thread` before it becomes visible; `iron_exec_wait_foreground_threads` neither waits
  for it nor counts it as a background thread still running. When the thread cannot start, the objects stay queued
  and the next collection tries again. The thread runs each queued finalizer as managed code under the execution
  lock, skips an object suppressed after it was queued (as .NET does), and gives up the execution lock while the
  queue is empty. A finalizer that blocks delays only the finalizers after it: collections and other threads go on.
  An exception escaping a finalizer ends the process as an unhandled exception does on .NET.
- **Shutdown**: `iron_gc_finalizer_stop` sets the stop flag, wakes the thread and joins it. As on .NET when `Main`
  returns, the finalizer that is running completes and the queued ones do not run (`examples/FinalizerAtExitTest.cs`); a
  finalizer that never returns blocks the exit, as it blocks the exit of a .NET process (checked with a probe). An
  unhandled exception in `Main` ends the process at once in `iron_exec_fail_unhandled`, without waiting for the running
  finalizer, as on .NET (`examples/fatal/FinalizerAtFailedExitTest.cs`). The host calls it on every exit path of
  `iron_host_run` (also when execution fails with a runtime error rather than a managed exception), after
  `iron_exec_wait_foreground_threads` when `Main` returned, before it chooses between abandoning and destroying the
  context; `iron_exec_destroy` calls it again before it destroys the threads, a no-op once the thread has stopped.
  `iron.contexts` (`tests/test_contexts.c`) runs `examples/FinalizerTest.cs` in two contexts in turn in one process.
- **`GC.WaitForPendingFinalizers`** (`iron_gc_wait_for_pending_finalizers`): while objects are queued or a finalizer
  runs, starts the thread if needed, gives up the execution lock and waits until the finalizer thread goes idle again
  (an idle generation counter under the finalization mutex, so no wake-up is lost). Called on the finalizer thread,
  it returns at once, as on .NET. It returns when the thread cannot start or finalization stopped.
- **Locks**: the lists, the ready queue and the running object are read and written under the execution lock; the
  finalization mutex guards the wake-up flag, the stop flag and the idle generation. Lock order: the execution lock,
  then the finalization mutex.
- **Effects**: no managed code runs inside the collector (removes H2 and the translation re-entrancy of
  [ironir.md](ironir.md) section 3), and nothing is allocated during a collection, so no object is born during one
  (removes L3).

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
| no virtual memory API | embedded systems (none supported today) | the planned `aligned_alloc` fallback of section 4.1 |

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
  (`iron/compiler.h`, a feature macro chosen at configure time) and have a standard no-op fallback (planned).
- LeakSanitizer scans `malloc`ed blocks, globals and stacks, not mapped memory, so a monitor or native memory that
  only an object in a cell refers to looked leaked when a context is abandoned with background threads running.
  Implemented: the heap registers the chunk map's top level, every arena and the committed part of every large object
  as root regions (`iron_gc_leak_roots_add`), in `src/gc/leak_roots_lsan.c` when `__lsan_register_root_region` links
  with the build's C flags, and in the no-op `src/gc/leak_roots_none.c` otherwise (`iron_leak_roots_source` in
  `cmake/IronPlatform.cmake` chooses the file). Free cells keep their old payload, so a native block that only a dead
  object referred to is not reported as leaked.

## 13. Migration plan

Each step lands with its tests, keeps `default`, `asan`, `m32` and `tsan` green (normal and `--gc-stress` runs),
updates this document and gc-memory.md, and reports benchmark numbers before and after on a Release build.

1. **Descriptors, an explicit mark stack and finalizers from the method table** in today's collector (sections 3.3
   and 3.5). Done: `iron.unit` marks a chain of 1,000,000 arrays (H6), `examples/InheritedFinalizerTest.cs` (H3).
2. **Statics registry** (section 6.3) and the handle table (section 6.4) with weak-short and weak-long semantics.
   Done: `iron.unit` checks slot reuse, value validation, and the clearing of both weak kinds. The corlib's
   `WeakReference`, `WeakReference<T>` and `GCHandle` sit on top of it (`examples/WeakReferenceTest.cs`,
   `examples/GCHandleTest.cs`).
3. **Finalizer thread** (section 8) with its shutdown protocol and `GC.WaitForPendingFinalizers`. Done:
   `examples/FinalizerTest.cs` keeps passing; `examples/FinalizerRegistrationTest.cs` covers `ReRegisterForFinalize`
   and `SuppressFinalize` counts and a resurrecting finalizer that allocates, `examples/FinalizerThreadTest.cs` a
   finalizer that blocks, an object suppressed after it was queued and `GC.WaitForPendingFinalizers` inside a
   finalizer; `iron.contexts` creates and destroys a context twice.
4. **Header accessors**: every reader of `IRON_GC_HEADER` outside `src/gc` moves to `iron_gc_get_type` and
   `iron_gc_get_size` (requests to the execution core and the corlib engineer); no behavior change. Done, with the
   monitor of a type descriptor moved into the descriptor (H10, `examples/TypeLockTest.cs`).
5. **The new heap**, in three changes:
   a. the platform functions of section 4.1 in both backends, with native tests. Done
      (`TEST(platform_virtual_memory)`; the Windows backend run under Wine only);
   b. in two changes, keeping the header fields of the time and its generation mark:
      1. arenas, the chunk map, size classes, small chunks of blocks with free lists, the eager sweep, and both lookups
         of section 4.4 for objects up to 8 KiB (`TEST(gc_heap_lookups)`); larger objects stay allocated one by one.
         Done (`src/gc/heap.c`, `src/gc/size_classes.c`);
      2. paged and large chunks, decommitting empty chunks beyond the retained ones; `all_objects` and `live_objects`
         deleted. Done (`TEST(gc_heap_returns_memory)`, `TEST(gc_heap_span_reuse)`);
   c. the two-word header, with free cells told by a NULL type and marks in side bitmaps per block, the size taken
      from the type, and `iron_monitor_destroy_object` called only for objects with a monitor. Done
      (`TEST(gc_header_words)`, `TEST(gc_heap_span_first_fit)`, `TEST(gc_heap_retries_after_collecting)`); replacing
      `iron_domain_is_type_descriptor` by the chunk map where a value is known to be a managed reference (section
      3.1) is requested from the execution core and the corlib engineer.
6. **Thread-local allocation** (section 4.5) with `iron_gc_thread_t` on the thread context (execution core), the
   per-type allocation class, and the `_on(thread)` entry points used by the interpreters' allocation sites.
7. **Precise IR roots**: the three-callback visitor (section 6.1), as IronIR translates methods with reference
   slots (IronIR migration plan, step 3 onwards). The visitor is in place; the IR reports reference slots and managed
   pointers through it, and value types follow with the IR frames that hold them.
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
- **Corlib**: `GC.CollectionCount`, `GC.GetTotalAllocatedBytes` over the internal calls this design adds;
  `Object.GetHashCode` mixed from the address; a managed `RuntimeType` (H10). Done: `GC.WaitForPendingFinalizers`,
  `WeakReference`, `WeakReference<T>`, `GCHandle`, the header accessors in `src/corlib/object.c`.
- **Platform** (this area): the fallback of section 4.1, if a target without a virtual memory API is supported. Done:
  the functions of section 4.1 in the POSIX and Windows backends.

## 15. Decisions of the design reviews

- Chunks of 1 MiB and blocks of 64 KiB on every target; a flat 4096-entry chunk map on 32-bit targets, a fixed top
  level sized from the configured address width on 64-bit ones with a three-level fallback, and one compare against
  that width (section 4.2).
- Eager sweep; lazy only if pause measurements on large heaps demand it (section 4.7).
- Byte offsets in descriptors, plus an "all aligned" flag (section 3.3).
- Descriptors and finalizers are prepared outside collections; the marker never allocates for them and never skips an
  object (sections 3.3 and 3.5).
- An exact object-start check for every reference followed, separate from the interior lookup; end pointers of
  exact-fit cells, chunk ends and block tails (section 4.4); `live_objects` deleted in step 5b.2.
- H10: a managed `RuntimeType`, or accessors and a monitor that handle type descriptors, before the header shrink;
  the chunk map replaces `iron_domain_is_type_descriptor` only for values known to be managed references, untrusted
  handles keep the exact check (section 3.1).
- Explicit layouts that overlap or misalign references are rejected at load, after checking ECMA-335 II.10.7 and
  CoreCLR (section 12).
- Finalization lists without allocation during a collection, suppressed entries removed, the ready queue a root, a
  finalizer thread in `ctx->threads` flagged as a runtime thread, and a stop protocol that runs before the host's
  abandon-or-destroy choice and waits for the running finalizer, as .NET does (section 8).
  `GC.WaitForPendingFinalizers` suspends execution and returns at once on the finalizer thread, as the .NET probe
  showed. The finalizer thread starts lazily, after the first collection that
  queues an object and outside the marker, and a failed start keeps the objects queued for the next collection.
  Registration counts follow CoreCLR (one `NO_FINALIZE` flag, one entry per registration), as the .NET probes showed.
- Per-type allocation class set only when the finalizer is known, budget per block, a fast path that only bumps over
  zeroed cells, and the slow path for swept blocks, arrays and strings (section 4.5).
- Arenas instead of per-chunk over-reservation; committed memory reads as zero on both backends (decommit by a
  `MAP_FIXED` remapping on every POSIX system), `aligned_alloc` plus clearing for a fallback only if a target needs
  one; a `zeroed` flag per block (section 4.1). Page-rounded charging and decommitted tails for large objects;
  own reservations for objects larger than an arena (section 4.6).
- Heap internals in a private header and an opaque GC state behind a pointer in the context (section 4.2); 64-bit
  statistics counters under one lock (section 7); step 5 split in three (section 13).
- Low items: the pacing intent (section 7), size-class waste (section 4.3), page rounding of medium objects (section
  4.6), shadow-frame debug checks (section 6.5), the execution-lock assertion in the slow path (section 4.5), the card
  table's place decided with the generational step (section 9), one copy of the measurement table (gc-memory.md).
