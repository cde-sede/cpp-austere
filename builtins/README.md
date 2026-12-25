# GCC and clang builtins

Every builtin function GCC and clang define, extracted from their sources, plus the names their manuals document.

| | GCC | clang |
|---|---|---|
| Source | gcc-mirror/gcc `7c0ed9975a07` (2026-12-15, GCC 17.0.0 trunk) | llvm/llvm-project `a89c7fe341c0` (2026-12-15, LLVM 24.0.0 trunk) |
| Rows (name, target) | 19,621 | 31,533 |
| Unique names | 19,595 | 31,334 |
| Theme files | 277 | 402 |
| Documented names (manual scrape) | 5,388 | 401 + 85 type traits |

## Files

- `gcc_builtins.tsv`, `clang_builtins.tsv`: one row per (name, target). Columns:
  - `name`: the spelling you call.
  - `target`: `generic` or an architecture (`x86`, `aarch64`, `arm`, `arm_neon`, `riscv`, `ppc`, ...).
  - `theme`: see "Themes" below.
  - `feature`: the full feature/ISA guard as the compiler records it (clang: the `Features` string, e.g. `avx512fp16,avx512vl|avx10.2`; GCC: the `OPTION_MASK_ISA_*`, `*_builtin_avail_*`, s390 `B_*` flags or rs6000 stanza found with the entry).
  - `header`, `langs`: clang only: the header a library builtin belongs to (`MATH_H`, ...) and the languages that have it (`ALL_LANGUAGES`, `ALL_MS_LANGUAGES`, `OCL_*`, `HLSL_LANG`, ...).
  - `prototype`: clang only: the builtin type string (`Builtins.td` encoding).
  - `source`: the file (and table/section) the row came from.
- `gcc_builtins_flat.txt`, `clang_builtins_flat.txt`: sorted unique names, one per line.
- `tree/<compiler>/<target>/<theme>.txt`: the same names grouped for porting; `tree/<compiler>/INDEX.tsv` lists each file and its count.
- `docs/`: names scraped from the manuals: `gcc_doc_builtins.txt` (and `gcc_doc_builtins_by_page.tsv` with the page each name came from), `clang_doc_builtins.txt`, `clang_doc_type_traits.txt`.
- `scripts/`: everything needed to regenerate the above (`run.sh` drives it).

## Themes

Target-independent builtins (`target = generic`) share one taxonomy across both compilers (`scripts/themes.py`):
`libc/<header>` (math, complex, string, strings, stdio, stdlib, ctype, wctype, wchar, unistd, libintl, time, ...),
`atomic/{gnu,sync,c11,scoped,opencl,hip}`, `arith/{overflow,carry}`, `bits`, `float/{classify,constants,environment}`,
`vector/{elementwise,reduce,matrix,generic}`, `fortify`, `varargs`, `frame`, `stack`, `hints`, `language`, `type_traits`,
`cpu`, `machine`, `coroutine`, `openmp`, `transactional_memory`, `sanitizer`, `instrumentation`, `objc`, `ms`, `opencl`, `hlsl`, `debug`.

How a theme is chosen, in order:
1. clang: the libc header the builtin is declared with (`HeaderDesc`); for a `__builtin_X` alias, the header of `X` (also after stripping `f16`/`f128`/... suffixes).
2. GCC: the `/* Category: ... */` section of `builtins.def` it sits in (math, _Complex math, string/memory, stdio, ctype, wctype, integer overflow), or the `.def` file it comes from (`sync-builtins.def`, `omp-builtins.def`, `gtm-builtins.def`, `sanitizer.def`, `coroutine-builtins.def`).
3. clang: the language mask (`ALL_MS_LANGUAGES` gives `ms`, OpenCL gives `opencl`, ...).
4. Name rules in `themes.py` (the "miscellaneous" builtins of both compilers).

Target builtins: the theme is the first atom of the compiler's own feature guard, which is the minimum ISA the builtin needs: `x86/avx512vl`, `nvptx/sm_80`, `loongarch/lsx`, `mips/dspr2`, `systemz/vxe2`, `ppc/power9-vector`. Families that clang keeps in separate tables carry a prefix: `sve/…`, `sme/…`, `mve/…`, `cde/…`, `rvv/…`, `rvv-sifive/…`, `rvv-andes/…`, `neon/…`, `fp16/…`, `x86_64/…`, `zos/…`. A target with no guard on an entry gets `base`.

## Method

### Documentation scrape
- GCC: crawl every page whose "Up" chain reaches `Built-in-Functions.html` (93 pages, every target subsection). Take names from `def-name` tags, from prototypes in `<pre>` blocks, `<dt>` items and table cells, from the identifier list on the Library-Builtins page, and any `__builtin_*`/`__sync_*`/`__atomic_*`/`__lsx_*`/`__lasx_*`/`__arm_*` identifier. Example-code names and `_HTM_*`/`_XABORT_*` macro constants are removed.
- clang: `LanguageExtensions.html` (the only page that lists builtins); identifiers in code spans that match builtin prefixes and the MS/x86 intrinsics it documents; type traits go to a separate file.

### clang source (exact)
1. Sparse checkout of llvm-project (no tests or docs), configure with `CLANG_ENABLE_CIR=OFF` (otherwise MLIR is required) and build only `clang-tablegen-targets` (`clang-tblgen` plus every generated `.inc`), at -j6.
2. Parse the `Builtin::Info{StrOffsets{name, type, attrs, features}, HeaderDesc, langs}` records in each generated table section (`GET_BUILTIN_INFOS`, `GET_BUILTIN_PREFIXED_INFOS`, `GET_{NEON,SVE,SME,MVE,CDE,RISCVV}_BUILTIN_INFOS`), and add the prefix each target applies in `clang/lib/Basic/Targets/*.cpp` `getTargetBuiltins()` (`__builtin_ia32_`, `__builtin_arm_`, `__builtin_neon_`, `__builtin_sve_`, `__builtin_sme_`, `__builtin_arm_mve_`, `__builtin_arm_cde_`, `__builtin_rvv_`, `__builtin_HEXAGON_`, `__builtin_s390_`).
3. The X-macro `.def` tables (PPC, MIPS, LoongArch base/LSX/LASX, VE, WebAssembly, XCore, the AArch64 SVE-NEON bridge) go through `clang -E` with `BUILTIN`/`TARGET_BUILTIN`/`LIBBUILTIN`/`TARGET_HEADER_BUILTIN` redefined to print their arguments.
4. Keyword builtins: `KEYWORD(__builtin_*)` in `TokenKinds.def`; type traits from the generated `BuiltinTraits.inc`; builtin templates from `BuiltinTemplates.inc`.

### GCC source
GCC has no single table, so each kind of source is handled separately:
1. `gcc/builtins.def` is split at its `Category:` comments; each slice (with the file's macro preamble) and each included `.def` goes through `cpp` with `DEF_BUILTIN` redefined to print `NAME`, `BOTH_P` and the enum. When `BOTH_P` is true the plain library name (`memcpy` next to `__builtin_memcpy`) is added too. Internal entries whose name is not an identifier (`"unreachable trap"`) are dropped.
2. Front ends: `__builtin_*`/RID keywords from the `c_common_reswords` table, C++ traits from `cp/cp-trait.def`, and `__builtin_*` literals registered in `c-family/` and `cp/`.
3. Targets: every `config/<arch>/*.cc` that mentions builtins goes through `cpp` with its own macros. Headers that are not found are replaced by empty stubs, so only the target's local headers and `.def` files are really included. Adjacent string literals are then joined (`"__builtin_mips_" "addu_qb"`), and every `"__builtin_*"` literal plus every name passed to a `*builtin*(...)` registration call is taken. The theme comes from the availability guard on the same table line.
4. Tables whose names are built at runtime are reconstructed from their preprocessed static arrays:
   - AArch64 AdvSIMD: `"__builtin_aarch64_" + name`, plus `_<sig>` when an operand qualifier is unsigned/poly. The operand count is taken from the qualifier array (GCC uses `insn_data`). This needs `aarch64-builtin-iterators.h`, which is generated with GCC's own `geniterators.sh` from `iterators.md`.
   - ARM: `__builtin_neon_` (NEON, VFP; suffix rule as AArch64, only in that fcode range), `__builtin_mve_`, `__builtin_arm_` (ACLE, CDE; no suffix).
   - GCN: `"__builtin_gcn_" + name`.
   - ARC and AVR names are lowercased at runtime (`arc_tolower`/`avr_tolower`); the same transform is applied.
5. rs6000 uses its own `.def` syntax, parsed directly: `rs6000-builtins.def` (theme = `[stanza]`) and `rs6000-overload.def` (both the `vec_*` and the `__builtin_vec_*` spelling).
6. SystemZ themes come from the `B_*` flags in `s390-builtins.def` (`B_DEP`/`B_INT` are not ISAs).

## Validation
- clang: spot checks across every table (`__builtin_ia32_rdtsc`, `__rdtsc`, `__builtin_neon_vaddq_v`, `__builtin_sve_svadd_s32_z`, `__builtin_rvv_vadd_vv`, `__builtin_HEXAGON_A2_abs`, `__builtin_lsx_vadd_b`, `__builtin_wasm_memory_size`, `__builtin_ve_vl_vld_vssl`, `__builtin_offsetof`, `__is_trivially_copyable`, ...). The clang output comes from the same tables clang itself is compiled from, so it is exact.
- GCC vs its own headers: of the 8,771 distinct `__builtin_*` names used in `gcc/config/*/*.h` (`*intrin.h`, `arm_neon.h`, `arm_mve.h`, `altivec.h`, ...), all but 41 are in the list. The 41 are type names (`__builtin_neon_qi`, `__builtin_va_list`, ...) or macros those headers define themselves (`__builtin_vec_xl`, `__builtin_epiphany_fmadd`, ...). The AArch64 AdvSIMD reconstruction matches all 438 names that `arm_neon.h`/`arm_acle.h` call, signature suffixes included.
- GCC vs its manual: 1,867 documented names are not in the source list. They are inline functions in installed headers (`__lsx_*`, `__lasx_*`, Loongson MMI, `__crc_*`, `cmse_*`, `amo_*`, PowerPC `vec_*` macros), placeholders (`__builtin_fabsfn`, `__sync_op_and_fetch`, MIPS `_cond_`), or stale/typo entries (`__builtin_ia32_llwpcb16`, `__builtin_rx_sat`, `__builtin_arc_mul64`, `_builtin_diexq`).

## Known gaps
- **GCC SVE/SME (AArch64), MVE (ARM) and RVV (RISC-V) intrinsics** are created at runtime by C++ "shape" code (`#pragma GCC aarch64 "arm_sve.h"`, `#pragma riscv intrinsic "vector"`), which appends type, predication and policy suffixes. The sources hold only base names, so the list has those (`svadd`, `__arm_vaddq`, `__riscv_vadd`; source column says "base name"), not every `svadd_s32_z`. clang defines them as real builtins (`__builtin_sve_*`, `__builtin_rvv_*`), so the clang list is complete for those.
- GCC entries inside `#if` blocks that test host or configure macros are lost, because those macros are undefined when the file is preprocessed out of tree. The header cross-check above found no such loss.
- The AArch64/ARM `_<sig>` suffix uses the qualifier-array length as the operand count. All header-used names match, but a builtin no header calls could differ in its suffix.
- `x86` covers both `-m32` and `-m64`. 64-bit-only clang builtins have themes starting `x86_64/`. GCC marks them through the `OPTION_MASK_ISA_64BIT` guard, which shows up in `feature`.
- A name defined by several targets appears once per target in the TSV and once in the flat list.

## Reproduce
```
sh scripts/run.sh <work-dir>          # JOBS=6 by default; KEEP_SOURCES=1 keeps the checkouts
```
Needs git, cmake, ninja, clang/clang++, cpp (GCC), python3 and curl. It does a sparse, depth-1 fetch of the pinned commits (override with `LLVM_COMMIT`/`GCC_COMMIT`). Peak disk use is about 0.8 GB, and sources and build trees are deleted at the end. Running it against the same checkouts reproduces every output byte for byte. The manuals are fetched live, so the `docs/` lists follow the current web pages.
