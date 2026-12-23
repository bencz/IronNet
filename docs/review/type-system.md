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
- **Dispatch uses method tables** (`method_table.c`, II.10.3 and II.12.2): `callvirt` and `ldvirtftn` run the method
  `iron_type_find_implementation` gives, cached per type.
- **Static constructors** run at the precise triggers of I.8.9.5 (`iron_type_init_required`) in both engines.
  `[ThreadStatic]` fields have per-thread storage (`iron_field_get_thread_static_address`).
- **Assemblies bind by identity.** A TypeRef resolves in the assembly its AssemblyRef binds to (`binding.c`): name,
  culture and minimum version are checked, as CoreCLR's binder does; the referencing assembly's directory, the
  application directory, the search paths and the domain's load callback are tried, and type forwarders followed;
  multi-module assemblies (File, ModuleRef) are not supported.
- **Thread safety** rests on the global execution lock; the loader has no lock or publication protocol of its own.

## 2. Code map

| File | Contents |
| --- | --- |
| `domain.c` | Domain creation and teardown, the assembly list, `iron_domain_find_type` (by full name, cached in `type_cache`), the descriptor registry (`iron_domain_is_type_descriptor`), the execution context binding |
| `assembly.c` | Assembly load from a file or memory, release, `iron_assembly_find_type` (a per-assembly index of top-level types by namespace and name), entry point |
| `binding.c` | AssemblyRef binding (`iron_assembly_bind_reference`) and type lookup through ExportedType forwarders (`iron_assembly_resolve_type`) |
| `member_lists.c` | The property, event and nested-type lists of TypeDefs (PropertyMap, EventMap, NestedClass), indexed once per assembly |
| `type_loader.c` | TypeDef loading by level (`load_type_definition`), TypeRef resolution (cached per row), interfaces, nested and enclosing types, properties and events lists, inheritance and nesting cycle checks |
| `well_known.c` | The corlib types the VM knows by identity (`iron_well_known_type_t`), recognized once when their TypeDef loads from the corlib |
| `constructed_types.c` | The table of constructed types (structural keys), arrays, pointers and byrefs, release of constructed types |
| `generics.c` | Generic parameters, constraint checks, instantiation of types (`iron_type_make_generic`) and methods (`iron_method_make_generic`) |
| `signature.c` | Signature reading, skipping and matching (II.23.2), all bounded by `IRON_SIGNATURE_MAX_DEPTH` and sharing one ArrayShape reader; MemberRef matching for methods and fields; resolution of signature types and TypeSpecs in a generic context |
| `methods.c` | MethodDef and MemberRef resolution, signatures, parameters and their defaults, local signatures, bodies |
| `fields.c` | Field resolution, signatures, constants, RVA data, `iron_type_find_instance_field` |
| `properties.c` | Property and event resolution and signatures |
| `method_table.c` | Method tables, interface maps, `iron_type_find_implementation` |
| `type_relations.c` | Assignability (I.8.7), variance, array-element compatibility, `Nullable<T>` |
| `type_names.c` | `iron_type_append_name`: names as `Type.ToString` and cast messages write them |
| `layout.c` | Instance layout (sequential, explicit, packing, `ClassSize`) |
| `statics.c` | Static field storage, `iron_field_get_address`, type initializers (`iron_type_init_static`) |
| `exec_method.c` | `iron_exec_method` and its frame setup (execution core) |
| `src/iron.c` | The host startup shared by the embedding API and `src/main.c`: `iron_host_start` (domain, execution context, internal calls, corlib), `iron_host_run`, `iron_host_stop`, `iron_run_assembly` |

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
(`gc.c`) and by every layout that reads it.

### Statics

Static storage is laid out once, at the first static field access (`statics.c`, `compute_static_field_layout`), when
the types of the static fields are complete; a value-type field whose type cannot be laid out yet leaves
`static_layout_computed` unset and the next access tries again. Literal fields have no storage and a field with an RVA
lives in the image (`iron_field_has_static_storage`). The other static fields go to one of two blocks:

- `static_data`, shared by every thread, allocated with the layout; `iron_field_get_address` returns its fields.
- the type's block of thread statics, for the fields marked with the corlib's `System.ThreadStaticAttribute`
  (`field->thread_static`, read at field load in `fields.c`; only an attribute type of that name is resolved). The
  layout gives the type a slot (`thread_static_slot`, with `domain->thread_static_types[slot]` naming the type) and
  the block size `thread_static_size`. Each thread context holds an `iron_thread_statics_t` (`blocks[slot]`), and
  `iron_field_get_thread_static_address(field, thread)` allocates the thread's block zeroed on its first access, as
  .NET does: no type initializer runs per thread, so a field initializer sets the value only on the thread that runs
  the `.cctor`. `iron_thread_statics_release` frees a thread's blocks; the collector marks them as roots of their
  thread (`gc.c`, `gc_mark_thread_statics`). `iron_field_get_address` returns NULL for a thread-static field.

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
  interface method for this exact type. Walking from the type to its bases, the first class with a MethodImpl for the
  method, or that lists the interface and itself defines a public virtual method of its name and signature, gives a
  slot; only when no class of the chain implements it does a class that lists the interface take an inherited public
  virtual method. The type's method in that slot is the implementation, so overrides in derived classes apply. Without
  one, the most specific default implementation among the type's interfaces is used (the one whose interface extends
  the interfaces of all the others), or none.

A method's `slot` is its vtable index, or its position in its interface. `iron_type_find_implementation(type, method)`
returns the method a `callvirt` runs (the contract is in `runtime.h`): for an interface method, walking from the type to
its bases, a class that lists the interface, or else a variance-compatible instance of it, gives the entry, so a variant
match in a derived class comes before an exact one in a base class (II.12.2, Case 5). A generic method instance is
resolved through its definition and instantiated again. Arrays get the method table of `System.Array`; the generic
interfaces of vectors are left to the array bridges of `exec.c`. `tests/test_type_system.c` checks the answers against
`examples/MethodTableTest.cs`, whose expected output comes from .NET, and the interpreter runs that program.

`exec.c` (`find_virtual_implementation`) dispatches `callvirt` and `ldvirtftn` through, in order: the per-type
`dispatch_cache` (keyed by the called method), the vector bridges for the generic interfaces of arrays, the method table
and interface map, and last a name-and-signature binding for a class method called on an object outside that class's
hierarchy, which `System.Type` descriptors reached through `MemberInfo` need until a managed `RuntimeType` exists.
Default interface methods are implemented but not tested: the corlib does not declare
`RuntimeFeature.DefaultImplementationsOfInterfaces`, so C# does not compile them.

## 3. Findings

### [low] The `Nullable<T>` shortcut
- `iron_type_is_assignable_to` accepts `T` for `Nullable<T>` everywhere, not only in `isinst`/`unbox`
  (`type_relations.c`).

### Static constructors and thread statics
- Where: `statics.c` (`iron_type_init_static`). `iron_type_init_required(type, trigger)` (`runtime.h`) gives the
  triggers of I.8.9.5: a static field access always; without `beforefieldinit`, a static method call, a constructor
  call, and an instance method call on a value type. Both engines call it at static field accesses, calls and `newobj`
  (`exec.c`, `call_method`; IronIR's `CALL_INIT`), as `examples/PreciseInitTest.cs` checks against .NET.
- Another thread that reaches the type while its initializer runs waits for it on `domain->type_init_done`, unless
  that would close a cycle of waiting threads (`type_init_wait_would_deadlock`, II.10.5.3.3). A failed initializer is
  latched: every later access rethrows the same `TypeInitializationException` (threading-platform.md).
- `ldsfld`, `ldsflda`, `stsfld` and reflection reach a `[ThreadStatic]` field through
  `iron_field_get_thread_static_address` (section 2, Statics); a block that cannot be allocated raises
  `OutOfMemoryException`.

### [low] Assembly binding covers single-module assemblies
- Category: missing-feature. Status: by code reading.
- Where: `binding.c`. An AssemblyRef binds, once per row, through `iron_domain_bind_assembly` to an assembly with the
  identity it asks for (`iron_assembly_name_t`, read from the row; `iron_assembly_matches_name`): the same name and
  culture (compared without case; empty and `neutral` are the neutral culture) and a version at least the requested
  one. Public key tokens are not compared, as in CoreCLR's binder (`src/coreclr/binder`, `TestCandidateRefMatchesDef`
  compares names with `INCLUDE_DEFAULT`); `iron_public_key_token` (the reversed last 8 bytes of the key's SHA-1,
  II.6.2.1.3, `src/core/sha1.c`) serves reflection (`AssemblyName.GetPublicKeyToken`). The
  binder looks at the loaded assemblies by name; for `mscorlib`, `netstandard`, `System.Runtime` and
  `System.Private.CoreLib` it takes the corlib; else it loads `<name>.dll` from the directory of the referencing
  assembly, the application directory (`iron_host_config_t.base_path`, the program's directory in `ironnet`) or a
  search path (`-L`); else it asks the domain's `load_callback`. A reference whose name no assembly has binds to the
  corlib, which defines the types of every framework contract IronNet supports; one that finds an assembly of that
  name with another identity does not bind, and the types it names do not load. A TypeRef with an AssemblyRef scope is
  looked up in the bound assembly and through its ExportedType forwarders (up to 8 hops); a Module, ModuleRef or nil
  scope looks in the current assembly and its forwarders (II.22.38). `iron_domain_bind_assembly` with no requesting
  assembly is the binder for `Assembly.Load`. `examples/AssemblyBindingTest.cs` runs a program with a library of its own
  (`examples/lib`, listed in `AssemblyBindingTest.refs`); `iron.unit` checks tokens and the identity rules.
- Missing: multi-module assemblies (File, ModuleRef), the `Assembly.Load` internal call in the corlib, and the identity
  of a bound reference for reflection. A reference to a contract facade gives the corlib, where .NET loads the facade.

### [high] First resolutions scan metadata and compare names
- Category: performance. Status: CONFIRMED by code.
- Each method caches what the tokens of its body resolve to (`token_cache`, kinds METHOD, FIELD and TYPE, in
  `src/runtime/token_cache.h`), and each type caches the implementation found for each virtual or interface method
  called on its instances (`dispatch_cache`, keyed by the called method's address).
- The first resolution of each token and the first call per (type, method) still take the slow paths:
  the first build of each type's method table.
- Costs paid on every execution, found by reading:
  - `bind_runtime_field` scans the field lists of the object's type hierarchy on every `ldfld`, `ldflda` and `stfld`
    (`exec.c`).
  - Every virtual call on a reference that may be a `System.Type` tests `iron_domain_is_type_descriptor` (`exec.c`), an
    inline pointer-set lookup of about 20 instructions (gc-memory.md H10).
- Fix: sections 5.1 and 5.2.

### [low] RVA statics keep the file's byte order
- A field with an RVA (II.16.3.2) lives in the image: `iron_field_get_address` (`statics.c`) returns its data in the
  loader's writable copy of the file, and static layout gives it no storage (`examples/RvaStaticTest.cs`). The bytes
  stay little-endian, so `ldsfld` of a multi-byte RVA field reads them in the host's order on a big-endian CPU; C#
  reaches such data through pointers to byte blobs and `RuntimeHelpers.InitializeArray`, which converts.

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

### [low] Metadata lookups
- Every table II.22 requires sorted (ClassLayout, Constant, CustomAttribute, DeclSecurity, FieldLayout, FieldMarshal,
  FieldRVA, GenericParam, GenericParamConstraint, ImplMap, InterfaceImpl, MethodImpl, MethodSemantics, NestedClass) is
  searched through `iron_metadata_key_rows`, a binary search when the image keeps the table sorted (checked at load);
  method-to-type and field-to-type ownership use `iron_metadata_list_owner`; top-level types are found by name through
  a per-assembly index (`iron_assembly_find_type`, built on the first lookup).
- The property, event and nested-type lists of a TypeDef come from per-assembly indexes built once
  (`member_lists.c`); the owner of a property or event from `iron_metadata_list_owner`. Only the rare Ptr tables
  (uncompressed `#-` metadata) are still searched linearly for an event or property owner.

### [low] Duplicated resolvers with different behaviour
- `exec.c` (`resolve_type_signature`) duplicates `iron_signature_resolve_type` (`signature.c`) but does not skip custom
  modifiers or `PINNED`, and has no `FNPTR` case; its `resolve_type_spec` duplicates
  `iron_type_spec_resolve_in_context`, its `resolve_runtime_field_uncached` matches the fields of a TypeSpec parent by
  name only where `iron_field_resolve_token_in_context` (`fields.c`) matches the signature, and its
  `resolve_method_token` duplicates much of `iron_resolve_method_token` (`methods.c`).
- `FNPTR` signatures resolve to `System.IntPtr` (`signature.c`), so function-pointer identity is lost.
- MemberRef signatures (`iron_signature_matches_member_ref`, `iron_signature_matches_field_ref`) compare types by
  name first and then by the types the names resolve to, so nested types and types of other scopes that share a simple
  name stay apart (`examples/MemberRefSignatureTest.cs`); custom modifiers are ignored in the comparison.

### [medium] Type objects are runtime descriptors
- Category: correctness. Status: CONFIRMED (`examples/GenericParameterReflectionTest.cs`).
- `System.Type` instances are the native `iron_runtime_type_t` descriptors, not managed `RuntimeType` objects:
  `typeof(int).GetType().Name` is `Type` (.NET: `RuntimeType`).
- A method's generic parameter has a null `DeclaringType`; .NET returns the type that declares the method.
- Fix: a managed `RuntimeType : Type` per descriptor (see native-corlib.md, section 4); generic parameters keep their
  declaring type and method.

## 4. Missing features in this area

**Assemblies**
- The `Assembly.Load` internal call; multi-module assemblies (File, ModuleRef); identity of bound references for
  reflection.

**Resolution**
- TypeRef scopes (Module, ModuleRef, AssemblyRef); visibility and accessibility checks.
- MemberRef parents ModuleRef and MethodDef (vararg call sites); function-pointer types; custom modifiers in signature
  identity.

**Dispatch**
- Static virtual members of interfaces; interface maps of arrays bound to generic helper methods; tests for default
  interface methods (the corlib does not declare `RuntimeFeature.DefaultImplementationsOfInterfaces`).

**Generics**
- Shared canonical code for reference instantiations; explicit recursion limits.

**Statics**
- A wait record per type for initializers running on another thread, instead of one domain-wide condition.

**Layout**
- Explicit-layout validation (object references overlapping non-references must be rejected).
- A target ABI alignment table for interop structs on 32-bit targets (native `int64`/`double` alignment is 4 on i386
  SysV and 2 on m68k).

**Reflection support from the runtime**
- General custom attribute lookup; only `[Flags]` is read, in `corlib/enum.c`.
- Real managed `RuntimeType` objects.
- P/Invoke metadata (ImplMap).

## 5. Plan for the remaining work

### 5.1 Dispatch
- `callvirt` on a class method becomes `type->vtable[slot]`; interface calls use a per-call-site monomorphic inline
  cache `(type*, target*)` over `iron_type_find_implementation`. Generic virtual methods get a cache keyed
  `(type*, definition*, instantiation)`.

### 5.2 Resolved IL and caches
- Per module, row-indexed caches for TypeRef, and for MemberRef and TypeSpec when they do not depend on generic context.
- The execution core's prepared representation resolves call, field and static-access operands once (roadmap Stage 2).

### 5.3 Statics storage
- Statics: a reference block and a non-reference block per type, registered with the GC when allocated, so marking
  does not walk every field of every type. Thread statics already use per-thread blocks indexed by a per-type slot.

### 5.4 Generic code sharing
- Canonicalise reference-type arguments to one shared instantiation for layout and prepared code. Keep exact types as
  thin descriptors that point to the shared method table plus their argument list.
- This matters for memory under heavy `Task<T>` and async state-machine use: every instantiation clones every method,
  field, property and event descriptor of its definition (`complete_generic_instance`) and re-reads the GenericParam
  table once per method.

### 5.5 Portability
- Field storage is accessed with `memcpy` and metadata constants go through little-endian readers. Nothing in the loader
  was found by reading to depend on byte order or alignment; the 32-bit build (`m32`) runs the suite, no big-endian
  target has been run.
- Keep the managed layout rules (8-byte alignment for `int64`/`double`) for managed-only types. Use a per-target ABI
  table for types marshalled to native code.
- Replace the fixed namespace buffer of `iron_domain_find_type` with a builder.
