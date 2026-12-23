# IronNet review: pe-metadata

Scope: `src/pe/pe.c`, `include/iron/pe.h`, `src/metadata/metadata.c`, `include/iron/metadata.h`, byte helpers in
`src/core/platform.c` / `include/iron/platform.h`, and the consumption of the metadata API by the type loader in
`src/runtime` (`type_loader.c`, `signature.c`, `methods.c`, `fields.c`, `properties.c`) / `src/runtime/exec.c`
(signature decoding, token resolution).

Method: full read of the area files; a guard-page C harness linked against `build/review/libiron.a` (about 10,000
mutated inputs); about 5,200 mutated executables run through `build/review/ironnet`; targeted byte patches; callgrind on
a Release build made in my own build dir; C# probes compared with real .NET 8/11. All scratch files and my build dir are
deleted; each finding carries the recipe to reproduce it.

## 1. Summary

- The pure parsers hold up where they were written carefully. The metadata root, stream headers, `#~` header, row-size
  computation and heap accessors survived 4,000 mutations with no crash. All reads are byte-wise little-endian, so
  `pe.c` and `metadata.c` are big-endian and strict-alignment safe, with two exceptions noted below.
- Row sizes and coded-index tables match ECMA-335 II.22/II.24.2.6 for all 45 tables, except one wrong tag
  (HasCustomAttribute tag 8).
- **Performance:** the row API decodes whole rows. Sorted tables are searched with `iron_metadata_key_rows` and member
  owners with `iron_metadata_list_owner`, both binary searches, but some scans and `iron_assembly_find_type` remain
  linear.
- **Safety:** PE headers, method bodies and exception sections are read through bounds-checked spans, signature
  decoding has a depth limit, list columns are validated at load, and the type loader rejects metadata cycles. A
  malformed-image test (`iron.images`) checks this under the sanitizers. Field access through a byref or pointer is not
  bounds-checked, so a hostile image can make `stfld` write past an object; a fuzz harness and validation of row counts
  and heap indexes are still missing.
- **Top risk, compatibility:** `AssemblyRef` and `ExportedType` are never read. Only corlib and the main executable are
  ever loaded and `-L` does nothing. MemberRef signature matching compares types by simple name, so the wrong overload
  gets called.
- Conformance gaps: the heap-sizes extra-data bit, `#-` pointer tables for Field/Method/Param, and signed compressed
  integers.
- Unit tests for PE, metadata and signature decoding are limited to `tests/test_images.c`: malformed-image checks, and
  the metadata lookup helpers compared with brute force.

## 2. Findings

### [high] Metadata lookups decode whole rows; some scans remain linear
- Category: performance, design
- Where: `src/metadata/metadata.c` (`iron_metadata_read_row` decodes every column of a row for any lookup).
- Ten of the tables II.22 requires to be sorted (GenericParam, GenericParamConstraint, Constant, FieldRVA,
  InterfaceImpl, ClassLayout, NestedClass by nested class, MethodSemantics, MethodImpl, CustomAttribute) are searched
  with `iron_metadata_key_rows`: a binary search when the image keeps the table sorted, which `verify_sorted_tables`
  checks at load, and every row otherwise. Member owners come from `iron_metadata_list_owner`, always a binary search,
  because `iron_metadata_init` rejects list columns that decrease. TypeRefs are resolved once per row.
  `tests/test_images.c` (`check_metadata_lookups`) compares both helpers with brute force and checks that
  `iron_metadata_encode_coded` round-trips through `iron_metadata_decode_coded`.
- Still linear in the type loader (`src/runtime`): FieldLayout (sorted by II.22 but not covered by
  `iron_metadata_key_rows`, nor are DeclSecurity, FieldMarshal and ImplMap), NestedClass by enclosing class (two passes
  per type), PropertyMap and EventMap, and `iron_assembly_find_type`, a `strcmp` scan that also loads every type it
  passes (its first miss loads the whole corlib).
- Fix: see section 4. Precomputed column offsets with inline column getters, a per-assembly name hash that does not
  load types, and per-RID token caches for MemberRef, TypeSpec and MethodSpec.

### [medium] Field access through a pointer with no recorded owner is not bounds-checked
- Category: hostile-input, memory-safety
- Where: `src/runtime/exec.c` (`instance_field_fits_object`), called by `ldfld`, `ldflda` and `stfld`.
- Valid list columns still decide which type owns which field, so an image whose `TypeDef.FieldList` gives a type a
  field of its neighbour asks for accesses past the storage the IL reaches. The check bounds the field by the object
  for an object reference; by the managed object a pointer points into, which `ldflda`, `ldelema` and pointer
  arithmetic record in `iron_value_t.interior.owner` and `iron_gc_object_containing` validates; by the boxed storage of
  a byref to a value-type local or argument; and by the slot of a byref to any other local or argument.
  `tests/test_images.c` (`run_with_shifted_field_lists`) runs `ValueTypeTest.exe` with each such shift under the
  `asan` preset.
- What remains: a pointer with no recorded owner (one an internal call returns, one loaded back from memory, a static
  field's address, unmanaged memory) is trusted.

### [medium] Signatures nested deeper than 128 levels are rejected
- Category: compatibility
- Where: `IRON_SIGNATURE_MAX_DEPTH` (`metadata.h`), checked by the recursive decoders in `signature.c` and `exec.c`.
- Status: CONFIRMED (probe). The limit keeps a hostile blob from exhausting the native stack: 128 levels of the largest
  decoder frame (about 1.1 KB) fit in the native stack reserve. .NET 10 runs a field of type `int` with 1000 array
  ranks; IronNet raises `InvalidProgramException` past 128 levels.
- Fix: one iterative decoder for the PTR/BYREF/SZARRAY/modifier prefix chain (section 4), which removes the limit for
  the common deep case.

### [medium] Metadata tables are not validated once at load
- Category: hostile-input, design
- Where: `src/metadata/metadata.c` (`parse_tables_stream`), `src/runtime/methods.c`, `fields.c`, `properties.c` (`if
  (!method->name)` means "not loaded yet").
- Status: CONFIRMED from code. The type loader rejects inheritance and nesting cycles, self-scoped TypeRef chains and
  layout cycles where it meets them. `iron_metadata_init` requires a `#Strings` heap that starts with the empty string
  and rejects an image whose list columns (TypeDef.FieldList and MethodList, MethodDef.ParamList,
  PropertyMap.PropertyList, EventMap.EventList) decrease or point past the child table's rows + 1 (`verify_lists`). The
  `iron.images` test covers these. What is missing from a whole-table pass:
  - row counts at most `0xFFFFFF`;
  - string, blob and GUID columns in range, so accessors cannot fail later;
  - explicit loader states on runtime types (UNLOADED, LOADING, LOADED, FAILED) instead of the `name == NULL`
    sentinel.

### [high] MemberRef signature matching compares types by simple name: the wrong overload is called
- Category: correctness
- Where: `src/runtime/signature.c` (`metadata_type_tokens_equal`), fed by `src/metadata/metadata.c:1082`
  (`iron_metadata_get_type_name`)
- Status: CONFIRMED (probe).
- Repro: ```csharp class A { public class Inner {} }  class B { public class Inner {} } class G<T> { public string
  M(A.Inner x) => "A"; public string M(B.Inner x) => "B"; } var g = new G<int>(); Console.WriteLine(g.M(new A.Inner()));
  Console.WriteLine(g.M(new B.Inner())); ``` The C# compiler binds the second call to `M(B.Inner)`, so the output must
  be `A` then `B`. IronNet prints `A` then `A`.
- Cause: two TypeDef/TypeRef tokens count as equal when namespace and name strings match. The enclosing type and the
  resolution scope are ignored, and tokens from the same module are not even compared by value first. The same weakness
  is in `iron_assembly_find_type` (`assembly.c`), which will return a nested type for a top-level name.
- Fix: compare resolved type identity. Same module means token equality. Otherwise resolve both sides through the
  per-RID TypeRef cache and compare pointers. Custom modifiers must take part in the comparison too.

### [high] `AssemblyRef` and `ExportedType` are never consumed: no reference loading or type forwarding
- Category: missing-feature
- Where: no use of `IRON_TABLE_ASSEMBLY_REF`, `IRON_TABLE_EXPORTED_TYPE`, `IRON_TABLE_MODULE_REF` or `IRON_TABLE_FILE`
  outside `metadata.c` and `types.c`. `iron_domain_add_search_path` (`domain.c`) stores paths that nothing reads.
  `main.c:326,337` are the only load calls. `type_loader.c` (`resolve_type_ref_uncached`) resolves a TypeRef by scanning
  all loaded assemblies by name.
- Status: CONFIRMED (probe).
- Repro: `Lib.dll` with `A`, `B`, `C` plus `App.exe` referencing it, same directory, `ironnet -L . App.exe`. Result:
  `Unresolved method: Inner::.ctor (token 0x0A000006)` and `Cannot resolve constructor token`, visible only with
  `--debug-level warn`. By default nothing is printed.
- Impact: any program with a second assembly fails. Binaries built against the official reference assemblies point at
  `System.Runtime` or `netstandard` and depend on `ExportedType` forwarders, so that stated goal is not reachable yet.
- Fix: resolve `TypeRef.ResolutionScope` properly. AssemblyRef: load by name, version and public key token from the
  search paths, cached per AssemblyRef RID. ModuleRef and Module: same assembly. TypeRef: nested lookup. Consult
  `ExportedType` when the target lacks the TypeDef, with a hop limit.
- This overlaps the loader reviewer's area; it is listed here because the tables are parsed and then dropped.

### [medium] Signed compressed integers are decoded incorrectly
- Category: correctness (ECMA-335 II.23.2)
- Where: `src/metadata/metadata.c:1167-1181`
- Status: CONFIRMED (unit probe against the spec's own examples).

| Bytes | Expected | IronNet |
|---|---|---|
| `7B` | -3 | -62 |
| `01` | -64 | -1 |
| `80 01` | -8192 | -1 |
| `C0 00 00 01` | -268435456 | -1 |
| `7F` | -1 | -64 |

- Positive values decode correctly.
- Cause: the encoding is a rotate-left of an N-bit two's complement value (N = 7, 14 or 29). The code computes `-(raw >>
  1) - 1`.
- Impact today: latent. Array lower bounds are the only user, and callers discard or merely compare them
  (`signature.c`). It becomes visible once `int[-3...]` shapes or reflection over array bounds are
  implemented.
- Fix: `v = raw >> 1; if (raw & 1) v |= (width == 1 ? 0xFFFFFFC0 : width == 2 ? 0xFFFFE000 : 0xF0000000);`. The unsigned
  reader must report the encoded width.

### [medium] Heap-sizes extra-data bit (0x40) is ignored: tables are silently misparsed
- Category: correctness, Partition II conformance (de facto)
- Where: `src/metadata/metadata.c:421-441`
- Status: CONFIRMED (probe against System.Reflection.Metadata on .NET 11).
- Repro: in ReflectionTest.exe set `HeapSizes |= 0x40`, insert 4 bytes after the row counts, and fix the stream offsets
  and sizes. SRM reads it exactly like the original (4 typedefs, 6 methods, 27 member refs). SRM and the CoreCLR native
  reader both skip this word.
- IronNet: `iron_metadata_init` succeeds with every table shifted by 4 bytes, then fails with "Assembly has no entry
  point" (exit 1, silent by default).
- Fix: after the row counts, `if (heap_sizes & 0x40) skip 4 bytes` with a bounds check. Also store `sorted`, and keep
  bits 0x20 (delta only) and 0x80 (has deleted rows) for diagnostics.

### [medium] `#-` streams are accepted but Field, Method and Param pointer tables are never applied
- Category: correctness, Partition II conformance
- Where: `src/metadata/metadata.c:195` treats `#-` exactly like `#~`. `properties.c` and `type_loader.c` honour
  PropertyPtr and EventPtr (`3469-3494`, `3552-3577`, `5358`, `5576`) but has no reference to `IRON_TABLE_FIELD_PTR`,
  `IRON_TABLE_METHOD_PTR` or `IRON_TABLE_PARAM_PTR`.
- Status: CONFIRMED from code; not reproduced, because no tool on this machine emits unoptimized metadata.
- Scenario: an assembly saved in uncompressed form (older Reflection.Emit, some obfuscators, edit-and-continue images)
  has `TypeDef.FieldList` and `MethodList` pointing into the Ptr tables. IronNet uses them as direct Field/MethodDef
  RIDs, binding the wrong members without any error. In `#-` the sorted tables also need not be sorted;
  `iron_metadata_key_rows` then falls back to a scan.
- Fix: put list-range resolution inside the metadata layer, for example `iron_md_list_range()` plus
  `iron_md_deref_ptr(table, i)`, so consumers cannot forget the indirection. For an unsorted table, build a sort
  permutation lazily.

### [medium] `ldstr` allocates a new string on every execution; literals are not interned
- Category: correctness, performance (cross-area: `exec.c` consuming `#US`)
- Where: `src/runtime/exec.c:3864-3877`; `iron_metadata_get_user_string` at `src/metadata/metadata.c:641`
- Status: CONFIRMED against real .NET 8.

| Expression | Real .NET | IronNet |
|---|---|---|
| `ReferenceEquals(A(), B())`, both returning `"hello"` | True | False |
| `ReferenceEquals(A(), A())` | True | False |
| `""` versus `string.Empty` | same object | different objects |

- ECMA-335 III.4.16 requires the same object for equal literals. A literal in a hot loop also allocates each iteration,
  which adds GC pressure.
- An invalid `#US` index pushes `null` instead of failing.
- Fix: a per-assembly literal table keyed by `#US` offset (open addressing, values are GC roots), backed by the domain
  intern table. `ldstr` then becomes one lookup.

### [medium] Row API is type-unsafe and decodes whole rows
- Category: design, performance
- Where: `include/iron/metadata.h:477` (`void *out_row`), `src/metadata/metadata.c:727-1080` (a 350-line switch
  duplicating the 170-line switch in `compute_row_size`)
- Status: CONFIRMED from code and profile.
- Details:
  - The token's table byte decides how many bytes are written into `out_row`. A caller passing an IL-derived token with
    a struct for another table overflows its stack (a TypeSpec row is 4 bytes, a MethodDef row 20). Today's callers do
    guard the table first (for example `exec.c:4027`, `methods.c` (`iron_resolve_method_token`)), but nothing enforces
    it.
  - Every scan decodes all columns to test one (`iron_metadata_key_rows` reads only the key column).
- Fix: schema-driven column layout and `static inline` getters (section 4).

### [low] RVA mapping ignores sections with `VirtualSize == 0`
- Category: correctness
- Where: `iron_pe_rva_to_span` (`src/pe/pe.c`)
- Status: CONFIRMED from code. The mapping uses `VirtualSize` as the section extent (II.25.3 calls it the total size),
  so a section with `VirtualSize == 0` maps nothing; Windows loaders fall back to `SizeOfRawData`. Whether .NET does is
  not checked.

### [medium] NULL strings flow into consumers
- Category: hostile-input
- Where: `metadata.c:580` returns NULL for a bad index. `methods.c` (`iron_resolve_method_token`) evaluates
  `strcmp(meth->name, method_name)` with `method_name` taken unchecked from the MemberRef row.
- Status: PLAUSIBLE: the probes did not hit the `strcmp(NULL)` crash because TypeRef-parent MemberRefs take another
  path. (Load and resolve failures are no longer silent: the host reports them on stderr, and unresolved tokens raise
  managed exceptions.)
- Fix: decide at the API level. Either return `""` plus an error flag, or validate all string, blob and GUID columns
  once at load so accessors cannot fail.

### [medium] Five independent signature-grammar walkers
- Category: design, duplication
- Where: `signature.c` (skip, match, resolve); `exec.c:2847` (resolve again), `6541` (render to
  text, used for matching at `exec.c:1780`, `6997`)
- Status: CONFIRMED from code.
- Consequences already visible: each walker carries its own copy of the depth cap; custom modifiers, `pinned`, array
  sizes and lower bounds are thrown away everywhere; FNPTR collapses to `System.IntPtr` (`signature.c`), so
  function-pointer signatures cannot be compared or reflected; matching by rendered text repeats the simple-name
  problem.
- Fix: one decoder (section 4) and delete the rest.

### [low] HasCustomAttribute tag 8 is mapped to "no table"
- Category: correctness (II.24.2.6)
- Where: `src/metadata/metadata.c:26`
- Status: CONFIRMED from code.
- Tag 8 ("Permission") is the DeclSecurity table (0x0E). With `0xFF`:
  - `compute_coded_index_size` ignores DeclSecurity rows. An assembly whose DeclSecurity table has at least 2048 rows
    and is the largest of the 22 gets a 2-byte column where 4 is correct, and every later table is misparsed.
  - A custom attribute on a security declaration decodes to nil.
- Fix: `IRON_TABLE_DECL_SECURITY`.

### [low] `iron_metadata_get_user_string` returns `const iron_u16 *` into unaligned little-endian bytes
- Category: portability (big-endian, strict alignment)
- Where: `src/metadata/metadata.c:664`, `include/iron/metadata.h:457`
- Status: CONFIRMED from code.
- The single caller (`exec.c:3875`) reads through `iron_read_u16_le`, so nothing breaks today. The type invites
  `str[i]`, which is byte-swapped on big-endian hosts and a bus error on strict-alignment CPUs.
- Fix: return `const iron_u8 *` plus the UTF-16 unit count, with a `iron_md_us_copy(dst, src, n)` helper (memcpy on LE,
  swap loop on BE).

### [low] File loading: `long` sizes, narrow paths, whole-file copy
- Category: portability, performance
- Where: `src/pe/pe.c:369-423`
- Status: CONFIRMED from code.
- `ftell` returns `long` (2 GB cap on Windows and 32-bit). `fopen` takes a narrow path, so non-ASCII paths fail on
  Windows. `fseek` results are unchecked. The whole file is read into the heap and `sys_alloc` zero-fills it first
  (`memory.c:94-96`).
- Fix: `iron_platform_map_file()` (mmap or MapViewOfFile, read-only, with a read fallback). Since parsing is byte-wise,
  a mapped image needs no fix-ups.

### [low] Other loose ends
- Category: correctness, docs
- Status: CONFIRMED from code unless noted.
- `metadata.c:525-528`: metadata root version, tables-stream version and reserved fields are not checked.
- `metadata.c:435`: row counts above `0xFFFFFF` are accepted, then silently masked by `IRON_MAKE_TOKEN`.
- CLI header (`pe.c:202-230`): `cb`, `flags` (ILONLY, NATIVE_ENTRYPOINT) and the runtime version are not validated. A
  native entry point RVA would be treated as a token.
- `pe.h` stores full DOS and optional headers that nothing reads.
- `iron_metadata_get_string` runs `memchr` on every call.

## 3. Missing features against ECMA-335 Partition II

**PE / CLI header**
- Managed resources (`cli_header.resources` plus ManifestResource) are never consumed.
- Multi-module assemblies: the File table, ModuleRef-scoped references and a File-token entry point.
- The strong-name and VTableFixups directories are parsed but unused (acceptable); image flags are not validated.
- No memory-mapped loading.

**Metadata streams and tables**
- Extra-data bit; FieldPtr, MethodPtr and ParamPtr; deleted-row markers in `#-`; no use of the Sorted vector.
- Tables parsed but never used by the VM: AssemblyRef, ExportedType, ModuleRef, File, ManifestResource, ImplMap
  (P/Invoke), FieldMarshal, DeclSecurity. CustomAttribute is used only for `[Flags]` detection (`enum.c:258`).
- No whole-table validation pass for the remaining II.22 rules (row counts, heap index ranges). List columns are checked
  at load, sortedness is recorded per table, and cycles and the `#Strings` heap are checked where the loader meets
  them.

**Blob grammars (II.23)**
- Custom attribute value blobs (II.23.3): no decoder. Element types 0x50, 0x51, 0x53, 0x54 and 0x55 are not defined.
- Marshalling descriptors (II.23.4): none.
- Signatures:
  - Custom modifiers are dropped rather than preserved.
  - `pinned` is dropped.
  - ARRAY sizes and lower bounds are dropped, and signed decoding is wrong.
  - FNPTR is flattened to IntPtr.
  - The MethodDef parent of a MemberRef (vararg call sites) is not resolved (`methods.c`, `iron_resolve_method_token`).
  - No canonical-encoding or trailing-data checks, except for local signatures.

**Tests**
- No unit tests for the table reader, heaps, compressed integers or signature decoding; no fuzz target. The PE loader,
  method bodies, cyclic type metadata, list-column rejection and the lookup helpers are covered by
  `tests/test_images.c`.

## 4. Redesign recommendations

**Keep**
- Field-by-field little-endian parsing with no struct overlays. This is the right choice for big-endian and
  strict-alignment hosts.
- The stream and tables header parsing and the heap accessors: sound and fuzz-clean.
- `iron_sig_reader_t` as the low-level cursor.
- The `iron_result_t` error style.

**Rewrite: PE layer (about 300 lines)**
- One span type and one overflow-proof range check used everywhere; 64-bit arithmetic for `offset + size`.
- Validate sections once at load: raw range inside the file, sorted by RVA. Map an RVA by `min(VirtualSize or RawSize,
  RawSize)` and return a span, never a bare pointer.
- `iron_platform_map_file` with a read fallback. Keep only the fields the VM uses.

**Rewrite: table access as schema-driven, zero-copy and searchable**
- Replace both giant switches with one static schema: per table, a short array of column codes (fixed 1/2/4; string,
  GUID or blob index; table index; coded index).
- At init compute `struct { const iron_u8 *base; iron_u32 rows; iron_u16 row_size; struct { iron_u8 off, size; } col[9];
  }` per table.
- Access: ```c static inline iron_u32 iron_md_col(const iron_md_table_t *t, iron_u32 rid, unsigned c) { const iron_u8 *p
  = t->base + (iron_size)(rid - 1) * t->row_size + t->col[c].off; return t->col[c].size == 2 ? iron_rd16(p) :
  iron_rd32(p); } ``` with `iron_rd16` / `iron_rd32` as `static inline` (memcpy plus byte swap on BE, or byte
  composition; both compile to one load on x86 and ARM64 and are legal on strict-alignment CPUs).
- Typed row structs can stay as thin wrappers generated from the schema: `iron_md_typedef(md, rid, &row)`, one function
  per table, so the compiler checks the struct type.
- Search primitives in the metadata layer:
  - Equal range: `iron_metadata_key_rows` binary-searches ten sorted tables when the image keeps them sorted. Planned:
    the other four sorted tables, and a lazily built permutation index (one `iron_u32[rows]` per table, sorted once) for
    an unsorted image instead of the scan.
  - `iron_md_list_range(parent_table, rid, list_col, &first, &end)`: clamps to rows+1 and hides the Ptr-table
    indirection.
  - Owner of a child row: `iron_metadata_list_owner` (an upper-bound binary search on the list column for Method and
    Field to TypeDef, Param to MethodDef, Property and Event to their map row).
  - Enclosing-to-nested index built once from NestedClass.
- Name lookup: a per-assembly open-addressing hash from (namespace, name) to TypeDef RID for top-level types only, plus
  ExportedType entries, built in one pass at load with the hash stored in the slot. It replaces
  `iron_assembly_find_type`'s scan.
- Token caches: flat arrays indexed by RID per module (`void *typeref_cache[rows]`, likewise MemberRef, TypeSpec,
  MethodSpec, StandAloneSig), filled lazily and published atomically.
- Expected effect: the 60-80% of instructions now spent in row scans drops to noise, and load becomes O(n log n) instead
  of O(n^2).

**Rewrite: one signature module (`src/metadata/sig.c`)**
- Correct compressed unsigned and signed decoding. Reject non-canonical and `0xFF` forms where the grammar forbids them.
- `iron_sig_skip_type(reader)` with an explicit nesting limit of 64.
- A streaming visitor, or a compact parsed form in the assembly arena: `iron_sig_type_t { kind; token-or-index; mods[];
  child; args[]; rank; sizes[]; lobounds[]; flags (byref, pinned) }`. Parsed method, field, local and property
  signatures are cached per row.
- One structural equality routine taking a "resolve token to type identity" callback. It replaces
  `signature_type_matches`, `metadata_type_tokens_equal` and the text-rendering comparison in `exec.c`.
- Delete the name-based matchers of `signature.c` and `exec.c:6524-6760` once callers are ported.

**Rewrite: method body parsing**
- Span-checked header and code; a clause iterator over all sections; results cached per method in the arena. Today the
  parser is called from several places (`methods.c`, `exec_method.c`) and allocates each time.

**Add**
- A load-time validation pass and loader state flags (see the cycles finding).
- A `#US` literal table for `ldstr`.
- Tests: unit tests for compressed integers (the II.23.2 table), row-size computation with 2- and 4-byte index
  combinations (synthetic row counts), heap edge cases and RVA mapping.
- A libFuzzer or AFL entry point around `pe_load`, `metadata_init`, "read all rows" and "parse all bodies", with a
  corpus of the example executables. The guard-page harness found every memory bug above within minutes.

**Delete**
- The `void *` form of `iron_metadata_read_row`; unused header copies in `iron_pe_image_t`;
  `iron_metadata_t.version[256]` (keep a pointer and length).

## 5. Suggested order of work

1. Loader robustness: the one-pass validation and loader state flags.
2. Small conformance fixes: signed compressed integers, the extra-data bit, HasCustomAttribute tag 8, storing the Sorted
   vector.
3. Schema-driven table layout with inline column getters.
4. List ranges with the Ptr indirection; port the remaining scans of the type loader (FieldLayout, NestedClass by
   enclosing type, PropertyMap, EventMap).
5. Type-name hash and per-RID token caches; fix TypeRef resolution to honour ResolutionScope; AssemblyRef loading from
   the search paths; ExportedType forwarding.
6. Unified signature module; port the consumers; delete the five walkers; fix the nested-type identity comparison.
7. `ldstr` literal table; mmap-backed images.
8. Unit tests and a fuzz target in CI. Then the missing grammars: custom attribute blobs, marshalling descriptors,
   manifest resources.
