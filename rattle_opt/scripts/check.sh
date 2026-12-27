#!/usr/bin/env bash
# SPDX-License-Identifier: MIT
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
REPO="$(cd "$ROOT/.." && pwd)"
export RATTLE_BAZEL_DISK_CACHE="${RATTLE_BAZEL_DISK_CACHE:-$HOME/.cache/rattle-bazel-disk-cache}"

echo "=== 1. Rattle proofs (base + opt) ==="
(cd "$ROOT" && bazel test --override_module=rattle="${RATTLE_DSP:-$HOME/rattle}/rattle" --override_module=rattle_dsp_proofs="${RATTLE_DSP:-$HOME/rattle}/proofs" --disk_cache="$RATTLE_BAZEL_DISK_CACHE" --jobs=2 --nocache_test_results //base:all //opt:all)

echo "=== 2. Build Rattle C ABI bridge & shared library ==="
(cd "$ROOT" && bazel build --override_module=rattle="${RATTLE_DSP:-$HOME/rattle}/rattle" --override_module=rattle_dsp_proofs="${RATTLE_DSP:-$HOME/rattle}/proofs" --disk_cache="$RATTLE_BAZEL_DISK_CACHE" --jobs=2 //:nanort_bridge //:libnanort_rattle.so)

echo "=== 3. Check zero dsp_core duplicates ==="
python3 ${RATTLE_DSP:-$HOME/rattle}/docs/dsp/tools/dup_scan.py --min 2 --extra "$ROOT"

echo "=== 4. Compile & run direct C++ FFI parity harness ==="
TMPBIN="$(mktemp /tmp/nanort_ffi_XXXXXX)"
trap 'rm -f "$TMPBIN"' EXIT
g++ -O2 -std=c++11 -I"$REPO" -I"$ROOT/include" "$ROOT/harness/test_rattle_ffi.cc" \
  -L"$ROOT/bazel-bin" -Wl,-rpath,"$ROOT/bazel-bin" -lnanort_rattle -o "$TMPBIN"
"$TMPBIN"
