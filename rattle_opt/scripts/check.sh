#!/usr/bin/env bash
# SPDX-License-Identifier: BSD-3-Clause
# End-to-end verification gate for drjit rattle_opt proofs, FFI parity, and native checks.
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
RATTLE_OPT_DIR="$(cd "$SCRIPT_DIR/.." && pwd)"
REPO_ROOT="$(cd "$RATTLE_OPT_DIR/.." && pwd)"

BAZEL_FLAGS=(--jobs=2)
if [[ -d "${BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}" ]]; then
    BAZEL_FLAGS+=(--disk_cache="${BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}")
fi

echo "==> 1. Zero-axiom, zero-unsafe, proved=True static audit"
if grep -rnE '^\s*axiom\b|\bunsafe\s*\{|proved\s*=\s*False' \
    "$RATTLE_OPT_DIR/base" "$RATTLE_OPT_DIR/opt" "$RATTLE_OPT_DIR/src" "$RATTLE_OPT_DIR/proofs" "$RATTLE_OPT_DIR/BUILD.bazel"; then
    echo "ERROR: forbidden axiom / unsafe block / proved=False found!" >&2
    exit 1
fi

echo "==> 2. Bazel proof & test suite"
(
    cd "$RATTLE_OPT_DIR"
    bazel test "${BAZEL_FLAGS[@]}" --nocache_test_results \
        @rattle_dsp_proofs//dsp_core:dsp_core_test //base:drjit_base_test //opt:drjit_opt_test
    bazel build "${BAZEL_FLAGS[@]}" //:drjit_bridge //:libdrjit_rattle.so
    mkdir -p "$RATTLE_OPT_DIR/build"
    cp -f bazel-bin/libdrjit_rattle.so "$RATTLE_OPT_DIR/build/libdrjit_rattle.so"
)

echo "==> 3. Direct C++ FFI parity + benchmark (strict IEEE-754)"
g++ -O3 -std=c++17 -mavx2 -mfma -fno-fast-math -ffp-contract=off -Wall -Wextra \
    -I"$REPO_ROOT/include" -I"$REPO_ROOT/ext/drjit-core/include" -I"$RATTLE_OPT_DIR/include" \
    "$RATTLE_OPT_DIR/harness/test_and_bench_rattle_ffi.cpp" \
    -L"$RATTLE_OPT_DIR/build" -Wl,-rpath,"$RATTLE_OPT_DIR/build" -ldrjit_rattle \
    -o "$RATTLE_OPT_DIR/build/test_and_bench_rattle_ffi"
"$RATTLE_OPT_DIR/build/test_and_bench_rattle_ffi"

echo "==> 4. C++ unit test suite (ASan + UBSan)"
g++ -O2 -g -std=c++17 -mavx2 -mfma -Wall -Wextra -fsanitize=address,undefined \
    -I"$REPO_ROOT/include" -I"$REPO_ROOT/ext/drjit-core/include" \
    "$RATTLE_OPT_DIR/harness/test_color_cpp.cpp" \
    -o "$RATTLE_OPT_DIR/build/test_color_cpp_san"
"$RATTLE_OPT_DIR/build/test_color_cpp_san"

echo "==> 5. Frozen golden oracle SHA-256 verification"
python3 "$RATTLE_OPT_DIR/scripts/freeze_oracle.py" --verify \
    3b92226e2f59611fb8d4a55de46e5ec9cfcf66b30a51b6884017a4bf17d46ff2 \
    46729f33f35eb7f33c0efe6e26b31393dcc68af2bae8b7b874ad70629fca1c33

echo "==> ALL CHECKS PASSED"
