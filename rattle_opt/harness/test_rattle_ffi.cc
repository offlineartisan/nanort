// SPDX-License-Identifier: MIT
// Direct C++ FFI parity & smoke harness for libnanort_rattle.so alongside nanort.h.
#include <cassert>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "nanort.h"
#include "nanort_rattle.h"

static uint32_t ref_clamp_bin(int32_t q, uint32_t bin_size) {
  uint32_t nonneg = (q < 0) ? 0u : static_cast<uint32_t>(q);
  uint32_t last = bin_size - 1u;
  return (nonneg < last) ? nonneg : last;
}

static void check_assign_and_accum(const std::vector<int32_t> &qx,
                                   const std::vector<int32_t> &qy,
                                   const std::vector<int32_t> &qz,
                                   uint32_t bin_size, const char *label) {
  const size_t n = qx.size();
  std::vector<uint32_t> ox_b(n, 0xdeadbeefu), oy_b(n, 0xdeadbeefu),
      oz_b(n, 0xdeadbeefu);
  std::vector<uint32_t> ox_o(n, 0xdeadbeefu), oy_o(n, 0xdeadbeefu),
      oz_o(n, 0xdeadbeefu);

  nanort_rattle_sah_assign_3axis_base(qx.data(), n, qy.data(), n, qz.data(), n,
                                      bin_size, ox_b.data(), n, oy_b.data(), n,
                                      oz_b.data(), n);
  nanort_rattle_sah_assign_3axis_opt(qx.data(), n, qy.data(), n, qz.data(), n,
                                     bin_size, ox_o.data(), n, oy_o.data(), n,
                                     oz_o.data(), n);

  std::vector<uint32_t> ref_counts(3u * static_cast<size_t>(bin_size), 0u);
  for (size_t i = 0; i < n; ++i) {
    uint32_t rx = ref_clamp_bin(qx[i], bin_size);
    uint32_t ry = bin_size + ref_clamp_bin(qy[i], bin_size);
    uint32_t rz = 2u * bin_size + ref_clamp_bin(qz[i], bin_size);
    assert(ox_b[i] == rx && ox_o[i] == rx);
    assert(oy_b[i] == ry && oy_o[i] == ry);
    assert(oz_b[i] == rz && oz_o[i] == rz);
    assert(ox_b[i] < bin_size);
    assert(oy_b[i] >= bin_size && oy_b[i] < 2u * bin_size);
    assert(oz_b[i] >= 2u * bin_size && oz_b[i] < 3u * bin_size);
    ref_counts[rx]++;
    ref_counts[ry]++;
    ref_counts[rz]++;
  }

  std::vector<uint32_t> cb(3u * static_cast<size_t>(bin_size), 77u);
  std::vector<uint32_t> co(3u * static_cast<size_t>(bin_size), 88u);
  nanort_rattle_sah_accum_3axis_base(qx.data(), n, qy.data(), n, qz.data(), n,
                                     bin_size, cb.data(), cb.size());
  nanort_rattle_sah_accum_3axis_opt(qx.data(), n, qy.data(), n, qz.data(), n,
                                    bin_size, co.data(), co.size());

  assert(cb == ref_counts);
  assert(co == ref_counts);

  size_t sx = 0, sy = 0, sz = 0;
  for (uint32_t k = 0; k < bin_size; ++k) {
    sx += cb[k];
    sy += cb[bin_size + k];
    sz += cb[2u * bin_size + k];
  }
  assert(sx == n && sy == n && sz == n);
  std::printf("[PASS] FFI parity %s (n=%zu, bin_size=%u, sx=%zu sy=%zu sz=%zu)\n",
              label, n, bin_size, sx, sy, sz);
}

int main() {
  // Check scalar indexing across all 3 axes and multiple bin sizes.
  const uint32_t bin_sizes[] = {1u, 2u, 7u, 8u, 16u, 64u, 256u};
  for (size_t s = 0; s < sizeof(bin_sizes) / sizeof(bin_sizes[0]); ++s) {
    uint32_t B = bin_sizes[s];
    for (uint32_t axis = 0; axis < 3u; ++axis) {
      for (uint32_t idx = 0; idx < B; ++idx) {
        uint32_t expected = axis * B + idx;
        uint32_t got_b = nanort_rattle_sah_bin_idx_base(axis, idx, B);
        uint32_t got_o = nanort_rattle_sah_bin_idx_opt(axis, idx, B);
        assert(got_b == expected);
        assert(got_o == expected);
        assert(got_b < 3u * B);
      }
    }
  }
  std::printf("[PASS] FFI scalar sah_bin_idx parity (all axes & bin sizes)\n");

  // Edge cases: empty, single, negative/overflowing quantized coords.
  check_assign_and_accum({}, {}, {}, 64u, "empty");
  check_assign_and_accum({-2147483647 - 1}, {0}, {2147483647}, 1u, "bin_size_1");
  check_assign_and_accum({-100, -1, 0, 1, 31, 63, 64, 100000},
                         {63, 64, -5, 17, 0, 42, 62, 1},
                         {0, 63, 12, -999, 65, 33, 3, 64},
                         64u, "edge_coords");

  // Deterministic pseudo-random batch (matches real primitive counts).
  std::vector<int32_t> qx, qy, qz;
  uint32_t rng = 0x12345678u;
  auto next_i32 = [&]() -> int32_t {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<int32_t>(rng % 80u) - 8;
  };
  for (size_t i = 0; i < 4096; ++i) {
    qx.push_back(next_i32());
    qy.push_back(next_i32());
    qz.push_back(next_i32());
  }
  check_assign_and_accum(qx, qy, qz, 64u, "random_4096");

  // Cross-check nanort::ContributeBinBuffer directly against Rattle counts!
  const unsigned int B = 64u;
  const unsigned int n = 128u;
  std::vector<float> verts;
  std::vector<unsigned int> faces;
  std::vector<unsigned int> indices;
  std::vector<int32_t> nqx, nqy, nqz;
  for (unsigned int i = 0; i < n; ++i) {
    float cx = static_cast<float>(i) + 0.25f;
    float cy = static_cast<float>(n - 1u - i) * 2.0f + 0.5f;
    float cz = static_cast<float>((i * 37u) % n) * 3.0f + 0.1f;
    float eps = 0.05f;
    unsigned int base = static_cast<unsigned int>(verts.size() / 3u);
    verts.push_back(cx - eps); verts.push_back(cy - eps); verts.push_back(cz - eps);
    verts.push_back(cx + eps); verts.push_back(cy - eps); verts.push_back(cz - eps);
    verts.push_back(cx);       verts.push_back(cy + eps); verts.push_back(cz + eps);
    faces.push_back(base + 0u);
    faces.push_back(base + 1u);
    faces.push_back(base + 2u);
    indices.push_back(i);
  }
  nanort::TriangleMesh<float> mesh(verts.data(), faces.data(), sizeof(float) * 3u);
  nanort::real3<float> bmin, bmax;
  nanort::ComputeBoundingBox(&bmin, &bmax, indices.data(), 0u, n, mesh);
  nanort::BinBuffer<float> bins(B);
  nanort::ContributeBinBuffer(&bins, bmin, bmax, indices.data(), 0u, n, mesh);

  // Extract identical quantized_center inputs matching nanort.h:1319-1337.
  nanort::real3<float> scene_size = bmax - bmin;
  nanort::real3<float> inv_size;
  for (int j = 0; j < 3; ++j) {
    inv_size[j] = (scene_size[j] > 0.0f) ? (static_cast<float>(B) / scene_size[j]) : 0.0f;
  }
  for (unsigned int i = 0; i < n; ++i) {
    nanort::real3<float> pmin, pmax, center;
    mesh.BoundingBoxAndCenter(&pmin, &pmax, &center, indices[i]);
    nanort::real3<float> q = (center - bmin) * inv_size;
    nqx.push_back(static_cast<int32_t>(q[0]));
    nqy.push_back(static_cast<int32_t>(q[1]));
    nqz.push_back(static_cast<int32_t>(q[2]));
  }
  std::vector<uint32_t> rattle_counts(3u * B, 0u);
  nanort_rattle_sah_accum_3axis_opt(nqx.data(), n, nqy.data(), n, nqz.data(), n,
                                    B, rattle_counts.data(), rattle_counts.size());

  int mismatches = 0;
  for (unsigned int k = 0; k < 3u * B; ++k) {
    if (bins.bin[k].count != rattle_counts[k]) {
      if (mismatches < 10) {
        std::printf("[MISMATCH] bin[%u] (axis=%u idx=%u): nanort=%zu rattle=%u\n",
                    k, k / B, k % B, bins.bin[k].count, rattle_counts[k]);
      }
      ++mismatches;
    }
  }
  if (mismatches != 0) {
    std::printf("[FAIL] nanort::ContributeBinBuffer vs Rattle: %d mismatched bins\n",
                mismatches);
    return 1;
  }
  std::printf("[PASS] nanort::ContributeBinBuffer matches Rattle 3-axis counts across all %u bins (0 mismatches)\n",
              3u * B);
  return 0;
}
