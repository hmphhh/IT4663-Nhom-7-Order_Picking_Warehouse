#include "alns.hpp"

#include <algorithm>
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
  // Optimal route uses zero-stock shortcut shelf 4: 0 -> 1 -> 4 -> 2 -> 0 (10+2+2+12 = 26).
  assert(mapped.cost == 26);
}

void test_config_defaults_and_noise_override() {
  AlnsConfig cfg;
  assert(abs(cfg.repair_noise - 0.30) < 1e-12);
  assert(cfg.segment_size == 20);

  Instance orig = make_random_instance(12, 30, 555);
  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);
  cfg.time_limit_s = 0.0;
  cfg.max_iterations = 40;
  cfg.seed = 101;
  cfg.repair_noise = 0.25;
  AlnsResult r1 = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  AlnsResult r2 = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  assert(r1.iterations == 40);
  assert(r1.best.cost == r2.best.cost);
  assert(r1.best.tour == r2.best.tour);
  Solution m1 = map_solution_to_original(r1.best, prep, orig);
  assert(verify_solution(orig, m1).valid);

  // Out-of-range repair_noise values must clamp safely to [0.0, 0.99].
  for (double raw_noise : {-0.5, 0.0, 1.5}) {
    AlnsConfig c_clamp = cfg;
    c_clamp.max_iterations = 15;
    c_clamp.repair_noise = raw_noise;
    AlnsResult rc = solve_alns(prep.reduced, c_clamp, prep.mandatory_reduced);
    Solution mc = map_solution_to_original(rc.best, prep, orig);
    assert(verify_solution(orig, mc).valid);
    assert(rc.iterations == 15);
  }
}

void test_symmetric_shortcut_and_no_shelf_moves() {
  // Symmetric non-metric instance: shelf 1 & 2 mandatory (d[1][2] = 50),
  // shelf 3 has 0 stock but d[1][3] + d[3][2] = 2 + 2 = 4 < 50.
  Instance orig;
  orig.N = 2;
  orig.M = 3;
  orig.Q = {
      {},
      {0, 5, 0, 0},
      {0, 0, 5, 0},
  };
  orig.d = {
      {0, 10, 10, 40},
      {10, 0, 50, 2},
      {10, 50, 0, 2},
      {40, 2, 2, 0},
  };
  orig.q = {0, 5, 5};
  orig.detect_symmetry();
  assert(orig.is_symmetric);

  PreprocessResult prep = preprocess(orig);
  assert(prep.feasible);
  assert(prep.orig_to_reduced[3] > 0);

  // With enable_shelf_moves = true, symmetric shortcut shelf 3 is inserted:
  // 0 -> 1 -> 3 -> 2 -> 0 = 10 + 2 + 2 + 10 = 24.
  AlnsConfig cfg_on;
  cfg_on.time_limit_s = 0.0;
  cfg_on.max_iterations = 20;
  cfg_on.seed = 42;
  cfg_on.enable_shelf_moves = true;
  AlnsResult r_on = solve_alns(prep.reduced, cfg_on, prep.mandatory_reduced);
  Solution m_on = map_solution_to_original(r_on.best, prep, orig);
  assert(verify_solution(orig, m_on).valid);
  assert(m_on.cost == 24);

  // With enable_shelf_moves = false, shortcut insertion is suppressed (cost = 70).
  AlnsConfig cfg_off = cfg_on;
  cfg_off.enable_shelf_moves = false;
  AlnsResult r_off = solve_alns(prep.reduced, cfg_off, prep.mandatory_reduced);
  Solution m_off = map_solution_to_original(r_off.best, prep, orig);
  assert(verify_solution(orig, m_off).valid);
  assert(m_off.cost == 70);

  // Exhausted budget (time_limit_s = 0, max_iterations = 0) must activate deadline
  // immediately and skip post-greedy HLS/shortcut passes (leaving cost = 70, iters = 0).
  AlnsConfig cfg_exhausted;
  cfg_exhausted.time_limit_s = 0.0;
  cfg_exhausted.max_iterations = 0;
  cfg_exhausted.seed = 42;
  cfg_exhausted.enable_shelf_moves = true;
  AlnsResult r_ex =
      solve_alns(prep.reduced, cfg_exhausted, prep.mandatory_reduced);
  Solution m_ex = map_solution_to_original(r_ex.best, prep, orig);
  assert(verify_solution(orig, m_ex).valid);
  assert(r_ex.iterations == 0);
  assert(m_ex.cost == 70);

  // Tight positive deadline on M=200 must keep log valid and monotonic.
  Instance big = make_random_instance(30, 200, 909);
  PreprocessResult prep_big = preprocess(big);
  assert(prep_big.feasible);
  AlnsConfig cfg_tight;
  cfg_tight.time_limit_s = 0.005;
  cfg_tight.seed = 19;
  AlnsResult r_tight =
      solve_alns(prep_big.reduced, cfg_tight, prep_big.mandatory_reduced);
  Solution m_tight = map_solution_to_original(r_tight.best, prep_big, big);
  assert(verify_solution(big, m_tight).valid);
  assert(!r_tight.log.empty());
  assert(r_tight.log.back().best_cost == r_tight.best.cost);
  for (size_t i = 1; i < r_tight.log.size(); ++i) {
    assert(r_tight.log[i].best_cost <= r_tight.log[i - 1].best_cost);
  }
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

void test_mandatory_shelves_are_reordered() {
  // Regression: Destroy used to skip mandatory shelves, so their visiting order
  // froze in a local optimum (cost 125 for every seed). Brute-force optimum: 97.
  Instance inst;
  inst.N = 6;
  inst.M = 6;
  inst.Q = {
      {0, 0, 0, 0, 0, 0, 0},
      {0, 0, 0, 0, 0, 0, 0},
      {0, 0, 0, 0, 3, 0, 0},
      {0, 0, 0, 0, 0, 1, 0},
      {0, 0, 6, 2, 0, 0, 0},
      {0, 8, 1, 2, 0, 7, 0},
      {0, 7, 0, 6, 0, 0, 4},
  };
  inst.q = {0, 0, 1, 1, 2, 4, 4};
  inst.d = {
      {0, 25, 10, 27, 93, 64, 47},
      {1, 0, 26, 59, 47, 67, 14},
      {31, 90, 0, 46, 54, 83, 69},
      {18, 41, 35, 0, 100, 96, 72},
      {39, 86, 95, 6, 0, 100, 6},
      {1, 28, 30, 34, 37, 0, 89},
      {23, 40, 43, 96, 49, 26, 0},
  };
  inst.detect_symmetry();
  PreprocessResult prep = preprocess(inst);
  assert(prep.feasible);
  assert(!prep.mandatory_reduced.empty());
  assert(static_cast<int>(prep.mandatory_reduced.size()) < prep.reduced.M);

  AlnsConfig cfg;
  cfg.time_limit_s = 0.0;
  cfg.max_iterations = 2000;
  for (uint64_t seed = 1; seed <= 3; ++seed) {
    cfg.seed = seed;
    AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
    Solution orig = map_solution_to_original(res.best, prep, inst);
    assert(verify_solution(inst, orig).valid);
    assert(orig.cost == 97);
  }

  // Shelves the caller marks mandatory must stay in the tour even when they are
  // not needed for coverage, so Repair alone would not bring them back.
  Instance sample = make_official_sample();
  vector<int> forced;
  for (int j = 1; j <= sample.M; ++j) {
    forced.push_back(j);
  }
  cfg.max_iterations = 300;
  AlnsResult all = solve_alns(sample, cfg, forced);
  assert(verify_solution(sample, all.best).valid);
  assert(static_cast<int>(all.best.tour.size()) == sample.M);

  const AlnsResult free_res = solve_alns(sample, cfg);
  for (int j = 1; j <= sample.M; ++j) {
    AlnsResult one = solve_alns(sample, cfg, {j});
    assert(verify_solution(sample, one.best).valid);
    assert(count(one.best.tour.begin(), one.best.tour.end(), j) == 1);
    assert(one.best.cost >= free_res.best.cost);
  }
}

void test_repair_insertion_cache_exact_parity() {
  auto brute_cheapest = [](const Instance& inst, const Solution& sol, int shelf) {
    int best_p = 0;
    long long best_d = numeric_limits<long long>::max();
    const int k = static_cast<int>(sol.tour.size());
    for (int p = 0; p <= k; ++p) {
      long long d = insertDelta(inst, sol, shelf, p);
      if (d < best_d) {
        best_d = d;
        best_p = p;
      }
    }
    return pair<int, long long>{best_p, best_d};
  };

  auto verify_case = [&](const Instance& inst, const vector<pair<int, int>>& steps,
                         bool lazy_skip_odd_initially) {
    Solution sol;
    sol.clear(inst.N);
    vector<char> in_tour(inst.M + 1, 0);
    RepairInsertionCache cache(inst.M);

    // Query initial state (from empty tour K = 0)
    for (int j = 1; j <= inst.M; ++j) {
      if (lazy_skip_odd_initially && (j % 2 == 1)) {
        continue;
      }
      auto got = cache.query(inst, sol, j);
      auto exp = brute_cheapest(inst, sol, j);
      assert(got == exp);
    }

    for (size_t step_idx = 0; step_idx < steps.size(); ++step_idx) {
      const int shelf = steps[step_idx].first;
      const int pos = steps[step_idx].second;
      assert(!in_tour[shelf]);
      apply_insert(inst, sol, shelf, pos);
      in_tour[shelf] = 1;
      cache.on_insert(inst, sol, pos);

      for (int j = 1; j <= inst.M; ++j) {
        if (in_tour[j]) {
          continue;
        }
        // On lazy mode, keep some shelves unqueried until step 2 to test
        // late lazy population alongside updated cached entries.
        if (lazy_skip_odd_initially && step_idx < 2 && (j % 2 == 1)) {
          continue;
        }
        auto got = cache.query(inst, sol, j);
        auto exp = brute_cheapest(inst, sol, j);
        assert(got == exp);
      }
    }
  };

  // Case 1: Symmetric instance with many exact delta ties (verifies smallest-pos tie-breaking)
  {
    Instance inst;
    inst.N = 1;
    inst.M = 12;
    inst.Q.assign(2, vector<int>(inst.M + 1, 1));
    inst.q = {0, 1};
    inst.d.assign(inst.M + 1, vector<long long>(inst.M + 1, 10));
    for (int i = 0; i <= inst.M; ++i) {
      inst.d[i][i] = 0;
    }
    // Add a few distinct distances to mix strict improvements and ties.
    inst.d[0][3] = inst.d[3][0] = 4;
    inst.d[3][7] = inst.d[7][3] = 2;
    inst.d[7][5] = inst.d[5][7] = 6;
    inst.detect_symmetry();

    vector<pair<int, int>> steps = {
        {3, 0}, {7, 1}, {1, 0}, {5, 2}, {9, 4}, {2, 2}, {11, 0},
    };
    verify_case(inst, steps, false);
    verify_case(inst, steps, true);
  }

  // Case 2: Asymmetric non-metric instance with negative insertion deltas and ties
  {
    Instance inst;
    inst.N = 2;
    inst.M = 15;
    inst.Q.assign(3, vector<int>(inst.M + 1, 1));
    inst.q = {0, 1, 1};
    inst.d.assign(inst.M + 1, vector<long long>(inst.M + 1, 0));
    mt19937_64 rng(2026);
    uniform_int_distribution<long long> dist(1, 12);
    for (int u = 0; u <= inst.M; ++u) {
      for (int v = 0; v <= inst.M; ++v) {
        if (u != v) {
          // Small range [1..12] creates both triangle violations and exact ties.
          inst.d[u][v] = dist(rng);
        }
      }
    }
    // Force a huge direct edge so shortcut shelves get negative deltas.
    inst.d[0][4] = 100;
    inst.d[4][8] = 100;
    inst.detect_symmetry();
    assert(!inst.is_symmetric);

    vector<pair<int, int>> steps = {
        {4, 0}, {8, 1}, {2, 0}, {6, 1}, {10, 4}, {12, 2}, {1, 3}, {14, 0}, {7, 5},
    };
    verify_case(inst, steps, false);
    verify_case(inst, steps, true);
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
  test_config_defaults_and_noise_override();
  test_symmetric_shortcut_and_no_shelf_moves();
  test_infeasible_instance();
  test_repair_candidate_cap_and_m1000_throughput();
  test_zero_demand_instance();
  test_all_mandatory_tour_perturbation();
  test_mandatory_shelves_are_reordered();
  test_repair_insertion_cache_exact_parity();
  cout << "All ALNS tests passed\n";
  return 0;
}
