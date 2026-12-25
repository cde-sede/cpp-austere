#!/bin/sh
# Reproduce the GCC and clang builtin lists.
# usage: run.sh <work-root>     (scripts are taken from this script's directory)
# Needs: git, cmake, ninja, clang/clang++, cpp (GCC), python3, curl. Peak disk ~0.8 GB.
set -eu

ROOT=$(realpath "$1")
SCRIPTS=$(dirname "$(realpath "$0")")
LLVM_COMMIT=${LLVM_COMMIT:-a89c7fe341c0c127a1ab9544a150f2a8d8899463}
GCC_COMMIT=${GCC_COMMIT:-7c0ed9975a07ed51c856e43b913d5d1914470243}
JOBS=${JOBS:-6}
SRC=$ROOT/src
OUT=$ROOT/out
WORK=$ROOT/work
mkdir -p "$SRC" "$OUT/docs" "$WORK"

# 1. Documentation scrape (GCC manual section "Built-in Functions", clang LanguageExtensions).
mkdir -p "$ROOT/gccdoc" "$ROOT/clangdoc"
python3 -I "$SCRIPTS/crawl_gcc.py" "$ROOT/gccdoc"
python3 -I "$SCRIPTS/extract_gcc.py" "$ROOT/gccdoc" "$OUT/docs/gcc_doc_builtins.txt"
mv "$OUT/docs/gcc_doc_builtins.txt.bypage" "$OUT/docs/gcc_doc_builtins_by_page.tsv"
curl -sSL https://clang.llvm.org/docs/LanguageExtensions.html -o "$ROOT/clangdoc/LanguageExtensions.html"
python3 -I "$SCRIPTS/extract_clang.py" "$ROOT/clangdoc/LanguageExtensions.html" \
    "$OUT/docs/clang_doc_builtins.txt" "$OUT/docs/clang_doc_type_traits.txt"

# 2. llvm-project: sparse checkout (no tests/docs), build clang-tblgen, run every clang tablegen.
if [ ! -d "$SRC/llvm-project" ]; then
    git init -q "$SRC/llvm-project"
    git -C "$SRC/llvm-project" remote add origin https://github.com/llvm/llvm-project.git
    git -C "$SRC/llvm-project" sparse-checkout set --no-cone \
        '/llvm/' '!/llvm/test/' '!/llvm/unittests/' '!/llvm/docs/' \
        '/clang/' '!/clang/test/' '!/clang/unittests/' '!/clang/docs/' '/cmake/' '/third-party/' \
        '/libc/shared/' '/libc/src/__support/' '/libc/hdr/' '/libc/include/llvm-libc-macros/' \
        '/libc/include/llvm-libc-types/' '/libc/config/'
    git -C "$SRC/llvm-project" fetch -q --depth 1 --filter=blob:none origin "$LLVM_COMMIT"
    git -C "$SRC/llvm-project" checkout -q FETCH_HEAD
fi
cmake -S "$SRC/llvm-project/llvm" -B "$SRC/build-tblgen" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DLLVM_ENABLE_PROJECTS=clang -DCLANG_ENABLE_CIR=OFF -DLLVM_TARGETS_TO_BUILD=X86 \
    -DLLVM_INCLUDE_TESTS=OFF -DLLVM_INCLUDE_BENCHMARKS=OFF -DLLVM_INCLUDE_EXAMPLES=OFF \
    -DLLVM_INCLUDE_DOCS=OFF -DCLANG_INCLUDE_TESTS=OFF -DCLANG_INCLUDE_DOCS=OFF \
    -DLLVM_ENABLE_ZLIB=OFF -DLLVM_ENABLE_ZSTD=OFF -DLLVM_ENABLE_LIBXML2=OFF \
    -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++ > "$WORK/cmake.log"
ninja -C "$SRC/build-tblgen" -j"$JOBS" clang-tablegen-targets > "$WORK/ninja.log"
python3 -I "$SCRIPTS/extract_clang_src.py" "$SRC/llvm-project" "$SRC/build-tblgen" "$OUT/clang_builtins.tsv"

# 3. GCC: sparse checkout of gcc/ sources (no .md except two iterators.md, no testsuite).
if [ ! -d "$SRC/gcc" ]; then
    git init -q "$SRC/gcc"
    git -C "$SRC/gcc" remote add origin https://github.com/gcc-mirror/gcc.git
    git -C "$SRC/gcc" sparse-checkout set --no-cone \
        '/gcc/*.def' '/gcc/*.h' '/gcc/*.cc' '/gcc/c-family/' '/gcc/cp/*.def' '/gcc/cp/*.cc' \
        '/gcc/cp/*.h' '/gcc/config/' '!/gcc/config/**/*.md' '/gcc/BASE-VER' '/gcc/DATESTAMP' \
        '/gcc/config/aarch64/iterators.md' '/gcc/config/arm/iterators.md'
    git -C "$SRC/gcc" fetch -q --depth 1 --filter=blob:none origin "$GCC_COMMIT"
    git -C "$SRC/gcc" checkout -q FETCH_HEAD
fi
mkdir -p "$WORK/stubs"
sh "$SRC/gcc/gcc/config/aarch64/geniterators.sh" "$SRC/gcc/gcc/config/aarch64/iterators.md" \
    > "$WORK/stubs/aarch64-builtin-iterators.h"
python3 -I "$SCRIPTS/extract_gcc_src.py" "$SRC/gcc" "$WORK" "$OUT/gcc_builtins.tsv"

# 4. Flat lists and the <compiler>/<target>/<theme>.txt tree.
rm -rf "$OUT/tree"
python3 -I "$SCRIPTS/make_tree.py" "$OUT"

# 5. Cleanup: sources, build tree and scratch (outputs and scripts stay).
if [ "${KEEP_SOURCES:-0}" != 1 ]; then
    rm -rf "$SRC" "$WORK" "$ROOT/gccdoc" "$ROOT/clangdoc"
fi
