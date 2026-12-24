#include "alns.hpp"

#include <cassert>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <random>
#include <string>
#include <vector>

using namespace std;
using namespace warehouse;

namespace {

Instance make_official_sample() {
  Instance inst;
  inst.N = 6;
  inst.M = 5;
  inst.Q = {
      {},
      {0, 3, 2, 2, 4, 2},
      {0, 4, 3, 7, 3, 5},
      {0, 6, 7, 2, 5, 4},
      {0, 2, 3, 3, 2, 1},
      {0, 2, 5, 7, 6, 1},
      {0, 7, 2, 1, 6, 5},
  };
  inst.d = {
      {0, 16, 10, 13, 13, 19},
      {16, 0, 8, 3, 19, 5},
      {10, 8, 0, 7, 23, 11},
      {13, 3, 7, 0, 16, 6},
      {13, 19, 23, 16, 0, 22},
      {19, 5, 11, 6, 22, 0},
  };
  inst.q = {0, 8, 7, 4, 8, 11, 13};
  inst.detect_symmetry();
  return inst;
}

Instance make_single_shelf_instance() {
  Instance inst;
  inst.N = 3;
  inst.M = 3;
  inst.Q = {
      {},
      {0, 10, 1, 1},
      {0, 10, 1, 1},
      {0, 10, 1, 1},
  };
  inst.d = {
      {0, 4, 20, 30},
      {4, 0, 18, 28},
      {20, 18, 0, 15},
      {30, 28, 15, 0},
  };
  inst.q = {0, 5, 6, 7};
  inst.detect_symmetry();
  return inst;
}

Instance make_random_instance(int N, int M, uint64_t seed) {
  mt19937_64 rng(seed);
  uniform_int_distribution<int> coord_dist(0, 100);
  vector<int> x(M + 1);
  vector<int> y(M + 1);
  for (int j = 0; j <= M; ++j) {
    x[j] = coord_dist(rng);
    y[j] = coord_dist(rng);
  }
  Instance inst;
  inst.N = N;
  inst.M = M;
  inst.d.assign(M + 1, vector<long long>(M + 1, 0));
  for (int u = 0; u <= M; ++u) {
    for (int v = 0; v <= M; ++v) {
      long long dx = x[u] - x[v];
      long long dy = y[u] - y[v];
      inst.d[u][v] = static_cast<long long>(llround(hypot(dx, dy)));
    }
  }
  uniform_int_distribution<int> stock_dist(0, 10);
  inst.Q.assign(N + 1, vector<int>(M + 1, 0));
  inst.q.assign(N + 1, 0);
  for (int i = 1; i <= N; ++i) {
    int total = 0;
    for (int j = 1; j <= M; ++j) {
      inst.Q[i][j] = stock_dist(rng);
      total += inst.Q[i][j];
    }
    inst.q[i] = max(1, total / 6);
  }
  inst.detect_symmetry();
  return inst;
}

void test_official_sample() {
  Instance orig = make_official_sample();
  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);
  AlnsConfig cfg;
  cfg.time_limit_s = 0.3;
  cfg.seed = 42;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  VerificationResult vr = verify_solution(orig, mapped);
  assert(vr.valid);
  assert(mapped.cost == 42);
  assert(!res.log.empty());
  assert(res.log.back().best_cost == res.best.cost);
  for (size_t i = 1; i < res.log.size(); ++i) {
    assert(res.log[i].best_cost <= res.log[i - 1].best_cost);
  }
}

void test_single_shelf_k1() {
  Instance orig = make_single_shelf_instance();
  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);
  AlnsConfig cfg;
  cfg.time_limit_s = 0.1;
  cfg.seed = 7;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  VerificationResult vr = verify_solution(orig, mapped);
  assert(vr.valid);
  assert(mapped.tour.size() == 1);
  assert(mapped.cost == 8);
}

void test_ablation_modes_and_log() {
  Instance orig = make_random_instance(20, 60, 12345);
  PreprocessResult prep = preprocess(orig);
  AlnsConfig cfg_a;
  cfg_a.time_limit_s = 0.0;
  cfg_a.max_iterations = 20;
  cfg_a.seed = 99;
  cfg_a.enable_shelf_moves = true;
  AlnsResult r1 = solve_alns(prep.reduced, cfg_a, prep.mandatory_reduced);
  Solution m1 = map_solution_to_original(r1.best, prep, orig);
  assert(verify_solution(orig, m1).valid);
  assert(r1.best.cost <= r1.initial_cost);
  assert(r1.iterations == 20);

  AlnsConfig cfg_b = cfg_a;
  cfg_b.enable_shelf_moves = false;
  AlnsResult r2 = solve_alns(prep.reduced, cfg_b, prep.mandatory_reduced);
  Solution m2 = map_solution_to_original(r2.best, prep, orig);
  assert(verify_solution(orig, m2).valid);

  AlnsResult r3 = solve_alns(orig, cfg_a);
  assert(verify_solution(orig, r3.best).valid);

  const filesystem::path log_path =
      filesystem::temp_directory_path() / "alns_test_conv.csv";
  write_convergence_csv(log_path.string(), r1.log);
  {
    ifstream f(log_path);
    string header;
    getline(f, header);
    assert(header == "time_s,iteration,best_cost");
  }
  filesystem::remove(log_path);
}

void test_large_instance_runtime() {
  Instance orig = make_random_instance(50, 200, 2026);
  PreprocessResult prep = preprocess(orig);
  AlnsConfig cfg;
  cfg.time_limit_s = 0.3;
  cfg.seed = 11;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  assert(verify_solution(orig, mapped).valid);
  assert(res.best.cost <= res.initial_cost);
}

void test_deterministic_seed_reproducibility() {
  Instance orig = make_random_instance(20, 60, 777);
  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);

  AlnsConfig cfg;
  cfg.time_limit_s = 0.0;
  cfg.max_iterations = 150;
  cfg.seed = 2026;

  AlnsResult r1 = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  AlnsResult r2 = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);

  assert(r1.iterations == 150);
  assert(r1.iterations == r2.iterations);
  assert(r1.best.cost == r2.best.cost);
  assert(r1.best.tour == r2.best.tour);

  Solution m1 = map_solution_to_original(r1.best, prep, orig);
  assert(verify_solution(orig, m1).valid);
}

void test_asymmetric_non_triangle_instance() {
  Instance orig;
  orig.N = 2;
  orig.M = 4;
  // Shelf 4 has Q[*][4] = 0 (useless) but acts as strict shortcut:
  // d[1][4] + d[4][2] = 2 + 2 = 4 < d[1][2] = 50.
  // Asymmetric: d[u][v] != d[v][u].
  orig.Q = {
      {},
      {0, 5, 0, 1, 0},
      {0, 0, 5, 1, 0},
  };
  orig.d = {
      {0, 10, 40, 35, 30},
      {30, 0, 50, 25, 2},
      {12, 20, 0, 30, 25},
      {28, 15, 22, 0, 18},
      {25, 15, 2, 20, 0},
  };
  orig.q = {0, 5, 5};
  orig.detect_symmetry();
  assert(!orig.is_symmetric);

  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);
  assert(prep.orig_to_reduced[4] > 0);

  AlnsConfig cfg;
  cfg.time_limit_s = 0.2;
  cfg.seed = 42;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  VerificationResult vr = verify_solution(orig, mapped);
  assert(vr.valid);
  assert(mapped.cost == mapped.recompute_cost(orig));
}

void test_infeasible_instance() {
  Instance orig;
  orig.N = 2;
  orig.M = 3;
  orig.Q = {
      {},
      {0, 1, 2, 1},  // total supply = 4 < q[1] = 10
      {0, 5, 5, 5},
  };
  orig.d = {
      {0, 5, 6, 7},
      {5, 0, 4, 3},
      {6, 4, 0, 5},
      {7, 3, 5, 0},
  };
  orig.q = {0, 10, 3};
  orig.detect_symmetry();

  PreprocessResult prep = preprocess(orig);
  assert(!prep.feasible);

  AlnsConfig cfg;
  cfg.time_limit_s = 0.1;
  cfg.seed = 42;
  AlnsResult res = solve_alns(orig, cfg);
  assert(!res.best.is_feasible(orig));
  assert(res.iterations == 0);
}

void test_repair_candidate_cap_and_m1000_throughput() {
  {
    Instance orig = make_random_instance(25, 100, 314);
    PreprocessResult prep = preprocess(orig);
    assert(prep.feasible);
    AlnsConfig cfg;
    cfg.max_repair_candidates = 16;
    cfg.time_limit_s = 0.0;
    cfg.max_iterations = 40;
    cfg.seed = 314;
    AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
    Solution mapped = map_solution_to_original(res.best, prep, orig);
    assert(verify_solution(orig, mapped).valid);
    assert(res.best.cost <= res.initial_cost);
    assert(res.iterations == 40);
  }

  {
    Instance orig = make_random_instance(50, 1000, 1000);
    PreprocessResult prep = preprocess(orig);
    assert(prep.feasible);

    AlnsConfig cfg_all;
    cfg_all.time_limit_s = 0.5;
    cfg_all.seed = 1000;
    cfg_all.max_repair_candidates = 0;
    AlnsResult r_all = solve_alns(prep.reduced, cfg_all, prep.mandatory_reduced);
    Solution m_all = map_solution_to_original(r_all.best, prep, orig);
    assert(verify_solution(orig, m_all).valid);
    assert(r_all.best.cost <= r_all.initial_cost);

    AlnsConfig cfg_cap = cfg_all;
    cfg_cap.max_repair_candidates = 32;
    AlnsResult r_cap = solve_alns(prep.reduced, cfg_cap, prep.mandatory_reduced);
    Solution m_cap = map_solution_to_original(r_cap.best, prep, orig);
    assert(verify_solution(orig, m_cap).valid);
    assert(r_cap.best.cost <= r_cap.initial_cost);

    cout << "M=1000 iters (all vs cap=32): " << r_all.iterations << " (cost "
         << r_all.best.cost << ") vs " << r_cap.iterations << " (cost "
         << r_cap.best.cost << ")\n";
  }
}

void test_zero_demand_instance() {
  Instance orig;
  orig.N = 2;
  orig.M = 3;
  orig.Q = {
      {},
      {0, 2, 1, 3},
      {0, 1, 4, 2},
  };
  orig.d = {
      {0, 10, 3, 8},
      {10, 0, 5, 5},
      {3, 5, 0, 5},
      {8, 5, 5, 0},
  };
  orig.q = {0, 0, 0};
  orig.detect_symmetry();

  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);

  Solution s_ts = two_stage_greedy(orig);
  assert(verify_solution(orig, s_ts).valid);
  assert(s_ts.cost == 6);
  Solution s_jg = joint_greedy(orig);
  assert(verify_solution(orig, s_jg).valid);
  assert(s_jg.cost == 6);

  AlnsConfig cfg;
  cfg.time_limit_s = 0.0;
  cfg.max_iterations = 20;
  cfg.seed = 42;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  VerificationResult vr = verify_solution(orig, mapped);
  assert(vr.valid);
  assert(mapped.tour.size() >= 1);
  assert(mapped.cost == 6);
  assert(res.iterations == 20);
  assert(!res.log.empty());
  assert(res.log.back().best_cost == 6);

  AlnsResult res2 = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  assert(res2.iterations == res.iterations);
  assert(res2.best.cost == res.best.cost);
  assert(res2.best.tour == res.best.tour);
}

void test_all_mandatory_tour_perturbation() {
  // Subcase A: 1 mandatory shelf (no alternative permutation exists)
  {
    Instance orig;
    orig.N = 1;
    orig.M = 1;
    orig.Q = {
        {},
        {0, 5},
    };
    orig.d = {
        {0, 4},
        {4, 0},
    };
    orig.q = {0, 5};
    orig.detect_symmetry();

    PreprocessResult prep = preprocess(orig);
    assert(prep.feasible);
    assert(prep.mandatory_orig.size() == 1);

    AlnsConfig cfg;
    cfg.time_limit_s = 0.0;
    cfg.max_iterations = 20;
    cfg.seed = 42;
    AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
    Solution mapped = map_solution_to_original(res.best, prep, orig);
    VerificationResult vr = verify_solution(orig, mapped);
    assert(vr.valid);
    assert(mapped.cost == 8);
    assert(res.iterations == 0);
  }

  // Subcase B: 6 all-mandatory shelves on asymmetric distances
  {
    Instance orig;
    orig.N = 6;
    orig.M = 6;
    orig.Q.assign(7, vector<int>(7, 0));
    for (int i = 1; i <= 6; ++i) {
      orig.Q[i][i] = 1;
    }
    orig.q.assign(7, 1);
    orig.q[0] = 0;
    orig.d.assign(7, vector<long long>(7, 0));
    for (int u = 0; u <= 6; ++u) {
      for (int v = 0; v <= 6; ++v) {
        if (u != v) {
          orig.d[u][v] =
              (u < v) ? (10 + u * 3 + v * 5) : (25 + u * 2 + v * 4);
        }
      }
    }
    orig.detect_symmetry();
    assert(!orig.is_symmetric);

    PreprocessResult prep = preprocess(orig);
    assert(prep.feasible);
    assert(prep.mandatory_orig.size() == 6);

    AlnsConfig cfg;
    cfg.time_limit_s = 0.0;
    cfg.max_iterations = 30;
    cfg.seed = 42;
    AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
    Solution mapped = map_solution_to_original(res.best, prep, orig);
    assert(res.iterations == 30);
    assert(verify_solution(orig, mapped).valid);
    assert(mapped.tour.size() == 6);
    assert(mapped.cost <= res.initial_cost);
  }
}

}

int main() {
  test_official_sample();
  test_single_shelf_k1();
  test_ablation_modes_and_log();
  test_large_instance_runtime();
  test_deterministic_seed_reproducibility();
  test_asymmetric_non_triangle_instance();
  test_infeasible_instance();
  test_repair_candidate_cap_and_m1000_throughput();
  test_zero_demand_instance();
  test_all_mandatory_tour_perturbation();
  cout << "All ALNS tests passed\n";
  return 0;
}
