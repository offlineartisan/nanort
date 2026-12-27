// SPDX-License-Identifier: MIT
// Regression test + BVH SAH cost & ray-traversal benchmark for ContributeBinBuffer Y/Z axes.
#include <algorithm>
#include <cassert>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <vector>

#include "nanort.h"

static float SurfaceArea(const float bmin[3], const float bmax[3]) {
  float dx = std::max(0.0f, bmax[0] - bmin[0]);
  float dy = std::max(0.0f, bmax[1] - bmin[1]);
  float dz = std::max(0.0f, bmax[2] - bmin[2]);
  return 2.0f * (dx * dy + dy * dz + dz * dx);
}

static double ComputeBVHSahCost(const nanort::BVHAccel<float> &accel,
                                float c_trav = 0.2f, float c_isect = 1.0f) {
  const std::vector<nanort::BVHNode<float> > &nodes = accel.GetNodes();
  if (nodes.empty()) return 0.0;
  float root_sa = SurfaceArea(nodes[0].bmin, nodes[0].bmax);
  if (root_sa <= 0.0f) return 0.0;
  double cost = 0.0;
  for (size_t i = 0; i < nodes.size(); ++i) {
    float sa = SurfaceArea(nodes[i].bmin, nodes[i].bmax);
    double prob = static_cast<double>(sa) / static_cast<double>(root_sa);
    if (nodes[i].flag == 1) {
      cost += prob * static_cast<double>(nodes[i].data[0]) * c_isect;
    } else if (nodes[i].flag == 0) {
      cost += prob * c_trav;
    }
  }
  return cost;
}

static void BuildAxisClusterMesh(int dominant_axis, int num_tris,
                                 std::vector<float> *verts,
                                 std::vector<unsigned int> *faces) {
  verts->clear();
  faces->clear();
  verts->reserve(static_cast<size_t>(num_tris) * 9u);
  faces->reserve(static_cast<size_t>(num_tris) * 3u);

  // Two tight clusters separated by a wide gap along `dominant_axis`.
  // Perpendicular axes share identical bounds so SAH should strongly prefer
  // splitting on `dominant_axis` near the gap!
  int a1 = (dominant_axis + 1) % 3;
  int a2 = (dominant_axis + 2) % 3;
  uint32_t rng = 0x9e3779b9u ^ static_cast<uint32_t>(dominant_axis * 17);
  auto rand01 = [&]() -> float {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<float>(rng & 0x00ffffffu) / static_cast<float>(0x01000000u);
  };

  for (int i = 0; i < num_tris; ++i) {
    float c[3];
    // Cluster 0 has 10% of tris at [0, 1]; cluster 1 has 90% at [90, 91].
    bool small_cluster = (i < num_tris / 10);
    c[dominant_axis] = small_cluster ? (rand01() * 1.0f) : (90.0f + rand01() * 1.0f);
    // Identical span on perpendicular axes, making wrong-axis splits expensive.
    c[a1] = rand01() * 20.0f;
    c[a2] = rand01() * 20.0f;

    // Small triangles oriented perpendicular to dominant_axis.
    float p0[3] = {c[0], c[1], c[2]};
    float p1[3] = {c[0], c[1], c[2]};
    float p2[3] = {c[0], c[1], c[2]};
    p1[a1] += 0.25f;
    p2[a2] += 0.25f;

    unsigned int base = static_cast<unsigned int>(verts->size() / 3u);
    verts->push_back(p0[0]); verts->push_back(p0[1]); verts->push_back(p0[2]);
    verts->push_back(p1[0]); verts->push_back(p1[1]); verts->push_back(p1[2]);
    verts->push_back(p2[0]); verts->push_back(p2[1]); verts->push_back(p2[2]);
    faces->push_back(base + 0u);
    faces->push_back(base + 1u);
    faces->push_back(base + 2u);
  }
}

static void RunScenario(const char *name, int dominant_axis, int num_tris,
                        int num_rays, int rounds) {
  std::vector<float> verts;
  std::vector<unsigned int> faces;
  BuildAxisClusterMesh(dominant_axis, num_tris, &verts, &faces);

  nanort::TriangleMesh<float> mesh(verts.data(), faces.data(), sizeof(float) * 3u);
  nanort::TriangleSAHPred<float> pred(verts.data(), faces.data(), sizeof(float) * 3u);
  nanort::BVHBuildOptions<float> opts;
  nanort::BVHAccel<float> accel;

  double build_ms_med = 0.0;
  std::vector<double> build_times;
  for (int r = 0; r < rounds + 3; ++r) {
    auto t0 = std::chrono::steady_clock::now();
    bool ok = accel.Build(static_cast<unsigned int>(num_tris), mesh, pred, opts);
    auto t1 = std::chrono::steady_clock::now();
    assert(ok);
    if (r >= 3) {
      build_times.push_back(
          std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
  }
  std::sort(build_times.begin(), build_times.end());
  build_ms_med = build_times[build_times.size() / 2];

  double sah = ComputeBVHSahCost(accel);
  const std::vector<nanort::BVHNode<float> > &nodes = accel.GetNodes();
  int root_axis = nodes.empty() ? -1 : nodes[0].axis;
  nanort::BVHBuildStatistics st = accel.GetStatistics();

  // Generate rays sweeping across the gap perpendicular to dominant_axis.
  int a1 = (dominant_axis + 1) % 3;
  int a2 = (dominant_axis + 2) % 3;
  std::vector<nanort::Ray<float> > rays(static_cast<size_t>(num_rays));
  uint32_t rng = 0x517cc1b7u;
  auto rand01 = [&]() -> float {
    rng ^= rng << 13;
    rng ^= rng >> 17;
    rng ^= rng << 5;
    return static_cast<float>(rng & 0x00ffffffu) / static_cast<float>(0x01000000u);
  };
  for (int i = 0; i < num_rays; ++i) {
    rays[static_cast<size_t>(i)].org[dominant_axis] = -10.0f;
    rays[static_cast<size_t>(i)].org[a1] = rand01() * 20.0f;
    rays[static_cast<size_t>(i)].org[a2] = rand01() * 20.0f;
    rays[static_cast<size_t>(i)].dir[dominant_axis] = 1.0f;
    rays[static_cast<size_t>(i)].dir[a1] = (rand01() - 0.5f) * 0.1f;
    rays[static_cast<size_t>(i)].dir[a2] = (rand01() - 0.5f) * 0.1f;
    rays[static_cast<size_t>(i)].min_t = 0.0f;
    rays[static_cast<size_t>(i)].max_t = 1.0e+30f;
  }

  nanort::TriangleIntersector<float, nanort::TriangleIntersection<float> >
      isector(verts.data(), faces.data(), sizeof(float) * 3u);
  std::vector<double> trace_times;
  size_t hits = 0;
  for (int r = 0; r < rounds + 5; ++r) {
    size_t local_hits = 0;
    auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < num_rays; ++i) {
      nanort::TriangleIntersection<float> isect;
      if (accel.Traverse(rays[static_cast<size_t>(i)], isector, &isect)) {
        ++local_hits;
      }
    }
    auto t1 = std::chrono::steady_clock::now();
    if (r >= 5) {
      trace_times.push_back(
          std::chrono::duration<double, std::milli>(t1 - t0).count());
    }
    hits = local_hits;
  }
  std::sort(trace_times.begin(), trace_times.end());
  double trace_ms_med = trace_times[trace_times.size() / 2];

  std::printf("%s: root_axis=%d sah=%.4f nodes=%zu leaves=%u depth=%u build_ms=%.3f trace_ms=%.3f hits=%zu\n",
              name, root_axis, sah, nodes.size(), st.num_leaf_nodes,
              st.max_tree_depth, build_ms_med, trace_ms_med, hits);
}

int main(int argc, char **argv) {
  int num_tris = (argc > 1) ? std::atoi(argv[1]) : 10000;
  int num_rays = (argc > 2) ? std::atoi(argv[2]) : 50000;
  int rounds = (argc > 3) ? std::atoi(argv[3]) : 25;
  RunScenario("X_gap_10_90", 0, num_tris, num_rays, rounds);
  RunScenario("Y_gap_10_90", 1, num_tris, num_rays, rounds);
  RunScenario("Z_gap_10_90", 2, num_tris, num_rays, rounds);
  return 0;
}
