#include "alns.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
#include <numeric>
#include <random>
#include <stdexcept>
#include <string>
#include <utility>
#include <vector>

using namespace std;

namespace warehouse {

namespace {

vector<char> build_in_tour(const Instance& inst, const Solution& sol) {
  vector<char> in_tour(inst.M + 1, 0);
  for (int s : sol.tour) {
    if (s >= 1 && s <= inst.M) {
      in_tour[s] = 1;
    }
  }
  return in_tour;
}

vector<char> build_mandatory_mask(const Instance& inst,
                                  const vector<int>& mandatory) {
  vector<char> mask(inst.M + 1, 0);
  for (int s : mandatory) {
    if (s >= 1 && s <= inst.M) {
      mask[s] = 1;
    }
  }
  return mask;
}

int count_removable(const Solution& sol, const vector<char>& is_mandatory) {
  int cnt = 0;
  for (int s : sol.tour) {
    if (!is_mandatory[s]) {
      ++cnt;
    }
  }
  return cnt;
}

void destroy_random(const Instance& inst,
                    Solution& sol,
                    vector<char>& in_tour,
                    const vector<char>& is_mandatory,
                    int count,
                    mt19937_64& rng) {
  vector<int> removable;
  removable.reserve(sol.tour.size());
  for (int i = 0; i < static_cast<int>(sol.tour.size()); ++i) {
    if (!is_mandatory[sol.tour[i]]) {
      removable.push_back(i);
    }
  }
  shuffle(removable.begin(), removable.end(), rng);
  int to_remove = min(count, static_cast<int>(removable.size()));
  vector<int> chosen(removable.begin(), removable.begin() + to_remove);
  sort(chosen.rbegin(), chosen.rend());
  for (int pos : chosen) {
    int shelf = sol.tour[pos];
    apply_remove(inst, sol, pos);
    in_tour[shelf] = 0;
  }
}

void destroy_worst_detour(const Instance& inst,
                          Solution& sol,
                          vector<char>& in_tour,
                          const vector<char>& is_mandatory,
                          int count,
                          double p_exp,
                          mt19937_64& rng) {
  uniform_real_distribution<double> u01(0.0, 1.0);
  for (int step = 0; step < count; ++step) {
    vector<pair<long long, int>> cands;
    cands.reserve(sol.tour.size());
    for (int pos = 0; pos < static_cast<int>(sol.tour.size()); ++pos) {
      if (!is_mandatory[sol.tour[pos]]) {
        long long saving = -removeDelta(inst, sol, pos);
        cands.emplace_back(saving, pos);
      }
    }
    if (cands.empty()) {
      break;
    }
    sort(cands.begin(), cands.end(), [](const auto& a, const auto& b) {
      return a.first > b.first;
    });
    double scaled = pow(u01(rng), p_exp) * static_cast<double>(cands.size());
    int idx = min(static_cast<int>(floor(scaled)),
                  static_cast<int>(cands.size()) - 1);
    int pos = cands[idx].second;
    int shelf = sol.tour[pos];
    apply_remove(inst, sol, pos);
    in_tour[shelf] = 0;
  }
}

void destroy_segment(const Instance& inst,
                     Solution& sol,
                     vector<char>& in_tour,
                     const vector<char>& is_mandatory,
                     int count,
                     mt19937_64& rng) {
  int k = static_cast<int>(sol.tour.size());
  if (k == 0) {
    return;
  }
  uniform_int_distribution<int> start_dist(0, k - 1);
  int start = start_dist(rng);
  vector<int> chosen;
  for (int off = 0; off < k && static_cast<int>(chosen.size()) < count; ++off) {
    int pos = (start + off) % k;
    if (!is_mandatory[sol.tour[pos]]) {
      chosen.push_back(pos);
    }
  }
  sort(chosen.rbegin(), chosen.rend());
  for (int pos : chosen) {
    int shelf = sol.tour[pos];
    apply_remove(inst, sol, pos);
    in_tour[shelf] = 0;
  }
}

bool has_deficit(const Instance& inst, const Solution& sol) {
  for (int i = 1; i <= inst.N; ++i) {
    if (sol.covered[i] < inst.q[i]) {
      return true;
    }
  }
  return false;
}

pair<int, long long> cheapest_position(const Instance& inst,
                                       const Solution& sol,
                                       int shelf) {
  int best_pos = 0;
  long long best_delta = numeric_limits<long long>::max();
  int limit = static_cast<int>(sol.tour.size());
  for (int p = 0; p <= limit; ++p) {
    long long delta = insertDelta(inst, sol, shelf, p);
    if (delta < best_delta) {
      best_delta = delta;
      best_pos = p;
    }
  }
  return {best_pos, best_delta};
}

void repair_coverage_cheapest(const Instance& inst,
                              Solution& sol,
                              vector<char>& in_tour,
                              const vector<double>& supply,
                              mt19937_64& rng) {
  uniform_real_distribution<double> noise_dist(0.98, 1.02);
  while (has_deficit(inst, sol)) {
    int best_j = -1;
    int best_pos = 0;
    double best_score = numeric_limits<double>::infinity();
    for (int j = 1; j <= inst.M; ++j) {
      if (in_tour[j]) {
        continue;
      }
      double wcov = 0.0;
      for (int i = 1; i <= inst.N; ++i) {
        long long rem = static_cast<long long>(inst.q[i]) - sol.covered[i];
        if (rem > 0 && inst.Q[i][j] > 0) {
          double gain =
              static_cast<double>(min<long long>(rem, inst.Q[i][j]));
          wcov += gain / max(1.0, supply[i]);
        }
      }
      if (wcov <= 0.0) {
        continue;
      }
      auto [pos, delta] = cheapest_position(inst, sol, j);
      double cost_term = static_cast<double>(max(1LL, delta));
      double score = (cost_term / wcov) * noise_dist(rng);
      if (score < best_score) {
        best_score = score;
        best_j = j;
        best_pos = pos;
      }
    }
    if (best_j == -1) {
      break;
    }
    apply_insert(inst, sol, best_j, best_pos);
    in_tour[best_j] = 1;
  }
}

void repair_bottleneck_first(const Instance& inst,
                             Solution& sol,
                             vector<char>& in_tour,
                             const vector<double>& supply,
                             mt19937_64& rng) {
  uniform_real_distribution<double> noise_dist(0.98, 1.02);
  vector<long long> avail(inst.N + 1, 0);
  for (int i = 1; i <= inst.N; ++i) {
    for (int j = 1; j <= inst.M; ++j) {
      if (!in_tour[j]) {
        avail[i] += inst.Q[i][j];
      }
    }
  }
  while (has_deficit(inst, sol)) {
    int bottleneck = -1;
    double worst_ratio = -1.0;
    for (int i = 1; i <= inst.N; ++i) {
      long long rem = static_cast<long long>(inst.q[i]) - sol.covered[i];
      if (rem > 0) {
        double denom = max(1.0, static_cast<double>(avail[i]));
        double ratio = static_cast<double>(rem) / denom;
        if (ratio > worst_ratio) {
          worst_ratio = ratio;
          bottleneck = i;
        }
      }
    }
    if (bottleneck == -1) {
      break;
    }
    int best_j = -1;
    int best_pos = 0;
    double best_score = numeric_limits<double>::infinity();
    for (int j = 1; j <= inst.M; ++j) {
      if (in_tour[j] || inst.Q[bottleneck][j] <= 0) {
        continue;
      }
      double wcov = 0.0;
      for (int i = 1; i <= inst.N; ++i) {
        long long rem = static_cast<long long>(inst.q[i]) - sol.covered[i];
        if (rem > 0 && inst.Q[i][j] > 0) {
          double mult = (i == bottleneck) ? 2.0 : 1.0;
          double gain =
              static_cast<double>(min<long long>(rem, inst.Q[i][j]));
          wcov += mult * gain / max(1.0, supply[i]);
        }
      }
      if (wcov <= 0.0) {
        continue;
      }
      auto [pos, delta] = cheapest_position(inst, sol, j);
      double cost_term = static_cast<double>(max(1LL, delta));
      double score = (cost_term / wcov) * noise_dist(rng);
      if (score < best_score) {
        best_score = score;
        best_j = j;
        best_pos = pos;
      }
    }
    if (best_j == -1) {
      break;
    }
    apply_insert(inst, sol, best_j, best_pos);
    in_tour[best_j] = 1;
    for (int i = 1; i <= inst.N; ++i) {
      avail[i] -= inst.Q[i][best_j];
    }
  }
}

template <size_t K>
int select_roulette(const array<double, K>& weights, mt19937_64& rng) {
  double sum = accumulate(weights.begin(), weights.end(), 0.0);
  uniform_real_distribution<double> dist(0.0, sum);
  double r = dist(rng);
  double acc = 0.0;
  for (size_t i = 0; i < K; ++i) {
    acc += weights[i];
    if (r <= acc) {
      return static_cast<int>(i);
    }
  }
  return static_cast<int>(K - 1);
}

template <size_t K>
void update_weights(array<double, K>& weights,
                    array<double, K>& scores,
                    array<int, K>& uses,
                    double rho,
                    double min_w) {
  for (size_t i = 0; i < K; ++i) {
    if (uses[i] > 0) {
      double avg = scores[i] / static_cast<double>(uses[i]);
      weights[i] = max(min_w, (1.0 - rho) * weights[i] + rho * avg);
    }
    scores[i] = 0.0;
    uses[i] = 0;
  }
}

}

AlnsResult solve_alns(const Instance& inst,
                      const AlnsConfig& cfg,
                      const vector<int>& mandatory) {
  auto t_start = chrono::steady_clock::now();
  mt19937_64 rng(cfg.seed);

  vector<double> supply(inst.N + 1, 0.0);
  for (int i = 1; i <= inst.N; ++i) {
    for (int j = 1; j <= inst.M; ++j) {
      supply[i] += inst.Q[i][j];
    }
  }
  vector<char> is_mandatory = build_mandatory_mask(inst, mandatory);

  LocalSearchConfig ls_cfg;
  ls_cfg.enable_shelf_moves = cfg.enable_shelf_moves;
  ls_cfg.first_improvement = cfg.ls_first_improvement;
  ls_cfg.max_iterations = cfg.ls_max_iterations;

  Solution current = joint_greedy(inst, mandatory);
  if (!current.is_feasible(inst)) {
    current = two_stage_greedy(inst, mandatory);
  }
  hybrid_local_search(inst, current, mandatory, ls_cfg);

  Solution best = current;
  AlnsResult result;
  result.best = best;
  result.initial_cost = best.cost;

  auto elapsed_now = [&]() {
    auto dt = chrono::steady_clock::now() - t_start;
    return chrono::duration<double>(dt).count();
  };
  result.log.push_back({elapsed_now(), 0, best.cost});

  array<double, 3> d_weights = {1.0, 1.0, 1.0};
  array<double, 3> d_scores = {0.0, 0.0, 0.0};
  array<int, 3> d_uses = {0, 0, 0};

  array<double, 2> r_weights = {1.0, 1.0};
  array<double, 2> r_scores = {0.0, 0.0};
  array<int, 2> r_uses = {0, 0};

  double init_c = static_cast<double>(max(1LL, current.cost));
  double temp = max(1.0, cfg.init_temp_ratio * init_c / log(2.0));
  uniform_real_distribution<double> u01(0.0, 1.0);

  int iter = 0;
  while (elapsed_now() < cfg.time_limit_s) {
    int removable = count_removable(current, is_mandatory);
    if (removable == 0) {
      break;
    }
    ++iter;

    int min_q =
        max(1, static_cast<int>(floor(cfg.min_destroy_frac * removable)));
    int max_q =
        max(min_q, static_cast<int>(ceil(cfg.max_destroy_frac * removable)));
    max_q = min(max_q, removable);
    uniform_int_distribution<int> q_dist(min_q, max_q);
    int q_rem = q_dist(rng);

    int d_op = select_roulette(d_weights, rng);
    int r_op = select_roulette(r_weights, rng);
    ++d_uses[d_op];
    ++r_uses[r_op];

    Solution cand = current;
    vector<char> in_tour = build_in_tour(inst, cand);

    if (d_op == 0) {
      destroy_random(inst, cand, in_tour, is_mandatory, q_rem, rng);
    } else if (d_op == 1) {
      destroy_worst_detour(
          inst, cand, in_tour, is_mandatory, q_rem, cfg.worst_detour_p, rng);
    } else {
      destroy_segment(inst, cand, in_tour, is_mandatory, q_rem, rng);
    }

    if (r_op == 0) {
      repair_coverage_cheapest(inst, cand, in_tour, supply, rng);
    } else {
      repair_bottleneck_first(inst, cand, in_tour, supply, rng);
    }

    if (cand.is_feasible(inst)) {
      hybrid_local_search(inst, cand, mandatory, ls_cfg);
      long long delta = cand.cost - current.cost;
      if (cand.cost < best.cost) {
        best = cand;
        current = move(cand);
        d_scores[d_op] += cfg.sigma1;
        r_scores[r_op] += cfg.sigma1;
        result.log.push_back({elapsed_now(), iter, best.cost});
      } else if (delta < 0) {
        current = move(cand);
        d_scores[d_op] += cfg.sigma2;
        r_scores[r_op] += cfg.sigma2;
      } else {
        double prob = exp(-static_cast<double>(delta) / temp);
        if (u01(rng) < prob) {
          current = move(cand);
          d_scores[d_op] += cfg.sigma3;
          r_scores[r_op] += cfg.sigma3;
        }
      }
    }

    temp = max(1e-6, temp * cfg.cooling_rate);

    if (cfg.segment_size > 0 && iter % cfg.segment_size == 0) {
      update_weights(
          d_weights, d_scores, d_uses, cfg.reaction_factor, cfg.min_weight);
      update_weights(
          r_weights, r_scores, r_uses, cfg.reaction_factor, cfg.min_weight);
    }
  }

  result.best = best;
  result.iterations = iter;
  result.elapsed_s = elapsed_now();
  return result;
}

void write_convergence_csv(const string& path,
                           const vector<ConvergencePoint>& log) {
  ofstream out(path);
  if (!out) {
    throw runtime_error("Cannot open convergence log file: " + path);
  }
  out << "time_s,iteration,best_cost\n";
  out << fixed << setprecision(6);
  for (const auto& pt : log) {
    out << pt.time_s << ',' << pt.iteration << ',' << pt.best_cost << '\n';
  }
}

}
