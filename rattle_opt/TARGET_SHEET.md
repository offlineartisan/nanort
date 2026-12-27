# Target Sheet: `lighttransport/nanort`

## 1. Integration & Policy Rules
- **Upstream repository:** `lighttransport/nanort`
- **Default / PR base branch:** `release` (`cdf474a`)
- **Branch naming:**
  - `rattle-opt`: contains `rattle_opt/` proofs, FFI bridge, harness, ledgers (never merged into upstream PR).
  - `fix/sah-contribute-bin-buffer-yz-axes`: clean minimal bug-fix branch directly off `upstream/release`.
- **License (root + target file):** MIT (`LICENSE`, `nanort.h` lines 11-28). Permissive; `rattle-opt` may be published.
- **AI policy:** None found (checked `README.md`, `nanort.h`, repo root — no `CONTRIBUTING.md`, no `.github/`, no `AGENTS.md`).
- **CLA / DCO:** None required.
- **Formatter:** `.clang-format` at repo root (`BasedOnStyle: Google`, `IndentWidth: 2`, `TabWidth: 2`, `UseTab: Never`, `BreakBeforeBraces: Attach`, `Standard: Cpp03`).
- **Compiler warning gates:** `Makefile.dev` uses `clang++ -Werror -Weverything -Wno-padded -Wno-c++98-compat -Wno-c++98-compat-pedantic`; `CMakeLists.txt` uses `-O2 -Wall` (non-MSVC) with C++11 (`CMAKE_CXX_STANDARD 11`). Header itself promises C++03 compatibility by default.
- **Sanitizer presets:** `test/regression/possible-accuracy-problem-30/Makefile.dev` uses `clang++ -I../../../ -std=c++11 -fsanitize=address -g -O0`.
- **Open overlapping PRs:** 0 open PRs (`gh pr list --repo lighttransport/nanort --state open`).
- **Regression origin:** Bug introduced in commit `5ef99d0` (PR #78, `madmann91-binning_sah_fix`).

## 2. Target Specification & Contract
- **Target file:** `nanort.h:1304-1357` (`nanort::ContributeBinBuffer`)
- **Bug line:** `nanort.h:1347`: `if (bin_idx < bins->bin_size)`
  - `BinBuffer<T>` allocates `bin.resize(3 * size)` (`nanort.h:1255`) for X (`j=0`), Y (`j=1`), and Z (`j=2`).
  - `bin_idx = static_cast<unsigned int>(j) * bins->bin_size + idx`.
  - For all `j >= 1` (Y and Z axes), `bin_idx >= bins->bin_size`, so every Y and Z bin contribution is silently dropped.
- **Shipped callers:**
  - `BVHAccel<T>::BuildShallowTree` (`nanort.h:1675`)
  - `BVHAccel<T>::BuildTree` (`nanort.h:1809`)
  - Paired with `FindCutFromBinBuffer` (`nanort.h:1372-1420`), which reads all `3 * bins->bin_size` entries.
- **Minimal native fix:** Change line 1347 from `if (bin_idx < bins->bin_size)` to `if (bin_idx < bins->bin.size())` and reuse `bin_idx` on line 1348 (`Bin<T>& bin = bins->bin[bin_idx];`).
- **Numerical / indexing contract:** **Regime A** (exact integer indexing & bounds safety over `ℕ`/`ℤ`):
  - `sah_clamp_bin(q, B) = min(positive_part(q), B - 1) < B` (for `B >= 1`).
  - `sah_bin_idx(axis, idx, B) = axis * B + idx < 3 * B` (for `axis < 3`, `idx < B`).
  - Injectivity: equal `sah_bin_idx` implies identical `(axis, idx)` — X, Y, Z bins never collide or alias.
  - Per-axis count conservation: every primitive increments exactly one bin in `[0, B)`, one in `[B, 2B)`, and one in `[2B, 3B)` with zero dropped axes.
- **Secondary defects noticed (out of scope for this PR):**
  - `IntersectRayAABB` (`nanort.h:2295`): multiplying negative `tmax` by `1.00000024f` shrinks instead of widens.
  - `FindCutFromBinBuffer`: empty sides produce `T(0) * inf = NaN`, leaving `minBin = 1` when an entire axis is flat/degenerate.

## 3. Verification Targets & Host Environment
- **Host:** x86-64 Linux, AMD Ryzen 9 7900X3D, `g++ (GCC) 16.2.1`, `clang++`, `bazel 8.4.2`, `clang-format`.
- **Verification matrix:**
  - Regression test reproducing dropped Y/Z bins (_red_ on `upstream/release` `cdf474a`, _green_ on fix).
  - Existing regression test `test/regression/possible-accuracy-problem-30/main.cc`.
  - C++03, C++11, C++17, C++20 compile checks (`-Wall -Wextra -Wconversion` and `clang++ -Werror -Weverything` subset).
  - ASan + UBSan (`-fsanitize=address,undefined`).
  - Native planted-bug check (reverting `< bins->bin.size()` back to `< bins->bin_size`).
  - Stack frame audit (`-fstack-usage`) and linked size (`size`).
  - Pinned CPU-0 interleaved benchmark (`taskset -c 0`, >=25 rounds) measuring BVH build SAH cost, tree depth/nodes, and ray-trace traversal time on X/Y/Z-aligned stacks.
  - Rattle proofs (`//base`, `//opt`, `//:nanort_bridge`, `//:libnanort_rattle.so`), `dup_scan.py`, planted-bug check, and direct C++ FFI parity harness.
