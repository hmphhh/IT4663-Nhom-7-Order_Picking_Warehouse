#include "alns.hpp"

#include <cassert>
#include <cmath>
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
  cfg.time_limit_s = 0.2;
  cfg.seed = 42;
  AlnsResult res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
  Solution mapped = map_solution_to_original(res.best, prep, orig);
  VerificationResult vr = verify_solution(orig, mapped);
  assert(vr.valid);
  assert(mapped.cost <= 44);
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
  cfg_a.time_limit_s = 0.15;
  cfg_a.seed = 99;
  cfg_a.enable_shelf_moves = true;
  AlnsResult r1 = solve_alns(prep.reduced, cfg_a, prep.mandatory_reduced);
  Solution m1 = map_solution_to_original(r1.best, prep, orig);
  assert(verify_solution(orig, m1).valid);
  assert(r1.best.cost <= r1.initial_cost);
  assert(r1.iterations > 0);

  AlnsConfig cfg_b = cfg_a;
  cfg_b.enable_shelf_moves = false;
  AlnsResult r2 = solve_alns(prep.reduced, cfg_b, prep.mandatory_reduced);
  Solution m2 = map_solution_to_original(r2.best, prep, orig);
  assert(verify_solution(orig, m2).valid);

  AlnsResult r3 = solve_alns(orig, cfg_a);
  assert(verify_solution(orig, r3.best).valid);

  const string log_path = "/tmp/alns_test_conv.csv";
  write_convergence_csv(log_path, r1.log);
  ifstream f(log_path);
  string header;
  getline(f, header);
  assert(header == "time_s,iteration,best_cost");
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

}

int main() {
  test_official_sample();
  test_single_shelf_k1();
  test_ablation_modes_and_log();
  test_large_instance_runtime();
  cout << "All ALNS tests passed\n";
  return 0;
}
