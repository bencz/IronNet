# IronNet review: portability, build, tests, endianness, alignment, UB

Reviewed at commit 435832d (branch v2). Host: Fedora 45 x86-64, GCC 16.2.1, Clang 23.1.6, mingw-w64 GCC 16.2.1 + wine,
.NET SDK 11.

## 1. Summary

- File-format decoding is in good shape: PE, metadata tables, blobs, IL operands, constants, `ldstr` and
  `InitializeArray` all go through byte-wise `iron_read_*_le`, so they are endian- and alignment-safe.
- The big-endian problems are in the interpreter's value model, not the loaders. Byrefs into primitive stack slots read
  the first bytes of a union, so `ref byte/bool/char/short` and small enums read the wrong byte on BE.
- Native-int arithmetic is wrong on every platform (`nint` 6*7 gives 0), and `newarr` with a native-int length reads the
  wrong half on 64-bit BE.
- Float-to-int conversions are C undefined behaviour, vary by CPU, and differ from real .NET on 7 of 8 probes.
  `Interlocked` wraparound is signed-overflow UB.
- FieldRVA statics read through `ldsflda` are zero-filled and undersized (ASan heap overflow).
- What I ran at `435832d`: the unit tests and 61/61 examples pass on x64 (GCC -O0, -O2, -O3 -flto), i686 (`-m32`), mingw
  i686 and x86_64 under wine, and UBSan (also with `--gc-threshold 1`). UBSan is clean on the existing tests; every UB
  finding below needed a new probe.
- Example output is byte-identical to the x64 Debug baseline in all of those runs.
- 64-bit atomics on 32-bit x86: Clang `-m32` (i386) builds warning-free without libatomic and passes CTest. The GNU
  backend casts 64-bit atomic operands to an 8-aligned typedef (`src/platform/gnu/iron/atomic.h`), so the compiler
  emits the inline instruction; `iron_stack_value_t.value` is `_Alignas(8)` (`types.h`); `gc.c` asserts that object
  payloads and array elements start 8-aligned; `cmake/IronAtomics.cmake` probes the same operations through a pointer
  and links libatomic only when they need it.
- Not run: any big-endian build (no BE libc here), MSVC, macOS, BSD, AIX, ARM. BE findings are confirmed by code reading
  plus a freestanding model under `qemu-m68k`.
- Build and test infrastructure: the native unit tests are thin, there is no CI, and no big-endian toolchain.

## 2. Findings

### [HIGH] Big-endian: byrefs to primitive locals/arguments read the wrong bytes for sub-int types
- Category: portability/endianness. CONFIRMED by reading and by a freestanding BE model run under `qemu-m68k-static`
  (reads 0 instead of 200).
- `exec.c:1046-1055`: `ldloca`/`ldarga` on a primitive slot push `byref.ptr = &slot->value`, the address of the union.
- Consumers that copy the first N bytes of that union:
  - `ldind.i1/u1/i2/u2` (`exec.c:3410-3447`, via `read_storage_element` at `1889`).
  - Boxing through a byref (`exec.c:2602`, then `iron_gc_box`).
  - `store_storage_value` and `store_stack_slot_value` byref branches (`exec.c:2330-2333`, `2686-2692`).
  - `iron_corlib_value_argument_data` (`src/corlib/value.c:45-49`).
- bool/byte/sbyte/char/short/ushort and sub-int enums are stored in slots as a 32-bit `i32`. On BE the first byte is the
  most significant one.
- Scenario on s390x/ppc64/mips-be: `byte b = 200; Read(ref b)` gives 0. `b.ToString()`, `c.ToString()`,
  `flag.ToString()` and `smallEnum.ToString()` go through the same path. `stind` is correct because it consults
  `byref.stack_slot`.
- The probe `RefSmall.cs` passes on LE and should become a regression test.
- Fix: keep locals and arguments in a per-frame byte buffer with their true size and offset (the eval stack keeps
  widened values). Then byrefs are plain pointers on every endianness and the `stack_slot` side channel disappears. This
  is also the faster design. Stop-gap: make `ldind`, box and the byref copy paths consult `stack_value_addressed_slot`
  as `stind` already does.

### [HIGH] Native-int arithmetic is wrong on all platforms; union members are read against the tag
- Category: portability/word-size. CONFIRMED on x64 and i686.
- Native ints have two representations: `IRON_VAL_PTR` when loaded from storage (`exec.c:1955`), and `I64`/`I32` after
  `conv.i`/`conv.u` (`exec.c:5252-5271`).
- `mul/div/rem/and/or/xor/shl/shr/neg/not` (`exec.c:4552-4796`) handle only `I32`/`I64`/`F*`. A `PTR` operand falls into
  the `.i32` or float branch.
- Probe with `static nint F, G`:

| Expression | Real .NET 10 | IronNet |
|---|---|---|
| `F*G` (6, 7) | 42 | 0 |
| `-F` | -6 | 0 |
| `F&G` (0x100000001, 0x100000003) | 4294967297 | 1 |
| `F\|G` | 4294967299 | 3 |
| `F>>1` | 2147483648 | 0 |

- Related reads of `.i32` regardless of tag:
  - `newarr` length (`exec.c:5286`). `new T[longLength]` emits `conv.ovf.i`, which is `I64`-tagged on 64-bit, so 64-bit
    BE allocates a zero-length array and LE silently truncates.
  - Shift counts (`exec.c:4745-4773`).
  - `store_field_value` and `iron_stack_pop_ptr` read `.ptr` of `I32`-tagged values (`exec.c:1119-1123`, `2192`,
    `2140`). ECMA allows implicit int32 to native int; LE zero-extends, 64-bit BE yields garbage.
  - Raw `&value->value` copies into struct storage (`exec.c:2351`, `2711`). PLAUSIBLE.
- Fix: one canonical native-int representation (`intptr_t` under its own tag), one `binary_numeric_op` implementing the
  ECMA-335 III.1.5 tables, and `stack_value_to_i64/u64` used everywhere instead of direct member reads.

### [HIGH] Float-to-integer conversions are C undefined behaviour and CPU-dependent
- Category: undefined-behavior. CONFIRMED by UBSan and by a differential run.
- `exec.c:5144-5271` (`conv.i1..u8`, `conv.i`, `conv.u`) cast `double`/`float` directly, e.g.
  `(iron_i32)val1.value.f64`. Out of range and NaN are UB (C99 6.3.1.4).
- UBSan reports at `exec.c:5159`, `5167`, `5169`, `5177`, `5187`, `5207`, `5217`.

| Expression | IronNet x64 | .NET 10 x64 |
|---|---|---|
| `(int)1e20` | -2147483648 | 2147483647 |
| `(long)1e20` | long.MinValue | long.MaxValue |
| `(uint)1e20` | 0 | 4294967295 |
| `(ulong)-1.0` | 18446744073709551615 | 0 |
| `(int)NaN` | -2147483648 | 0 |
| `(int)3e10f` | -2147483648 | 2147483647 |
| `(short)3e10f` | 0 | -1 |

- Results will also differ between x86 and ARM64/PPC, which saturate in hardware.
- Fix: explicit saturating helpers (NaN gives 0, as .NET 9+ does on every architecture), shared by `conv.*` and
  `conv.ovf.*`.
- `checked_convert_integer` (`exec.c:761-783`) uses `long double`, `truncl` and `ldexpl`. On aarch64/s390x/ppc64 that is
  software quad or double-double arithmetic; plain `double` comparisons against 2^N are sufficient.

### [HIGH] FieldRVA statics are zero-filled and undersized when accessed with ldsflda/ldsfld
- Category: portability (FieldRVA) / correctness. CONFIRMED.
- `fields.c` (`load_field_rva_data`) records `rva_data`; only `RuntimeHelpers.InitializeArray` consumes it.
  `compute_static_field_layout` (`statics.c`) allocates zeroed storage, and `exec.c:5713-5722` returns that
  address.
- Scenario: `byte* p = stackalloc byte[] {1,...,12}` (Roslyn emits `ldsflda` + `cpblk`) sums to 0 instead of 78. ASan
  reports a heap-buffer-overflow READ of 12 bytes from an 8-byte static (`exec.c:3676`). The storage is `sizeof(void*)`,
  so the overrun is larger on 32-bit.
- Same path: `ReadOnlySpan<byte>` literals and `"..."u8`.
- Fix: size the static from `ClassLayout.ClassSize` and copy the RVA bytes when the static is laid out. A raw copy is
  correct on BE too: Roslyn uses direct RVA access only for byte data, and multi-byte data goes through
  `InitializeArray`/`CreateSpan`, which must swap.
- The FieldRVA lookup is a lookup per field (`fields.c`, `load_field_rva_data`, through `iron_metadata_key_rows`); index
  it once.

### [MEDIUM] Signed-overflow UB in Interlocked internal calls and in the disassembler
- Category: undefined-behavior. CONFIRMED by UBSan for `threading.c`; by reading for the rest.
- `src/corlib/threading.c:46`, `60`, `74`, `88`, `213`, `227` compute `old + 1`, `old - 1` and `old + value` in signed
  types. `Interlocked.Increment(ref int.MaxValue)` and `Interlocked.Add` trigger it.
- `src/disasm/disasm.c:104`, `126`, `159`, `187`: `code[ip+3] << 24` shifts into the sign bit of `int`.
- Fix: do the arithmetic in unsigned types; use `iron_read_u32_le` in the disassembler.

### [MEDIUM] Managed recursion depth depends on native stack size
- Category: portability. CONFIRMED.
- Each managed call recurses natively through `iron_exec_method`, `iron_exec_instructions` and `call_method`: about 1.2
  KB at `-O2` (optimized builds use `-O2`: at `-O3` the interpreter frame grows to 8.6 KB) and 4.2 KB at `-O0`.
- Managed threads are created with the OS default stack (`iron_thread_start`): 8 MB on glibc, 512 KB on macOS
  secondary threads, 128 KB on musl. Overflow is detected (`Stack overflow.`) where the backend knows the stack bounds
  (Linux, macOS, Windows); on BSD and AIX it is still a SIGSEGV.
- Fix: explicit stack size for managed threads and stack bounds for the other POSIX systems now; a non-recursive call
  path in the interpreter later.

### [MEDIUM] Native tests are thin; no CI
- Category: tests/ci. CONFIRMED.
- The native unit tests are one CTest entry (`iron.unit`, 31 cases in `tests/test_main.c`). Malformed images are
  covered by `iron.images` (`tests/test_images.c`), which corrupts two example assemblies; there is no fuzz target.
- No `.github/`. The former conformance plan (since removed) recorded that Linux, macOS, AIX and BE were not run.

### [MEDIUM] Internal calls have no shared prototypes
- Category: design/duplication. CONFIRMED (`-Wmissing-prototypes`: 147; `-Wredundant-decls`: 45).
- `src/corlib/*.c` define `icall_*` without a visible prototype and `corlib_main.c:11` onward re-declares them locally
  (188 `extern` lines). A signature mismatch between the two cannot be diagnosed.
- Fix: one header generated from a single table of name, signature and function, included by both sides. The same table
  can drive registration.

### [LOW] Smaller portability items
- `packing_size` (`ClassLayout.PackingSize`) is not validated as a power of two before the layout code rounds with it
  (`layout.c`, `statics.c`). CONFIRMED by reading.
- `sys_alloc` (`memory.c`) ignores `align` (no caller asks for more than pointer alignment today) and does `malloc` +
  `memset` where `calloc` would do.
- The 64-bit `Interlocked` internal calls (`threading.c`) apply `iron_atomic_*_i64` to the byref they receive, and the
  GNU backend tells the compiler that operand is 8-aligned. A `long` field placed off its natural alignment by explicit
  layout (`Pack = 1`, `FieldOffset`) breaks that promise; CPUs whose 64-bit atomics need 8-byte alignment (ARMv7
  `ldrexd`/`strexd`) would fault. x86 is fine. PLAUSIBLE, by reading; not run on such hardware.
- `src/metadata/metadata.c:664` returns `const iron_u16 *` into the #US heap, which is unaligned and LE. The only caller
  reads it correctly; the API should return `const iron_u8 *`. `corlib/marshal.c:232-238` reads `iron_u16` through a
  possibly unaligned user pointer.
- LLP64: no correctness issue found, and the wine64 run is clean. Cosmetic only: `%lu` with `(unsigned long)size_t` in
  19 log calls, `long ftell` (`pe.c:374`).
- `.clang-format` says Allman, but the code attaches braces to control statements and has trailing whitespace (68 lines
  in `pe.c`, 156 in `exec.c`). Formatting is not enforced, and running the tool would rewrite the tree.
- Performance side notes (other reviewers own these):
  - `iron_type_compute_layout` has no `layout_computed` early-out and runs on every `iron_gc_alloc_object` (`gc.c:137`,
    `layout.c`).
  - `iron_gc_header_t` is 48 bytes on LP64; reordering the two `u32` fields makes it 40.
  - `iron_result_t` is 32 bytes returned by value everywhere.
  - Each instruction makes three non-inlined `iron_debug_should_log` calls.

### [LOW] Documentation and repository hygiene
- The CLI default corlib path is `corlib/corlib.dll` (`main.c:77`); no build produces that file.
- No LICENSE. `.gitignore` is a 225-line Visual Studio template.
- `CMakeLists.txt`: `install(EXPORT)` has no `IronNetConfig.cmake`.

## 3. Endianness, alignment and word-size audit

Verdicts: OK = safe on BE and strict alignment. BE = wrong on big-endian. W = word-size issue. A = alignment issue.

| Location | What | Verdict |
|---|---|---|
| `platform.h:48-122` | `iron_read_*/write_*_le`, inline and byte-wise | OK |
| `core/platform.c:10-15` | Byte order detected at run time from the first byte of a `u32`; no preprocessor detection. Only `iron_platform_get_info` reports it | OK |
| `pe/pe.c:14-230` | DOS, COFF, optional, section and CLI headers, field by field. No struct overlay, no packed structs. `sizeof(iron_dos_header_t)` is 64 on both ABIs | OK; bounds checked with `iron_range_fits` |
| `metadata/metadata.c:136-170`, `410-560`, `750-1060` | Stream headers, table rows, indices | OK |
| `metadata.c:598-636`, `1142-1160` | Blob and compressed integers | OK |
| `metadata.c:1300-1367` | Method headers and EH clauses | OK |
| `metadata.c:641-668` | #US heap returned as `const iron_u16 *` | A hazard in the API type; current use OK |
| `exec.c:3864-3876` | `ldstr`: per-char `iron_read_u16_le` into host-order UTF-16 | OK (strings are not interned) |
| `reflection.c:1797` | Constant strings | OK |
| `methods.c` (`load_parameter_default`), `fields.c` (`load_field_constant`) | Parameter defaults and field constants | OK |
| `exec.c:3290`, `3379-3393`, `4829-5038` and all token reads | IL operands via `iron_read_*_le` | OK for endian (truncated operands not all bounds-checked) |
| `disasm/disasm.c:104-187` | Manual byte assembly | Endian OK; signed-shift UB |
| `corlib/runtime_helpers.c:37-217` | `InitializeArray`: per-element LE to host, recursing into struct fields | OK. Perf: per-element call even on LE; add a `memcpy` fast path for LE or 1-byte elements |
| `fields.c` (`load_field_rva_data`), `exec.c` | FieldRVA data via `ldsflda` | Broken on all platforms (finding above) |
| Custom-attribute blobs | Not decoded anywhere; only the table is scanned (`enum.c:258-280`) | Nothing to audit yet; future decoders must use `iron_read_*_le` |
| `BitConverter` | Not in corlib | When added, `IsLittleEndian` must come from the runtime |
| corlib C# | Pointer reinterpretations between same-size types (`Math.cs`, `Double.cs`, `Single.cs`, `Interlocked.cs`), byte-order neutral | OK |
| `exec.c:1889-1964`, `2151-2198` | Field, array and indirect access via `memcpy` of true-size values | OK |
| `exec.c:5317-5489` | `ldelem.*`/`stelem.*` via `memcpy` | OK |
| `exec.c:1046-1055` plus consumers | Byref to primitive slot is the union address | BE for sub-int types |
| `exec.c:2351`, `2711`; `value.c:45-49` | Raw copy from `&value->value` | BE when the target is narrower than the tag (PLAUSIBLE) |
| `exec.c:4552-4796` | Arithmetic on `PTR`-tagged native ints | W, wrong on all platforms |
| `exec.c:5286`, `4745-4773` | `newarr` length and shift count read `.i32` | BE on 64-bit; LE truncates |
| `exec.c:1119-1123`, `2140`, `2192` | `.ptr` read from an `I32`-tagged value | BE on 64-bit; LE zero-extends negatives |
| `exec.c:540-590`, `690-705`, `3046-3070` | Tag-aware widening helpers | OK; this is the pattern to use everywhere |
| `exec.c:3219-3225` | Trace reads `.i64` for any tag | Debug only |
| `gc/gc.c:25-26`, `28-46` | Array payload, lengths, bounds; payload and element data 8-aligned on LP64 and ILP32 (`_Static_assert`) | OK |
| `gc.c:527`, `579`, `1039-1053` | Mark and write barrier via `memcpy` | OK |
| `gc.c` (`gc_mark_type_statics`) | Static references read with `memcpy` | OK, also with `Pack < pointer size` |
| `gc.h` (`iron_gc_header_t`) | GC header 48/24 bytes; payload stays 8-aligned with malloc | OK |
| `corlib/string.c:15-25`, `exec.c:7534-7536` | String is `u32` length + `u16[]` at payload offsets 0 and 4 | OK |
| `core/memory.c:159-260` | Arena: aligns the absolute address, block data at a 16-aligned offset, `align - 1` bytes of slack per block for 8-aligned `malloc`, overflowing sizes return NULL | OK |
| `core/memory.c:372-439`, `485` | Pool free list `*(void **)`, object size rounded to pointer size | OK; A on ILP32 for objects holding `i64`/`double` (pool has no users today) |
| `layout.c`, `statics.c` | Field layout: natural alignment capped at 8 | OK; `i64` is 8-aligned on 32-bit, which suits atomics |
| `corlib/threading.c:46-227` | Atomics on a byref target; slots and naturally laid out fields are 8-aligned | A for an `int64` field misaligned by explicit layout; signed-overflow UB |
| `corlib/marshal.c:23-41` | Tag-aware pointer arguments | OK |
| `types.c:313-341` | Element sizes use `sizeof(void *)` | OK |
| `u32`/`size_t` | Sizes computed in `iron_size` with explicit guards; `(iron_u32)` narrowing is guarded | OK; all go through `iron_size_mul_add` |
| Pointer to 32-bit int casts | None found unguarded; `stack_value_address` widens through `uintptr_t` | OK |

What big-endian checking is possible on this machine:
- `qemu-{m68k,ppc,ppc64,s390x,aarch64_be}-static` are installed, but there is no big-endian libc or sysroot, so IronNet
  cannot be linked for BE.
- `clang --target=<be-triple>` fails on the host glibc headers (`bits/floatn.h`); only 8 of 36 files syntax-check.
- `m68k-linux-gnu-gcc -ffreestanding` compiles 5 of 35 files.
- A freestanding static m68k binary does run. Under the 4 GB `ulimit -v` it needs `-Wl,-Ttext-segment=0x10000` and
  `qemu-m68k-static -R 0x20000000`.

To run the real suite on BE, install one of:
1. `zig`. `zig cc -target s390x-linux-musl` (or `powerpc64-linux-musl`, `mips-linux-musl`) produces static binaries that
   the installed qemu runs. Set `CMAKE_CROSSCOMPILING_EMULATOR=qemu-s390x-static` so `ctest` works unchanged.
2. Fedora cross GCC (`gcc-s390x-linux-gnu`, `gcc-powerpc64-linux-gnu`) plus a glibc sysroot, e.g. from `dnf
   --installroot=... --forcearch=s390x install glibc-devel` or debootstrap.
3. `podman run --arch s390x debian` with qemu binfmt.

## 4. Undefined-behaviour audit

Runs with Clang 23, `-fsanitize=undefined,float-cast-overflow` (alignment checks included), all errors recoverable:
- `iron_tests`: every case passes, zero reports.
- 61 examples: zero reports, output identical to baseline. (The `--gc-threshold 1` run applied no stress: the option was
  not wired at the time.)
- `-O3 -flto -fstrict-aliasing`: unit tests and 61/61 examples identical. `-Wstrict-aliasing=1` flags only container-of
  patterns (`memory.c:188-448`, `gc.c:25/30`, `exec.c:6322`, `main.c:225`), which are valid.
- ASan needs to run without `ulimit -v`; I used `hard_rss_limit_mb=3000` and a timeout instead. 61/61 examples and the
  unit tests are clean. It flagged the `RvaStatic` and `DeepRec` probes.

UB found by new probes or by reading:

| Class | Where | Status |
|---|---|---|
| Float to int out of range / NaN | `exec.c:5144-5271` | CONFIRMED (UBSan) |
| Signed overflow | `threading.c:46`, `60`, `74`, `88`, `213`, `227` | CONFIRMED (UBSan) |
| Shift into sign bit | `disasm.c:104`, `126`, `159`, `187` | CONFIRMED by reading |
| Heap overflow | `exec.c:974` (eval stack); `exec.c:3676` (RVA static) | CONFIRMED (ASan) |
| Misaligned access | `marshal.c:238` | By reading; not triggered on x86 |
| Type punning | The value union is read against its tag at the sites in section 3 | Defined in C99, but endian-dependent |

Clean by inspection:
- Integer `add/sub/mul/neg/not/shl` use unsigned arithmetic (`exec.c:4477-4796`).
- `div`/`rem` handle zero and `MIN / -1`.
- Shift counts are masked; arithmetic right shift is done manually (`exec.c:707-739`).
- Checked arithmetic is range-tested before computing (`exec.c:807-836`).

## 5. Build and test system recommendations

One build system:
- Add options `IRON_ENABLE_TRACE` (compile trace logging out of release),
  `IRON_SANITIZE=address;undefined` and `IRON_FUZZ`.

Pass/fail criteria:
- Turn this review's probes into tests: `NativeInt`, `FloatConv`, `RefSmall`, `RvaStatic`, `DeepRec`, `Wrap`.
- Split `tests/test_main.c` so each case is its own CTest.

Warning flags, with unique diagnostic counts today (GCC 16, all POSIX sources):

| Flag | Count | Action |
|---|---:|---|
| `-Wshadow`, `-Wstrict-prototypes`, `-Wold-style-definition`, `-Wundef`, `-Wvla`, `-Wformat=2`, `-Wwrite-strings`, `-Wpointer-arith`, `-Wlogical-op`, `-Wjump-misses-init`, `-Wimplicit-fallthrough=5`, `-Wfloat-conversion` | 0 | Enable now |
| `-Wconversion` | 1 (`memory.c:881`) | Enable |
| `-Wdouble-promotion` | 2 | Enable |
| `-Wduplicated-branches` | 1 (the type loader) | Enable |
| `-Wcast-align=strict` | 8 | Enable after fixing; all are listed in section 3 |
| `-Wcast-qual` | 16 | Enable after fixing |
| `-Wredundant-decls` | 45 | Fixed by the icall header |
| `-Wmissing-prototypes` | 147 | Fixed by the icall header |
| `-Wsign-conversion` | 59 | Worth enabling |
| `-Wfloat-equal` | 13 | Leave off; the comparisons are intended |
| `-Wswitch-enum` | 2246 | Leave off |
| `-Wpadded` | 2597 | Leave off |

Keep `-Werror` for CI and the developer presets, but make it OFF by default for people building a release tarball with a
newer compiler.

Presets: add `mingw-i686`, `mingw-x86_64`, `zig-s390x`, `zig-ppc64` and `fuzz` (the sanitizer and `m32` presets exist).

CI matrix (GitHub Actions):
- Linux x64, GCC and Clang, Debug and Release, with `-Werror`.
- Linux x64 ASan + UBSan, including the `--gc-stress` pass.
- Linux i686 (`-m32`).
- Windows MSVC x64 and x86 (`/W4 /WX`), and mingw.
- macOS arm64.
- s390x and ppc64 BE through zig cc + qemu-user, or `uraimo/run-on-arch-action`.
- Alpine/musl, for the small thread stacks.
- A job that builds corlib and the examples and runs the differential comparison against .NET.

Fuzzing:
- libFuzzer or AFL++ targets for `iron_pe_load` (memory buffer, `copy_data=false`), `iron_metadata_load` plus
  `iron_metadata_read_row` over all tables, signature readers and `iron_metadata_read_method_body`, and a
  run-with-timeout target over mutated examples.
- Seed with the example assemblies of a build (`build/<preset>/managed/*.exe`).

## 6. Suggested order of work

1. Replace the eval-stack asserts with real checks and enforce a call-depth limit. Rename the `IRON_DEBUG` configuration
   macro.
2. Add the six probes as examples. Start CI with Linux GCC/Clang, sanitizers, `-m32` and mingw.
3. Fix value-model correctness on LE first: canonical native int and a single numeric-op helper, saturating float
   conversions, unsigned arithmetic in Interlocked, FieldRVA statics.
4. Add the zig (or sysroot) BE toolchain and an s390x job. Then fix slot byrefs properly with true-size frame storage
   for locals and arguments, plus the remaining `.i32`/`.ptr` reads from section 3.
5. Set managed thread stack sizes.
6. Generate the icall header and enable the extra warning flags. Add fuzz targets.
7. Remove dead portability code, add LICENSE, make `.clang-format` match the code and enforce it.

## Appendix: probe programs

The scratch folder was deleted as instructed, so the probe sources no longer exist. Each one is a few lines of C#
compiled with `csc -nostdlib -r:corlib.dll -unsafe+ -runtimemetadataversion:v4.0.30319`:

- `NativeInt`: `static nint F, G;` then print `(long)(F*G)`, `F/2`, `-F`, `~F`, `G%F`, `F<<2` for 6 and 7, and `F&G`,
  `F|G`, `F^G`, `F>>1` for `0x100000001` and `0x100000003`.
- `FloatConv`: a `static double D` / `static float S` assigned at run time, then `unchecked((int)D)`, `(long)D`,
  `(uint)D` for 1e20; `(byte)D`, `(ulong)D` for -1.0; `(int)D` for NaN; `(int)S`, `(short)S` for 3e10f.
- `RefSmall`: locals `byte 200`, `short -2`, `char 'A'`, `bool true`, `enum : byte` passed by `ref` to methods that
  return the value, plus `.ToString()` on each and `new int[(long)3].Length`.
- `RvaStatic`: `byte* p = stackalloc byte[] { 1, ..., 12 };` and sum the twelve bytes (expect 78).
- `DeepRec`: the `Depth` function quoted in the first finding, called with 200, 5000 and 200000.
- `Wrap`: `Interlocked.Increment` on `int.MaxValue` and `long.MaxValue`, `Decrement` on `int.MinValue`, `Add(ref
  int.MaxValue, 5)`.
