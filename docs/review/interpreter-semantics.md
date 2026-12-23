# IronNet review: interpreter-semantics

Scope: `src/runtime/exec.c` (read fully), the run loop `iron_exec_method` in `src/runtime/exec_method.c` (it is
the other half of the interpreter), `include/iron/exec.h`, `include/iron/opcodes.h`, `src/runtime/opcode_table.c`,
`src/disasm/disasm.c`. Probes were C# programs compiled against `build/review/managed/corlib.dll`, run on
`build/review/ironnet` and, where behaviour is in question, on real .NET 8.0.32 (x64). Memory errors were confirmed with
valgrind on the prebuilt binary. Big-endian and 32-bit findings come from code reading only.

## 1. Summary

- Opcode coverage is complete (every ECMA-335 opcode has a `case`) and the integer/float core is right: a 119-line
  differential test of arithmetic, shifts, comparisons with NaN, `conv.*`, `conv.ovf.*`, checked arithmetic and div/rem
  edge cases produced identical output to .NET 8 x64. Unaligned access is safe (all loads/stores go through `memcpy`),
  IL operands are read little-endian explicitly.
- The architecture around that core is the problem. Five design choices produce most of the findings: (1) one evaluation
  stack per thread shared by all frames, so its size and the native stack bound the recursion depth; (2) virtual
  dispatch by method *name* at every `callvirt` instead of vtable slots; (3) exception state kept in one thread-global
  variable and a single-pass, frame-by-frame unwinder; (4) value types on the stack/locals are individual GC heap
  objects; (5) one C recursion (`iron_exec_method` -> `iron_exec_instructions` -> `call_method`) per managed call, with
  operands popped into C locals before allocating.
- Top risks: wrong method called for `new`/private/hidden methods, static constructors not run, wrong results for
  native-int arithmetic.
- My recommendation is a rewrite of the execution core (frame layout, dispatch, EH, call path), keeping the per-opcode
  arithmetic/conversion code and the helper predicates. Details in section 4.

## 2. Findings

### [high] Virtual and interface dispatch is a name-and-signature search, not method tables
- Category: correctness, design. Status: CONFIRMED.
- `exec.c` (`find_virtual_implementation`), used by `callvirt` and `ldvirtftn`.
- The search walks from the runtime type towards the base: a MethodImpl first, then a virtual method with the
  contract's name and parameter types. It follows these slot rules: only virtual methods implement or override
  (II.10.3.2, II.12.2), so a non-virtual or private method of the same name never takes over a base virtual or a base's
  explicit interface implementation; explicit implementations are found only through their MethodImpl rows, so one of
  another interface with the same member name never matches; a newslot method (C# `new virtual`) and every override
  below it belong to a new slot, so a call through the base class does not reach them
  (`examples/NonVirtualHidingTest.cs`). For an interface method the search starts at the nearest class that lists the
  interface itself (II.12.2: it maps the interface), and the method found there is then dispatched as a class virtual
  on the object, so an override of that slot applies and a newslot method below the mapping class does not
  (`examples/InterfaceSlotTest.cs`, `examples/MethodTableTest.cs`).
- A class method called on an object outside that class's hierarchy still binds by name and signature, non-virtual
  methods included: `System.Type` objects reached through `MemberInfo` (netstandard binaries) rely on it until `Type`
  derives from `MemberInfo`.
- Remaining: the loader now builds method tables and interface maps (`iron_type_load_method_table`,
  `iron_type_find_implementation` in `method_table.c`), but `callvirt` does not use them yet; the name search applies
  no accessibility checks (II.10.3.3, a `strict` virtual) and no most-specific default interface method resolution,
  and the first call per (type, method) pays the search.
- Interface variance (II.9.11) works for calls: when the object's type does not implement the called interface
  instance itself, `find_virtual_implementation` maps the call to the same method of a variant-compatible instance it
  implements (`variant_interface_method`), so `IEnumerable<object>` over a `List<string>` and an `IComparer<object>`
  used as `IComparer<string>` dispatch as in .NET (`examples/VarianceDispatchTest.cs`). Delegate variance works.
- The search compares strings over the methods of every type in the hierarchy plus `iron_method_load_signature`; it
  runs once per (type, method) pair, and the result is cached in the type's `dispatch_cache`.
- Fix: build vtables and interface maps at type load following ECMA-335 II.10.3 and II.12.2 (slot reuse vs `newslot`,
  MethodImpl, variance-aware interface lookup); `callvirt` becomes an indexed load. Delete
  `find_virtual_implementation`.

### [critical] Type initializers do not run on static method calls or `newobj`
- Category: correctness. Status: CONFIRMED.
- `statics.c` (`iron_type_init_static`); the only triggers in the interpreter are `ldsfld/ldsflda/stsfld` (`exec.c`;
  `stsfld` keeps the value to store on the evaluation stack, rooted, while the initializer runs, as
  `examples/StaticInitStoreTest.cs` checks). `call_method` (`exec.c`) never triggers it.
- Scenarios:
  - `class A { static A() { Console.WriteLine("A.cctor"); } public static void M() {...} }`: `A.M()` and `new B()` never
    print the cctor line. .NET runs the cctor first (ECMA-335 I.8.9.5: first access to any static member or first
    instance constructor, for types without `beforefieldinit`).
- A thread that reaches a type whose initializer another thread is running waits for it, and a failed initializer is
  latched as one `TypeInitializationException` rethrown on every later access (threading-platform.md;
  `examples/TypeInitWaitTest.cs`, `examples/TypeInitFailureTest.cs`).
- Fix: triggers on `call`/`newobj`/static field access for precise types. Place the check at IL pre-decode time so
  initialized types pay nothing.

### [medium] One execution lock serializes every thread
- Category: concurrency (caused by the run loop). Status: CONFIRMED by code reading.
- `iron_exec_method` (`exec_method.c`) runs a frame in batches of `IRON_EXECUTION_QUANTUM` (4,096) instructions
  (`iron_exec_instructions`) under one mutex and calls `iron_exec_yield_execution` after each batch, in every frame;
  that hands the lock to a waiting thread. `examples/ThreadHandOverTest.cs` has two threads hand over 200 times, also
  while one spins inside a called method. Blocking internal calls (sleep, join, monitor waits, console reads) release
  it around their wait.
- Threads never run IL in parallel, so this cannot meet the "real threads" goal.
- Fix: remove the lock from the instruction loop. Run threads concurrently and stop them for GC with a safepoint poll at
  loop back-edges, calls and allocation.

### [high] Native-int values tagged `IRON_VAL_PTR` are mishandled by most arithmetic opcodes
- Category: correctness. Status: CONFIRMED.
- `read_storage_element` gives `IRON_VAL_PTR` for `native int`/pointer fields, `ldind.i`, pointer-typed storage
  (`exec.c`), while `conv.i/conv.u` give I64/I32 and `ldelem.i` gives I64. The arithmetic cases of
  `iron_exec_instructions` only test for I32/I64/F64 and fall through to the `float` or 32-bit branch: `mul`, `div`,
  `div.un`, `rem`, `and/or/xor`, `shl/shr/shr.un`, `neg`, `not`, `conv.r4/r8`.
- Scenario with `static nint sn = 6, big = (nint)0x100000000;` (IronNet / expected): `sn * sn` 0 / 36; `big & big` 0 /
  4294967296; `big | sn` 6 / 4294967302; `~big` -1 / -4294967297; `-sn` 0 / -6; `big << 1` 0 / 8589934592; `big >> 1` 0
  / 2147483648; `(double)big` 0 / 4294967296. Mixed operations work only because the other operand went through `conv.i`
  and became I64.
- 32-bit targets (PLAUSIBLE, code reading): `stack_value_to_i64` (`exec.c`) zero-extends PTR, so signed
  comparisons of a negative `nint` loaded from a field are wrong.
- Fix: have exactly one stack representation for native int (I64 on 64-bit, I32 on 32-bit); keep a separate tag only for
  values the GC must treat as interior pointers.

### [high] `constrained. callvirt` of a non-virtual method on a value type does not box
- Category: correctness. Status: CONFIRMED.
- `exec.c`, the `callvirt` case: boxing only happens when `requires_virtual_dispatch` is true.
- Scenario: `static Type GenType<T>(T t) => t.GetType();` with `T = int`. Roslyn emits `ldarga; constrained. !!T;
  callvirt Object::GetType`. IronNet passes the byref as `this` to the icall and throws `InvalidCastException: Object
  reference is not managed by this execution domain`. .NET returns `System.Int32`.
- Fix: follow ECMA-335 III.2.1 literally: value type that implements the method -> pass the pointer; otherwise box,
  regardless of the virtual flag.

### [high] Storing a reference performs a runtime type check, which rejects valid stores
- Category: correctness. Status: CONFIRMED.
- `store_storage_value` (`exec.c`), reached from `stfld`, `stsfld`, `stelem` and `stelem.ref`.
- `static IList<object> f1; f1 = new string[1];` (a valid implicit conversion) fails, because the assignability test
  does not know array-to-generic-interface variance; `string[] is IList<object>` is also `False` (.NET: `True`). The
  failure surfaces as `InvalidProgramException`.
- Field stores need no check in valid IL; it costs a hierarchy walk per `stfld`. Only `stelem.ref` needs one (it raises
  `ArrayTypeMismatchException`, as .NET does).

### [high] Exception handling is single-pass: `finally` blocks run before outer filters
- Category: correctness. Status: CONFIRMED.
- `exec_method.c` (`iron_exec_method`, after a batch ends with an exception), `exec.c` (`iron_find_exception_handler`).
  Each frame searches only its own clauses; an unhandled exception returns
  `IRON_ERR_EXCEPTION` up the C stack, so inner frames are gone before an outer filter runs.
- Scenario: `Inner() { state = 1; try { throw ...; } finally { state = 0; } }` called under `catch (Exception) when
  (CheckState())`: the filter sees `state=0` (.NET: 1). Output order "inner finally, filter" instead of "filter, inner
  finally".
- Also `exception_matches_catch` resolves the catch token with `iron_type_resolve_token` only (`exec.c`): `catch
  (MyEx<int>)` or a catch of `MyEx<T>` in a generic method cannot be resolved (TypeSpec), logs "Cannot resolve exception
  handler type token" and the exception goes unhandled. CONFIRMED.
- What works: nested `leave` through several finallys, exception inside finally replacing the pending one, exception
  inside a filter treated as `false`, catch inside finally, `fault` clauses.
- Fix: two-pass unwinding over an explicit interpreter frame chain (4.4).

### [high] Recursion depth is bounded by the native stack; `tail.` is ignored
- Category: correctness, missing-feature. Status: CONFIRMED.
- Each managed call nests three C functions (`iron_exec_method`, `iron_exec_instructions`, `call_method`), so the depth
  is bounded by the native stack: a one-argument recursive method stops between 3,000 and 3,600 frames in a Release
  build on an 8 MB stack, and far earlier in Debug and ASan builds.
- The depth is also bounded by the thread's evaluation stack (`IRON_EVAL_STACK_CAPACITY`, 16,384 slots), which all
  frames share: a call's arguments stay on it until the call returns, and `ensure_call_stack_space` (`exec_method.c`)
  requires the callee's `max_stack` slots to be free. A six-argument recursive method stops between 2,300 and 2,400
  frames (Release).
- Running out ends the process with `Stack overflow.`, as .NET does, but .NET reaches more than 200,000 frames.
  `tail_prefix` is set and never read, so F# code that relies on `tail.` for loops overflows.
- Fix: managed calls must not recurse on the C stack (4.3); then `tail.` becomes a frame replacement.

### [high] Sub-int32 locals and arguments break on big-endian when their address is taken
- Category: portability/endianness. Status: PLAUSIBLE (code reading; no BE target here).
- Locals are stored as widened 32-bit stack values. `ldloca` yields `&slot->value` (`iron_stack_push_slot_byref`,
  `exec.c`). Stores through the byref use the slot (`store_stack_slot_element`), but loads read raw bytes at that
  address: the `ldind.*` cases, value-type receivers for icalls (`call_method`), `mkrefany`.
- Scenario on BE: `static void Bump(ref short s) { s++; }` reads the two most significant bytes of the int32 slot; `bool
  b; b.ToString()` reads the top byte and reports `False`.
- Related, same cause: generic `ldelem/stelem/ldelema` and `newarr` take the index/length as `value.i32` (their cases in
  `exec.c`) even when it is a 64-bit native int; on BE that is the high half.
- Fix: keep locals/arguments in their in-memory layout (typed homes) so a byref is an ordinary pointer; widen on
  `ldloc`, narrow on `stloc`. This also removes the `byref.stack_slot` side channel and its special cases.

### [medium] 64-bit array index or length is truncated to 32 bits
- Category: correctness. Status: CONFIRMED.
- The `newarr` case, `iron_stack_pop_i32` (`exec.c`) used by `ldelem.*`/`stelem.*`, and the `value.i32` reads listed
  above.
- Scenario with `long big = 0x100000001`: `a[big]` returns `a[1]`, `g.Set(big, 5)` writes element 1, `new byte[big]`
  creates a 1-element array. .NET throws `IndexOutOfRangeException` / `OverflowException`.

### [medium] Unboxing ignores enum/underlying-type equivalence
- Category: correctness. Status: CONFIRMED. `exec.c`, the `unbox` case.
- `object o = 5; var e = (E4)o;` and `object o2 = E4.X; int i = (int)o2;` both throw `InvalidCastException`; .NET
  returns 5 for both. Same family: `int[]` to `uint[]` and `E[]` to `int[]` casts fail (`isinst` gives `False`, .NET
  `True`).

### [medium] Internal failures surface as a generic `InvalidProgramException`
- Category: correctness. Status: CONFIRMED.
- Unresolved method, field and type tokens raise `MissingMethodException`, `MissingFieldException` and
  `TypeLoadException`, and a failed array allocation raises `OutOfMemoryException`. Every other instruction failure (a
  failed box or store, malformed IL, an operation the interpreter does not support) becomes `InvalidProgramException`
  in the run loop, where .NET would raise a specific exception or succeed.
- The member names in `MissingMethodException` messages omit .NET's return type and parameter list.

### [low] `ldstr` pushes `null` when its literal cannot be created
- Category: correctness. Status: CONFIRMED by code reading. `exec.c` (the `ldstr` case).
- Literals are interned (III.4.16): the first execution creates the string, interns it in the context's table
  (`iron_exec_intern_string`, which roots it) and caches it per method by token, so `object.ReferenceEquals("abc",
  "abc")` is `True` as on .NET. A user-string lookup or allocation failure still pushes `null` silently instead of
  raising `OutOfMemoryException` or `BadImageFormatException`.

### [medium] Function pointers lose their identity once stored in a field; `calli` then fails
- Category: correctness. Status: CONFIRMED. `exec.c`, the `calli` case and `read_storage_element`.
- `Holder.fp = &Twice; Holder.fp(21)` (static `delegate*<int,int>` field) dies with "calli requires a managed function
  pointer produced by ldftn". The same code with a local works, because locals keep the dynamic tag. Any round trip
  through a field, array, `IntPtr` or `conv.i` loses the `METHOD_PTR` tag. `calli` also only compares parameter counts
  and has no unmanaged path.

### [medium] `ldtoken` cannot resolve a method MemberRef
- Category: correctness. Status: CONFIRMED by code reading. `exec.c` (the `ldtoken` case).
- The `FIELD || MEMBER_REF` branch is tested before the method branch, and `resolve_runtime_field` (`exec.c`) only
  finds fields, so a method MemberRef ends as "Cannot resolve runtime handle token". Affects
  `MethodBase.GetMethodFromHandle` patterns (expression trees, some compiler-generated code). Fix: decide field vs
  method from the MemberRef signature's first byte (0x06 = field).

### [medium] Varargs are not usable end to end
- Category: missing-feature. Status: CONFIRMED.
- `arglist` exists (`exec.c`) but `call_method` passes exactly `method->param_count` arguments
  and the call-site MemberRef with a sentinel signature does not resolve ("Cannot resolve call target token").
  `ArgIterator` is absent from the corlib. `mkrefany/refanyval/refanytype` work.

### [low] Instance field access searches the object's type on every execution
- Category: performance (noted in passing). Status: CONFIRMED by code reading.
- `ldfld`, `ldflda` and `stfld` call `bind_runtime_field` (`exec.c`) on every execution: a walk over the
  fields of the object's type and its bases, comparing tokens, to find the field of the runtime type.
- The call path itself caches what it looks up: the resolved token per method (`token_cache`), the call kind
  (`method->call_flags`), the bound internal call (`method->internal_call`) and the virtual implementation per type and
  method (`dispatch_cache`). Arguments stay on the caller's evaluation stack and are copied into the callee's frame in
  the thread's frame arena. A byref or pointer argument still costs one walk of the object list in every collection
  that runs during the call (gc-memory.md, C2).

### [medium] Every value-type local, load and `newobj` is a separate GC allocation
- Category: performance, design. Status: CONFIRMED by code reading.
- `exec.c` (`store_stack_slot_value`, `push_stack_value_copy`), `exec_method.c` (`enter_method_frame`). A struct local
  is a heap box allocated at frame entry; `ldloc`, `dup`, `ldfld`, `ldelem`, `ldobj` and `newobj` of a struct each
  allocate another. `acc = acc + a` on a
  3-double struct costs about five GC objects per iteration. It is also the reason finding 5 exists.

### [low] Float-to-integer conversions rely on C undefined behaviour
- Category: portability. Status: CONFIRMED by code reading. `exec.c`, the `conv.*` cases.
- `(iron_i32)val1.value.f64` etc. are undefined for NaN and out-of-range values. On x86-64 the results match .NET 8 x64
  (`(int)NaN == int.MinValue`), but ARM64, RISC-V, wasm and an optimizing compiler may differ. `conv.u` from float32
  goes through `(iron_i32)` first, unlike the float64 path. .NET 10 x64 saturates (measured: NaN gives 0, `(int)1e20`
  gives `Int32.MaxValue`, `(uint)-5.0` gives 0, and the 8- and 16-bit targets saturate to `int32` before truncating).
  Fix: explicit range tests with those results; design/ironir.md, section 6.5. `conv.ovf.*` is already written
  safely.

### [low] `rem` of MinValue by -1 returns 0
- Status: CONFIRMED. `exec.c`, the `rem` case. .NET 10 on x64 throws `OverflowException` for `int` and `long`
  (measured); ECMA-335 III.3.55 allows either. IronIR throws, as .NET does (design/ironir.md, section 2.4).

### [low] Operand bytes are read without bounds checks
- Category: hostile-input. Status: CONFIRMED by code reading.
- Only `ldarg/ldloc` long forms, `switch` and `leave` check the remaining code size. `ldc.*`, branches, tokens
  (all `iron_read_u32_le(code + ip)` sites of `exec.c`) and `iron_opcode_decode` for a trailing `0xFE`
  (`opcode_table.c`) read up to 8 bytes past the method body. Branch targets are validated only by the `ip >=
  code_size` test of the next instruction, so a branch may land inside an instruction. A one-time validation pass (4.1)
  removes all per-instruction checks.

### [low] Prefix state lives in the frame and survives early returns
- Status: CONFIRMED by code reading. The prefix state is cleared after the instruction that follows the prefix
  (`frame->prefix_pending`, at the end of `iron_exec_instructions`), which most `return IRON_INTERP_EXCEPTION` paths
  skip, so a prefixed instruction that throws leaves its prefix set for the first instruction of the handler.
  `volatile.` is honoured only by `cpblk/initblk`; `readonly.` only by `ldelema` (which otherwise checks the exact
  element type of reference arrays, III.4.9); `unaligned.` is parsed and unused (harmless: accesses through pointers
  use `memcpy`).

### [low] Smaller items
- `break` opcode returns `IRON_INTERP_BREAK`, which the run loop treats as a fatal error (`exec.c`, the `break`
  case; `exec_method.c`, `iron_exec_method`).
- `jmp` is a nested call followed by return (`exec.c`, the `jmp` case): correct result, but grows the C stack.
- `box` of a reference type runs an assignability check and may throw `InvalidCastException` (`exec.c`, the `box`
  case); ECMA says it is a no-op.
- `ckfinite` on a non-float throws instead of being invalid IL; `conv.r.un` on a float reinterprets the bits
  (`exec.c`). Invalid IL only.
- Disassembler (`disasm.c:88-196`): no case for `IRON_OP_F32/F64`, so everything after `ldc.r4/ldc.r8` is decoded from
  the operand bytes (CONFIRMED: `ldc.r8` followed by a run of `nop` and a bogus `br IL_4269255D`); short variable
  indices and `unaligned.` operands print as signed; `switch` prints no targets and `ip += 4 + n * 4` can wrap on
  hostile input; `code[ip+3] << 24` shifts into the sign bit.

## 3. Missing features (ECMA-335 III / runtime contract)

- Calls: real tail calls (`tail.`); varargs call sites and `ArgIterator`; unmanaged `calli` and P/Invoke (no loader for
  native libraries anywhere in `src`); `constrained. call` for static virtual members.
- Dispatch: vtables, `newslot`, MethodImpl-accurate interface maps, array `IList<T>` variance, enum/integral array
  compatibility.
- Exceptions: two-pass unwinding; TypeSpec catch types; stack traces.
- Statics: precise vs `beforefieldinit` trigger rules, `[ThreadStatic]` (attribute missing from corlib, no per-thread
  storage in `iron_field_get_address`).
- Type signatures in `resolve_type_signature_at_depth` (`exec.c`): custom modifiers (`cmod_reqd/opt`), `FNPTR`,
  `PINNED`, `SENTINEL` are not parsed, so a TypeSpec containing them fails.
- Verification: none. No stack-depth, type or branch-target validation; malformed IL corrupts memory.
- `volatile.` semantics once threads really run in parallel; `ldfld` on a static field.

## 4. Redesign recommendations

Keep: the arithmetic, comparison, shift, `conv.*` and `conv.ovf.*` bodies (they pass the differential test),
`checked_convert_integer` and the checked add/sub/mul helpers, the finally-continuation idea for `leave`, the opcode
table, the explicit little-endian IL readers, the `memcpy`-based field access. Rewrite: frame and stack layout,
instruction decoding, the call path, virtual dispatch, exception unwinding, type initialization. Delete:
`find_virtual_implementation` and the array-interface bridge-by-name lookup, the `byref.stack_slot` mechanism, the
execution lock.

### 4.1 Pre-decode IL once per method
On first call, translate the body into an internal instruction array (16-bit opcodes plus inline operands) in a single
pass that also validates it:
- resolve every token once and embed the pointer (`iron_runtime_method_t*`, field offset, type pointer, interned string
  object); for generic code shared between instantiations keep an index into a per-instantiation table;
- track the static type of each stack slot (I4/I8/R4/R8/native int/object/byref/value type of size n) and emit
  type-specialized opcodes (`ADD_I4`, `ADD_I8`, `ADD_R8`, `LDFLD_I4`, `LDFLD_VT`). This removes run-time tags and the
  whole class of "PTR fell into the float branch" bugs, and makes native int width a translate-time decision (correct on
  32-bit);
- compute `max_stack`, check stack depth at joins, check branch targets land on instruction boundaries, check operand
  bounds. After this pass the loop needs no checks;
- fold prefixes into the following instruction (`CALLVIRT_CONSTRAINED_BOX`, `LDELEMA_READONLY`) so no prefix state
  exists at run time;
- place class-init checks and rewrite them to the unchecked form after the first execution. Dispatch with computed goto
  where the compiler supports it (`#if defined(__GNUC__)`), `switch` otherwise; both are C99-compatible behind one
  macro.

### 4.2 Frame and stack layout
One contiguous, growable-by-segment stack per thread of 8-byte slots. A frame is `[header][args][locals][eval stack of
max_stack slots]`, bump-allocated at call and released at return; one capacity check per call covers arguments, locals
and the evaluation area.
- Arguments are passed by overlapping the caller's outgoing stack slots with the callee's argument area: no copies, no
  `malloc`.
- Value types live inline, occupying `ceil(size/8)` slots, in their real field layout. Locals and arguments are stored
  in memory layout ("homes"), so `ldloca/ldarga` produce plain pointers; this is the fix for big-endian and
  strict-alignment targets (slots are 8-byte aligned; wider alignment needs are rare and can be handled by padding).
- GC roots: the translator emits a per-method slot map for args/locals (object, byref, or value-type-with-refs
  descriptor); the evaluation area is scanned with the static type information at safepoints, or conservatively for
  interior pointers only. Because operands stay on the stack until the instruction completes, the pop-then-allocate bug
  class disappears.

### 4.3 Calls without C recursion
Managed-to-managed `call/callvirt/newobj` push an interpreter frame and continue in the same C loop; `ret` pops it. C
recursion remains only for runtime-initiated calls (cctor, finalizer, delegate invoke from native code, reflection
invoke). Consequences: depth limited by the managed stack size, a clean `StackOverflowException`, `tail.` implemented by
reusing the frame, `jmp` likewise, and exception unwinding can see all frames.

### 4.4 Exceptions
Keep per-method clause tables; store in each frame the IP and, per active catch clause, the caught exception object (for
`rethrow`). On throw: pass 1 walks interpreter frames from the throw point, evaluating typed clauses and running filters
(as a nested interpreter activation above the faulting frame, as ECMA-335 I.12.4.2.5 describes) until a handler is
found; pass 2 unwinds to it, running `finally/fault` handlers. Unhandled after pass 1: report and terminate before any
finally runs, like the CLR. Native-to-managed boundaries stop the walk and convert to an error return.

### 4.5 Dispatch tables
At type load build the vtable (slot inherited, `newslot` appends, `override` replaces, MethodImpl redirects) and an
interface map `{interface type -> array of method pointers}`. `callvirt` on a class method is `obj->type->vtable[slot]`.
Interface calls use a small per-call-site inline cache (`type -> target`) in the pre-decoded instruction, backed by the
interface map; variance and array interfaces are resolved when the map is queried, once per (type, interface) pair.
Delegates store the resolved method pointer plus a small "invoke kind" enum instead of comparing names at call time.

### 4.6 Threads and GC interaction
No lock in the loop. A global "suspend requested" flag polled at back-edges, calls and allocations; threads park at the
poll; blocking icalls mark themselves as in a GC-safe region. `volatile.` then needs real acquire/release barriers.

## 5. Suggested order of work

1. Type initialization: triggers on `call`/`newobj`.
2. Vtables and interface maps; delete name-based dispatch. Make `ldelema` raise `ArrayTypeMismatchException`; drop the
   type check from field stores.
3. Single native-int representation; `constrained.` boxing rule; enum/underlying unbox equivalence; 64-bit index/length
   checks; `ldtoken` MemberRef; function-pointer identity.
4. Pre-decode pass with validation and token resolution (4.1), then the new frame layout with inline value types (4.2).
5. Non-recursive calls, `tail.`, stack-overflow detection (4.3), then two-pass exception handling (4.4).
6. Remove the execution lock; safepoints (4.6). Re-test everything on a 32-bit build and, when a sysroot is available,
   on a big-endian target.
7. Convert the remaining fatal `IRON_INTERP_ERROR` paths into managed exceptions; fix the disassembler operand table.

A regression suite should come with step 1: the probes used here (rethrow, hide-by-name, cctor order, filter order,
native-int arithmetic, constrained `GetType`, variance, deep recursion, 64-bit indices) are each a few lines of C# with
a known .NET answer.
