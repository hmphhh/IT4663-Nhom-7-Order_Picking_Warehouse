#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core.hpp"

using namespace std;

namespace warehouse {

struct AlnsConfig {
  double time_limit_s = 5.0;
  uint64_t seed = 42;
  bool enable_shelf_moves = true;
  bool ls_first_improvement = true;
  int ls_max_iterations = 10000;
  int segment_size = 50;
  double reaction_factor = 0.2;
  double sigma1 = 33.0;
  double sigma2 = 9.0;
  double sigma3 = 3.0;
  double min_weight = 0.1;
  double min_destroy_frac = 0.10;
  double max_destroy_frac = 0.35;
  double worst_detour_p = 3.0;
  double init_temp_ratio = 0.05;
  double cooling_rate = 0.995;
};

struct ConvergencePoint {
  double time_s = 0.0;
  int iteration = 0;
  long long best_cost = 0;
};

struct AlnsResult {
  Solution best;
  long long initial_cost = 0;
  int iterations = 0;
  double elapsed_s = 0.0;
  vector<ConvergencePoint> log;
};

AlnsResult solve_alns(const Instance& inst,
                      const AlnsConfig& cfg,
                      const vector<int>& mandatory = {});

void write_convergence_csv(const string& path,
                           const vector<ConvergencePoint>& log);

}
