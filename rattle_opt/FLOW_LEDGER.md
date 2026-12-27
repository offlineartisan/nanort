# Flow Ledger: `lighttransport/nanort`

## 1. Repository Rules, Licensing, and Policy
- **Upstream:** `lighttransport/nanort`, default branch `release` (`cdf474a`).
- **License (root + `nanort.h`):** MIT (permissive). `rattle-opt` may be published via `--push-rattle-opt` after `sanitize_rattle_opt.py`.
- **AI policy:** None found (`README.md`, `nanort.h`, repo root; no `CONTRIBUTING.md`, `.github/`, or `AGENTS.md`).
- **Issue-first rule:** None found.
- **CLA / DCO:** None required.
- **Open overlapping PRs:** 0 open PRs (`gh pr list --repo lighttransport/nanort --state open`).
- **Regression origin:** `git blame -L 1339,1356 nanort.h` points to commit `5ef99d0b` (2023-02-04, accompanying merge `31cc87c` of `madmann91/nanort:binning_sah_fix`).
- **Formatter:** `.clang-format` (`Google`, 2-space indent, `Standard: Cpp03`).
- **Compiler/sanitizer gates:** `CMakeLists.txt` (`-O2 -Wall`, C++11); `Makefile.dev` (`clang++ -Werror -Weverything ...`); `test/regression/possible-accuracy-problem-30/Makefile.dev` (`clang++ -std=c++11 -fsanitize=address -g -O0`).

## 2. Target & Numerical Contract
- **Target:** `nanort::ContributeBinBuffer` (`nanort.h:1304-1357`), callers `BVHAccel<T>::BuildShallowTree` (`nanort.h:1675`) and `BVHAccel<T>::BuildTree` (`nanort.h:1809`), paired with `FindCutFromBinBuffer` (`nanort.h:1372-1420`).
- **Defect:** `nanort.h:1347` checks `if (bin_idx < bins->bin_size)` even though `bin_idx = j * bins->bin_size + idx` and `bins->bin` has size `3 * bins->bin_size`. All Y-axis (`j = 1`) and Z-axis (`j = 2`) contributions are silently dropped at every BVH level.
- **Fix:** `nanort.h:1347-1348`: check `if (bin_idx < bins->bin.size())` and reuse `Bin<T>& bin = bins->bin[bin_idx];`.
- **Contract regime:** Regime A (exact integer bin clamping, `axis * B + idx < 3 * B` bounds safety, axis injectivity/disjointness, and per-axis count conservation).
- **Secondary defects noted (out of scope for this PR):**
  - `IntersectRayAABB` (`nanort.h:2295`): multiplying negative `tmax` by `1.00000024f` shrinks instead of widens.
  - `FindCutFromBinBuffer`: empty side gives `T(0) * inf = NaN`, leaving `minBin = 1` on flat/degenerate axes.

## 3. Red Regression Test on Unmodified Upstream (`cdf474a`)
Command: `g++ -O2 -std=c++03 -I/tmp/upstream_hdr test/regression/contribute-bin-buffer-yz-axes/main.cc -o /tmp/reg_red && /tmp/reg_red`
```text
FAIL bin_size=1 axis=1 count=0 expected=32
FAIL bin_size=1 axis=2 count=0 expected=32
FAIL bin_size=16 axis=1 count=0 expected=32
FAIL bin_size=16 axis=2 count=0 expected=32
FAIL bin_size=64 axis=1 count=0 expected=32
FAIL bin_size=64 axis=2 count=0 expected=32
FAIL axis=1 root_axis=0 expected=1
FAIL axis=2 root_axis=0 expected=2
FAILED
UPSTREAM_EXIT=1
```

## 4. Rattle Proofs (`rattle_opt/`)
- **Crates:** `//base:nanort_base`, `//opt:nanort_opt`, `//:nanort_bridge`, `//:libnanort_rattle.so` (`134K`).
- **Properties proved:** `#![targets("x86_64-linux")]`, `#![total]`, `proved = True`, **0 axioms**, **0 `unsafe` blocks** (only `#[unsafe(no_mangle)]` FFI export attributes in `src/lib.rt`). Reuses `@rattle_dsp_proofs//dsp_core` (`GridIndex.idx2d_lt`, `GridIndex.idx2d_eq`, `CellHash`, `Geom`).
- **Tests:**
  - `//base:nanort_base_test`: PASSED (0.0s)
  - `//opt:nanort_opt_test`: PASSED (0.0s)
  - `dup_scan.py --min 2 --extra rattle_opt`: 0 duplicates of `dsp_core`.
  - `objdump -d bazel-bin/libnanort_rattle.so`: only 2 `ud2` instructions total (in `_overflow` and `_panic` stubs; 0 in hot loops).
- **Rattle planted-bug check:** Replaced `sah_bin_idx_base(1u32, iy, bin_size)` with `sah_bin_idx_base(0u32, iy, bin_size)` in `base/src/lib.rt`. `bazel test //base:all` failed theorem checking (`expected 1, found 0`). Restored and re-tested: both `nanort_base_test` and `nanort_opt_test` PASSED.
- **Direct C++ FFI parity (`rattle_opt/harness/test_rattle_ffi.cc`):**
  - Against unmodified upstream `nanort.h`: `FAIL` with `128` mismatched bins (all 64 Y bins and all 64 Z bins).
  - Against fixed `nanort.h`: `PASS` with `0` mismatches across all `192` bins (`64` X + `64` Y + `64` Z), plus scalar/empty/`bin_size=1`/edge/`random_4096` checks.

## 5. Native Verification Matrix (Fixed `nanort.h`)
- **Host:** AMD Ryzen 9 7900X3D 12-Core Processor, x86-64 Linux, `g++ (GCC) 16.2.1 20260810`, `clang version 23.1.5`.
- **Regression test (`test/regression/contribute-bin-buffer-yz-axes/main.cc`):**
  - `g++ -O2 -std={c++03,c++11,c++17,c++20}`: 4/4 PASS
  - `clang++ -O2 -Wall -Wextra -std={c++03,c++11,c++17,c++20}`: 4/4 PASS
  - ASan + UBSan (`clang++` and `g++`, `-O1 -g -std=c++11 -fsanitize=address,undefined -fno-omit-frame-pointer`): 2/2 PASS
  - `clang-format --dry-run --Werror`: PASS
- **Existing regression test (`test/regression/possible-accuracy-problem-30/main.cc`):** `clang++ -std=c++11 -fsanitize=address -g -O0`: PASS
- **Warning check (`Makefile.dev`):** `clang++ -c -Werror -Weverything -Wno-padded -Wno-c++98-compat -Wno-c++98-compat-pedantic nanort.cc` fails with 10 pre-existing Clang 23 `-Wlifetime-safety-intra-tu-suggestions` diagnostics on `real3::operator[]` (`nanort.h:366`), `safemin` (`nanort.h:1227`), and `safemax` (`nanort.h:1231`); 0 diagnostics on `nanort.h:1347-1348`.
- **Native planted-bug check:** Reverted `if (bin_idx < bins->bin.size())` to `if (bin_idx < bins->bin_size)` -> `PLANTED_EXIT=1` with all 8 failures reproduced. Restored -> PASS.

## 6. Cost & Pinned CPU-0 Benchmark (`taskset -c 0`)
- **Linked size (`g++ -O3 -std=c++11`):** `text` `41891` -> `42233` bytes (`+342`), `data` `728` -> `728`, `bss` `16` -> `16`.
- **Runtime helper diff (`nm`):** empty (0 new helpers).
- **Stack frames (`-fstack-usage`):** `ContributeBinBuffer` `64` -> `64` bytes (static); `BuildTree` `384` -> `416` bytes (`+32`, dynamic, bounded).
- **Benchmark:** `rattle_opt/harness/bench_yz_bvh.cc`, 10,000 triangles, 50,000 rays, 25 rounds median after warmup, `g++ -O3 -std=c++11`, `taskset -c 0`:

| Scene | Arm | `root_axis` | SAH cost | Nodes | Leaves | Max depth | Build ms | Trace ms | Hits |
|---|---|---:|---:|---:|---:|---:|---:|---:|---:|
| `X_gap_10_90` | upstream (`cdf474a`) | 0 | 250.9862 | 7305 | 3653 | 26 | 6.679 | 2628.786 | 21620 |
| `X_gap_10_90` | fixed | 0 | 2.2317 | 6549 | 3275 | 15 | 7.200 | 22.465 | 21620 |
| `Y_gap_10_90` | upstream (`cdf474a`) | 0 | 583.5422 | 7561 | 3781 | 28 | 12.869 | 304.188 | 21595 |
| `Y_gap_10_90` | fixed | 1 | 2.2237 | 6607 | 3304 | 15 | 7.057 | 22.253 | 21595 |
| `Z_gap_10_90` | upstream (`cdf474a`) | 0 | 672.0495 | 7549 | 3775 | 26 | 7.245 | 315.126 | 21726 |
| `Z_gap_10_90` | fixed | 2 | 2.2334 | 6553 | 3277 | 15 | 7.073 | 24.581 | 21726 |
