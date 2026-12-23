# IronNet review: type-system

Scope: the type loader under `src/runtime` (the files that share `src/runtime/loader.h`), `include/iron/runtime.h`,
`forward.h`, `src/iron.c`, and the resolution and dispatch paths of `src/runtime/exec.c` that consume it (plus the two
places in `src/gc/gc.c` that read type metadata). The findings came from code reading and about 25 C# probes run on
IronNet and real .NET; the ones fixed since are removed, and section 2 maps the code as it is now.

## 1. Summary

- **Identity is structural.** A generic instance, array, pointer or byref is one descriptor per structure: definition
  or element pointer plus argument pointers (`constructed_types.c`). Names are built only for reflection and messages
  (`iron_type_append_name`).
- **Types load in levels** (`iron_load_level_t`): identity, hierarchy, complete, with failures latched. Self-referential
  constraints (CRTP) and types whose statics contain each other load.
- **Method tables exist in the loader** (`method_table.c`, II.10.3 and II.12.2), but `callvirt` in `exec.c` still
  searches implementations by name; the switch to `iron_type_find_implementation` is the next step of the execution
  core.
- **Static constructors** run only on static field access. `[ThreadStatic]` is ignored.
- **No assembly binding.** Only the corlib and the main program are ever loaded; AssemblyRef, ExportedType, ModuleRef
  and File are never read.
- **Thread safety** rests on the global execution lock; the loader has no lock or publication protocol of its own.

## 2. Code map

| File | Contents |
| --- | --- |
| `domain.c` | Domain creation and teardown, the assembly list, `iron_domain_find_type` (by full name, cached in `type_cache`), the descriptor registry (`iron_domain_is_type_descriptor`), the execution context binding |
| `assembly.c` | Assembly load from a file or memory, release, `iron_assembly_find_type`, entry point |
| `type_loader.c` | TypeDef loading by level (`load_type_definition`), TypeRef resolution (cached per row), interfaces, nested and enclosing types, properties and events lists, inheritance and nesting cycle checks |
| `well_known.c` | The corlib types the VM knows by identity (`iron_well_known_type_t`), recognized once when their TypeDef loads from the corlib |
| `constructed_types.c` | The table of constructed types (structural keys), arrays, pointers and byrefs, release of constructed types |
| `generics.c` | Generic parameters, constraint checks, instantiation of types (`iron_type_make_generic`) and methods (`iron_method_make_generic`) |
| `signature.c` | Signature reading, skipping and matching (II.23.2), resolution of signature types and TypeSpecs in a generic context |
| `methods.c` | MethodDef and MemberRef resolution, signatures, parameters and their defaults, local signatures, bodies |
| `fields.c` | Field resolution, signatures, constants, RVA data, `iron_type_find_instance_field` |
| `properties.c` | Property and event resolution and signatures |
| `method_table.c` | Method tables, interface maps, `iron_type_find_implementation`, MethodImpl lookup |
| `type_relations.c` | Assignability (I.8.7), variance, array-element compatibility, `Nullable<T>` |
| `type_names.c` | `iron_type_append_name`: names as `Type.ToString` and cast messages write them |
| `layout.c` | Instance layout (sequential, explicit, packing, `ClassSize`) |
| `statics.c` | Static field storage, `iron_field_get_address`, type initializers (`iron_type_init_static`) |
| `exec_method.c` | `iron_exec_method` and its frame setup (execution core) |

### Identity

`domain->constructed_types` maps `{base, args, arg_count, shape}` to the one descriptor of that structure: `base` is the
generic definition or the element type, `shape` the element type of the construction (`GENERICINST`, `SZARRAY`,
`ARRAY` with its rank, `PTR`, `BYREF`). The vector, pointer and byref types of a type are also cached on it
(`szarray_type`, `pointer_type`, `byref_type`), so the common constructions need no hashing. A generic instance has
its definition's `name` and `namespace_` and no `full_name`; arrays, pointers and byrefs have neither. TypeDefs keep
their `full_name` (`Namespace.Name`, `Outer+Inner`), which `iron_domain_find_type` matches. The table owns every
constructed type; the GC marks the statics of generic instances through it.

### Load levels

A TypeDef loads in `load_type_definition`:

1. `IRON_LOAD_IDENTITY`: row, names, generic parameters, enclosing type, full name, well-known recognition.
2. `IRON_LOAD_HIERARCHY`: kind, base type and interfaces. A TypeSpec base or interface resolves over the type's own
   generic parameters (`class E<U> : Gen<U[]>`, `IEquatable<E<U>>`). A base that does not resolve, or an inheritance or
   nesting cycle (II.9.1), fails the load.
3. `IRON_LOAD_COMPLETE`: fields, ClassLayout and FieldLayout, instance layout, methods, properties, events, nested
   types.

`loading` is set while a level loads; a type named again meanwhile (a field, a signature, a constraint) is returned at
the level it has. A failure sets `IRON_LOAD_FAILED`: the descriptor stays published and owned, and every later
resolution returns NULL (the instruction that needed it raises `TypeLoadException`, `MissingMethodException` or
`MissingFieldException`). A type that closed a cycle fails with every type of its assembly that linked to it as base or
enclosing type (`abandon_cyclic_type`).

A generic instance is published at `IRON_LOAD_IDENTITY` before anything else, so a constraint or signature that names
it while it loads finds it. Its constraints (II.10.1.7) are checked once every argument has reached
`IRON_LOAD_HIERARCHY`; until then the check waits for the next use (`constraints_pending`). Its members are cloned once
its definition has loaded (`complete_generic_instance`); an instance named while its definition loads (a field of type
`Node<int>` in `Node<T>`) gets them at its next lookup or layout. A violation or a failed clone latches the instance as
failed.

An instance layout is final when every base and value-type field type it reads had a final layout
(`layout_is_final`); otherwise `layout_computed` stays false and the layout is computed again at the next allocation
(`gc.c`) and by every layout that reads it. Static storage is laid out at the first static field access.

### Well-known types

`iron_type_is_well_known(type, id)` compares one byte. The corlib is the first assembly loaded into the domain
(`domain->corlib`); only its types are recognized. `iron_domain_well_known_type(domain, id)` loads a well-known type on
first request, `iron_domain_primitive_type(domain, element_type)` gives the type an element type names in a
signature, and `iron_type_is_array_generic_interface` tells the generic interfaces a vector implements.

### Method tables and interface maps

`iron_type_load_method_table` builds, once per type and after its base and interfaces:

- the vtable (II.10.3): a copy of the base's slots; each virtual method without `newslot` overrides the most derived
  inherited slot whose declaring or current method has its name and signature (generic method parameters compared by
  position, custom modifiers ignored), and with it every slot that method fills (II.10.3.4); `strict` methods override
  only accessible ones (II.10.3.3); overriding a `final` method fails the table; other virtual methods add a slot. Then
  the MethodImpl rows whose declaration is a base class method put their body in that slot.
- the interface map (II.12.2): every interface of the type and of its bases, each once, with the implementation of each
  interface method for this exact type: walking from the type to its bases, the first class with a MethodImpl for the
  method, or that lists the interface and has a public virtual method of its name and signature, gives a slot, and the
  type's method in that slot is the implementation, so overrides in derived classes apply. Without one, the most
  specific default implementation among the type's interfaces is used, or none when two are equally specific.

A method's `slot` is its vtable index, or its position in its interface. `iron_type_find_implementation(type, method)`
returns the method a `callvirt` runs (the contract is in `runtime.h`); a generic method instance is resolved through
its definition and instantiated again. Arrays get the method table of `System.Array`; the generic interfaces of vectors
are left to the array bridges of `exec.c`. `tests/test_type_system.c` checks the answers against
`examples/MethodTableTest.cs`, whose expected output comes from .NET. Default interface methods are implemented but not
tested: the corlib does not declare `RuntimeFeature.DefaultImplementationsOfInterfaces`, so C# does not compile them.

## 3. Findings

### [critical] Virtual and interface dispatch is still a name search in the interpreter
- Category: correctness. Status: CONFIRMED (`examples/MethodTableTest.cs`, a known failure until the switch).
- Where: `exec.c` (`find_virtual_implementation`, `search_implementation`, `variant_interface_method`). It walks from
  the runtime type up the bases comparing names and parameter types, with rules for newslot, final and explicit
  implementations. `class TwoBase : IA { string IA.Foo() }`, `class TwoDerived : TwoBase, IB { string IB.Foo() }`:
  `((IA)d).Foo()` runs `IB.Foo`; .NET runs `IA.Foo`.
- Fix: `callvirt` and `ldvirtftn` through `iron_type_find_implementation` (slot dispatch for class methods, the
  interface map for interface methods), keeping the per-type cache; then delete the name search.

### [low] The `Nullable<T>` shortcut
- `iron_type_is_assignable_to` accepts `T` for `Nullable<T>` everywhere, not only in `isinst`/`unbox`
  (`type_relations.c`).

### [high] Static constructor semantics
- Category: correctness. Status: CONFIRMED (P1, P19).
- Where: `statics.c` (`iron_type_init_static`); the only triggers are the static field accesses in `exec.c` and one
  reflection path.
- Scenarios:
  - A type without `beforefieldinit` (explicit `static A()`): `A.M()` and `new A()` do not run the initializer. .NET
    prints `A.cctor` first; IronNet never prints it.
  - `[ThreadStatic]` is ignored and `ThreadStaticAttribute` is missing from corlib. A binary built against the .NET
    references prints `42 main 7` where .NET prints `0 null 42`.
- Another thread that reaches the type while its initializer runs waits for it, unless that would close a cycle of
  waiting threads (`type_init_wait_would_deadlock`, II.10.5.3.3); the wait is a yield loop. A failed initializer is
  latched: every later access rethrows the same `TypeInitializationException` (threading-platform.md).
- Fix: section 5.4.

### [high] No assembly binding; TypeRef scope is ignored
- Category: missing-feature, correctness. Status: CONFIRMED (M1).
- Where: `type_loader.c` (`resolve_type_ref_uncached`) resolves every non-nested TypeRef by namespace and name across
  all loaded assemblies in load order, through `iron_assembly_find_type` (`assembly.c`). `src/main.c` loads corlib and
  the exe and nothing else. `IRON_TABLE_ASSEMBLY_REF`, `EXPORTED_TYPE`, `MODULE_REF` and `FILE` are never read in
  `src/runtime`. `-L`, `assembly_paths` and `load_callback` are stored and never used.
- Scenario: `M1.exe` referencing `Lib.dll` in the same directory, even with `-L .`, gives "Unresolved method:
  N.Greeter::Hello". No program with a dependency runs.
- PLAUSIBLE once more assemblies load: the first assembly in load order with a matching name wins, internal types
  included. `iron_assembly_find_type` also matches nested types, because a nested type takes its enclosing type's
  namespace.
- `iron_assembly_find_type` resolves every TypeDef row before the match, so the first reference to a type late in corlib
  loads most of corlib. This defeats lazy loading.
- Fix: section 5.5.

### [high] First resolutions scan metadata and compare names
- Category: performance. Status: CONFIRMED by code.
- Each method caches what the tokens of its body resolve to (`token_cache`, kinds METHOD, FIELD and TYPE, in
  `src/runtime/token_cache.h`), and each type caches the implementation found for each virtual or interface method
  called on its instances (`dispatch_cache`, keyed by the called method's address).
- The first resolution of each token and the first call per (type, method) still take the slow paths:
  `iron_assembly_find_type` (a linear `strcmp` scan of the TypeDef table that resolves every TypeDef it passes) and the
  name search of `exec.c` (first finding).
- Costs paid on every execution, found by reading:
  - `bind_runtime_field` scans the field lists of the object's type hierarchy on every `ldfld`, `ldflda` and `stfld`
    (`exec.c`).
  - Every virtual call does a hash lookup in `iron_domain_is_type_descriptor` (`exec.c`).
- Fix: sections 5.1 and 5.3.

### [medium] MemberRef signature matching compares types by simple name
- Category: correctness. Status: CONFIRMED (P13).
- Where: `signature.c` (`metadata_type_tokens_equal`, via `iron_metadata_get_type_name` of `metadata.c`). Enclosing
  type and resolution scope are ignored.
- Scenario: in `class G<T>` with overloads `M(A.Inner)` and `M(B.Inner)`, `g.M(new B.Inner())` prints `M(A.Inner)`.
- Fix: compare resolved type pointers; resolve both signatures in the proper generic context instead of comparing blobs
  textually.

### [medium] RVA-backed static fields read as zero through `ldsflda`
- Category: correctness. Status: CONFIRMED (P15).
- Where: `iron_field_get_address` (`statics.c`) always returns `static_data + offset`. `compute_static_field_layout`
  gives RVA fields zeroed storage and never copies or aliases `field->rva_data`, which only
  `RuntimeHelpers.InitializeArray` uses.
- Scenario: `byte* p = stackalloc byte[16] {1,...,16}; p[3]` prints `0`; .NET prints `4`. The same applies to
  `ReadOnlySpan<byte>` static data and `u8` literals.
- Fix: for `HasFieldRVA` fields the address is the mapped image data.

### [medium] Crashes on malformed or adversarial metadata
- Category: hostile-input.
- Inheritance and nesting cycles, value types that contain each other by value, and deep signatures are rejected
  (`iron.images` covers the cycles). Failed loads are latched and their descriptors stay owned, so nothing published is
  freed early.
- `iron.images` changes every byte of `GenericTest.exe`'s metadata tables in turn and resolves every type, TypeSpec and
  MemberRef of each copy.
- Remaining: the metadata rows are not validated once at load (pe-metadata.md); type loading recursion is not bounded
  by depth.

### [medium] The type loader has no synchronization of its own
- Category: concurrency, design. Status: PLAUSIBLE.
- Where: all lazy initialization is unguarded check-then-fill: `load_level` and `loading` of types, `if
  (!method->name)` (`methods.c`), `if (field->name)` (`fields.c`), `if (!assembly->types)` (`type_loader.c`), the
  constructed type table, the interner, the generic method cache, method tables, and the `signature_loading` flags.
- It is safe today only because the execution lock is held while a type loads: it changes hands only between batches
  of instructions (`iron_exec_yield_execution`) and in blocking internal calls. That lock is incompatible with the "real
  threads" goal, and any path that drops it mid-load (a blocking internal call, or a static constructor that sleeps)
  exposes partially filled descriptors.

### [low] One execution context per domain
- Statics, latched type initializer exceptions and the per-method caches (the strings of `ldstr` among them) hold
  objects of one context's heap, so a domain serves one execution context. `iron_domain_bind_context` and
  `iron_domain_unbind_context` (`domain.c`) record it; a second context on the same domain must be refused by
  `iron_exec_create`, which does not call them yet.

### [low] `iron_run_assembly` and `iron_run_assembly_memory` never load corlib
- Category: correctness, duplication. Status: CONFIRMED by code (`src/iron.c`).
- Both create a domain, load only the user assembly and execute, so every TypeRef fails. `main.c` has a separate,
  working sequence. The two bodies are copies of each other, and `g_initialized` is an unsynchronized global.

### [low] Dead infrastructure
- Never read: `IRON_TYPE_BEFORE_FIELD_INIT` (the TypeAttributes flag is defined but type initializers ignore it).

### [low] Linear scans of metadata tables
- ClassLayout, Constant, CustomAttribute, FieldRVA, GenericParam, GenericParamConstraint, InterfaceImpl, MethodImpl,
  MethodSemantics and NestedClass (by nested type) are searched through `iron_metadata_key_rows`, a binary search when
  the image keeps the table sorted (checked at load); method-to-type and field-to-type ownership use
  `iron_metadata_list_owner`.
- Still full-table loops: FieldLayout (`load_type_layout_metadata`, sorted by II.22 but not covered by
  `iron_metadata_key_rows`), NestedClass by enclosing type (`load_type_nested_types`, `resolve_type_ref_uncached`),
  PropertyMap and EventMap by parent (`load_type_properties`, `load_type_events`, `properties.c`).

### [low] Duplicated resolvers with different behaviour
- `exec.c` (`resolve_type_signature`) duplicates `iron_signature_resolve_type` (`signature.c`) but does not skip custom
  modifiers or `PINNED`, and has no `FNPTR` case; its `resolve_method_token` duplicates much of
  `iron_resolve_method_token` (`methods.c`).
- `FNPTR` signatures resolve to `System.IntPtr` (`signature.c`), so function-pointer identity is lost.
- A field MemberRef is matched by name only, and with a TypeSpec parent the base types are not searched (`fields.c`).

### [medium] Type objects are runtime descriptors
- Category: correctness. Status: CONFIRMED (`examples/GenericParameterReflectionTest.cs`).
- `System.Type` instances are the native `iron_runtime_type_t` descriptors, not managed `RuntimeType` objects:
  `typeof(int).GetType().Name` is `Type` (.NET: `RuntimeType`).
- A method's generic parameter has a null `DeclaringType`; .NET returns the type that declares the method.
- Fix: a managed `RuntimeType : Type` per descriptor (see native-corlib.md, section 4); generic parameters keep their
  declaring type and method.

## 4. Missing features in this area

**Assemblies**
- AssemblyRef binding by name, version, culture and public key token; probing paths; `Assembly.Load`.
- ExportedType forwarding; facade mapping (`netstandard`, `System.Runtime`, `mscorlib`, `System.Private.CoreLib`) as an
  explicit table rather than by accident.
- Multi-module assemblies (File, ModuleRef); duplicate-load detection.

**Resolution**
- TypeRef scopes (Module, ModuleRef, AssemblyRef); visibility and accessibility checks.
- MemberRef parents ModuleRef and MethodDef (vararg call sites); function-pointer types; custom modifiers in signature
  identity.

**Dispatch**
- Slot dispatch in the interpreter (first finding); static virtual members of interfaces; interface maps of arrays
  bound to generic helper methods.

**Generics**
- Shared canonical code for reference instantiations; explicit recursion limits.

**Statics**
- Precise and `beforefieldinit` triggers; a parked wait for an initializer running on another thread instead of the
  current yield loop.
- Thread statics; RVA statics.

**Layout**
- Explicit-layout validation (object references overlapping non-references must be rejected).
- A target ABI alignment table for interop structs on 32-bit targets (native `int64`/`double` alignment is 4 on i386
  SysV and 2 on m68k).

**Reflection support from the runtime**
- General custom attribute lookup; only `[Flags]` is read, in `corlib/enum.c`.
- Real managed `RuntimeType` objects.
- P/Invoke metadata (ImplMap).

## 5. Plan for the remaining work

### 5.1 Lookup by name
- Per assembly, build once a hash of (namespace, name) to TypeDef row for top-level types, and (enclosing row, name) for
  nested types; `iron_assembly_find_type` and TypeRef resolution use it without loading other types.

### 5.2 Dispatch
- `callvirt` on a class method becomes `type->vtable[slot]`; interface calls use a per-call-site monomorphic inline
  cache `(type*, target*)` over `iron_type_find_implementation`. Generic virtual methods get a cache keyed
  `(type*, definition*, instantiation)`.

### 5.3 Resolved IL and caches
- Per module, row-indexed caches for TypeRef, and for MemberRef and TypeSpec when they do not depend on generic context.
- The execution core's prepared representation resolves call, field and static-access operands once (roadmap Stage 2).

### 5.4 Static initialization and statics storage
- Per-type init record `{state, owner thread, stored exception handle}`; a domain init mutex and condition variable (or
  one per type).
- Same-thread re-entry returns immediately. Another thread waits unless that would close a wait cycle (I.8.9.5), in
  which case it proceeds.
- Triggers: precise types at first static method call, static field access or constructor call; `beforefieldinit` types
  at first static field access.
- Statics: a reference block and a non-reference block per type, registered with the GC when allocated; thread statics
  as per-thread blocks indexed by a per-type slot; RVA statics alias the image.

### 5.5 Assembly binding
- Per assembly, a `references[]` array bound lazily from AssemblyRef rows: a facade-name table to corlib, then
  already-loaded assemblies by simple name, then the application directory and `-L` paths, then `load_callback`.
- Apply a simple version policy (accept equal or higher) and record identity (name, version, culture, token) for
  reflection.
- TypeRef resolution: bind the scope, look up in that assembly's name hash, then follow its ExportedType forwarders with
  a hop limit.

### 5.6 Generic code sharing
- Canonicalise reference-type arguments to one shared instantiation for layout and prepared code. Keep exact types as
  thin descriptors that point to the shared method table plus their argument list.
- This matters for memory under heavy `Task<T>` and async state-machine use: every instantiation clones every method,
  field, property and event descriptor of its definition (`complete_generic_instance`) and re-reads the GenericParam
  table once per method.

### 5.7 Portability
- Field storage is accessed with `memcpy` and metadata constants go through little-endian readers. Nothing in the loader
  was found by reading to depend on byte order or alignment; the 32-bit build (`m32`) runs the suite, no big-endian
  target has been run.
- Keep the managed layout rules (8-byte alignment for `int64`/`double`) for managed-only types. Use a per-target ABI
  table for types marshalled to native code.
- Replace the fixed namespace buffer of `iron_domain_find_type` with a builder.
