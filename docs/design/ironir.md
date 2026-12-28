# IronIR: the prepared internal representation

Status: **migration steps 1 and 2, the object, managed-pointer and value-type parts of step 3 and step 4 are
implemented** (section 14): the front end (`src/runtime/ir/ir_check.c`), the translator (`ir_emit.c`), the loop with
its frame stack (`ir_run.c`), the exception dispatcher (`ir_eh.c`) and the root maps (`ir_gcmap.c`) run the static and
instance methods over numbers, object references, managed pointers and value types, with or without exception
clauses; every other method runs on the old interpreter,
which decodes raw IL on every instruction (`src/runtime/exec.c`, `iron_exec_instructions`, and
`src/runtime/exec_method.c`, `iron_exec_method`). The rest of the design is planned. The old interpreter's state and
defects are in [review/perf-interpreter.md](../review/perf-interpreter.md) and
[review/interpreter-semantics.md](../review/interpreter-semantics.md). This document is the design of Stage 2 of the
[roadmap](../roadmap.md): what replaces that loop, why each choice was made, and the order in which it lands. When a
part is implemented, the text describing it becomes the description of the code and loses the "planned" label.

Section references (I.12.4.2.5, III.1.8.1.3, ...) are to ECMA-335, 6th edition (June 2012). ".NET" means .NET 10.0.15
on x86-64 Linux, the version the expected outputs record; every statement about .NET behavior below was measured with
a probe program on that runtime unless it says otherwise.

## 1. Goals and constraints

- **Execution speed first.** Translation may make the first call of a method slower; the owner accepts a slower
  startup for faster steady-state execution. Memory per translated method may grow within reason.
- **Identical observable behavior** to .NET for every program the suite runs, and closer to .NET where IronNet differs
  today (section 2.4 lists the known differences this design removes, each with a regression test).
- **Every MSIL nuance**: all of Partition III, every prefix on every instruction it applies to, unverifiable but valid
  IL, invalid IL rejected with `InvalidProgramException` instead of a crash.
- **Portability**: pure C11 (AGENTS.md); an interpreter only, no JIT; Linux, Windows, macOS and other POSIX systems on
  x86, x86-64, AArch64 and ppc64le (little-endian), ppc64 and s390x (big-endian), and m68k (big-endian, 32-bit, `int32`
  aligned to 2 bytes by its C ABI, no native 64-bit compare-and-swap); strict-alignment CPUs; optional computed-goto
  dispatch behind a configure-time feature macro with a `switch` fallback that is built and tested. Section 4.5 lists
  what each target property changes.
- **Safe with hostile input**: the translator validates everything the loop relies on, so the loop itself has no
  bounds checks on operands, branch targets or stack depth.
- **One implementation per rule**: each IL rule (a conversion, a comparison, an overflow check) is written once and
  instantiated for each operand kind by macros over a data table, not copied per opcode.

## 2. Measurements this design rests on

### 2.1 Baseline benchmarks

`benchmarks/` holds the programs; `cmake -DIRON_BUILD_BENCHMARKS=ON`, then the `iron_run_benchmarks` target runs each
three times on `ironnet`, checks its output against `benchmarks/expected/` (written by .NET through
`iron_benchmark_reference_outputs`) and prints the best wall time. Release preset, GCC 16.2.1, i9-11900K, current
tree (old interpreter), best of 3:

| Benchmark | What it runs | Best (s) |
| --- | --- | --- |
| Empty | startup: load corlib and program, print one line | 0.007 |
| Arithmetic | int, long, double loops and a switch, 5 M iterations in all | 0.623 |
| Calls | `Fib(27)` and 1 M iterations of two static calls | 0.425 |
| Fields | 1 M iterations each of instance fields inline, through a method, and static fields | 1.291 |
| Arrays | 2,000 rounds over `int[1024]`, `Pair[256]` (struct) and `object[256]` | 0.740 |
| Dispatch | 500,000 iterations each of virtual, interface and delegate calls | 0.869 |
| Collections | 100,000 `List<int>.Add`, indexer, foreach; `Dictionary<int,int>` set and `TryGetValue` | 1.257 |
| Allocation | 300,000 small objects, a linked list, 300,000 box and unbox | 0.480 |
| Strings | 300,000 `StringBuilder.Append`, `Length` and indexer; 5,000 concatenations | 0.357 |
| Exceptions | 15,000 throws through 0 to 3 frames with finally and a filter; 600,000 try/finally | 0.327 |
| Structs | 300,000 struct calls with struct arguments and returns; struct local fields | 1.224 |

### 2.2 Prototype numbers (from perf-interpreter.md, section 2.3)

A standalone prototype with pre-decoded 16-bit IR, typed opcodes, untagged 8-byte slots and calls without C
recursion executed, per loop iteration (callgrind instructions, Ir): `intloop` 3,605 today, 107 as a stack IR with
computed goto, 145 as a stack IR with `switch`, 46 as a register IR with computed goto, 60 as a register IR with
`switch`. Time per iteration went from about 250 ns to 5-13 ns. Register IR was 2.3 times better than a 1:1 stack IR;
computed goto was worth 0 to 25 percent over `switch`.

### 2.3 Dynamic IL instruction mix

Counted with a throwaway instrumented copy of the current interpreter over the ten benchmarks above (corlib code
included; each benchmark weighted equally). Share of executed IL instructions:

- `ldloc.s` 11.7, `add` 9.9, `ldarg.0` 7.4, `ldloc.1` 5.9, `ldc.i4.1` 5.3, `ldfld` 4.7, `stloc.s` 4.1, `blt.s` 3.7,
  `ret` 3.3, `ldloc.0` 2.9, `ldloc.2` 2.5, `ldarg.1` 2.4, `stloc.0` 2.0, `conv.i8` 2.0, `ldloc.3` 1.9, `call` 1.8,
  `stfld` 1.6, `callvirt` 1.5, `xor` 1.3, `stloc.1` 1.3, `mul` 1.1, `nop` 1.1 percent.
- Pure moves of locals, arguments and constants (`ldloc*`, `ldarg*`, `stloc*`, `ldc*`) are about **47 percent** of
  all executed IL instructions. A register IR whose operands name frame slots directly removes nearly all of them.
- Most frequent adjacent pairs: `ldc.i4.1 + add` 4.5, `stloc.s + ldloc.s` 3.5, `add + stloc.s` 3.3,
  `ldarg.0 + ldfld` 2.9, `ldloc.s + ldc.i4.1` 2.9, `conv.i8 + add` 1.8, `call + ldarg.0` 1.4, `ldloc.1 + blt.s` 1.1,
  `add + ret` 0.8 percent. Every one of them becomes a single register-IR instruction (`add.i4.imm`, `add.i8` with a
  widened operand, `ldfld.i4 dst, A0, offset`, `blt.i4`), which is why the superinstruction list in section 12.4 is
  short.
- The corlib is compiled without `-optimize+`, so its IL keeps `nop` and redundant `stloc`/`ldloc` pairs
  (`callvirt + nop` is 2.3 percent of Collections). The translator drops `nop`; compiling the corlib optimized is a
  separate, measurable change for the corlib owner.

### 2.4 Behavior that differs from .NET today and that this design changes

Measured with probe programs on .NET and on `ironnet` before step 2; since then both engines follow .NET for `rem`,
the conversions and the type-initializer triggers (`ir_arith.h` holds the conversion and division rules both use):

| Case | .NET | IronNet today | IronIR |
| --- | --- | --- | --- |
| A call to a method that references a missing method or field | `MissingMethodException` / `MissingFieldException` at the call site, before the method starts | thrown inside the method, where a local `catch` catches it | at the call site (translation fails) |
| `int.MinValue % -1`, `long.MinValue % -1` | `OverflowException` | returns 0 | `OverflowException` |
| `(int)double.NaN`, `(int)1e20`, `(uint)-5.0`, `(ulong)-1e20` | 0, `Int32.MaxValue`, 0, 0 (saturating) | C conversions (undefined behavior in C; `Int32.MinValue` on x86) | saturating, section 6.5 |
| Filter of an outer frame and `finally` of an inner frame | filter runs first (two passes, I.12.4.2.5) | inner `finally` first | two passes within an activation (section 9.1) |
| Static method call or `newobj` of a type with a type initializer, no `beforefieldinit` | initializer runs first (I.8.9.5) | only static field accesses trigger it | precise triggers, section 10 |
| `object.ReferenceEquals` of two loads of the same literal | `True` | `True` (interned per method) | `True` (interned at the first execution of each `ldstr`) |

An unhandled exception on .NET (measured with a filter, an inner and an outer `finally`): pass 1 runs the filter, the
runtime prints `Unhandled exception.` and the stack trace on stderr, then pass 2 runs the inner and the outer
`finally`, then the process aborts (exit code 134 on Linux). IronIR runs the filter first, but until step 6 the
report comes after the `finally` blocks: pass 1 stops at the activation's entry, and the exception reaches the
thread's base, which reports it, only after pass 2 left the activation (section 9.1).

## 3. Pipeline

A method is translated on its first invocation, whatever invokes it (a call instruction, a delegate, reflection, a
thread start, a type initializer, the host's entry point); `ldftn` and `ldvirtftn` only resolve the method and never
translate it. Translation runs under the execution lock, at a safepoint of the calling thread, and publishes the
result in `method->ir`. A method that has no IL body (internal calls, runtime-implemented delegate
methods, abstract methods) has no IR: the call sites that reach it bind directly to the internal call or to the
delegate operation (section 7).

1. **Decode and validate** (`ir_decode.c`): one linear pass over the IL bytes. Every instruction is decoded with the
   opcode table of `opcode_table.c` (which stays the single description of IL encodings, also used by the disassembler
   and the trace); operand lengths are checked against the code size (III.1.7.1); prefixes are attached to the
   instruction they precede and their combinations checked against III.2 (only the listed successors; `unaligned.`
   and `volatile.` may combine in either order; a prefix is never the last instruction); every branch, `switch`,
   `leave` target and every exception clause boundary must be the first byte of an instruction (III.1.7.2, III.1.7.3,
   III.1.7.6) and not the byte after a prefix; local and argument indices are in range.
2. **Basic blocks**: leaders are offset 0, branch targets, the instruction after any branch, `ret`, `throw`, `rethrow`,
   `endfinally`, `endfilter`, `leave`, `jmp`, and every try start, handler start and filter start.
3. **Abstract interpretation** (`ir_types.c`). III.1.7.5 defines the stack state by one forward pass in IL order, so
   the pass runs in two phases. The first walks the blocks in IL order and fixes the depth at every block entry: from
   the fall-through or from a branch that appears earlier in the stream, and empty for a block that follows an
   unconditional transfer and is not the target of an earlier branch (a later branch to it with a non-empty stack is
   invalid). The second iterates a worklist over the same blocks, merging only kinds and classes (section 6.2) until
   nothing changes; it can no longer change a depth. A catch, filter or filtered-handler entry starts with the
   exception object; a finally or fault entry starts empty. The pass resolves every token (types, fields, methods,
   signatures, user strings) and records the type of every stack entry, so the emitter knows each operand kind. It
   reuses the pop, push and flow columns of `opcode_table.c`, the signature decoder of `signature.c` and the
   assignability rules of `type_relations.c`; it does not repeat them.
4. **Slot assignment** (section 4): arguments, locals, hidden locals and evaluation-stack temporaries get frame slot
   indices.
5. **Emission** (`ir_emit.c`): typed IR instructions in IL order with resolved operands; local, argument and constant
   loads stay virtual on the abstract stack and become direct operands (section 6.6); `leave` is expanded into explicit
   finally calls (section 9.3).
6. **Side tables**: IR-offset-to-IL-offset map, exception clauses in IR offsets with resolved catch types, GC stack
   shapes per safepoint (section 4.4), the per-method object constant table.
7. **Publish**: the `iron_ir_method_t` is complete before `method->ir` is set (section 11.6).

Translation never allocates on the managed heap: the native caller that asks for a method (the host's entry point
with its `string[]` argument, an internal call) may hold references the GC cannot see, so a literal is interned at the
first execution of its `ldstr` (`LDSTR_INIT`, which then rewrites itself to `LDSTR`), not at translation. Each method
has a translation state (untranslated, being translated, translated or unsupported, the markers of `method->ir`); a
request for a method that is being translated runs it on the old interpreter. In Stage 4 a second thread waits for the
first translation instead.

A translation failure (invalid IL, an unresolvable token, a frame that exceeds the limits of section 5.1) throws at
the call site that asked for the method, as .NET does: `InvalidProgramException` ("Common Language Runtime detected an
invalid program.") for invalid IL, `MissingMethodException`, `MissingFieldException` or `TypeLoadException` with the
messages `throw_unresolved_token` already produces for unresolved tokens (I.12.4.2.3 allows detection at translation,
and .NET does it there). The failure is not latched: a later call translates again and throws again, as .NET does
for a method its JIT rejects.

Eager resolution can reject a method of the corlib that references an API the corlib does not define yet, which the
old interpreter tolerates until the instruction executes. Step 1 of the migration therefore first only logs every
corlib and example method whose translation would fail, and enforces translation failures at call sites only once
that list is clear, or once the translator emits a `throw.resolution` instruction at the failing IL offset instead
(I.12.4.2.3 allows the exception as late as the first execution of the instruction), decided from that data.

Translation resolves and loads types but never runs a type initializer: initialization stays at execution time
(section 10).

The code is split by contract, each module with one responsibility. Implemented: `ir_check.c` (decoding, structural
validation and abstract interpretation; its state, shared with the emitter, is in `ir_front.h`), `ir_emit.c` (slot
assignment, emission), `ir_run.c` (the loop, the frame stack, the entries from the old interpreter and the calls out
of IronIR), `ir_arith.h` (the arithmetic, comparison and conversion rules as `static inline` functions, used by the
handlers and by the emitter's constant folding), `ir_opcodes.def` (the instruction set) and `ir_internal.h` (slots,
units, frame records, `iron_ir_method_t`), `ir_gcmap.c` (the root enumeration over frame descriptors and stack
shapes), `ir_eh.c` (the two-pass exception dispatcher). Planned as they are needed: `ir_calls.c` (inline caches,
delegate stubs), and
`ir_intrinsics.c`; the frame stack and the internal-call marshaling move out of `ir_run.c` when they grow.
`iron_ir_method_t` is opaque outside them: `runtime.h` only declares the pointer field of `iron_runtime_method_t`.

## 4. Frames and values

### 4.1 Slots

A frame is an array of 8-byte **slots**. C11 allows `_Alignas` only on an object or a member, not on a typedef or a
union type, and without it the union of `int32`, `int64`, `float`, `double` and a pointer is 2-aligned on m68k and
4-aligned on i386; the slot is therefore a struct whose single member carries the alignment:

```c
typedef struct iron_ir_slot { _Alignas(8) union { int32_t i4; int64_t i8; float r4; double r8; void *p; } v; }
    iron_ir_slot_t;
_Static_assert(sizeof(iron_ir_slot_t) == 8 && _Alignof(iron_ir_slot_t) == 8, "slots are 8 bytes, 8-aligned");
```

Slots are 8 bytes on 32-bit targets too, so `int64` and `double` fit one slot and the IR is the same on every target.
Slots carry no tag.

- A value is stored at **offset 0 of its slot with its real width**: an `int32` occupies the first 4 bytes, a `bool`
  local the first byte, a pointer the first 4 or 8 bytes. Every instruction reads and writes a slot with the width of
  the value it handles, through the C type of that width, so the bytes a value occupies are the same on little- and
  big-endian hosts and a byref to a local (`ldloca`) points at the value itself. This removes the big-endian byref
  defect of the tagged representation and the `byref.stack_slot` side channel.
- Evaluation-stack values use their stack type (III.1.8.1.2.1, column "in stack state"): `int32` for every integer of
  4 bytes or less, `int64`, native int (`int64` or `int32` by target), `float` and `double` (section 6.1), object
  reference, managed pointer, unmanaged pointer (native int), value type.
- A **value type** occupies `ceil(size / 8)` consecutive slots and keeps its field layout from the type loader; a copy
  is a `memcpy` of its size. Value types are never boxed on the evaluation stack or in locals, so `v = Add(v, d)` on a
  two-int struct allocates nothing. Slots give 8-byte alignment, which covers every primitive of the CLI and every
  layout the type loader computes from them; a type whose computed alignment exceeds 8 is rejected at translation.

### 4.2 Frame layout

```
fp -> [ arguments ][ locals ][ hidden locals ][ filter region ][ temporaries (evaluation stack) ]
```

- **Arguments** in signature order, `this` first; a value-type argument takes its slot count; a value-type `this` is a
  managed pointer (one slot); a `TypedReference` takes two slots (the managed pointer, then the type descriptor), a
  layout the VM defines.
- **Locals** in signature order. All locals are zeroed at entry, with or without `localsinit` (III.1.8.1.1 requires
  zeroing for verifiable code; zeroing always keeps the GC scan of locals precise and costs one `memset` of a size known
  at translation).
- **Hidden locals**: the object of a `newobj` while its constructor runs (one slot, when the method has a `newobj`),
  then one slot per exception clause, in the clause table's order: the exception of a catch or filter clause (for
  `rethrow`; a root of the frame descriptor), the return address of a finally or fault clause (section 9.3); the
  saved state of synchronized methods is planned (section 7.11). The `newobj` object is cleared when the constructor
  returns and a caught exception when `leave` exits its handler, so they do not keep an object alive after their use;
  a handler left by an exception keeps its exception until the frame returns or the slot is reused.
- **Filter region**: in methods with filters, the temporaries of filter code (section 9.2), as many slots as the
  deepest stack of the method's filters plus the widest entry and two (`measure_filters` in `ir_emit.c`); filter code
  that would need more is not translated.
- **Temporaries**: the evaluation stack. Stack depth `d` maps to a fixed slot offset, the sum of the slot counts of the
  entries below it; the abstract interpretation guarantees that the entries below depth `d` have the same types on
  every path (section 6.2), so the offset of each depth is the same at every instruction of a block, and the emitter
  makes it the same at every block boundary.

Small integer locals and arguments (`bool`, `byte`, `sbyte`, `short`, `ushort`, `char`) are stored at their width.
`stloc` truncates (`st.u1 L, t`), `ldloc` extends (`ld.u1 t, L`), as III.1.6 (Table III.9) describes for implicit
coercion. A caller passes a small integer argument as its `int32` stack value; the callee prologue narrows it in place
(one store per small parameter, emitted only when the signature has one), so a byref to the parameter reads the right
bytes on big-endian hosts. The narrowing is emitted on little-endian hosts too, where it is the same store, so the
tests of every target exercise it. Every entry into a method passes small-integer arguments in this `int32` form:
call instructions, internal-call marshaling of results into arguments, reflection invoke, delegates and nested
activations; only `jmp` enters after the narrowing step, because its arguments are the current method's homes,
already narrowed. Return values follow the same rule in the other direction (`ret.u1` truncates and re-extends).

#### 4.2.1 Implicit coercion

III.1.6 (Table III.9) and the stores of Partition III convert a stack value to the type of the location it goes to.
One coercion table, indexed by (stack kind, location type), gives the conversion and is applied at every store and
pass site: call arguments (the overlapping and the copying call forms, internal-call marshaling, `newobj`, delegate
invocation, reflection invoke), `ret`, `stloc`, `starg`, `stfld`, `stsfld`, `stind`, `stelem`, `stobj`, and the
destinations the emitter forwards (section 6.6, which forwards only when the table says "no conversion"):

- `int32` into native int: sign extension (zero extension into native unsigned int and pointer types); `int32` into
  `int64` has no implicit conversion in Table III.9 (invalid IL; compilers emit `conv.i8`);
- native int into `int32` and smaller: truncation (Table III.9), which on big-endian hosts means the low-order bytes
  of the 8-byte value, read as the value and narrowed, never the first 4 bytes of the slot; `int64` into `int32` has
  no implicit conversion in Table III.9 and is invalid IL, rejected at translation;
- `F` into `float32`: rounding to single precision; into `float64`: widening of an `R4`;
- native int into a byref parameter: allowed by III.1.6, the value is then tracked by the GC (the slot's class in the
  callee is a managed pointer).

Arguments in the overlapping form are converted in place before the call (a sign extension of an `I4` temporary into
the full slot, a rounding of an `R8` into an `R4` view); the copying form converts while it copies.

### 4.3 The frame stack

- Each thread owns a **segmented frame stack**: a list of chunks (256 KB each, from the thread's allocator), never
  moved once allocated, so a pointer into a frame (`ldloca`, `ldarga`, a value-type `this`) stays valid. A frame never
  spans two chunks. The platform layer has no virtual-memory reservation API, and chunks avoid committing a large
  region on Windows.
- A frame larger than a chunk gets its own chunk of the size it needs. A call whose callee frame does not fit in the
  rest of the current chunk uses the copying call form: the arguments are copied into the next chunk, the callee runs
  there, and its return value goes to the caller's temporary (the record's return address). Chunks are kept until the
  thread ends, and the next chunk is reused when it is large enough, so a loop calling across a chunk boundary
  allocates nothing (implemented: `place_frame` and `next_chunk` in `ir_run.c`; records come in chunks of 4,096).
- **Frame records** live in a separate per-thread stack of fixed-size record chunks, linked and never reallocated
  (`iron_ir_frame_t`: the method's IR, the frame pointer, the current IR offset of that frame, the caller record, the
  return address, the chunk limits, the old-interpreter frame of an entry, flags), so a pointer to a record stays
  valid. Keeping
  records outside the slot array is what allows a callee's arguments to overlap the caller's temporaries (section
  7.1): the callee's locals and temporaries follow its arguments, over the caller's dead temporaries above the
  arguments and past the caller's frame end, where no live caller data lies.
- The **managed stack limit** is a field of `iron_exec_config_t` (default 64 MB of slots and records per thread on
  64-bit targets, 16 MB on 32-bit), checked at every call: one pointer comparison of the callee's frame end against the
  chunk end, and a slow path that opens the next chunk or ends the process with "Stack overflow." as today and as .NET
  does (`examples/fatal/StackOverflowTest.cs`). With a 1-argument method a frame is about 4 slots plus a 48-byte record,
  so the default allows more than 500,000 frames (.NET reaches more than 200,000, interpreter-semantics.md). A thread
  given a maximum stack size (`iron_thread_set_max_stack_size`, raised to `IRON_EXEC_MIN_THREAD_STACK`, 256 KiB) has its
  frame stack bounded by that size too when it is below the context's limit (`stack_limit` in `ir_run.c`), in chunks of
  at most an eighth of it, and its native thread is started with that size (`iron_thread_start`), rounded up by the
  platform backend to its page size and minimum.
- Native C stack: managed-to-managed calls do not recurse in C. Only **nested activations** (section 7.10) recurse,
  and they keep the native stack check of `ensure_call_stack_space`: a call fails fast below the thread's
  `native_stack_limit`, its stack's low bound plus a reserve (`IRON_NATIVE_STACK_RESERVE`, 256 KiB, or a quarter of
  the stack left at the thread's first managed call when that is less). The old interpreter recurses in C on every
  call, so the same check bounds its depth.
- **Sufficient execution stack** (`iron_exec_sufficient_execution_stack`, the rule of
  `RuntimeHelpers.TryEnsureSufficientExecutionStack`, whose internal call is in `src/corlib/runtime_helpers.c`): true
  when `IRON_EXEC_SUFFICIENT_STACK` (CoreCLR's `MinExecutionStackSize`, 128 KiB on 64-bit hosts and 64 KiB on 32-bit
  ones, from `Thread::SetStackLimits` in `src/coreclr/vm/threads.cpp`) is left both above `native_stack_limit` and in
  the frame stack. CoreCLR asks the margin of the native stack above its lower bound, and its interpreter of the
  interpreter's own stack; IronNet measures from the points where it fails fast, so the margin is what a caller can
  still use. On the native side the margin also scales with `native_call_bytes`, the running average (weight 1/8, so
  one unusually deep call such as a reflection invoke or a type initializer fades) of the native stack a call made by
  an old-interpreter frame takes, measured by `ensure_call_stack_space` from the caller frame's `native_stack` and not
  counting calls from IronIR code, whose activation's frames lie in between. Those frames differ by build (about 4 KiB
  on a 64-bit Release build, about 26 KiB under AddressSanitizer), so the native margin is the largest of
  `IRON_EXEC_SUFFICIENT_STACK`, `IRON_EXEC_GUARD_CALLS` (8) average calls, the nested calls that creating and throwing
  `InsufficientExecutionStackException` take with room left, and `IRON_EXEC_SUFFICIENT_CALLS` (32) average calls
  capped at half of `native_stack_span`, the native stack above `native_stack_limit` at the thread's first managed
  call; the cap keeps a small thread (`maxStackSize`) usable. The frame-stack side (`iron_ir_stack_sufficient`) looks
  above the thread's innermost record (`top`): every frame takes room in both chunk lists, so each list must be able
  to take half of `IRON_EXEC_SUFFICIENT_STACK` more, in the room left in its current chunk and the chunks after it
  (their frames are dead and `next_chunk` reuses them) and in whole new chunks of the size `next_chunk` opens, and
  the new chunks of both lists must fit together in the part of `stack_limit` no chunk reserves yet. The native side
  is a few compares; the frame-stack side walks the chunks above `top`. The old interpreter's evaluation stack, which
  also ends the process when a call needs more than is left, is not part of the rule.
- Measured depths of a recursion that stops at the first false result, on 64-bit Linux, Release (.NET 10 in
  parentheses): on the main thread about 597,000 translated frames and about 2,700 old-interpreter frames (171,651);
  on a 256 KiB thread 1,112 translated and 19 old-interpreter frames (2,618); on a 512 KiB thread 2,972 and 86
  (8,080); on a 1 MiB thread 8,183 and 219 (19,002). The old interpreter's depth is bounded by its native frames,
  which move to the frame stack with the methods in step 4 (section 14). A debug build without optimization is
  deeper in native frames: compiled by clang at `-O0` with AddressSanitizer, one activation of `run` takes about 80
  KiB, so a chain of calls that alternates between the engines reaches the native margin after about 20 levels of a
  synchronous `await` resume, and an `async` recursion 100 calls deep overflows the 8 MiB main thread, where the
  optimized builds and .NET complete it.

### 4.4 GC roots without tags

The roadmap requires precise roots from Stage 2 (Stage 3, item 3). Each method's IR carries:

- a **frame descriptor** for arguments, locals and hidden locals, fixed for the method: lists of slot ranges that hold
  object references, managed pointers, and value types with references (with their type, scanned by the GC's existing
  value-type field walk);
- a **stack shape** per safepoint instruction: the classes of the temporaries live at that instruction (object,
  managed pointer, value type of type T with references), derived from the abstract stack state the translator already
  computed. Shapes are deduplicated; the safepoint table maps IR offsets to shape indices and is searched by binary
  search, only while the GC enumerates roots. A shape lists a temporary only when it holds a value at that
  instruction: entries the lazy stack still keeps virtual (section 6.6) are not in their temporaries yet and are not
  listed (the local they name is scanned through the frame descriptor), and a temporary is listed only if it was
  written earlier in the same block or is part of the block's entry state, which the emitter materializes at every
  block boundary. A shape therefore never covers a stale slot.

A **safepoint** is every instruction that can allocate, call, throw, block or poll: calls of every kind, `newobj`,
`newarr`, `box`, casts that throw, every instruction that can raise a runtime exception (the exception object is
allocated), back-edge polls, class-init guards, and the first execution of an `ldstr` (`LDSTR_INIT` interns). The
handler of a safepoint instruction stores the current IR offset into the frame record before it reaches the runtime
(`IR_SAVE_PC()`, which also records the thread's top record); the GC walks the frame records, looks up each frame's
shape and marks precisely. Between
safepoints the GC cannot run: the execution lock (and later the safepoint protocol of Stage 4) guarantees it.

Invariants the emitter keeps so shapes stay true:

- an instruction reads its operands before it writes its destination, and writes the destination last; an allocating
  instruction keeps its operands in their slots until the allocation is done;
- no safepoint lies between a callee's `ret` storing the return value into the caller's temporaries and the caller
  resuming at the next instruction (method-exit hooks and the monitor exit of a synchronized method run before the
  store);
- temporaries above the current depth are not scanned, so stale values there do not keep objects alive.

Debug builds check the maps: under `--gc-stress` (a collection before every allocation), every reference slot a shape
or a frame descriptor lists must hold null or a live object, and a failure reports the method, IR offset and slot. A
filter's record (section 9.2) is enumerated with the shapes of the filter's code only: it shares the frame of its
method, whose own record, further down, reports the frame descriptor. The record the filter interrupted is enumerated
with its own shape at its saved offset, and the exceptions of the thread's dispatches in progress (section 9.1) are
roots too.

Managed pointers in roots are first tested against the thread's frame-stack chunks (a pointer into a frame needs no
object, a range test per chunk), then resolved to their containing object by the GC's address-to-object lookup (today
`iron_gc_find_containing_object`, a walk of the object list; Stage 3 makes it O(1)). The type slot of a
`TypedReference` holds a type descriptor, not an object, and is not a root. Unmanaged pointers and native ints
are not roots: III.1.5, Table III.8, says the value stops being tracked after `conv.i`/`conv.u` from `&`, and pinned
locals keep their object alive because a pinned local is a managed-pointer slot in the frame descriptor.

The interface to the GC is one function the GC calls per thread beside its loops over the old interpreter's
`eval_stack`, frame arguments and frame locals (`gc.c`, `gc_mark_thread_roots`): `iron_ir_enumerate_roots(thread,
visitor)` in `ir_gcmap.c`, with the visitor of gc.md section 6.1 (`reference`, `interior` and `value` callbacks).
**Implemented** for object references and managed pointers: it walks the frame records from the thread's top record
through their callers and passes the address of every slot that the frame descriptor (`ref_homes`: arguments, locals
and the hidden `newobj` slot of reference type) or the stack shape at the record's saved IR offset lists to
`reference`, and the value of every managed-pointer slot (`byref_homes` and the shape's byref section) to `interior`,
except null and addresses inside the thread's frame-stack chunks, which need no object. A call saves the offset of the
call instruction itself (the callee returns to `pc + IR_CALL_UNITS`); while
the callee is a translated frame of the same activation, the caller's temporaries from the call's first argument slot
up overlap the callee's arguments and are skipped there, so each slot is visited once and a temporary the callee has
since overwritten is never read as the caller's. Shapes are recorded at every block start, before every safepoint
and before every arithmetic instruction that can throw, sorted by IR offset (equal offsets merged), and looked up by
binary search (`iron_ir_find_shape`). A value type whose type holds references (`iron_gc_type_contains_references`) is
passed to `value` with its first slot and its type: from the frame descriptor (`value_homes`) and from the shape's
value section (`shape_values`); the translator builds the GC descriptor of each such type
(`iron_gc_type_prepare`).

Every store of a reference into managed memory goes through one macro, `IR_STORE_REF(owner, address, value)`: `stfld`,
`stsfld`, `stelem.ref` and `stind.ref` of a reference, and (planned) the interlocked intrinsics and the internal-call
marshaling of results into managed memory. Every copy of a value type goes through `IR_STORE_VALUE(address, source,
size)` (`iron_ir_copy_value` in `ir_internal.h`): the value-type `stobj`, `stfld`, `stsfld` and `stelem`, `box` and
the return copy. It moves pointer-aligned values in pointer-sized words, one access each, so an aligned reference
field is never torn (I.12.6.6), and the other copies with `memmove`. Today both are plain stores; the card-marking
write barrier of Stage 3 goes into these two macros (planned: the value copy marks the cards of a heap destination
when its type holds references).

### 4.5 Byte order, word size and alignment on every target

- **Big-endian** (ppc64, s390x, m68k): every value narrower than its 8-byte slot or unit sits at offset 0 with its own
  width (section 4.1), and every handler reads and writes it with the C type of that width, never through a wider type
  or a union member of another width. That covers locals, arguments, temporaries, return values, value types inline
  in frames, and byrefs to any of them (a `ref short` to a local reads the local's two bytes). Fields, array elements
  and statics already live at their real width in managed memory. Small-integer parameters are narrowed in the callee
  prologue (section 4.2), so a value an `int32` stack slot carried is stored as its low-order bytes in the
  parameter's home. Internal-call marshaling writes the tagged ABI's members by width (`value.i32` for small
  integers), as today. Everything read from the assembly (IL operands, tokens, switch tables, `ldc.r8` bits,
  FieldRVA data) is read only by the decoder at translation, through the little-endian helpers of `platform.h`; the IR
  is native-order data and never decoded from bytes. `RuntimeHelpers.InitializeArray` converts element by element on
  big-endian hosts.
- **32-bit targets** (x86, m68k, 32-bit ARM): slots and units stay 8 bytes, so the IR and the frame layout are the
  same as on 64-bit hosts. A pointer or native int uses the first 4 bytes of its slot or unit. A 64-bit value occupies
  one whole slot or unit, which is 8-byte aligned (`_Alignas(8)`), so it is never split; its arithmetic is C
  `int64_t` arithmetic, which the compiler lowers to register pairs. Native int maps to the `i4` opcodes (section 5.2).
- **Alignment of IR memory** is never left to the C ABI or to `malloc`: m68k aligns `int32`, `int64` and `double` to 2
  bytes. The IR code, its data area and the frame-stack chunks are allocated with `iron_alloc_aligned(..., 8)`; the
  core allocator ignores the alignment today (portability.md), so honoring it is a dependency (section 13), and until
  then the IR over-allocates and rounds up itself. The `_Alignas(8)` member of the unit and slot structs makes their
  size and array stride 8 on every ABI. Operands are therefore read as typed C objects without unaligned accesses,
  which strict-alignment CPUs require.
- **Alignment of managed memory** comes from the type loader's target rules (AGENTS.md), not from the C compiler's
  layout of any struct, and may be smaller than the C type's `_Alignof` on a target (m68k packs an `int32` field at 2,
  `Pack = 1` layouts place fields anywhere). The alignment of a field's address is the smaller of the alignment the GC
  guarantees for object payloads (8 on every target, asserted in `gc.c`: the native header is six 4-byte fields on
  32-bit targets, 24 bytes, m68k included) and the alignment of the field's offset. The policy: a typed C access only
  where that alignment is proven to be at least `_Alignof` of the C type the handler uses, at translation; a
  `memcpy` of a constant size otherwise, and for every access through a pointer whose alignment is unknown (`ldind`,
  `stind`, `ldobj`, `stobj` on a `&` or a native int, `unaligned.`). Compilers turn the `memcpy` into the widest access
  the target allows, so misaligned packed fields work on CPUs that trap on unaligned loads. Both forms come from one
  handler family, parameterized by the opcode table.
- **Strict aliasing**: managed memory is accessed either through `memcpy` or through a typed access of the field's own
  type, never through a pointer to an unrelated C type, so explicit-layout overlays (`FieldOffset` unions) and
  `Unsafe.As` reinterpretations are copies of bytes, defined in C. The slots of a frame are accessed through the union
  member of the value's kind; a slot written as one kind and read as another (an `Unsafe.As` of a local, a
  reinterpreting `ldind` through `ldloca`) goes through `memcpy` too, which the translator selects whenever the
  access kind differs from the slot's declared kind.
- **64-bit atomics**: m68k has a native 32-bit compare-and-swap (`cas.l`) but no 64-bit one, so its 64-bit
  compare-and-swap and even its atomic 64-bit load are libatomic calls, which take a lock; some 32-bit ARM and x86
  configurations are similar. IronIR's own synchronization uses only pointer-size atomics (publication of
  `method->ir`, inline-cache cells), which are lock-free everywhere; the poll budget is a local of each activation of
  the loop and not atomic.
  64-bit atomics appear only where the program asks for them: `Interlocked` on `long` and `Volatile.Read`/`Write` of
  `long` use a configure-checked capability macro of `iron/atomic.h` and, where 64-bit compare-and-swap is absent, a
  fallback with a striped lock table (one lock per address hash), section 10.3.
- **Floating point evaluation**: `FLT_EVAL_METHOD` is 2 on m68k (68881 extended precision) and on x87 without SSE2,
  so C evaluates `float` and `double` expressions in extended precision. C11 removes the excess precision on
  assignment and cast, which the handlers do for every result (each result is stored into its slot as `float` or
  `double`), but the double rounding (extended, then the target precision) can differ from .NET's single rounding in
  the last bit for rare inputs. A configure check records `FLT_EVAL_METHOD`; where it is not 0, the platform backend
  sets the FPU's rounding precision to double at thread start where the hardware allows it (x87 precision control,
  the 68881 FPCR), and the remaining differences (single-precision operations, exponent range) are documented as a
  known gap of those targets. The `m32` preset builds with `-msse2 -mfpmath=sse`, which has no gap.
- These targets are built and run under QEMU user emulation once the cross toolchains are installed (testing.md);
  until then they are stated as not verified. A big-endian run (ppc64 or s390x under qemu-user) of the suite is a gate
  before migration step 2, the first step that executes IR.
- Native mirrors of managed layouts (`System.Delegate` fields, `System.String` length and characters, `TypedReference`,
  the runtime handle structs) take their offsets from the type loader, and a startup check compares each mirror with
  the loader's layout, so a corlib change or a target's layout rules cannot silently break them.

## 5. Instruction format

### 5.1 Units

The IR of a method is an array of 8-byte **units** (`iron_ir_unit_t`). As for slots, the alignment sits on the single
member, a union of views:

```c
typedef struct iron_ir_unit {
    _Alignas(8) union {
        struct { uint16_t op; uint16_t a; uint16_t b; uint16_t c; } r;   /* opcode and three 16-bit operands */
        struct { uint16_t op; uint16_t a; int32_t i; } ri;              /* opcode, one operand, a 32-bit immediate */
        int64_t i8;
        double r8;
        int32_t i4;
        float r4;
        void *p;
    } u;
} iron_ir_unit_t;
_Static_assert(sizeof(iron_ir_unit_t) == 8 && _Alignof(iron_ir_unit_t) == 8, "units are 8 bytes, 8-aligned");
```

On m68k the `ri` view has its `int32_t` at offset 4 because the two `uint16_t` fields fill 4 bytes, so no view
depends on padding the C ABI might insert.

- The first unit of an instruction holds the **16-bit opcode** and up to three 16-bit operands: destination and source
  **slot indices** (the handler addresses `fp + index`, a free scaled-index addressing mode on x86-64 and AArch64), a
  small immediate, or a 16-bit relative branch target in units.
- Pointers (methods, types, fields, call-site caches, constant objects) and 64-bit immediates occupy whole following
  units. Units are 8-byte aligned in an 8-byte-aligned array, so every pointer and 64-bit immediate is naturally
  aligned on every target, strict-alignment CPUs included, and is read as a plain C object of its type. A pointer on a
  32-bit target uses half a unit.
- The IR is produced in memory by the same process that executes it, in native byte order, and never stored in a
  file, so it has no byte-order concern.
- Each opcode has a fixed length in units, listed in the opcode table; handlers advance `pc` by that constant.
- Operands that do not fit their field have a long form (a 32-bit branch displacement, a 32-bit field offset, a
  32-bit immediate) in an extra unit. Step 2 has no long branch form yet: a method with a displacement beyond 16 bits
  (more than 32,767 units) is left to the old interpreter, and an immediate that does not fit 16 bits is loaded into a
  temporary instead. Slot indices are limited to 65,535 per frame (512 KB of slots); a larger frame
  is rejected at translation with `InvalidProgramException`, as .NET's JIT rejects frames past its own limits.

Rejected alternatives, and why:

- A `uint16_t` stream with pointers in a separate table (Mono's layout) costs a second base register and an indirect
  load for every pointer operand, and needs care for 64-bit immediates on strict-alignment CPUs.
- Direct threading (the handler address in each instruction) needs a full unit for the address alone on 64-bit hosts,
  doubling the size of the common three-operand instruction, for a gain the prototype bounds below 25 percent over a
  `switch`; token threading through a 16-bit opcode keeps the dense layout.
- Fixed 16-byte instructions waste a cache line per four instructions; most instructions need one unit.

### 5.2 Opcode table

`src/runtime/ir/ir_opcodes.def` is an X-macro table, one row per IR opcode: name, length in units, operand format,
safepoint flag, the handler family and its type parameters. The loop, the disassembler of the IR (`--dump-ir`, a host
option for tests and debugging), the emitter's length computation and the profile counters (section 12.4) are all
generated from it. Opcode families and their typed variants:

- moves: `mov` (by width: 4, 8, VT of n slots), `ld.<small>`/`st.<small>` for real-width homes, `ldc.i4`, `ldc.i8`,
  `ldc.r4`, `ldc.r8`, `ldnull`, `lea` (address of a slot: `ldloca`, `ldarga`);
- arithmetic: `add sub mul div div.un rem rem.un and or xor shl shr shr.un neg not` for `i4` and `i8`, the float
  operations for `r4` and `r8`, each in register-register form and, where the right operand is a constant, an
  immediate form (`add.i4.imm`, `shl.i4.imm`, ...);
- overflow arithmetic: `add.ovf`, `add.ovf.un`, `sub.ovf`, `sub.ovf.un`, `mul.ovf`, `mul.ovf.un` for `i4` and `i8`;
- comparisons `ceq cgt cgt.un clt clt.un` and branches `beq bne.un bge bgt ble blt bge.un bgt.un ble.un blt.un brtrue
  brfalse` for `i4`, `i8`, `r4`, `r8` and references (`beq`, `bne.un`, `ceq`, `cgt.un` only, per Table III.4), each
  with an immediate form for `i4`; the backward-branch variants poll (section 11.1);
- conversions: one opcode per (source kind, target) of Table III.8 plus the overflow-checked ones;
- memory: `ldind`/`stind`, `ldfld`/`stfld`, `ldsfld`/`stsfld`, `ldelem`/`stelem` by element kind (`i1 u1 i2 u2 i4 i8
  r4 r8 ref`, VT of size n, VT with references), each with volatile variants where III.2.6 allows the prefix;
- object model, calls, exceptions: sections 7 to 10.

Native int has no opcodes of its own: the translator maps it to the `i8` or `i4` opcode of the target's pointer width,
and the stack-shape class of a native int differs from that of a managed pointer only in the GC tables.

## 6. Typing

### 6.1 Stack kinds

The abstract stack holds verification types in stack state (III.1.8.1.2.1) refined where IronIR needs more:

- `I4`, `I8`, `I` (native int; also unmanaged pointers and function pointers, which are native ints on the stack);
- `R4` and `R8`: III.1.8.1.2.1 lets verification treat float numbers as one 64-bit kind, and I.12.1.3 lets the
  internal representation be wider, but .NET and IronNet today compute `float32` arithmetic in `float32`; keeping the
  two kinds apart reproduces those results bit for bit (`float + float` stays `float`, `float + double` is `double`);
- `O` with its static class when known (for devirtualization and for `castclass` elision), and the null type of
  `ldnull`;
- `&` with its element type, plus the controlled-mutability flag of III.1.8.1.2.2 (`readonly.`, `unbox`);
- `VT(T)` for a value type T, including `TypedReference` and the runtime handle structs;
- a function pointer from `ldftn`/`ldvirtftn` is an `I` whose value is the `iron_runtime_method_t *`; it survives a
  round trip through fields, arrays and `conv.i` because nothing distinguishes it from a native int, which fixes the
  "function pointers lose their identity" defect.

### 6.2 Merging at joins

III.1.8.1.3: stack depths must be equal; slot by slot, `U = S` if `S := T`, else `T` if `T := S`, else the closest
common supertype of two object types, else the merge fails (`InvalidProgramException`). IronIR applies the rule for
**kinds** and keeps the class information only as far as it is exact:

- `O` merged with `O` gives `O` with the closest common supertype (or no static class); `null` merges into any `O`;
- `&` merged with `&` of another element type keeps `&` without an element type (unverifiable but valid); a
  controlled-mutability pointer merged with an ordinary one is controlled-mutability;
- `I4` with `I`: the merge succeeds, because I.8.7.3 rule 4 makes `int32` and native int assignable-to each other.
  Which kind results is IronIR's choice: `I`, with a sign-extending move on the `I4` edge (in an edge block when the
  predecessor has several successors), which is what the .NET JIT is expected to do; like every .NET behavior IronIR
  copies for IL C# does not emit, it is confirmed by an IL test against .NET (section 15) before it is relied on;
- (the same applies to the zero extension of an `int32` stored into a native unsigned int or a pointer, section 4.2.1:
  until the IL test exists, step 2 leaves such a store, argument or return to the old interpreter on 64-bit targets);
- `R4` with `R8`: the `R4` edge is widened, the merged kind is `R8`;
- (step 2: the front end computes these merges, but the emitter has no edge blocks yet and leaves a method where a
  join changes a kind to the old interpreter);
- `VT(T)` merges only with `VT(T)`;
- anything else fails.

A merge that changes a block's entry state re-queues the block; the lattice is finite (kinds and the class
hierarchy), so the worklist terminates. A block whose state changed after it was emitted is not possible because
emission starts after the fixed point.

### 6.3 Specialization

Each IL instruction's IR opcode is selected from the operand kinds by the tables of III.1.5:

- binary numeric (Table III.2): `I4 op I4 -> I4`, `I8 op I8 -> I8`, `I op I -> I`, `I4 op I` and `I op I4 -> I` (the
  `I4` operand is sign-extended by the instruction's widening form, `add.i8.sx4`, on 64-bit targets), `R op R -> R`
  (R4 if both are R4), `& + I4`, `& + I`, `I + &` -> `&` (`add` only), `& - I4`, `& - I` -> `&`, `& - & -> I`
  (`sub` only); every other combination is invalid;
- unary (Table III.3), comparison and branch (Table III.4, where `O` compares only with `beq`, `bne.un`, `ceq` and
  `cgt.un`), integer operations (Table III.5: no floats for `and`, `or`, `xor`, `not`, `div.un`, `rem.un`), shifts
  (Table III.6: the shift count is `I4` or `I`, the result has the kind of the shifted value), overflow arithmetic
  (Table III.7, with `& add.ovf.un` and `& sub.ovf.un`), conversions (Table III.8);
- `ldind.*`, `stind.*`, `ldelem.*`, `stelem.*`, `ldfld`, `stfld` by the element kind of the instruction or the field's
  type; `ldelem`/`stelem`/`ldobj`/`stobj` with a type token become the primitive form when the token names a primitive
  or an enum, the VT form otherwise.

The cross product is limited to what the tables allow, so the opcode count stays in the hundreds, well within 16 bits.

### 6.4 Validation and the safety policy

The policy is .NET's (AGENTS.md, owner decision): invalid IL is rejected before it runs; verifiable IL is memory-safe
by construction; an object-type assumption the IL does not prove gets a checked form, emitted at translation only
where the proof is missing, so the common case pays nothing; valid but unverifiable pointer IL runs with .NET's
semantics and can corrupt memory or crash, as it can on .NET.

- **Invalid** (rejected at translation with `InvalidProgramException`): truncated instructions, branch targets inside
  instructions or after a prefix, stack underflow, a depth above `max_stack` (III.1.7.4), inconsistent depths at a
  join or kinds that do not merge (section 6.2), operand kinds outside the III.1.5 tables, a prefix on an instruction
  it does not apply to, an `unaligned.` operand other than 1, 2 or 4 (III.2.5), a non-empty stack at a block reached
  only after an unconditional transfer (III.1.7.5), fall-through into or out of a handler or filter,
  `endfinally` outside a finally or fault handler, `endfilter` that is not the last instruction of its filter,
  `rethrow` outside a catch handler, `leave` out of a filter, a finally or a fault handler, `ret` or `leave` inside a
  filter (III.3.34), a `br`, conditional branch or `switch` out of a protected block, handler or filter, a branch into
  a handler or filter, a branch into a protected block other than to its first instruction (I.12.4.2.8.2.7),
  fall-through out of a protected block, handler or filter (I.12.4.2.8.1), `ret` or `jmp` inside a protected block,
  filter or handler, a non-empty stack when falling into a protected block (all in I.12.4.2.8), `jmp` in a
  synchronized method (III.3.37),
  `localloc` inside a filter, catch, finally or fault block or with anything but its size on the stack (III.3.47),
  `tail.` not followed by `ret`, with more than the call's arguments on the stack, or with a callee whose return type
  is not assignable-to the current method's (III.2.4), `ret` with a non-empty stack beyond the return value.
- **`constrained. call`** (static virtual members of interfaces, which C# 11 emits for static abstract members) is
  translated once the type system resolves static virtual slots; until then it is rejected with
  `InvalidProgramException`, a documented limitation, because the corlib cannot use static abstract members yet
  (AGENTS.md: language features need VM support first).
- **Object-type assumptions**: the abstract stack tracks the static class of every `O`. Two kinds of site rely on it.
  The consumers: the receiver of `ldfld`, `ldflda`, `stfld`, `callvirt` and `call` of an instance method, a
  `castclass` the translator would elide, a call it would devirtualize. And every assignment of an object reference
  to a typed location, because the location's declared type becomes the static class of the next load from it: each
  pass and store site of section 4.2.1 (call arguments, `ret`, `stloc`, `starg`, `stfld`, `stsfld`, `stind.ref`,
  `stobj`, `stelem` into a reference array whose element type the IL names). A site uses its unchecked form when the
  stack entry's static class is verifier-assignable-to the type the site needs (III.1.8.1.2.3), which is the case for
  all verifiable IL, and a checked form otherwise (a type test before the access or the store), so an unproven object
  can never come back from a location as a proven one. The checked form throws `InvalidProgramException` when the
  test fails, since the IL was not correct for that object. .NET performs no such test (it runs such IL unchecked), so
  these checks are covered by native tests, not by examples with a .NET expectation (section 15).
- **Unverifiable but valid** pointer IL runs unchecked, as on .NET: pointer arithmetic on `&` and native ints,
  `ldind`/`stind` through arbitrary native ints and with widths that do not match the pointed-to type, `localloc`,
  `cpblk`/`initblk`, byrefs passed as native ints and the reverse (III.1.6), `calli` with any function pointer of a
  compatible signature, unaligned access, `no.` prefixes. Field access through a managed pointer costs no bound
  check: today's interpreter bounds every `ldfld`/`stfld` through a pointer by the owning object
  (`instance_field_fits_object`), while in IronIR a `&` to `T` is produced by `ldloca`, `ldarga`, `ldflda`, `ldelema`
  or `unbox` of that type, so the access is an ordinary load at a constant offset, and a `&` of unknown origin is
  unverifiable code that runs unchecked like the rest.
- Accesses through objects keep their null checks and array accesses their bounds checks: those are part of the
  instructions' semantics (`NullReferenceException`, `IndexOutOfRangeException`), not of verification.

### 6.5 Conversions

Integer conversions follow Table III.8 (truncate, sign extend, zero extend). Float to integer conversions saturate,
as .NET does (measured): NaN gives 0; a value above the target range gives its maximum, below gives its minimum;
`conv.i1`, `conv.u1`, `conv.i2`, `conv.u2` first saturate to `int32` and then truncate (`(sbyte)1000.0` is -24,
`(byte)1e10` is 255, `(ushort)3e9` is 65535); `conv.u4`, `conv.u8` saturate to the unsigned range (`(uint)-5.0` is 0);
`conv.i`, `conv.u` saturate to the pointer width. The checks are explicit comparisons in C, so no C undefined behavior
remains on any target. `conv.ovf.*` keep today's checks (they passed the differential test of interpreter-semantics.md)
and throw `OverflowException`. `conv.r.un` converts the unsigned integer value; `conv.r4` from `I8` rounds once.

### 6.6 From stack to registers

The emitter keeps the abstract stack **lazy**: an entry produced by `ldloc`, `ldarg`, `ldc.*`, `ldnull` or `dup` of
such an entry is a reference to the local, argument or constant, not a copy. A local or argument whose address is
taken anywhere in the method (`ldloca`, `ldarga`, also through `ldloca` + `initobj` or a value-type `this`) is never
kept virtual: its `ldloc`/`ldarg` copies the value at once. Through a stored byref, any store, call or block operation
(`stind`, `stobj`, `cpblk`, `initblk`, a callee writing through a `ref` argument) can change it, and a deferred read
would see the new value (`ref int r = ref x; int a = x + Bump(ref r);` must add the old `x`). When an instruction
consumes a virtual entry, the local's slot (or an immediate) becomes the instruction's operand directly. A virtual
entry is materialized into its temporary slot with a `mov` only when:

- the local it names is about to be written (`stloc`, `starg`, a store through `ldloca` of that local, or any
  instruction that takes the local's address) while the entry is still on the stack;
- the block ends (the stack must sit in its canonical temporaries at every block boundary);
- the entry is a call argument or another operand that must sit at its stack depth (calls, `newobj`, `ret` of a value
  type), or a small-integer local, which needs its widening load;
- the consumer has no form that takes that kind of operand (a constant where no immediate form exists).

The destination of an instruction followed by `stloc` or `starg` is forwarded to that local when nothing on the stack
refers to it, the local's address is never taken, and the coercion table of section 4.2.1 needs no conversion for
that store, so `ldloc.0; ldloc.1; add; stloc.0` emits `add.i4 L0, L0, L1` and `i++` emits `add.i4.imm L1, L1, 1`.
On the dynamic mix of section 2.3 these rules should give about one IR instruction for every two IL instructions
(an estimate from the 47 percent of pure moves, to be measured in step 2 of the migration).

## 7. Calls

### 7.1 Managed calls without C recursion

`call M` with arguments at stack depth `d`:

1. load the callee's IR from the call site's data unit; the site starts with NULL and its slow path translates `M`
   (which may throw at this call site) and patches the unit with the IR pointer. The fast path is a plain load from the
   caller's own IR, with no atomic access: MSVC's backend implements acquire loads out of line, which would put a
   function call on every managed call. Patching happens under the execution lock today; in Stage 4 the unit is
   published with a release store at a stop-the-world point or read with an inline acquire load where the backend
   has one (section 11.6);
2. convert the arguments in place where the coercion table of section 4.2.1 requires it (most call sites need
   nothing); the callee frame pointer is the address of the caller's temporary at depth `d`: the arguments are already
   in place (no copy); check the callee's frame end against the chunk end (stack overflow, or the copying form across
   chunks, section 4.3);
3. push a frame record (method, `fp`, caller record), zero the callee's locals, run the callee's prologue (small
   parameter narrowing, class-init guard, synchronized enter, when present);
4. decrement the poll budget (section 11.1); continue the loop at the callee's first instruction.

`ret` writes the return value (of the callee's return type, `ceil(size / 8)` slots) at the callee's `fp`, which is the
caller's temporary at depth `d`, the place the IL stack puts the result; it pops the record and resumes the caller
after its call instruction. The source of a value-type return may overlap the destination, so it is copied with
`memmove`.

`newobj` moves the constructor arguments up one slot to make room for `this` (they are few; the alternative,
allocating constructor arguments one slot higher, would break the fixed depth-to-slot mapping when arguments are pushed
in different blocks). For a reference type it allocates the object, stores it at depth `d` and in a hidden local (the
constructor may overwrite its argument 0 with `starg 0`), calls the constructor with `fp` at depth `d`, and leaves the
object at depth `d` as the result. For a value type, `this` is the address of a hidden local of the value's type, and
the value is copied to depth `d` after the constructor returns.
`System.String` constructors return the new string (today's `IRON_CALL_FLAG_STRING_CTOR`), array constructors of
multi-dimensional arrays allocate from their arguments (today's `allocate_array_for_constructor`).

Calls from **filter code** (section 9.2) cannot use the overlap, because the throwing frames above the filter's frame
are still on the stack. A filter's record has a record limit of itself plus one, so every call of filter code leaves
the inlined fast path for `place_frame`, which places the callee's frame past the interrupted frames and copies the
arguments there; calls of other code pay nothing for it.

### 7.2 Virtual calls

`callvirt` on a non-virtual method is a null check plus a direct call (the null check is the part of `callvirt` that
`call` lacks, III.4.2). On a virtual method:

- a class virtual has a slot in the loader's method table (`method->has_slot`, `method->slot`; `type->vtable[slot]`
  holds the declaration and the implementation, built by `iron_type_load_method_table`), so the translator embeds the
  slot number and the call is `type(obj)->vtable[slot].implementation`, one load more than a direct call;
- an interface method has no slot in the receiver's table, so each such call site has a **monomorphic inline
  cache**: a pointer to an immutable cell `{receiver type, target method}` in the method's data area. A hit is one
  type compare and a direct call; a miss resolves through `iron_type_find_implementation` (the interface map: exact,
  variant-compatible, default interface method; today's interpreter calls it through `find_virtual_implementation`,
  cached per type in `dispatch_cache`) and installs a new cell with one pointer store. After four misses the site
  switches to a four-entry polymorphic cell, then to the per-type cache without further cell updates.

A sealed class, a sealed method, or a receiver whose static class from the abstract stack is exact (just allocated
with `newobj`) makes the call direct at translation.

Implemented so far (step 3): a `callvirt` of a virtual method whose class or method is not sealed or final is
`CALLVIRT` with a monomorphic cache for class and interface methods alike: the call site holds the last receiver type
and its implementation, a hit is one type compare, and a miss rebinds the site through `iron_exec_resolve_virtual` (the
old interpreter's resolution, with its per-type `dispatch_cache`). The vtable-slot form, the polymorphic cell and the
exact-receiver rule are planned. A sealed or final target, and a `callvirt` of a non-virtual method, are a direct
`CALL` with a null check (`IR_CALL_NULL_CHECK`). A receiver whose static type can be `System.Type` may be a runtime
type descriptor rather than a heap object (section 13); the site then carries `IR_MAYBE_DESCRIPTOR` and reads the
receiver's type through `iron_managed_reference_get_type` instead of the object header.

### 7.3 Interface calls

The inline cache of section 7.2, keyed by the receiver's type; the miss path asks the interface map
(`iron_type_find_implementation`), except for the generic interfaces of vectors, which `iron_type_find_implementation`
leaves to the VM: the array bridges map them to `Array`'s generic helper methods, instantiated over the element type.

### 7.4 `constrained.`

Folded into the `callvirt` it prefixes (III.2.1), resolved at translation where the type is known (implemented:
`constrained_receiver` in `ir_emit.c`, the box made from the address by `BOX_PTR`):

- `thisType` is a reference type: the pointer is dereferenced and the call is an ordinary `callvirt`;
- `thisType` is a value type that implements the method (its own override, or a method it declares): direct call with
  the pointer as `this`, no boxing;
- `thisType` is a value type that does not implement it (an `Object` or `ValueType` method it does not override, or
  an interface method implemented only by a default interface method): box the value, then `callvirt`. This applies
  to non-virtual methods too (`GetType()` on a value type), which fixes the `constrained. callvirt GetType` defect.

In shared generic code (section 7.8, a later phase) the decision depends on the instantiation and moves to a
per-instantiation dictionary entry.

### 7.5 `tail.` and `jmp`

- `tail. call` (III.2.4): the callee replaces the current frame. The translator checks that the stack holds only the
  call's arguments (otherwise the IL is invalid). The arguments are moved down to the current `fp`, the record is
  reused, the callee's locals are zeroed, and the stack check uses the callee's frame size. The prefix is honored for
  `call`, `callvirt` and `calli` when the callee is a managed method with IR; it is executed as a normal call
  followed by `ret`, as III.2.4 allows ("implementation-specific restrictions ... clearly documented"), when the callee
  is an internal call, when the current method is synchronized, when it uses `localloc` (the memory must outlive the
  call; `localloc` is never verifiable, so III.2.4's requirement does not cover it), when it converts the address of a
  local or argument to a native int (`ldloca` or `ldarga` followed by `conv.u` or `conv.i`, the only way an address of
  the frame escapes other than through an argument), or when a managed pointer argument points into the frame being
  removed (an address range check at the call). Taking a local's address alone does not prevent the tail call: in
  verifiable code that address can leave the frame only as a managed-pointer argument, which the range check
  catches, so struct methods that use `ldloca` keep the tail calls III.2.4 requires. This list is the documentation
  the standard asks for.
- `jmp` (III.3.37): the evaluation stack is empty and the current arguments become the target's arguments; the frame
  is reused exactly like a tail call. The target's signature must match the current method's, otherwise
  `InvalidProgramException` at translation.

### 7.6 `calli`

The function pointer is an `I` holding an `iron_runtime_method_t *` (from `ldftn`, `ldvirtftn`, or a pointer that
round-tripped through memory). The call validates at run time that the pointer is a method of this domain (a
membership test requested from the type system, section 13) and that its signature matches the call site's
StandAloneSig (parameter count and kinds); both checks run once per (site, method) in the slow path of a per-site
cache keyed by the pointer. An unmanaged calling convention, or a pointer that is not a managed method, throws
`PlatformNotSupportedException` until P/Invoke exists (roadmap Stage 6); this is documented as a limitation, not
emulated.

### 7.7 Delegates

- `ldftn M` + `newobj D::.ctor(object, native int)` is recognized as one pattern at translation (III.4.21 describes it
  as the delegate construction sequence) and becomes `newdelegate D, M`: allocate, store target and method into the
  delegate's fields at offsets resolved once, no function-pointer value at run time. `ldvirtftn` + `newobj` resolves the
  virtual target at run time from the receiver.
- `D::Invoke` is an IR operation: read `_target`, `_methodPtr` and `_invocationList` at offsets resolved once (a native
  mirror of `System.Delegate` in one header, as AGENTS.md requires, replacing today's per-call field search by name).
  A single-cast delegate is one of four shapes, classified once when the delegate is created and stored in the
  delegate's invocation kind: closed over an instance (`_target` becomes argument 0 and the Invoke arguments follow,
  so the target frame starts one slot below the Invoke arguments, the slot that held the delegate itself), closed over
  the first argument of a static method (the same shift), open static (the Invoke arguments are the target's, no
  shift), and open instance (the first Invoke argument is `this`, no shift). A delegate closed over `null` keeps the
  closed shape with a null argument 0, as .NET allows for static methods, and an instance target called that way
  throws `NullReferenceException` only when it dereferences `this`, as on .NET.
- A multicast delegate is invoked by a small IR stub, generated once per delegate type: a loop over the invocation
  list that calls each element through the single-cast operation, so every target runs on the frame stack, exceptions
  and filters see the whole chain (section 9), and no C loop or nested activation is involved.
- `BeginInvoke` and `EndInvoke` throw `PlatformNotSupportedException` with .NET's message (recorded by a test from
  .NET's output), as .NET Core does.

### 7.8 Generic code

Every instantiation is translated separately (today's model: each instantiated `iron_runtime_method_t` has its own
resolved types). The IR then embeds exact types, field offsets and targets, and no instruction needs a generic
dictionary lookup at run time, which is the fastest form. Memory grows with the number of instantiations, and shared
code for reference-type instantiations (one IR per canonical form plus a per-instantiation dictionary for `newobj T`,
`castclass T`, `ldtoken T`, static access and `constrained.`) stays a later, measured option: it saves memory and
translation time and costs a dictionary load in each type-dependent instruction. `ldtoken` produces the
`RuntimeTypeHandle`, `RuntimeFieldHandle` or `RuntimeMethodHandle` value type (one slot holding the descriptor
pointer); a method MemberRef is told apart from a field MemberRef by its signature's first byte (II.23.2.4: 0x06 is a
field), which fixes the `ldtoken` MemberRef defect.

### 7.9 Varargs

A vararg call site (a MemberRef with a SENTINEL in its signature, II.23.2.2) uses a copying call form: the fixed
arguments are copied into the callee's frame at the top of the stack, and the callee receives a hidden argument, a
`RuntimeArgumentHandle` pointing at the caller's extra arguments plus the call site's signature (the "cookie"). The
extra arguments cannot overlap the callee frame because their size varies per call site. `arglist` (III.3.4) loads
that handle; `ArgIterator` in the corlib walks it through internal calls that read the cookie's types (a corlib and
VM task, listed in section 13).

### 7.10 Nested activations and internal calls

Native code that calls managed code starts a **nested activation**: an internal call invoking a delegate or a virtual
method, a type initializer, a finalizer at the base of the finalizer thread (gc.md section 8), an exception
constructor run on a throw path,
`ToString` for an unhandled-exception report, reflection invoke, a thread start, the host's entry point,
`iron_exec_method` of the embedding API. It pushes a boundary record on the thread's frame stack and runs the loop
until the boundary's callee returns. Nested activations are the only C recursion, and they keep the native stack
check.

Most of them start in the middle of an instruction of the topmost managed frame (an allocation that collects, a guard
that runs a type initializer, an internal call), when that frame's temporaries above the current depth may hold the
instruction's operands. The boundary record therefore always starts at `fp + frame_size` of the topmost frame, never
at the current stack depth, and the interrupted frame's IR offset is saved in its record first (`SAVE_PC()`), so
both the GC and the exception dispatcher see that frame at its safepoint. `frame_size` counts one slot more than the
deepest stack when the method contains a `newobj`, the slot its argument shift uses (section 7.1), so a nested
activation started during the allocation (a type initializer, say) cannot overwrite the last argument. Finalizers never
run inside a collection: the collector only queues them for the finalizer thread.

The stack shape of a call instruction (section 4.4) covers the caller's temporaries below the arguments and the
arguments themselves until the callee's frame record exists; from then on the arguments belong to the callee's frame
descriptor, and the caller's shape at that call lists only the depth below them. Both lists are taken from the same
abstract state, so the two views agree.

Boundaries are of two kinds for exception dispatch (section 9.1):

- **Catching** boundaries end a dispatch the way .NET's corresponding native frame does: a type initializer turns an
  escaping exception into `TypeInitializationException` (as today), reflection invoke into
  `TargetInvocationException`, a thread's base into the unhandled-exception report, a finalizer into the same report,
  the embedding API into an error result. The runtime's own activations are catching too: an exception constructor run
  on a throw path (an exception it raises replaces the one being created, as when .NET fails to construct an
  exception), and the `ToString` call of an unhandled-exception report (an exception it raises makes the report fall
  back to the type name, as `iron_exec_fail_unhandled` does today). Pass 1 stops at a catching boundary and treats it
  as the handler.
- **Transparent** boundaries are internal calls that call back into managed code on the caller's behalf (a comparison
  delegate called by a native sort, a virtual `Equals` called by a native hash table): pass 1 continues through them to
  the managed frames below, because on .NET those frames are managed code too. All records, of every activation, are on
  the one explicit frame stack, so the walk needs nothing from the C stack. When pass 2 reaches a transparent boundary
  it unwinds the native activation by returning an exception result from the loop to the internal call, which returns
  it to its own caller (the internal-call contract already requires that), and dispatch continues below.

Internal calls are **bound at translation** (`method->internal_call`, from the one table of `src/corlib`). Their ABI
(`iron_internal_call_fn`, tagged `iron_stack_value_t` arguments) belongs to the corlib; until the corlib engineer moves
to the typed ABI of roadmap Stage 2 item 6 (arguments read from slots, result written to a slot), the call op
marshals: it writes tagged values for the arguments into the thread's existing evaluation-stack array (which the GC
already scans by tag, so values held by the internal call stay rooted), boxes value-type arguments as the corlib
expects today, calls the function, and converts the tagged result into the destination slot. The kinds are known at
translation, so marshaling is a fixed sequence per call site, with no tag tests on the IR side.

Intrinsics (section 12.3) replace the most frequent internal calls before marshaling matters.

### 7.11 Synchronized methods

A method with `MethodImplOptions.Synchronized` (`IRON_IMPL_SYNCHRONIZED`, II.23.1.11) enters the monitor of `this` or
of its type object in its prologue and exits it on every return and in an implicit fault-and-finally region covering
the body, as .NET does. Today's interpreter does not implement it. A static synchronized method locks the type's
`RuntimeType` object, which needs managed `RuntimeType` objects (roadmap Stage 1, item 7); until then it locks a hidden
per-type object the VM allocates on first use and roots with the type, so static synchronized methods are mutually
exclusive as on .NET; only `lock (typeof(T))` in managed code does not interlock with them yet, which a test records
as a known failure.

## 8. Every other instruction family

| IL | IR |
| --- | --- |
| `nop` | nothing |
| `break` | calls `on_breakpoint` when a host set it; otherwise the behavior of .NET without a debugger, recorded by a test |
| `ldarg*`, `ldloc*`, `ldc*`, `ldnull`, `dup` | virtual entries (section 6.6); `dup` of a VT copies it when materialized |
| `starg*`, `stloc*` | direct destinations or `mov`/`st.<small>`; implicit coercion of III.1.6 |
| `ldarga*`, `ldloca*` | `lea dst, slot` (a managed pointer to the slot) |
| `pop` | nothing for a virtual entry; otherwise the depth drops |
| `ldind.*`, `stind.*` | by kind; null address throws `NullReferenceException`; `volatile.` gives acquire loads and release stores (section 10.3); `unaligned.` is accepted (all accesses through pointers already use `memcpy`-safe accessors); `stind.ref` is the one place of a future write barrier for stores through pointers |
| `ldfld`, `ldflda`, `stfld` | offset resolved at translation; a null object throws; an object operand that is a VT on the stack (not a pointer) reads the field from the temporary; a static field is accessed through its static address and the object is evaluated and discarded |
| `ldsfld`, `ldsflda`, `stsfld` | static address resolved at translation; class-init guard (section 10); thread statics through the thread's block (section 10.2); `volatile.` forms |
| `ldobj`, `stobj`, `cpobj`, `initobj` | primitive form for primitive and enum tokens; VT copy or zero of the type's size otherwise; reference-type token: `ldobj` is `ldind.ref`, `cpobj` copies a reference (III.4.4) |
| `sizeof` | constant at translation |
| `localloc` | allocates from the thread's `localloc` arena (section 8.1), zeroed; an `I4` or `I` size; when the memory cannot be allocated, III.3.47 specifies `StackOverflowException`, and IronIR does what .NET does for it, recorded by a test |
| `cpblk`, `initblk` | `memmove`/`memset`; `volatile.` adds full fences before and after, as today |
| `ldstr` | the interned string object (III.4.16), resolved at the first execution (`LDSTR_INIT`) and kept in the instruction; a literal the runtime does not intern is loaded at every execution |
| `box` | value types allocate and copy; `Nullable<T>` boxes `null` or the `T` (I.8.2.4); a reference-type token returns the value unchanged without a check (III.4.1) |
| `unbox` | type check (exact type, or enum and its underlying type per I.8.7, which fixes the enum unbox defect) and a controlled-mutability pointer to the box's data; `Nullable<T>` unboxes through a hidden temporary |
| `unbox.any` | `unbox` + copy for value types, `castclass` for reference types (III.4.33) |
| `castclass`, `isinst` | per-site cache of the last exact type that passed and of the last that failed (a negative entry, so a failing `isinst` in a loop does not search again); miss path is the type system's assignability (arrays, variance, `Nullable<T>`, interfaces); failure throws `InvalidCastException` with .NET's message |
| `newarr` | `I4` or `I` length; negative throws `OverflowException`, above `Array.MaxLength` throws `OutOfMemoryException` "Array dimensions exceeded supported range." (as today) |
| `ldlen` | `I` result |
| `ldelem*`, `stelem*`, `ldelema` | bounds check against the `I4` or `I` index compared as unsigned native int, so a 64-bit index above the length throws `IndexOutOfRangeException` instead of wrapping; `stelem.ref` and `stelem` on reference arrays check covariance (`ArrayTypeMismatchException`), with a fast path when the value is null, when the element type is `System.Object`, or when the value's static type rules out a runtime type descriptor and its exact type equals the element type; `ldelema` with a reference-type token checks that the element type is exactly the token's unless `readonly.` (III.2.3), and with a value-type token checks nothing, as on .NET; `no.` prefixes are accepted and ignored (III.2.2 makes skipping optional) |
| `ckfinite` | `ArithmeticException` for NaN or infinity on `R4`/`R8`; other kinds are invalid IL |
| `switch` | `switch.i4 src, n` followed by `n` targets and the fall-through, as units; index compared unsigned |
| `br*`, `b<cond>*` | typed branches, fused compare-and-branch, immediate forms; every backward transfer polls (section 11.1) |
| `ret` | section 7.1 |
| `throw`, `rethrow`, `leave*`, `endfinally`, `endfilter` | section 9; `throw` of null throws `NullReferenceException`; a thrown object that does not derive from `System.Exception` is wrapped in `RuntimeWrappedException` when the throwing assembly has `RuntimeCompatibilityAttribute(WrapNonExceptionThrows = true)` (C# always emits it) and thrown as is otherwise, as .NET does |
| `ldftn`, `ldvirtftn` | method pointer as `I`; `ldvirtftn` resolves on the receiver with a null check |
| `mkrefany`, `refanyval`, `refanytype` | `TypedReference` is `VT` of two slots (address, type); `refanyval` checks the type exactly and throws `InvalidCastException` |
| `arglist` | section 7.9 |
| `calli`, `call`, `callvirt`, `newobj`, `jmp` | section 7 |
| prefixes | folded into the instruction they precede at translation; no prefix state exists at run time, which removes the "prefix state survives early returns" defect |

### 8.1 The `localloc` arena

`localloc` memory lives in a per-thread arena separate from the frame-stack chunks (whose slots overlap between
caller and callee, section 7.1): a bump allocator over its own chunks, never moved, 16-byte aligned so that any
built-in type can be stored there (III.3.47). A method that contains `localloc` saves the arena's mark in its frame
record at entry; `ret`, a tail call and the unwinding of the frame in pass 2 restore the mark, which frees everything
the frame allocated (III.3.47: the memory is reusable when the method returns). The GC does not scan the arena and
does not treat it as an object: like every managed pointer that points neither into a frame nor into an object
(`stackalloc` spans, RVA static data, native memory), a pointer into it is ignored by the GC, which is correct
because such memory holds no object references the program can rely on (a reference stored there is invisible to
the GC, as on .NET).

Runtime exceptions are thrown with the exact .NET types and messages (measured): `NullReferenceException` "Object
reference not set to an instance of an object.", `DivideByZeroException` "Attempted to divide by zero.",
`OverflowException` "Arithmetic operation resulted in an overflow." (also for `div` and `rem` of the minimum by -1),
`IndexOutOfRangeException` "Index was outside the bounds of the array.", `InvalidCastException` "Unable to cast object
of type 'X' to type 'Y'.", `ArrayTypeMismatchException` "Attempted to access an element as a type incompatible with
the array.". The exception types come from the well-known type table, not from name lookups.

## 9. Exceptions

### 9.1 Two passes

I.12.4.2.5: the first pass searches for a handler, running filters; the second walks back to it running `finally` and
`fault` handlers; then the handler starts. With the managed frames of an activation on the explicit frame stack,
IronIR implements it directly (`ir_eh.c`):

- The method's clause table (`iron_ir_clause_t`) is in IR units (try start and end, handler start and end, filter
  start) with catch types resolved at translation through the calling method's context, so TypeSpecs and catch types
  of generic methods resolve; clauses keep the metadata order, innermost first (II.19). A clause whose handler is
  unreachable protects no reachable code and is left out. IL offsets become IR units through the map of each IL
  offset to the first unit emitted at or after it, so the ranges, which start and end at block boundaries, keep their
  meaning.
- **Pass 1** (`iron_ir_dispatch_begin`) walks frame records from the throwing frame outward. In each frame it tests
  the clauses whose try range contains the frame's current IR unit, in table order: a typed catch by assignability of
  the exception's type; a filter by running it (section 9.2). The walk stops at the first match or after the
  activation's entry record. Transparent and catching boundaries (section 7.10) are planned: today every activation
  boundary stops pass 1, so a handler below an old-interpreter frame or an internal call is not seen. Then the
  exception leaves the activation after pass 2 ran its `finally` blocks, and the caller (the old interpreter, which
  handles it in one pass as before) takes it over; a filter there runs after them, the order of section 2.4.
- **Pass 2** (`iron_ir_unwind`) walks the same frames again up to the handler's frame. In every frame it runs the
  `finally` and `fault` handlers whose try range contains the frame's offset, in table order (innermost first), then
  pops the frame; in the handler's frame it runs those of the clauses that come before the matched clause. A handler
  runs in the loop itself: the frame resumes at it with a null return address in the clause's slot, and its
  `endfinally` comes back to the unwinder. The handler's frame resumes at the handler (a catch handler, or the
  filtered handler of a filter that accepted) with the exception at depth 0 and in the clause's hidden local.
- **Dispatch state** (`iron_ir_dispatch_t`: the exception, the frame and clause pass 1 found, the frame pass 2 has
  reached, the IR unit there, the next clause to consider and the `finally` or `fault` handler it runs) lives in a
  per-thread stack of dispatch records whose exceptions the GC enumerates. A dispatch can start while another is in
  progress (a filter or a `finally` block that throws and catches inside itself, a `finally` of pass 2 that calls a
  method that throws), so the records nest. Each activation knows where its own dispatches start, so pass 2 and the
  checks of `endfinally` never touch a caller's.
- A dispatch that resumes a frame outside the `finally` or `fault` handler another dispatch of the same activation is
  running there, or that pops that frame, abandons that dispatch, whose exception is lost, as on .NET (section 9.3).
- **Resuming**: the unwinder does not dispatch the next instruction itself. The loop returns to `iron_ir_run`, which
  enters it again at the resumed record with the polls left. A dispatch reachable from the exception path of every
  handler makes GCC 16 stop folding the table load into each handler's indirect jump, one instruction more per IR
  instruction (measured on the Release build).
- **No handler**: the exception leaves the activation as an `IRON_ERR_EXCEPTION` result with the thread's current
  exception set, after pass 2 ran the `finally` and `fault` handlers of its frames. The caller converts it as section
  7.10 lists, and on a thread's outermost frame the runtime reports it (`iron_exec_fail_unhandled`: "Unhandled
  exception." and `ToString()` on stderr). .NET reports before pass 2 (section 2.4); IronIR gets that order when pass
  1 crosses activation boundaries (step 6).
- A failure of a call out of IronIR that raised no exception becomes `InvalidProgramException` (or
  `OutOfMemoryException` when an allocation failed), as the old interpreter reports it, so a handler can catch it.

### 9.2 Filters

A filter runs in pass 1 while every frame above its own is still on the stack, as I.12.4.2.5 and .NET require. Its
code uses its method's arguments and locals (the same `fp`), but its temporaries live in the **filter region** of the
frame (section 4.2), because the ordinary temporaries hold the arguments of the callee frames above. The filter runs
as a nested activation of the loop (`iron_ir_run`) with a filter record (`IR_FRAME_FILTER | IR_FRAME_ENTRY`) above
the innermost record: its `fp` is its method's frame, its caller the innermost interrupted record, and calls inside
the filter copy their arguments past them (section 7.1). The GC enumerates it as section 4.4 describes. `endfilter`
is translated as the `RET` of its `I4` result, which ends the activation; any nonzero result accepts, as the old
interpreter does. A filter contains no protected blocks of its own (I.12.4.2.7) and no clause of its frame applies
to its code; an exception raised by the filter's code, or by a method it calls that does not handle it, ends the
filter's activation after its own pass 2 (the `finally` blocks of the methods the filter called run), and the filter
returns `exception_continue_search` (III.3.34), which is also what .NET and the old interpreter do. A nested
activation checks the native stack as every managed call made in C does (`iron_exec_check_native_stack`).

### 9.3 `leave`, `endfinally`, nested handlers

- `leave` from a try or catch block with finally clauses between it and the target is expanded at translation into
  `CALLFINALLY F1; CALLFINALLY F2; ...; BR target` (III.3.46: the stack is emptied, the finally handlers of the exited
  try blocks run innermost first), preceded by clearing the hidden local of each catch or filter handler it exits.
  `CALLFINALLY A, C` stores the address of the next unit in slot A, F's hidden return slot, and jumps to F's handler;
  `ENDFINALLY A` jumps to the address in the slot. The same finally reached by pass 2 has a null address in its slot,
  which returns to the unwinder. No continuation is allocated, which removes the old interpreter's
  `iron_finally_continuation_t` allocation per `leave`.
- A finally clause cannot be re-entered while it runs, so one return slot per clause suffices; nested protected blocks
  inside a handler are ordinary clauses with their own slots.
- An exception thrown inside a `finally` or `fault` handler during pass 2 starts a new dispatch from the handler's
  offset. If it is caught inside that handler, the first dispatch continues; if it leaves the handler, it abandons
  the first one and the replaced exception is dropped, as .NET and the old interpreter do.
- `RETHROW A` raises the exception in slot A, the hidden local of the innermost catch or filtered handler enclosing
  the instruction, known at translation (I.12.4.2.8.2.2); the original exception object is rethrown.
- An exception thrown by the runtime itself (null reference, overflow, invalid cast, index, division, type
  initialization, out of memory) is created by the instruction's slow path and dispatched exactly like `throw`.

## 10. Static fields, class initialization, memory model

### 10.1 Class-init guards

I.8.9.5 gives the triggers: for a type with `beforefieldinit`, the initializer runs at or before the first access to
one of its static fields; for a precise type, at the first static field access, the first call of a static method, the
first call of an instance or virtual method of a value type, or the first constructor call.

- At translation, a type that is already initialized gets no guard at all (most corlib types are, by the time code
  using them is translated).
- Otherwise the translator emits the guarded form of the access (`ldsfld.i4.init`, `call.init`, `newobj.init`) or, for
  triggers on method entry, a guard in the callee's prologue. The guarded form checks the type's initialized state; the
  slow path runs `iron_type_init_static` (which waits for another thread's initializer, rethrows a latched
  `TypeInitializationException`, and lets the initializing thread itself through), and once the type is initialized it
  **rewrites its own opcode** to the unguarded form (a 16-bit store of the opcode field). Every guarded opcode has
  the same length and operand layout as its unguarded form, so the rewrite changes nothing but the opcode.
  Initialization errors surface exactly as today.
- Implemented so far: `CALL_INIT`, the guarded static call (step 2); `NEWOBJ_INIT` and the guarded static field
  forms `LDSFLD_INIT_*`/`STSFLD_INIT_*` (step 3), whose second unit holds the field until the type is initialized and
  its static address afterwards; and the precise triggers in the old
  interpreter's `call_method` (static method, constructor, instance method of a value type, through
  `iron_type_init_required`); `examples/PreciseInitTest.cs` and `examples/IrCallTest.cs` check them against .NET.

Rewriting code while another thread executes it is safe now because all managed code runs under the execution lock.
When the lock goes away (Stage 4), rewrites move to a stop-the-world safepoint or the guard becomes an atomic
acquire load of the initialized flag; section 11.6 lists this with the other Stage 4 obligations.

### 10.2 Thread statics

A `[ThreadStatic]` field (when the corlib defines the attribute and the type loader assigns thread-static offsets) is
accessed with `ldsflda.tls`: the thread's block of thread statics for the type, allocated and zeroed on first access by
that thread, plus the field offset. The block is a GC root of the thread. This depends on the type loader (Stage 1
item 4) and the corlib.

### 10.3 Volatile access and the memory model

- **`volatile.`** (III.2.6, I.12.6.7) gives acquire semantics to a load and release semantics to a store, without
  atomicity beyond I.12.6.6. IronIR implements it as an access plus a fence, the same way at every width and
  alignment: a volatile load is the ordinary access (typed or `memcpy`, section 4.5) followed by an acquire fence, a
  volatile store is a release fence followed by the ordinary access, so it also works combined with `unaligned.`, on
  8-byte values of 32-bit targets and on misaligned packed fields. `cpblk`/`initblk` with `volatile.` keep full fences
  before and after.
- **Ordinary accesses**: I.12.6.6 requires single-copy atomicity for naturally aligned accesses of native size or
  smaller, which plain loads and stores give on every supported CPU, and nothing for 8-byte values on 32-bit targets.
  While the execution lock serializes threads all of them are plain C accesses. When threads run in parallel (Stage
  4), the aligned native-size-and-smaller accesses become relaxed atomic accesses of their width (the same machine
  instruction on mainstream CPUs), so the C program has no data race on them; 8-byte accesses on 32-bit targets and
  misaligned accesses stay plain or `memcpy` accesses, as I.12.6.6 allows. The change is local to the memory-access
  handler family.
- **`Interlocked` and `Volatile`** on 64-bit locations need a 64-bit compare-and-swap. `iron/atomic.h` gets, as a
  dependency (section 13), acquire and release variants of its loads and stores, 8- and 16-bit widths, separate fence
  functions, and a configure-checked macro telling whether 64-bit atomics are lock-free. Where they are not (m68k,
  some 32-bit ARM and x86), the 64-bit intrinsics use a striped lock table (a small array of locks indexed by a hash of
  the address), the same technique libatomic uses, so every 64-bit atomic operation on one address agrees.

## 11. Runtime integration

### 11.1 Polls and the execution lock

The loop polls at **every backward transfer and every method entry** (the only places where a thread can run
unboundedly): backward branches, conditional or not, backward `switch` targets, and `leave` or `callfinally`
sequences whose target lies backward. The budget counter is a C local of the loop (written back to the thread at the
loop's exits); it is decremented, and at zero the slow path stores the IR offset, offers the execution lock to a
waiting thread (`iron_exec_yield_execution`), resets the budget and continues. Forward branches and straight-line
code never poll. `IRON_EXECUTION_QUANTUM` then counts polls instead of instructions; its value is chosen by measuring
`examples/ThreadHandOverTest.cs` and the two-thread throughput figures of perf-interpreter.md again. The same poll is
where the Stage 4 safepoint protocol will stop a thread for a collection, and where thread suspension and
`Thread.Interrupt` checks belong; .NET Core has no `Thread.Abort` (`PlatformNotSupportedException`), so no abort point
exists. A budget in a C local cannot be zeroed by another thread, so in Stage 4 a stop request is seen when the
budget runs out, a latency bounded by one quantum; if the measured latency is too high, the poll loads a per-thread
"stop requested" word instead (one load per back-edge, measured before it is adopted).

Polls, `SAVE_PC()` stores and class-init guards are not free: on a 44-Ir loop a poll adds 3 to 5 Ir (review
estimate). Step 2 measures the loop's C stack frame (`-fstack-usage`), its instruction count per IL operation
(callgrind) and its I-cache misses against the prototype of perf-interpreter.md section 2.3, with polls, `SAVE_PC()`
and guards included. Slow paths live in functions the compiler cannot fold into the loop (marked with the backend's
no-inline macro), so their locals do not grow the loop's frame.

Blocking internal calls keep releasing the lock around their waits, as today.

### 11.2 GC stress and allocation

Every allocation goes through the GC's allocation functions, which run a collection first under `--gc-stress`, so the
stress runs of CTest exercise every safepoint's stack shape. The IR itself allocates no GC object at run time except
for what the instruction means (objects, arrays, boxes, strings, exceptions).

### 11.3 Tracing and debugging

- `--trace`: when tracing is enabled at translation, the translator emits a `trace` instruction before each IR
  instruction (method, IL offset, IR opcode); the hot loop has no trace test when tracing is off.
- `on_method_enter`/`on_method_exit` hooks of `iron_exec_context_t` (set by the host's trace mode; never called today):
  the translator emits `hook.enter`/`hook.exit` when they are set, nothing otherwise.
- The IR-offset-to-IL-offset map serves stack traces and diagnostics. `ironnet --dump-ir <method>` prints a method's
  IR from the opcode table (a host option, not configuration).

### 11.4 Memory ownership and lifetime

An `iron_ir_method_t` (code units, data area with inline caches, clause table, frame descriptor, shapes, IL map,
object constant table) is allocated from the execution context's allocator in one block plus the cell area, owned by
the method, freed with the domain. Object constants (interned strings) are rooted by the intern table today; the object
constant table is enumerated as roots so a moving collector can update them later. Inline-cache cells are immutable
once published; a replaced cell stays allocated until the method's IR is freed (bounded by the four-miss policy).

### 11.5 Translation cost

Translation does one decode pass, a worklist pass that visits each block once per entry-state change (usually once),
token resolution (the dominant cost, now paid once per method instead of once per instruction execution through the
token caches) and one emission pass. It is measured in step 1 of the migration (time and IR size per IL byte over the
corlib methods the suite executes), and the startup of `Empty` is reported before and after. `token_cache.*` is no
longer needed by the IR (operands are resolved in place) and is deleted with the old interpreter; the per-type
`dispatch_cache` stays until method tables replace it.

### 11.6 Publication and thread safety

`method->ir` is published with a release store after the IR is complete (through `iron/atomic.h`), and the slow
paths that read it (call-site patching, delegate and reflection entry) use an acquire load, so a second thread never
sees a partial translation once threads run in parallel. The call fast path reads the IR pointer its call site
cached (section 7.1) with a plain load and no atomic, which is safe today because patching and execution both hold
the execution lock. Obligations for Stage 4 (no global lock): concurrent translation of the same method (the
translation state of section 3 makes the second thread wait), call-site patching and opcode rewrites (section 10.1),
done at a stop-the-world point or as release stores read with inline acquire loads where both compiler backends
provide them, inline-cache cell publication (already a single pointer store with release semantics), and the
memory-access change of section 10.3.

## 12. Dispatch

### 12.1 The loop

Implemented. One function, `run(thread, state, entry_record)` in `ir_run.c`, keeps `pc`, `fp`, the current frame
record and the poll budget in local variables. Handlers are written once with macros (`IR_CASE(op)`, `IR_NEXT(n)`,
`IR_DISPATCH()`), most of them generated from the rows of `ir_opcodes.def`; two dispatch modes are built from the same
handler text:

- `switch` (portable, always built and tested): `ir_dispatch: switch (pc->u.r.op) { ... }`, every handler ending with
  `goto ir_dispatch`; the default case is unreachable for translated code and ends the process.
- **computed goto** (token threading), when the configure-time check `IRON_HAVE_COMPUTED_GOTO` succeeds and the CMake
  option `IRON_ENABLE_COMPUTED_GOTO` (default ON) is set: `goto *ir_labels[pc->u.r.op]`, one table load and an indirect
  jump at the end of every handler, which gives the CPU one branch-prediction slot per handler.

Label addresses and `goto *` are GNU extensions; they are used only through macros of the gnu compiler backend
(`src/platform/gnu/iron/compiler.h`): `IRON_LABEL_ADDRESS(label)` is `(__extension__ &&label)` and
`IRON_GOTO_ADDRESS(p)` is `__extension__ ({ goto *(p); })`, the form that GCC and Clang both accept without a
diagnostic under `-Wpedantic` (the `__extension__` keyword marks the extension as intended; no diagnostic is
disabled). `cmake/IronPlatform.cmake` tests exactly those macros with `check_c_source_compiles` under `-Wpedantic
-Werror`, so a compiler that would warn falls back to the `switch`. The MSVC backend has no such macros and always
gets the `switch`. To keep the fallback tested, a dedicated preset (`nogoto`, inheriting `default`, with
`IRON_ENABLE_COMPUTED_GOTO=OFF`) runs the whole suite, `--gc-stress` runs included. Measured on the `Arithmetic` and
`Calls` benchmarks (Release, GCC 16), computed goto executes 13 to 14 percent fewer instructions than the `switch`
(perf-interpreter.md, section 2.6).

### 12.2 Hot paths

No hot path searches by name, locks, or allocates unless the instruction itself requires it: names are resolved at
translation; delegate and string fields are at offsets resolved once; field, static and element addresses are
computed from embedded offsets; calls read `M->ir` and use an inline cache; the lock is touched only at polls whose
budget ran out. Every helper the loop calls on a fast path is `static inline` in the loop's translation unit, so the
speed does not depend on LTO.

### 12.3 Intrinsics

Recognized by method identity (well-known types and method names compared once at translation) and replaced by IR
opcodes: `String.get_Length`, `String.get_Chars`, `Array.get_Length`, `Object..ctor` (removed), `Math.Abs`, `Min`,
`Max`, `Sqrt`, `Floor`, `Ceiling` on primitives, `RuntimeHelpers.InitializeArray` (with the per-element byte-order
conversion on big-endian hosts that AGENTS.md requires), `Type.GetTypeFromHandle(ldtoken T)`, and, as the corlib grows
them, `Span<T>` indexer and `Length`, `Unsafe.*`, `Interlocked.*`, `Volatile.*`. Each intrinsic must produce exactly
the managed implementation's results and exceptions; the differential tests of section 15 compare them with .NET.

### 12.4 Superinstructions

Selected by measurement, not by guess. A build option `IRON_IR_PROFILE` (OFF by default; a compile-time option, not an
environment variable) counts executed IR opcodes and adjacent IR opcode pairs, and `ironnet --ir-profile` prints them
at exit. A pair becomes a superinstruction when it accounts for at least 1 percent of executed IR instructions over
the benchmark set, and it is kept only if the Release benchmarks gain at least 3 percent. Starting candidates from the
IL pair data (section 2.3), most already single instructions in the register form: compare-and-branch with an
immediate, arithmetic with an immediate, `ldfld` on an argument or local object, `conv.i8` folded into the 64-bit
operation that consumes it, `ldelem` with a fused bounds check, a call whose result is immediately returned.

### 12.5 Register form beyond the stack mapping

The mapping of section 6.6 is a register IR over frame slots; it is the design from day one, because the prototype
showed 2.3 times fewer instructions than a stack IR. Further register allocation (sharing temporaries, keeping a hot
value in a C local across instructions) is left to measurement after step 6 of the migration.

## 13. Dependencies on other areas

Requests through the coordinator; the IR does not edit these areas.

- **GC** (`src/gc`): calls `iron_ir_enumerate_roots(thread, visitor)` from the per-thread root scan, alongside the
  existing loops while old-interpreter frames still exist, with the three callbacks of gc.md section 6.1 (done);
  finalizers run on the finalizer thread, never inside a collection (done, gc.md section 8).
- **Type system**: method tables with slot numbers and interface maps (Stage 1 item 3) for `callvirt` by slot; static
  virtual slots for `constrained. call`; precise and `beforefieldinit` triggers and the type's initialized state
  readable by the guard (Stage 1 item 4); thread-static offsets; managed `RuntimeType` objects for synchronized static
  methods (Stage 1 item 7); a pointer field `ir` in `iron_runtime_method_t` with `iron_ir_method_t` declared opaque
  (include/iron/runtime.h); a domain membership test for method pointers (`calli`); well-known type ids for the
  exceptions the runtime throws; the layouts the native mirrors check at startup (section 4.5).
- **Core and platform**: `iron_alloc_aligned` honoring its alignment in the core allocator; in `iron/atomic.h`,
  acquire and release variants of loads and stores, 8- and 16-bit widths, fences, and a configure-checked macro for
  lock-free 64-bit atomics (section 10.3); a no-inline macro in both compiler backends; the `FLT_EVAL_METHOD` check
  and the FPU precision setting at thread start (section 4.5).
- **Corlib**: the typed internal-call ABI (Stage 2 item 6); `ArgIterator`; `ThreadStaticAttribute`;
  `RuntimeWrappedException`; a native mirror header of `System.Delegate` and `System.String` layouts (or the
  confirmation that the existing layout readers are the mirror); optionally compiling the corlib with `-optimize+`.
  `src/corlib/reflection.c` reads `thread->current_frame` to find the calling and executing assembly; it moves to an
  interpreter function that walks the frame records (`iron_exec_frame_method(thread, depth)`, provided with the IR),
  so the frame layout stays private to the interpreter.
- **Build**: the `IRON_ENABLE_COMPUTED_GOTO` option and feature check (cmake/IronPlatform.cmake, the gnu compiler
  backend), the new sources in `CMakeLists.txt`, the `nogoto` preset, cross presets for the big-endian gate (being
  prepared by the type-system engineer).

## 14. Migration plan

Each step keeps `default`, `asan`, `m32` and `tsan` green, adds its regression tests, and updates this document,
perf-interpreter.md and interpreter-semantics.md. Benchmarks are run on a Release build before and after the steps that
change speed. A host option `--engine old|ir` (a command-line option, not configuration through the environment)
selects the engine while both exist: `old` runs every method on the old interpreter; `ir` runs each method on IronIR
wherever IronIR supports it (every instruction of the method; before step 4, also no exception clauses) and on the old
interpreter otherwise, which is also the default once step 2 lands. Regression tests of fixes only IronIR has (the
two-pass order from step 4, the precise class-init triggers from step 3, the coercions and saturating conversions
from step 2) are listed as IR-only and excluded from the `old` run. The `ir` run of the whole suite is a gate from
step 2 on; the `old` run (without the IR-only tests) is a gate until step 6 deletes the old engine and the option.

1. **Front end in check mode.** Decoder, validation, basic blocks and abstract interpretation run at each method's
   first call; the old interpreter still executes. Every corlib and example method whose translation would fail is
   logged first, by a native test that checks every method body of the corlib and the examples (`iron.ir-check`);
   **implemented so far**: `iron_ir_check_method` (`src/runtime/ir/ir_check.c`, declared in `include/iron/exec.h`)
   decodes and validates a body (operands, prefixes, branch targets, the clause rules of I.12.4.2.7 and I.12.4.2.8),
   resolves its tokens through the interpreter's own resolvers (`src/runtime/exec_internal.h`, in the generic
   context of a frame record it pushes for the method), marks reachable blocks, runs the III.1.7.5 forward pass and
   the merge worklist over the stack kinds of section 6.1, and checks the III.1.5 tables and the coercions of 4.2.1;
   it does not track the classes of objects yet and generates no code. `tests/test_ir_check.c` (`iron.ir-check`) runs
   it over every non-generic method body of the corlib and the examples (none is rejected today; generic definitions
   are skipped because they never execute, and instantiations are checked at their call sites once step 2 enforces
   the check), over hand-written bodies for the rules of section 6.4, and over mutated copies of short corlib bodies,
   which the `asan` preset checks for out-of-bounds reads. The front end's memory and time are bounded by the body:
   block entry states are allocated per block at their actual depth, at most `IR_FRONT_MAX_STATE_ENTRIES` (2^20)
   entries in all, and reachability visits each block once against each clause (the test checks 1,000 blocks under a
   `max_stack` of 65,535 and 2,000 nested `finally` clauses). Since step 2 the front end runs at the first call of
   every method the engine considers, and the translator replays it (`ir_front.h`). Still to do in this step: the
   call-site enforcement (a method the front end rejects runs on the old interpreter, as before), the IL assembler,
   and the recorded sizes and times;
   only when that list is clear, or once section 3 chose the lazy `throw.resolution` instruction from that data, do
   invalid IL and unresolvable tokens raise `InvalidProgramException` and the resolution exceptions at the call site
   (the .NET timing of section 2.4). IR bytes per method and per generic instantiation and translation time
   are recorded. Tools: an IL assembler built on `System.Reflection.Metadata` in `tools/` (it writes new bodies and
   exception clauses, which `tests/test_images.c` cannot), and a translator fuzz target over its output and over
   mutated bodies. The arithmetic, conversion and comparison bodies that passed the differential test are moved into
   shared `static inline` helpers, used by the old interpreter now and by the IR handlers later, so both engines run
   the same rules.
2. **IR, frame stack and loop for a subset**, with both engines coexisting: a method runs on IronIR when every
   instruction it contains is supported and it has no exception clauses, otherwise on the old interpreter. Calls
   across engines go through the internal-call marshaling of section 7.10 (an old-interpreter method looks like a
   native callee to IronIR, and an IronIR method like an internal call to the old interpreter); an exception leaving
   an IronIR frame unwinds it to the nearest boundary, where the old interpreter's dispatch takes over; the GC scans
   both kinds of frames. First subset: constants, locals, arguments, arithmetic, conversions, comparisons, branches,
   `switch`, static calls, `ret`. Gate before this step: the suite passes under qemu-user on one big-endian target.
   **Implemented**, with these choices and limits:
   - Engines: `iron_exec_config_t::engine` (`IRON_EXEC_ENGINE_IR`, the default, or `IRON_EXEC_ENGINE_OLD`), set by the
     host's `--engine ir|old`. `iron_exec_method` asks `iron_ir_prepare` for the method's IR (translated at its first
     call, under the execution lock) and runs it with `iron_ir_execute` when every argument is a plain number (or, since
     step 3, an object reference or a managed pointer, tagged `IRON_VAL_BYREF` or `IRON_VAL_PTR`); otherwise, and for
     every method the translator does not support, the old interpreter runs it. `method->ir` holds a marker for "being
     translated" (a re-entrant request runs the method on the old interpreter) and one for "unsupported", so a method is
     translated once; `domain->method_ir_release` frees the IR with the method.
   - Subset: static methods whose arguments, locals, return value and every stack value are numbers (`int32`,
     `int64`, native int, unmanaged pointers, `float32`, `float64`, small integers and enums of them), without
     exception clauses, prefixes, `synchronized` or varargs. The checks that need only the signature
     (`iron_ir_unsupported_signature`) run before the front end, so most methods the step leaves out cost no
     translation work (step 3 adds object references and instance methods). Instructions:
     everything of the first subset except `break`, `ckfinite` and `jmp`; calls are `call` of static methods over
     numbers. Not translated yet as well: a join that changes a stack kind (section 6.2), a branch displacement beyond
     16 bits (section 5.1), `switch` on a native int.
   - Calls out of IronIR (internal calls, runtime-implemented methods, methods the old interpreter runs) push tagged
     arguments on the thread's evaluation stack and go through `iron_exec_call`, the old interpreter's call path,
     which also runs the type-initializer triggers; a call from translated code into a type whose initializer is due
     is `CALL_INIT` (section 10.1). An exception leaving a translated frame leaves every frame of its activation, and
     `iron_ir_execute` returns `IRON_ERR_EXCEPTION` to the old interpreter, whose dispatch takes over.
   - Polls: every backward branch and every call decrements a budget of `IRON_EXECUTION_QUANTUM` polls; at zero the
     execution lock is offered to a waiting thread.
   - Tests: `examples/IrNumericTest.cs` and `examples/IrCallTest.cs` (IR-only through its deep recursion,
     `IRON_IR_ONLY_EXAMPLES`), the translation
     count of `iron.ir-check`, and the `managed.old.*` runs. The big-endian gate is not met: no big-endian target C
     library is installed (testing.md), so big-endian is not verified.
3. **Fields, arrays, objects**: `ldfld`/`stfld`/statics with class-init guards, `newobj`, `newarr`, array access,
   `box`/`unbox`, casts, `ldstr`, value types inline, virtual and interface calls with inline caches, delegates.
   **Implemented so far**, objects and managed pointers:
   - Frames: arguments, locals and stack values may be object references (`IR_REP_REF`, a pointer in its slot), and
     instance methods of reference types translate (`this` is argument 0). The GC finds them through the frame
     descriptor and the stack shapes of section 4.4 (`ir_gcmap.c`); `iron_ir_arguments_supported` accepts a tagged
     `IRON_VAL_OBJ` argument from the old interpreter.
   - Managed pointers: arguments, locals and stack values may be managed pointers (`IR_REP_BYREF`, an address in its
     slot, listed in `byref_homes` and the shapes' byref section), and instance methods of value types translate (`this`
     is a managed pointer, II.13.3). `ldloca`/`ldarga` (`LDA`; a local or argument whose address is taken is read from
     its home at every load, never from a cached copy), `ldflda` and `ldsflda` (guarded when the class needs
     initialization), `ldelema` (with the exact-type check of III.4.9 for a reference-type token), the `ldind`/`stind`
     family and `ldobj`/`stobj` of numbers and references, and `ldfld`/`stfld` through a managed or unmanaged pointer to
     a value type. A small integer home is stored at its own width, so a managed pointer to it addresses its bytes on
     either byte order. The old interpreter keeps a local or argument narrower than `int32` in the low-order bytes of
     its slot's `int32`, hands out their address (`iron_stack_push_slot_byref`), and once a frame has handed out such an
     address (`IRON_FRAME_NARROW_ADDRESSED`) extends them as the declared type says at every load of an argument or
     local (`push_variable_value`) and before a `jmp`, so either engine may write through the pointer. Calls to the old
     interpreter pass a managed pointer as `IRON_VAL_BYREF` without a stack slot; the old interpreter passes
     `IRON_VAL_BYREF` or `IRON_VAL_PTR`. A virtual call's receiver is tagged by the declared method, so an object
     reaches a value type's implementation boxed, as the old interpreter expects.
   - Instructions: `ldnull`; `ldfld`/`stfld` on reference-type owners (an offset of at most 65,535, the owner's layout
     computed at translation) and `ldsfld`/`stsfld` (the address resolved at translation, or the guarded form of section
     10.1), one opcode per access kind (`I1`, `U1`, `I2`, `U2`, 4 and 8 bytes, native, reference); `ldelem.*`/`stelem.*`
     (including `ldelem`/`stelem` with a type token) on vectors with an `int32` index, and `ldlen`, through
     `src/gc/array_layout.h`, with the III.4.33 element-type check of `stelem.ref` (a value whose static type cannot be
     `System.Type` is a heap object, so `STELEM_REF_HEAP` compares its header type with the element type before the
     assignability walk; any other value goes through `iron_managed_reference_is_assignable`, which tells runtime type
     descriptors apart); `newarr` with an `int32` length; `ldstr` (section 3); `castclass`/`isinst` with a per-site
     pass/fail type cache; `box` of numbers (of a reference type, nothing) and `unbox.any` to a number or reference
     type; `throw`; `newobj` of reference types (the new object lives in a hidden local, a root of the frame descriptor,
     from allocation until the constructor returns); `callvirt` (section 7.2); calls of instance methods. Faults raise
     the exception .NET raises: null reference, index out of range, array type mismatch, invalid cast, out of memory, a
     negative array length (`OverflowException`) and an array too long (`OutOfMemoryException`).
   - Calls to the old interpreter marshal references as `IRON_VAL_OBJ`, and `iron_exec_frame_method(thread, depth)`
     walks the old frames and the IronIR records together, so `Assembly.GetCallingAssembly` and `GetExecutingAssembly`
     see translated frames.
   - Value types (section 4.1): an argument, local or temporary of a value type other than the primitives takes
     `iron_ir_value_slots` consecutive slots (its storage rounded up to 8 bytes) and keeps the type loader's layout; a
     stack entry's temporary starts after those of the entries below it. Copies are `COPY` (a `memmove` of slots);
     `ldobj`/`stobj` and the `ldfld`/`stfld`/`ldsfld`/`stsfld`/`ldelem`/`stelem` of a value-type field or element are
     the address followed by `LDOBJ_VT`/`STOBJ_VT` (a copy of the type's storage size); `ldfld` of a value type on the
     stack takes its address (`LDA`); `initobj` zeroes the storage at the address; `sizeof` is a constant; `box`,
     `unbox` and `unbox.any` copy and test the type as III.4.1, III.4.32 and III.4.33 say; `newobj` of a value type
     zeroes the value in the temporary of the result, moves the arguments past it and calls the constructor with its
     address (`emit_value_newobj`); `ret` copies the bytes to the caller's temporary (`RET_VT`). A value type crosses
     into the old interpreter as the boxed copy it uses (`IRON_VAL_VALUETYPE`), made on the evaluation stack in
     `call_slow`; a value-type result of a method the old interpreter calls is written into a box allocated before the
     method runs. `constrained. callvirt` (section 7.4) is translated. Value types wider than 65,535 bytes, aligned past
     8, typed references, and `box`, `unbox` and `unbox.any` of `Nullable<T>` are not; the box of a `constrained.`
     receiver is a boxed `T` or a null reference for a `Nullable<T>` (`BOX_PTR`, `iron_box_storage_value`).
   - Not translated yet: thread statics, RVA and literal fields; `ldtoken`, `ldftn`/`ldvirtftn` and delegates; the
     prefixes other than `constrained.`; `newobj` of arrays, strings and abstract types; a native-int array index or
     length; the checked forms of section 6.4.
   - Tests: `examples/IrPointerTest.cs` (managed pointers to locals, arguments, fields, statics and elements of every
     width, value-type instance methods, writes through callees, and the faults), `examples/SmallRefTest.cs` (pointers
     to `bool`, `byte`, `sbyte`, `short`, `ushort` and `char` locals and arguments in both engines, written to by the
     other engine, meaningful on big-endian), `examples/IrObjectTest.cs` (fields of every width, statics and type
     initializers, virtual and interface calls, arrays and covariance, casts, boxing, literals, `System.Type` receivers,
     and the faults, caught by an old frame), `examples/IrValueTest.cs` (value types of one to four slots, with and
     without references, as locals, arguments, returns, fields, statics and elements, through pointers, boxed, built by
     `newobj`, in generic collections, across both engines, and the faults), `examples/AssemblyCallerTest.cs` (calling
     and executing assembly across translated frames), the `--gc-stress` run of every example, and the translation
     count of `iron.ir-check`.
4. **Exceptions**: two-pass dispatch, filters, `leave` expansion, `rethrow`; methods with clauses move to IronIR; across
   engine boundaries pass 1 stops at an old frame (the transitional limitation, gone in step 6). **Implemented**
   (section 9): `ir_eh.c` holds both passes and the dispatch stack, the loop runs `CALLFINALLY`, `ENDFINALLY` and
   `RETHROW`, the emitter expands `leave` and gives filters their region, and the clause table is resolved at
   translation. A method without clauses pays nothing at run time: the dispatcher runs only when an exception reaches
   a translated frame. Measured on the Release benchmarks (section 2.6 of perf-interpreter.md), Exceptions fell from
   2,294 to 179 million instructions and Collections from 1,593 to 477; an activation entered from the old
   interpreter costs about 15 instructions more (Dispatch, which enters one per delegate or virtual call from its old
   `Main`, 5,417 to 5,474 on the same tree).
   - Tests: `examples/IrExceptionTest.cs` (catch order, `leave` through nested `finally` blocks, filters before inner
     `finally` blocks across frames, rejecting, throwing and catching filters, filters over a 3,000-frame stack that
     call deep themselves, `rethrow`, exceptions replaced and caught inside `finally` blocks, abandoned dispatches
     across frames, runtime faults, catch types of generic methods, value types across a handler, a 1,000-frame
     unwind, constructors and type initializers that throw, and both directions across the old interpreter; IR-only,
     because the old interpreter runs an outer filter after the inner `finally` blocks), the existing exception
     examples, which now run on IronIR, `examples/StackGuardTest.cs` (its recursion, which has a handler, now runs on
     IronIR), the `--gc-stress` run of every example, and the translation count of `iron.ir-check`.
5. **The rest**: prefixes, `calli`, `jmp`, `tail.`, `localloc`, `cpblk`/`initblk`, typed references, `arglist`,
   synchronized methods, thread statics as available.
6. **Remove the old interpreter**: `iron_exec_instructions`, the tagged frame arguments and locals, `call_method`'s
   recursion, `token_cache.*`, the finally continuations, `byref.stack_slot`, the `--engine` option;
   `iron_stack_value_t` remains only in the internal-call ABI until the corlib's typed ABI lands. The review findings
   fixed by the rewrite are removed from their reports. An independent review precedes the performance steps.
7. **Performance**: intrinsics, superinstructions from the profile, vtable slots when the type system provides them,
   each measured and kept only if it pays.

## 15. Test plan

- **IL corner cases from C#** in `examples/`, expected output from .NET: every arithmetic and conversion kind with edge
  values (the saturating conversions and `rem` overflow of section 2.4), native-int arithmetic, compare and branch on
  each kind including NaN, byrefs to locals and arguments of every width (`ref bool`, `ref short`, `ref char`,
  `ref long`), ref locals whose target changes while a read of it is pending (`ref int r = ref x; int a = x + Bump(ref
  r);`, writes through `stind`, `stobj`, `cpblk`, `initblk` and callees), implicit coercions at every store and pass
  site of section 4.2.1 (small-integer parameters, fields, array elements and returns receiving `int32` stack values;
  the coercions C# never leaves implicit, such as `int32` into native int, through the IL assembler), value-type locals,
  arguments, returns and `this`, struct copies through `dup`, nested `finally` and `leave`, filters with inner `finally`
  (order), exceptions inside filters and finally blocks, `rethrow`, catch of generic exception types, exceptions
  crossing internal-call callbacks (a throwing comparer in `Array.Sort`), static initialization triggers, deep recursion
  (100,000 frames of a small method, a depth .NET reaches on its default main thread and IronIR reaches within the 16 MB
  default of 32-bit targets), `constrained.` calls on value and reference types (`GetType` on a generic `T`), interface
  variance, delegates (static, instance, closed over the first argument, closed over null, open instance, multicast,
  virtual through `ldvirtftn`), generic code over value and reference types, `stackalloc` (`localloc`), `fixed` (pinned
  locals), function pointers (`delegate*`) through fields, `TypedReference` with `__makeref`, `__refvalue`, `__reftype`,
  varargs with `__arglist` once `ArgIterator` exists.
- **IL that C# does not emit**, written with the IL assembler of step 1 and run on .NET for the expected output:
  `tail.` calls (constant-space recursion check), `jmp`, `ckfinite`, `cpblk`/`initblk` with `volatile.`, `no.`,
  `unaligned.`, `break`, the `int32`/native int merge of section 6.2, throws of objects that are not exceptions, and an
  invalid body for every rule of section 6.4.
- **Safety policy** (section 6.4): invalid IL raises `InvalidProgramException` before the method runs (each rule,
  expectations from .NET through the IL assembler); an object of the wrong type where the IL does not prove it reaches
  the checked form and raises `InvalidProgramException`, which .NET does not do, so these are native tests under
  `tests/` with their own expectations; verifiable code runs unchecked and correct; the translator fuzz target finds no
  crash of the translator itself (unverifiable pointer IL may crash the program it runs, as on .NET, so the fuzzer
  checks the translation, not the execution, of such bodies).
- **Multi-assembly probes**: a program compiled against one version of a library and run against another, for the
  resolution timing of section 2.4; this needs a CMake step that builds two library versions (a new test kind).
- **Both dispatch modes** run the suite (section 12.1, the `nogoto` preset), and `--gc-stress` runs every example as
  today; debug builds check every stack shape under `--gc-stress` (section 4.4). While the engines coexist, the suite
  also runs with `--engine old` and `--engine ir`.
- **32-bit and big-endian**: the `m32` preset for every step; big-endian under qemu-user as the gate of step 2, then
  for every step; m68k once its toolchain exists.
- **Benchmarks**: `iron_run_benchmarks` before and after each performance step, best of 3, Release; outputs checked
  against .NET.

## 16. Decisions from the design review

1. Filters keep the filter region and the copying call form inside filter code; the region is reserved only in methods
   that have filters, and the filter record is enumerated by the GC with the filter's shapes (sections 4.4, 9.2).
2. The `switch` fallback has its own preset, `nogoto`, inheriting `default` and running the full suite including
   `--gc-stress`; it is not merged with `m32` (section 12.1).
3. Generic code is translated per instantiation first; step 1 records IR bytes per instantiation, and frame records
   reserve a generic-context field for shared code later (sections 4.3, 7.8).
4. Polls sit on every backward transfer and every method entry; `ThreadHandOverTest` and the two-thread figures of
   perf-interpreter.md are measured again to set `IRON_EXECUTION_QUANTUM` (section 11.1).
5. `newobj` keeps moving its arguments up one slot unless a profile shows the move at 1 percent or more of the run
   (section 7.1).
