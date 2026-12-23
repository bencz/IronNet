# IronNet review: native-corlib

Scope: `src/corlib/*.c` (minus gc.c/threading.c), `include/iron/corlib.h`, `src/main.c`, the icall dispatch path in
`src/runtime/exec.c` that these depend on, and the managed `InternalCall` externs. Method: full read of the C files,
cross-check of managed externs vs the native table (metadata dump of `build/review/managed/corlib.dll`), ~120 C# probes
run on IronNet and on real .NET 8. Timing figures are from a private `-O3` build (the prebuilt `build/review` is `-g`
only). GC stress note: the host had no working stress option during this review, so stress was produced by keeping a 700
KB static array alive; above the 512 KB threshold, which did not adapt then, every allocation ran a full collection.

## 1. Summary

The native corlib is small (about 8K lines, 226 registered icalls) and defensively written against overflow, alignment
and endianness at the local level (memcpy field access, LE decoding in `InitializeArray` and metadata strings). I found
no big-endian or strict-alignment bug in these files.

It is not safe or compatible yet. Top risks:

- **Error mapping.** Icall error codes become generic exception types (`TypeLoadException` where .NET throws
  `ArgumentException`, `NotSupportedException` or `IndexOutOfRangeException`).
- **Type objects.** `System.Type` instances are raw native descriptors cast without validation; a user subclass of
  `Type` or a default handle is read as one.
- **Coverage.** Reflection has no custom attributes, binder conversions or `TargetInvocationException`. Marshal and
  Environment are a fraction of the .NET Standard 2.0 contract.

## 2. Findings

### [low] Icall binding happens on first call; receivers and hot accessors pay the general call path
- Category: performance. Status: by reading.
- Where: `exec.c` (`iron_lookup_internal_call`, `call_method`), `exec_method.c` (`iron_exec_method`).
- An internal call binds by its exact signature on its first call: `iron_internal_call_key` builds `"Type::Name(sig)"`
  from the MethodDef signature, looks it up in `ctx->internal_calls` and caches the function in
  `method->internal_call`. The resolved method is cached per token in the calling method's token cache. Later calls make
  one indirect call, with `args` pointing into the caller's evaluation stack (no copy, no GC handle, no heap walk).
- An extern with no entry is found only when called (`ironnet --verify-internal-calls` checks the whole table).
- A value-type receiver passed by reference is copied into a new heap value (`push_storage_value`) on every call.
  `String.Length`, `get_Chars` and `Array.Length` are ordinary internal calls, not interpreter intrinsics.
- Fix: bind at method creation; make those accessors intrinsics. See section 4.

### [high] Icall errors map to the wrong exception types
- Category: correctness. Status: CONFIRMED.
- Where: `exec.c` (`g_error_exceptions`, `convert_managed_call_error`). Icalls return generic `IRON_ERR_*` codes; the
  table turns each code into one exception type, and unmapped codes become `InvalidProgramException`.
- Repro (each is catchable, but as `TypeLoadException`):
  - `typeof(int).MakeArrayType(0)` (.NET: `IndexOutOfRangeException`)
  - `typeof(Nullable<>).MakeGenericType(typeof(string))` (.NET: `ArgumentException`)
  - `Array.CreateInstance(typeof(List<>), 1)` (.NET: `NotSupportedException`)
- Fix: icalls raise exact exception types (section 4). The string constructors already do it through `iron_throw_new`
  (`src/corlib/string.c`), but exceptions built from a message alone leave `ParamName` and `ActualValue` null; the
  managed validation of .NET (the VM running a static `String.Ctor` helper in place of the constructor) would remove
  that difference.

### [high] `System.Type` and handle arguments are cast to native descriptors without validation
- Category: memory-safety, hostile-input. Status: CONFIRMED.
- Where: `src/corlib/type.c:10-17` (`get_runtime_type_argument`) and every user of it;
  `reflection.c:717/733/766/890/990/1090/1136`; `marshal.c:82`; `type.c:43-70` (`GetTypeFromHandle`);
  `runtime_helpers.c:179`.
- Cause: a `Type` object is the `iron_runtime_type_t*` itself, and `System.Type` is abstract and subclassable. Only
  `Array.CreateInstance`, `MakeGenericType` and `MakeGenericMethod` call `iron_domain_is_type_descriptor`.
- Repro with `class MyType : Type {}` (it compiles against this corlib, whose `Type` declares no abstract members):
  `Marshal.SizeOf((Type)new MyType())` returns 8 and `new MyType().Name` returns `""`, read from an object that is not a
  descriptor; `IsAssignableFrom` and `GetMethods` return False and an empty array.
- Repro with handles: `Type.GetTypeFromHandle(default(RuntimeTypeHandle))` returns a non-null `Type` (.NET: null).
- Related: the reflection objects' private `_handle` field is a raw pointer that `FieldInfo.SetValue` can overwrite.
- Fix: one accessor `iron_corlib_type_argument()` that validates and throws `ArgumentException`/`NotSupportedException`.
  Decode handle structs properly (the value may be a struct holding the pointer). Target design: a managed `RuntimeType
  : Type` object holding the descriptor, so user subclasses never reach native code.

### [high] `Invoke` and `FieldInfo` semantics differ from .NET
- Category: correctness. Status: CONFIRMED against .NET 8.
- Where: `src/corlib/reflection.c:1424-1466` (argument conversion), `:1657-1661` (error return), `:1873` (init-only
  check).

| Case | IronNet | .NET |
|---|---|---|
| Target method throws | original exception | `TargetInvocationException` with inner |
| `int` passed for `long` or `double` parameter | `InvalidCastException` | widened |
| `int` passed for enum parameter | `InvalidCastException` | accepted |
| `null` for value-type parameter | `InvalidCastException` | `default(T)` |
| Wrong argument count | `ArgumentException` | `TargetParameterCountException` |
| Wrong argument type | `InvalidCastException` | `ArgumentException` |
| Null or wrong target | `NullReference` / `InvalidCast` | `TargetException` |
| Constructor of abstract class | creates instance | `MemberAccessException` |
| `SetValue` on `readonly` instance field | `InvalidOperationException` | allowed |
| `SetValue` on const | `InvalidOperationException` | `FieldAccessException` |
| `SetValue` of `short` into `int` field | `InvalidCastException` | widened |
| `GetMethod("Bar") == GetMethod("Bar")` | false (`Equals` is true) | true |
| `ParameterInfo.DefaultValue`, no default | null | `DBNull.Value` |

- Fix: binder in managed code (`CheckArguments` with widening table, enum underlying, `Type.Missing`); wrap the callee
  in `TargetInvocationException`; cache member wrappers per type so identity holds.

### [high] `ValueType.Equals` / `GetHashCode` ignore field `Equals` overrides
- Category: correctness. Status: CONFIRMED.
- Where: `src/corlib/valuetype.c:128-141` (reference fields compared by identity except strings; nested structs compared
  structurally), `:225-240` (hash uses the pointer value).
- Repro:
  - `struct Holder { Key K; }` with two `Key` instances that are `Equals`: IronNet `False`, hash differs; .NET `True`,
    same hash.
  - `struct Outer { Inner I; }` where `Inner` overrides `Equals`: IronNet `False`; .NET `True`.
  - `struct SO { object O; }` with two boxed `1`: IronNet `False`; .NET `True`.
- Effect: dictionary and hash-set keys built from such structs miss.
- Correct today: padding handling, NaN and ±0, and the bitwise path for structs with no fields.
- Fix: compute a "can compare bits" flag once per type (no references, no floats, no field type overriding `Equals`,
  tightly packed) and `memcmp` on that path; otherwise call each field's virtual `Equals`/`GetHashCode` from managed
  code. Hash is the first non-null field's hash, as in .NET.

### [medium] `Array.CreateInstance` with lower bounds or `void`
- Category: correctness. Status: CONFIRMED. Where: `src/corlib/array.c` (`CreateInstance`).
- `Array.CreateInstance(typeof(int), new[]{3}, new[]{0})` returns `Int32[*]` and `is int[]` is false; .NET returns
  `int[]` (rank 1 with a zero lower bound is an SZ array).
- `Array.CreateInstance(typeof(void), 1)` succeeds; .NET throws `NotSupportedException`.
- (`Array.Copy` widening, boxing, unboxing and same-size reinterpretation, `ArrayTypeMismatchException` and
  `SetValue` widening follow .NET: `examples/ArrayConversionTest.cs`.)

### [medium] `Type` property results differ from .NET
- Category: correctness. Status: CONFIRMED.
- Where: `src/corlib/type.c:72-147` (names), `:202-215` (`IsClass`), `:565-590` (`GetInterfaces`).

| Expression | IronNet | .NET |
|---|---|---|
| generic parameter `.Namespace` | null | declaring type's namespace |
| `IsClass` for `int[]`, `int*`, `int&`, `T` | False | True |
| `typeof(int[]).GetInterfaces().Length` | 6 | 11 |
| `typeof(int).MakeArrayType(1) == typeof(int[])` | True | False |
| `typeof(int[]).IsAssignableFrom(typeof(uint[]))` | False | True |
| generic parameter `.BaseType` | null | `Object` |
| `GenericParameterPosition` on non-parameter | `ArgumentException` | `InvalidOperationException` |

- `Type` does not derive from `MemberInfo`, and `TypeHandle`, `Assembly`, `Module`, `AssemblyQualifiedName`,
  `IsAbstract/IsSealed/IsPublic` and `GetTypeCode` are absent.
- Names follow .NET (`examples/TypeNameTest.cs`). Fix: `IsClass = !IsInterface && !IsValueType`; the array interface
  list and the array variance rules of ECMA-335 I.8.7.

### [medium] `Marshal.SizeOf` returns the managed size and accepts unmarshalable types
- Category: correctness. Status: CONFIRMED on IronNet; .NET values for `bool` and `char` are documented behaviour.
- Where: `src/corlib/marshal.c:71-98`.
- Repro: `SizeOf(typeof(bool))` gives 1 (.NET 4); `SizeOf(typeof(char))` gives 2 (.NET 1); `struct { bool; char; }`
  gives 4 (.NET 8).
- Repro: auto-layout class gives 12, `string` gives 8, `List<>` gives 24; .NET throws `ArgumentException` for all three.
- Fix: a native-layout pass (blittable check, `MarshalAs`, `Pack`, `CharSet`) producing `native_size` and field offsets,
  shared by `SizeOf`, `OffsetOf`, `StructureToPtr` and `PtrToStructure`.

### [medium] CLI host gaps
- Category: correctness, docs. Status: CONFIRMED.
- The default corlib path is relative to the working directory, not the executable.
- There is no way for managed code to set the process exit code (`Environment.ExitCode` is absent until the host
  supports it).
- On Windows `main(argc, argv)` receives ANSI arguments; `wmain` plus UTF-8 conversion is needed.

### [medium] Internal call prototypes are repeated by hand
- Category: design/duplication. Status: CONFIRMED.
- `corlib_main.c` repeats about 200 `extern` prototypes by hand; `corlib.h` declares a different, partial subset. A
  signature mismatch between a prototype and its definition cannot be diagnosed. (The table and the corlib are kept in
  step by `ironnet --verify-internal-calls`, run by CTest.)
- Fix: one `icalls.def` X-macro list generating prototypes and the table.

### [medium] Avoidable work on hot native paths
- Category: performance. Status: CONFIRMED from code; timings above.
- `iron_gc_alloc_string` looks up `"System.String"` by name on every allocation (`exec.c:7526`), though
  `domain->type_string` exists.
- `iron_gc_alloc_string_utf8` (`string.c:27-91`) mallocs a temporary UTF-16 buffer, decodes, allocates, copies and
  frees. An ASCII fast path writing straight into the new string removes one malloc and one copy for every name and
  number string.
- `Type.Name/FullName/Namespace` and the `Name` getters on `MethodInfo`, `FieldInfo`, `ParameterInfo`, `PropertyInfo`
  and `EventInfo` allocate a new string per call.
- Every reflection icall looks up the `_handle` field by name (`reflection.c`, three places).
- `InitializeArray` (`runtime_helpers.c:203-210`) converts element by element through a recursive function on
  little-endian hosts where one `memcpy` suffices.

### [low] Smaller issues
- `Object.GetHashCode` is the truncated address (`object.c:72`): the low 4 bits are always 0 (measured `hash & 15 == 0`)
  and the high bits are dropped on 64-bit. Use a mixed address or a header-stored counter.
- `iron_free(..., strlen(utf8) + 1)` passes the wrong size when the string contains U+0000 (`reflection.c`,
  `marshal.c`, `environment.c`). Harmless with malloc, wrong for a sized allocator.
- `Marshal.StringToHGlobalAnsi` truncates at an embedded NUL; `iron_corlib_pointer_argument` (`value.c`) zero-extends
  an `I32` on 64-bit.
- `icall_Environment_Exit` calls `exit()` directly: no finalizers, no thread shutdown.
- `Environment.NewLine` is `"\n"` on every platform (managed constant).
- A SHA-1 implementation sits at the top of `reflection.c` (`:11-137`); move it to a util file.

### [low] Internal-call binding and embedding gaps
- Category: correctness. Status: from reading.
- The MemberRef binding path builds its key from the TypeRef's namespace and name, while `iron_internal_call_key` uses
  the type's full name: an `InternalCall` on a nested type would pass `--verify-internal-calls` but not bind.
  `iron_corlib_verify_internal_calls` skips a MethodDef it cannot resolve instead of reporting it.
- `iron_exec_entry_point` ends the process on an unhandled exception, as the host must; an embedder has no way to get
  the exception back instead.

## 3. Missing features vs the .NET Standard 2.0 contract

- **Numbers**: formatting and parsing are managed (ported from .NET) over two native digit primitives in `floating.c`
  and `int32.c`; `Decimal` arithmetic is managed (`DecCalc`). `Enum` is managed over five small calls in `enum.c`
  that read the literal fields, the flags attribute and the bits of a boxed value, and box a value.
- **String (native side)**: `GetPinnableReference`.
- **Console**: `ReadKey`, `KeyAvailable`, colours, `IsOutputRedirected` (needs `isatty` in the platform layer).
- **Environment**: `GetEnvironmentVariable(s)`, `GetCommandLineArgs`, `CurrentDirectory` (crashes), `GetFolderPath`,
  `OSVersion`, `StackTrace`, `ProcessorCount`, `ExitCode`.
- **Reflection**
  - No custom attributes at all (`GetCustomAttributes`, `IsDefined`, `CustomAttributeData`, blob decoding). Only
    `FlagsAttribute` is detected, by constructor type name.
  - No `Activator`, `Module`, `MemberInfo.MetadataToken`, `ReflectedType`, `GetInterfaceMap`, `Type.GetType(string)`,
    assembly-qualified names, `Assembly.Load*`, `GetManifestResource*`, `GetReferencedAssemblies`.
  - No `MethodBase.GetCurrentMethod`, `GetMethodBody`, `MethodImplAttributes`, `Delegate.CreateDelegate`,
    `DynamicInvoke`.
  - No `PropertyInfo.GetValue/SetValue` in native; `Binder` and `BindingFlags.InvokeMethod` paths absent.
- **Marshal / interop**
  - No P/Invoke loader (no `dlopen`/`LoadLibrary` in `src/`).
  - `StructureToPtr`, `PtrToStructure`, `OffsetOf`, `Read*/Write*`, `Copy` for non-byte arrays.
  - `AllocCoTaskMem`, `ReAllocHGlobal`, `GetFunctionPointerForDelegate`, `GetDelegateForFunctionPointer`, `GCHandle`,
    `PtrToStringUTF8`, length-taking `PtrToString*`.
- **RuntimeHelpers**: `Equals`, `RunClassConstructor`, `GetObjectValue`, `EnsureSufficientExecutionStack`,
  `GetUninitializedObject`.
- **Array**: `long` index overloads, `ConstrainedCopy`, a native `IndexOf` fast path, `Buffer.BlockCopy`/`MemoryCopy`.

## 4. Redesign recommendations

**Keep:** the uniform `(ctx, args, argc, result)` handler signature; the memcpy-based, endian-explicit field access
style; overflow guards; the LE decoding in `InitializeArray` and `create_metadata_string`.

**Rewrite: icall binding.**
- One `src/corlib/icalls.def`: `ICALL("System.String", "get_Length", "", icall_String_get_Length)`. Generate prototypes
  and a table sorted by a precomputed 64-bit FNV-1a of `Type::Name(sig)`.
- Bind when the method is created (where `is_internal_call` is set) instead of on its first call, so an unbound extern
  is reported at load time. Startup self-check for unbound externs and unused entries.

**Rewrite: calling convention and rooting.**
- C locals: per-thread shadow stack of root frames, `IRON_GC_FRAME(thread, 3); IRON_GC_ROOT(0, array); ...
  IRON_GC_POP();`. It is a linked list of frames that the GC walks: O(1), no malloc.
- Immediate mitigation: a per-thread `no_gc_depth` raised by the icall dispatcher so allocations inside an icall never
  collect. `Invoke`, which re-enters managed code, lowers it and uses frames.

**Rewrite: error reporting.**
- `iron_throw_new(ctx, IRON_WK_ARGUMENT_OUT_OF_RANGE, "count", msg)` using a domain table of well-known exception types
  resolved once.
- Add `ArrayTypeMismatch`, `Format`, `NotSupported`, `TargetInvocation`, `TargetParameterCount`, `Target`,
  `FieldAccess`, `MemberAccess`, `MissingMethod`.
- The default case of `convert_managed_call_error` never returns a raw error to the interpreter loop.

**Rewrite: `Type` and reflection objects.**
- Managed `RuntimeType : Type` holding the descriptor pointer, one per descriptor, stored in the descriptor behind a
  strong handle.
- Native returns raw descriptor arrays; managed code builds and caches the `MemberInfo` wrappers per `RuntimeType`. This
  removes the four copy-pasted collector loops (about 450 lines), the GC hazards and the identity bug, and makes name
  strings cacheable.
- `Invoke`: managed binder and `TargetInvocationException` wrapping, with one native primitive `InvokeRaw(method,
  target, object[])` that roots through the array.

**Move to managed C#:** the `ValueType.Equals` slow path, reflection filtering and binding, `Environment` (over
`getenv`/`getcwd` primitives), Marshal logic.

**Keep native or make intrinsic:** `String.Length`/`get_Chars`/`Array.Length` as interpreter intrinsics; string
allocation and memmove/fill primitives; `Array.Copy/Clear`; `Math` (libm); `InitializeArray`; the bitwise
`ValueType.Equals` path; `Buffer.Memmove`.

**Strings:** keep host-endian UTF-16 with `[u32 length][chars][0]`; add an ASCII fast path for UTF-8 to UTF-16.

**Portability:** on Windows, wide-character console and argv; decide `Environment.NewLine` per platform. Add a
`iron_stack_value_t` accessor layer so no icall reads a union member that differs from the stored tag (today
`args[i].value.obj` is read for `PTR`/`VALUETYPE` tags in many places, which works only because the members overlap).

**Delete:** the stale half of `corlib.h`.

**Deduplicate:**
- String equality: `string.c:419` and `valuetype.c:12`.
- Integral load/store: `enum.c:19-131` and `valuetype.c:28-100`.
- `_handle` access: `reflection.c:141-161` and `:468-485`.
- Type-array marshalling: three copies.
- Generic-argument array validation: `type.c:604-628` and `reflection.c:1339-1357`.
- Constant-to-stack-value conversion: `reflection.c:1826-1832` and `:1968-1973`.
- Pointer argument decoding: `iron_corlib_pointer_argument` (`value.c`, used by `marshal.c`, `string.c` and
  `threading.c`) and `exec.c`.
- The `type == PTR ? ptr : obj` idiom, nine times.

## 5. Suggested order of work

1. Stop the crashes: handles or `no_gc_depth` around the
   reflection builders and `Invoke`; type-descriptor and handle validation; map all error codes and print unhandled
   exceptions and load errors.
2. Run the test suite under `--gc-stress` in CI to catch the remaining rooting bugs.
3. Bind icalls at method creation; add the string and array intrinsics. Re-measure.
4. Strings: ASCII fast path for UTF-8 conversions.
5. `icalls.def` with the startup self-check; register `CurrentDirectory`; delete dead entries.
6. `ValueType.Equals`/`GetHashCode` semantics; `Array.Copy`/`SetValue` conversions; `CreateInstance` SZ rule.
7. Managed `RuntimeType` and cached member wrappers; binder and `TargetInvocationException`; custom attribute decoding.
8. Marshal native layout, `StructureToPtr`/`PtrToStructure`, then the P/Invoke loader; the Environment contract gaps.
