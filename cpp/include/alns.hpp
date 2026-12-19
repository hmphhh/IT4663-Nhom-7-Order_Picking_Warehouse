#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "core.hpp"

namespace warehouse {

struct AlnsConfig {
  double time_limit_s = 5.0;
  // > 0 with time_limit_s <= 0.0 runs deterministic iteration-bounded mode
  int max_iterations = 0;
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
  // Exponential SA schedule: T0 = init_temp_ratio * c0, Tmin = min_temp_ratio * c0,
  // T(r) = T0 * (Tmin / T0)^r (replaces per-iteration cooling_rate).
  double init_temp_ratio = 0.05;
  double min_temp_ratio = 0.001;
  // 0 = all unused shelves; > 0 keeps the union of top-C shelves by wcov
  // and top-C nearest shelves to the current tour/depot.
  int max_repair_candidates = 0;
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
  std::vector<ConvergencePoint> log;
};

AlnsResult solve_alns(const Instance& inst,
                      const AlnsConfig& cfg,
                      const std::vector<int>& mandatory = {});

void write_convergence_csv(const std::string& path,
                           const std::vector<ConvergencePoint>& log);

}  // namespace warehouse
