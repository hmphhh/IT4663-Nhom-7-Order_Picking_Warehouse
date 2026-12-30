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
  const double safe_p = max(1e-6, p_exp);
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
    double scaled = pow(u01(rng), safe_p) * static_cast<double>(cands.size());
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

struct Deadline {
  bool active = false;
  chrono::steady_clock::time_point limit{};

  bool expired() const {
    return active && chrono::steady_clock::now() >= limit;
  }
};

uniform_real_distribution<double> make_noise_dist(double repair_noise) {
  const double clamped = min(0.99, max(0.0, repair_noise));
  return uniform_real_distribution<double>(1.0 - clamped, 1.0 + clamped);
}

bool all_demands_zero(const Instance& inst) {
  for (int i = 1; i <= inst.N; ++i) {
    if (inst.q[i] > 0) {
      return false;
    }
  }
  return true;
}

void ensure_non_empty_tour(const Instance& inst,
                           Solution& sol,
                           vector<char>& in_tour,
                           double repair_noise,
                           mt19937_64& rng) {
  if (!sol.tour.empty() || inst.M <= 0) {
    return;
  }
  auto noise_dist = make_noise_dist(repair_noise);
  int best_j = -1;
  double best_score = numeric_limits<double>::infinity();
  long long best_delta = numeric_limits<long long>::max();
  for (int j = 1; j <= inst.M; ++j) {
    long long delta = insertDelta(inst, sol, j, 0);
    double score = static_cast<double>(max(1LL, delta)) * noise_dist(rng);
    if (score < best_score ||
        (score == best_score &&
         (delta < best_delta || (delta == best_delta && j < best_j)))) {
      best_score = score;
      best_delta = delta;
      best_j = j;
    }
  }
  if (best_j != -1) {
    apply_insert(inst, sol, best_j, 0);
    in_tour[best_j] = 1;
  }
}

bool reinsert_mandatory_shelves(const Instance& inst,
                                Solution& sol,
                                vector<char>& in_tour,
                                vector<int>& removed_shelves,
                                double repair_noise,
                                const Deadline& deadline,
                                mt19937_64& rng) {
  shuffle(removed_shelves.begin(), removed_shelves.end(), rng);
  auto noise_dist = make_noise_dist(repair_noise);
  for (int shelf : removed_shelves) {
    if (deadline.expired()) {
      return false;
    }
    int best_pos = 0;
    double best_score = numeric_limits<double>::infinity();
    long long best_delta = numeric_limits<long long>::max();
    const int limit = static_cast<int>(sol.tour.size());
    for (int p = 0; p <= limit; ++p) {
      long long delta = insertDelta(inst, sol, shelf, p);
      double score = static_cast<double>(max(1LL, delta)) * noise_dist(rng);
      if (score < best_score ||
          (score == best_score && delta < best_delta)) {
        best_score = score;
        best_delta = delta;
        best_pos = p;
      }
    }
    apply_insert(inst, sol, shelf, best_pos);
    in_tour[shelf] = 1;
  }
  return true;
}

// Greedily insert unused shelves whose insertion strictly lowers tour cost
// (insertDelta < 0), exploiting non-metric shortcut shelves kept by preprocess.
// On metric/Euclidean instances, the first scan finds no negative delta and exits
// in one O((M - K) * K) pass. Returns true if at least one shelf was inserted.
bool insert_shortcut_shelves(const Instance& inst,
                             Solution& sol,
                             vector<char>& in_tour,
                             const Deadline& deadline) {
  bool any_inserted = false;
  vector<int> edge_u;
  vector<int> edge_v;
  vector<long long> edge_d;

  while (static_cast<int>(sol.tour.size()) < inst.M) {
    if (deadline.expired()) {
      break;
    }
    const int k = static_cast<int>(sol.tour.size());
    if (k == 0) {
      break;
    }
    edge_u.resize(k + 1);
    edge_v.resize(k + 1);
    edge_d.resize(k + 1);
    for (int p = 0; p <= k; ++p) {
      const int u = (p == 0) ? 0 : sol.tour[p - 1];
      const int v = (p == k) ? 0 : sol.tour[p];
      edge_u[p] = u;
      edge_v[p] = v;
      edge_d[p] = inst.d[u][v];
    }

    int best_w = -1;
    int best_pos = -1;
    long long best_delta = 0;
    for (int w = 1; w <= inst.M; ++w) {
      if (in_tour[w]) {
        continue;
      }
      const auto& dw = inst.d[w];
      if (inst.is_symmetric) {
        for (int p = 0; p <= k; ++p) {
          const long long delta = dw[edge_u[p]] + dw[edge_v[p]] - edge_d[p];
          if (delta < best_delta) {
            best_delta = delta;
            best_w = w;
            best_pos = p;
          }
        }
      } else {
        for (int p = 0; p <= k; ++p) {
          const long long delta =
              inst.d[edge_u[p]][w] + dw[edge_v[p]] - edge_d[p];
          if (delta < best_delta) {
            best_delta = delta;
            best_w = w;
            best_pos = p;
          }
        }
      }
    }

    if (best_w == -1) {
      break;
    }
    apply_insert(inst, sol, best_w, best_pos);
    in_tour[best_w] = 1;
    any_inserted = true;
  }
  return any_inserted;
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

void cap_candidates(const Instance& inst,
                    const Solution& sol,
                    vector<pair<double, int>>& pool,
                    int max_candidates) {
  const int n = static_cast<int>(pool.size());
  if (max_candidates <= 0 || n <= max_candidates) {
    return;
  }

  // Sample up to 4 anchors: depot {0} + up to 3 evenly spaced tour vertices.
  array<int, 4> anchors{};
  int num_anchors = 0;
  anchors[num_anchors++] = 0;
  const int k = static_cast<int>(sol.tour.size());
  if (k <= 3) {
    for (int i = 0; i < k; ++i) {
      anchors[num_anchors++] = sol.tour[i];
    }
  } else {
    anchors[num_anchors++] = sol.tour[0];
    anchors[num_anchors++] = sol.tour[k / 2];
    anchors[num_anchors++] = sol.tour[k - 1];
  }

  vector<long long> prox(n, 0);
  vector<int> by_wcov(n);
  vector<int> by_prox(n);
  for (int idx = 0; idx < n; ++idx) {
    const int j = pool[idx].second;
    long long best_d = numeric_limits<long long>::max();
    for (int a = 0; a < num_anchors; ++a) {
      const int u = anchors[a];
      best_d = min(best_d, inst.d[u][j] + inst.d[j][u]);
    }
    prox[idx] = best_d;
    by_wcov[idx] = idx;
    by_prox[idx] = idx;
  }

  auto wcov_cmp = [&pool](int a, int b) {
    if (pool[a].first != pool[b].first) {
      return pool[a].first > pool[b].first;
    }
    return pool[a].second < pool[b].second;
  };
  auto prox_cmp = [&pool, &prox](int a, int b) {
    if (prox[a] != prox[b]) {
      return prox[a] < prox[b];
    }
    return pool[a].second < pool[b].second;
  };

  nth_element(by_wcov.begin(), by_wcov.begin() + max_candidates, by_wcov.end(),
              wcov_cmp);
  nth_element(by_prox.begin(), by_prox.begin() + max_candidates, by_prox.end(),
              prox_cmp);

  vector<char> keep(n, 0);
  for (int i = 0; i < max_candidates; ++i) {
    keep[by_wcov[i]] = 1;
    keep[by_prox[i]] = 1;
  }

  vector<pair<double, int>> kept;
  kept.reserve(min(n, 2 * max_candidates));
  for (int idx = 0; idx < n; ++idx) {
    if (keep[idx]) {
      kept.push_back(pool[idx]);
    }
  }
  sort(kept.begin(), kept.end(), [](const auto& a, const auto& b) {
    return a.second < b.second;
  });
  pool.swap(kept);
}

bool repair_coverage_cheapest(const Instance& inst,
                              Solution& sol,
                              vector<char>& in_tour,
                              const vector<double>& supply,
                              int max_candidates,
                              double repair_noise,
                              const Deadline& deadline,
                              RepairInsertionCache& cache,
                              mt19937_64& rng) {
  auto noise_dist = make_noise_dist(repair_noise);
  cache.reset(inst.M);
  vector<pair<double, int>> pool;
  pool.reserve(inst.M);
  while (has_deficit(inst, sol)) {
    if (deadline.expired()) {
      return false;
    }
    pool.clear();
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
      pool.emplace_back(wcov, j);
    }
    if (pool.empty()) {
      break;
    }
    cap_candidates(inst, sol, pool, max_candidates);
    int best_j = -1;
    int best_pos = 0;
    double best_score = numeric_limits<double>::infinity();
    for (const auto& [wcov, j] : pool) {
      auto [pos, delta] = cache.query(inst, sol, j);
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
    cache.on_insert(inst, sol, best_pos);
  }
  ensure_non_empty_tour(inst, sol, in_tour, repair_noise, rng);
  return true;
}

bool repair_bottleneck_first(const Instance& inst,
                             Solution& sol,
                             vector<char>& in_tour,
                             const vector<double>& supply,
                             int max_candidates,
                             double repair_noise,
                             const Deadline& deadline,
                             RepairInsertionCache& cache,
                             mt19937_64& rng) {
  auto noise_dist = make_noise_dist(repair_noise);
  cache.reset(inst.M);
  vector<long long> avail(inst.N + 1, 0);
  for (int i = 1; i <= inst.N; ++i) {
    for (int j = 1; j <= inst.M; ++j) {
      if (!in_tour[j]) {
        avail[i] += inst.Q[i][j];
      }
    }
  }
  vector<pair<double, int>> pool;
  pool.reserve(inst.M);
  while (has_deficit(inst, sol)) {
    if (deadline.expired()) {
      return false;
    }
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
    pool.clear();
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
      pool.emplace_back(wcov, j);
    }
    if (pool.empty()) {
      break;
    }
    cap_candidates(inst, sol, pool, max_candidates);
    int best_j = -1;
    int best_pos = 0;
    double best_score = numeric_limits<double>::infinity();
    for (const auto& [wcov, j] : pool) {
      auto [pos, delta] = cache.query(inst, sol, j);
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
    cache.on_insert(inst, sol, best_pos);
    for (int i = 1; i <= inst.N; ++i) {
      avail[i] -= inst.Q[i][best_j];
    }
  }
  ensure_non_empty_tour(inst, sol, in_tour, repair_noise, rng);
  return true;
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

RepairInsertionCache::RepairInsertionCache(int num_shelves) {
  reset(num_shelves);
}

void RepairInsertionCache::reset(int num_shelves) {
  const int sz = max(0, num_shelves) + 1;
  if (static_cast<int>(best_pos.size()) < sz ||
      static_cast<int>(best_delta.size()) < sz) {
    best_pos.assign(sz, -1);
    best_delta.assign(sz, 0);
  } else {
    fill(best_pos.begin(), best_pos.end(), -1);
  }
}

pair<int, long long> RepairInsertionCache::query(const Instance& inst,
                                                 const Solution& sol,
                                                 int shelf) {
  if (shelf < 1 || shelf > inst.M) {
    return cheapest_position(inst, sol, shelf);
  }
  if (static_cast<int>(best_pos.size()) <= inst.M ||
      static_cast<int>(best_delta.size()) <= inst.M) {
    reset(inst.M);
  }
  if (best_pos[shelf] < 0) {
    auto [p, d] = cheapest_position(inst, sol, shelf);
    best_pos[shelf] = p;
    best_delta[shelf] = d;
  }
  return {best_pos[shelf], best_delta[shelf]};
}

void RepairInsertionCache::on_insert(const Instance& inst,
                                     const Solution& sol,
                                     int ins_pos) {
  if (inst.M <= 0) {
    reset(0);
    return;
  }
  const int k_new = static_cast<int>(sol.tour.size());
  if (static_cast<int>(best_pos.size()) <= inst.M ||
      static_cast<int>(best_delta.size()) <= inst.M) {
    reset(inst.M);
    return;
  }
  if (ins_pos < 0 || ins_pos >= k_new) {
    fill(best_pos.begin(), best_pos.end(), -1);
    return;
  }
  const int inserted = sol.tour[ins_pos];
  const int p1 = ins_pos;
  const int p2 = ins_pos + 1;
  const int u1 = (ins_pos == 0) ? 0 : sol.tour[ins_pos - 1];
  const int v1 = inserted;
  const int u2 = inserted;
  const int v2 = (p2 == k_new) ? 0 : sol.tour[p2];
  const long long base1 = inst.d[u1][v1];
  const long long base2 = inst.d[u2][v2];
  const auto& du1 = inst.d[u1];
  const auto& du2 = inst.d[u2];

  if (inst.is_symmetric) {
    const auto& dv1 = inst.d[v1];
    const auto& dv2 = inst.d[v2];
    for (int j = 1; j <= inst.M; ++j) {
      int& bp = best_pos[j];
      if (bp < 0) {
        continue;
      }
      if (j == inserted || bp == ins_pos) {
        bp = -1;
        continue;
      }
      if (bp > ins_pos) {
        ++bp;
      }
      long long& bd = best_delta[j];
      const long long d1 = du1[j] + dv1[j] - base1;
      if (d1 < bd || (d1 == bd && p1 < bp)) {
        bd = d1;
        bp = p1;
      }
      const long long d2 = du2[j] + dv2[j] - base2;
      if (d2 < bd || (d2 == bd && p2 < bp)) {
        bd = d2;
        bp = p2;
      }
    }
  } else {
    for (int j = 1; j <= inst.M; ++j) {
      int& bp = best_pos[j];
      if (bp < 0) {
        continue;
      }
      if (j == inserted || bp == ins_pos) {
        bp = -1;
        continue;
      }
      if (bp > ins_pos) {
        ++bp;
      }
      long long& bd = best_delta[j];
      const long long d1 = du1[j] + inst.d[j][v1] - base1;
      if (d1 < bd || (d1 == bd && p1 < bp)) {
        bd = d1;
        bp = p1;
      }
      const long long d2 = du2[j] + inst.d[j][v2] - base2;
      if (d2 < bd || (d2 == bd && p2 < bp)) {
        bd = d2;
        bp = p2;
      }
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
  RepairInsertionCache repair_cache(inst.M);

  LocalSearchConfig ls_cfg;
  ls_cfg.enable_shelf_moves = cfg.enable_shelf_moves;
  ls_cfg.first_improvement = cfg.ls_first_improvement;
  ls_cfg.max_iterations = cfg.ls_max_iterations;

  auto elapsed_now = [&]() {
    auto dt = chrono::steady_clock::now() - t_start;
    return chrono::duration<double>(dt).count();
  };

  Solution current = joint_greedy(inst, mandatory);
  if (current.tour.empty() || !current.is_feasible(inst)) {
    current = two_stage_greedy(inst, mandatory);
  }
  if (current.tour.empty() && inst.M > 0 && all_demands_zero(inst)) {
    int best_j = 1;
    long long best_delta = insertDelta(inst, current, 1, 0);
    for (int j = 2; j <= inst.M; ++j) {
      long long delta = insertDelta(inst, current, j, 0);
      if (delta < best_delta) {
        best_delta = delta;
        best_j = j;
      }
    }
    apply_insert(inst, current, best_j, 0);
  }
  if (current.tour.empty() || !current.is_feasible(inst)) {
    AlnsResult result;
    result.best = current;
    result.initial_cost = current.cost;
    result.iterations = 0;
    result.elapsed_s = elapsed_now();
    return result;
  }
  const bool iter_only = (cfg.max_iterations > 0 && cfg.time_limit_s <= 0.0);
  const bool both_limits = (cfg.max_iterations > 0 && cfg.time_limit_s > 0.0);
  Deadline deadline;
  if (!iter_only) {
    deadline.active = true;
    const double clamped_s = min(1e9, max(0.0, cfg.time_limit_s));
    deadline.limit =
        t_start + chrono::duration_cast<chrono::steady_clock::duration>(
                      chrono::duration<double>(clamped_s));
  }

  if (!deadline.expired()) {
    hybrid_local_search(inst, current, mandatory, ls_cfg);
  }
  if (cfg.enable_shelf_moves && !deadline.expired()) {
    vector<char> init_in_tour = build_in_tour(inst, current);
    if (insert_shortcut_shelves(inst, current, init_in_tour, deadline) &&
        !deadline.expired()) {
      hybrid_local_search(inst, current, mandatory, ls_cfg);
    }
  }

  Solution best = current;
  AlnsResult result;
  result.best = best;
  result.initial_cost = best.cost;
  result.log.push_back({elapsed_now(), 0, best.cost});

  array<double, 3> d_weights = {1.0, 1.0, 1.0};
  array<double, 3> d_scores = {0.0, 0.0, 0.0};
  array<int, 3> d_uses = {0, 0, 0};

  array<double, 2> r_weights = {1.0, 1.0};
  array<double, 2> r_scores = {0.0, 0.0};
  array<int, 2> r_uses = {0, 0};

  double scale_c = max(1.0, static_cast<double>(current.cost));
  double T0 = max(1e-6, cfg.init_temp_ratio * scale_c);
  double Tmin = min(T0, max(1e-6, cfg.min_temp_ratio * scale_c));
  uniform_real_distribution<double> u01(0.0, 1.0);

  int iter = 0;
  while (true) {
    if (iter_only) {
      if (iter >= cfg.max_iterations) {
        break;
      }
    } else if (both_limits) {
      if (iter >= cfg.max_iterations || elapsed_now() >= cfg.time_limit_s) {
        break;
      }
    } else {
      if (elapsed_now() >= cfg.time_limit_s) {
        break;
      }
    }

    int removable = count_removable(current, is_mandatory);
    bool mandatory_only = (removable == 0);
    if (mandatory_only) {
      if (current.tour.size() <= 1 ||
          (inst.is_symmetric && current.tour.size() <= 2)) {
        break;
      }
    }

    double progress = 1.0;
    if (iter_only) {
      progress =
          static_cast<double>(iter) / static_cast<double>(cfg.max_iterations);
    } else if (both_limits) {
      progress = max(elapsed_now() / cfg.time_limit_s,
                     static_cast<double>(iter) /
                         static_cast<double>(cfg.max_iterations));
    } else {
      progress = (cfg.time_limit_s > 0.0) ? (elapsed_now() / cfg.time_limit_s)
                                          : 1.0;
    }
    progress = min(1.0, max(0.0, progress));
    double temp = max(1e-9, T0 * pow(Tmin / T0, progress));

    ++iter;

    const int pool_sz =
        mandatory_only ? static_cast<int>(current.tour.size()) : removable;
    const double min_frac = min(1.0, max(0.0, cfg.min_destroy_frac));
    const double max_frac = min(1.0, max(0.0, cfg.max_destroy_frac));
    int min_floor = mandatory_only ? min(2, pool_sz) : 1;
    int min_q = max(min_floor, static_cast<int>(floor(min_frac * pool_sz)));
    min_q = min(min_q, pool_sz);
    int max_q = max(min_q, static_cast<int>(ceil(max_frac * pool_sz)));
    max_q = min(max_q, pool_sz);
    uniform_int_distribution<int> q_dist(min_q, max_q);
    int q_rem = q_dist(rng);

    int d_op = select_roulette(d_weights, rng);
    int r_op = select_roulette(r_weights, rng);
    ++d_uses[d_op];
    ++r_uses[r_op];

    Solution cand = current;
    vector<char> in_tour = build_in_tour(inst, cand);

    vector<char> no_mask;
    if (mandatory_only) {
      no_mask.assign(inst.M + 1, 0);
    }
    const vector<char>& destroy_mask =
        mandatory_only ? no_mask : is_mandatory;

    if (d_op == 0) {
      destroy_random(inst, cand, in_tour, destroy_mask, q_rem, rng);
    } else if (d_op == 1) {
      destroy_worst_detour(
          inst, cand, in_tour, destroy_mask, q_rem, cfg.worst_detour_p, rng);
    } else {
      destroy_segment(inst, cand, in_tour, destroy_mask, q_rem, rng);
    }

    bool repaired = true;
    if (mandatory_only) {
      vector<int> removed_shelves;
      removed_shelves.reserve(q_rem);
      for (int s : current.tour) {
        if (!in_tour[s]) {
          removed_shelves.push_back(s);
        }
      }
      repaired = reinsert_mandatory_shelves(
          inst, cand, in_tour, removed_shelves, cfg.repair_noise, deadline,
          rng);
    } else {
      if (r_op == 0) {
        repaired = repair_coverage_cheapest(
            inst, cand, in_tour, supply, cfg.max_repair_candidates,
            cfg.repair_noise, deadline, repair_cache, rng);
      } else {
        repaired = repair_bottleneck_first(
            inst, cand, in_tour, supply, cfg.max_repair_candidates,
            cfg.repair_noise, deadline, repair_cache, rng);
      }
    }
    if (!repaired) {
      break;
    }

    if (!cand.tour.empty() && cand.is_feasible(inst)) {
      if (cfg.enable_shelf_moves) {
        insert_shortcut_shelves(inst, cand, in_tour, deadline);
      }
      if (deadline.expired()) {
        if (cand.cost < best.cost) {
          best = cand;
          result.log.push_back({elapsed_now(), iter, best.cost});
        }
        break;
      }
      hybrid_local_search(inst, cand, mandatory, ls_cfg);
      if (cfg.enable_shelf_moves && !deadline.expired()) {
        vector<char> post_in_tour = build_in_tour(inst, cand);
        insert_shortcut_shelves(inst, cand, post_in_tour, deadline);
      }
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
