// ============================================================================
// TEST-ONLY MOCK IMPLEMENTATION of core.hpp for Member D's isolated ALNS
// testing and compilation.
//
// WARNING: This is NOT Member C's production `src/core.cpp`. It is linked
// strictly into `*_mock` test targets in `cpp/Makefile` so Member D can
// compile, verify, and benchmark ALNS independently without modifying
// `include/core.hpp` or creating `src/core.cpp`.
// ============================================================================

#include "core.hpp"

#include <algorithm>
#include <fstream>
#include <istream>
#include <limits>
#include <ostream>
#include <stdexcept>
#include <string>
#include <vector>

namespace warehouse {

// ============================================================================
// Instance & Solution Methods
// ============================================================================

void Instance::detect_symmetry() {
  is_symmetric = true;
  for (int u = 0; u <= M; ++u) {
    for (int v = u + 1; v <= M; ++v) {
      if (d[u][v] != d[v][u]) {
        is_symmetric = false;
        return;
      }
    }
  }
}

Solution::Solution(int N) : covered(N + 1, 0), cost(0) {}

void Solution::clear(int N) {
  tour.clear();
  covered.assign(N + 1, 0);
  cost = 0;
}

bool Solution::is_feasible(const Instance& inst) const {
  if (tour.empty()) {
    return false;
  }
  if (static_cast<int>(covered.size()) < inst.N + 1) {
    return false;
  }
  for (int i = 1; i <= inst.N; ++i) {
    if (covered[i] < inst.q[i]) {
      return false;
    }
  }
  return true;
}

long long Solution::recompute_cost(const Instance& inst) const {
  if (tour.empty()) {
    return 0;
  }
  long long total = inst.d[0][tour.front()];
  for (size_t idx = 0; idx + 1 < tour.size(); ++idx) {
    total += inst.d[tour[idx]][tour[idx + 1]];
  }
  total += inst.d[tour.back()][0];
  return total;
}

void Solution::recompute_coverage(const Instance& inst) {
  covered.assign(inst.N + 1, 0);
  for (int s : tour) {
    for (int i = 1; i <= inst.N; ++i) {
      covered[i] += inst.Q[i][s];
    }
  }
}

void Solution::sync(const Instance& inst) {
  recompute_coverage(inst);
  cost = recompute_cost(inst);
}

// ============================================================================
// I/O Functions
// ============================================================================

Instance read_instance(std::istream& in) {
  Instance inst;
  if (!(in >> inst.N >> inst.M) || inst.N < 0 || inst.M < 0) {
    throw std::runtime_error("Failed to read N and M");
  }
  inst.Q.assign(inst.N + 1, std::vector<int>(inst.M + 1, 0));
  for (int i = 1; i <= inst.N; ++i) {
    for (int j = 1; j <= inst.M; ++j) {
      if (!(in >> inst.Q[i][j])) {
        throw std::runtime_error("Failed to read Q matrix");
      }
    }
  }
  inst.d.assign(inst.M + 1, std::vector<long long>(inst.M + 1, 0));
  for (int u = 0; u <= inst.M; ++u) {
    for (int v = 0; v <= inst.M; ++v) {
      if (!(in >> inst.d[u][v])) {
        throw std::runtime_error("Failed to read distance matrix d");
      }
    }
  }
  inst.q.assign(inst.N + 1, 0);
  for (int i = 1; i <= inst.N; ++i) {
    if (!(in >> inst.q[i])) {
      throw std::runtime_error("Failed to read demand vector q");
    }
  }
  inst.detect_symmetry();
  return inst;
}

Instance read_instance_file(const std::string& path) {
  std::ifstream in(path);
  if (!in) {
    throw std::runtime_error("Cannot open instance file: " + path);
  }
  return read_instance(in);
}

void write_solution(std::ostream& out, const Solution& sol) {
  out << sol.tour.size() << '\n';
  for (size_t i = 0; i < sol.tour.size(); ++i) {
    if (i > 0) {
      out << ' ';
    }
    out << sol.tour[i];
  }
  out << '\n';
}

void write_solution_file(const std::string& path, const Solution& sol) {
  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error("Cannot open solution file: " + path);
  }
  write_solution(out, sol);
}

void write_preprocess_meta(const std::string& path, const PreprocessResult& prep) {
  std::ofstream out(path);
  if (!out) {
    throw std::runtime_error("Cannot open preprocess metadata file: " + path);
  }
  out << "{\n";
  out << "  \"feasible\": " << (prep.feasible ? "true" : "false") << ",\n";
  out << "  \"reduced_M\": " << prep.reduced.M << ",\n";
  out << "  \"num_removed_shelves\": " << prep.num_removed_shelves << ",\n";
  out << "  \"num_propagation_rounds\": " << prep.num_propagation_rounds << ",\n";
  out << "  \"mandatory_orig\": [";
  for (size_t i = 0; i < prep.mandatory_orig.size(); ++i) {
    if (i > 0) {
      out << ", ";
    }
    out << prep.mandatory_orig[i];
  }
  out << "],\n";
  out << "  \"reduced_to_orig\": [";
  for (int j = 1; j < static_cast<int>(prep.reduced_to_orig.size()); ++j) {
    if (j > 1) {
      out << ", ";
    }
    out << prep.reduced_to_orig[j];
  }
  out << "]\n";
  out << "}\n";
}

// ============================================================================
// O(1) Delta Evaluation & Solution Mutation Helpers
// ============================================================================

long long insertDelta(const Instance& inst,
                      const Solution& sol,
                      int shelf,
                      int pos) {
  const int k = static_cast<int>(sol.tour.size());
  if (k == 0) {
    return inst.d[0][shelf] + inst.d[shelf][0];
  }
  const int prev = (pos == 0) ? 0 : sol.tour[pos - 1];
  const int next = (pos == k) ? 0 : sol.tour[pos];
  return inst.d[prev][shelf] + inst.d[shelf][next] - inst.d[prev][next];
}

long long removeDelta(const Instance& inst, const Solution& sol, int pos) {
  const int k = static_cast<int>(sol.tour.size());
  const int s = sol.tour[pos];
  if (k == 1) {
    return -(inst.d[0][s] + inst.d[s][0]);
  }
  const int prev = (pos == 0) ? 0 : sol.tour[pos - 1];
  const int next = (pos == k - 1) ? 0 : sol.tour[pos + 1];
  return inst.d[prev][next] - (inst.d[prev][s] + inst.d[s][next]);
}

void build_tour_prefix_sums(const Instance& inst,
                            const std::vector<int>& tour,
                            std::vector<long long>& fwd,
                            std::vector<long long>& bwd) {
  const size_t k = tour.size();
  fwd.assign(k, 0);
  bwd.assign(k, 0);
  for (size_t i = 1; i < k; ++i) {
    fwd[i] = fwd[i - 1] + inst.d[tour[i - 1]][tour[i]];
    bwd[i] = bwd[i - 1] + inst.d[tour[i]][tour[i - 1]];
  }
}

long long twoOptDelta(const Instance& inst,
                      const std::vector<int>& tour,
                      int l,
                      int r,
                      const std::vector<long long>& fwd,
                      const std::vector<long long>& bwd) {
  const int k = static_cast<int>(tour.size());
  if (l < 0 || r >= k || l >= r) {
    return 0;
  }
  const int prev = (l == 0) ? 0 : tour[l - 1];
  const int next = (r == k - 1) ? 0 : tour[r + 1];
  const long long old_cost =
      inst.d[prev][tour[l]] + (fwd[r] - fwd[l]) + inst.d[tour[r]][next];
  const long long new_cost =
      inst.d[prev][tour[r]] + (bwd[r] - bwd[l]) + inst.d[tour[l]][next];
  return new_cost - old_cost;
}

long long relocateDelta(const Instance& inst,
                        const std::vector<int>& tour,
                        int from_pos,
                        int to_pos) {
  const int k = static_cast<int>(tour.size());
  if (from_pos == to_pos || k <= 1) {
    return 0;
  }
  const int s = tour[from_pos];
  const int rem_prev = (from_pos == 0) ? 0 : tour[from_pos - 1];
  const int rem_next = (from_pos == k - 1) ? 0 : tour[from_pos + 1];
  const long long rem_delta =
      inst.d[rem_prev][rem_next] - (inst.d[rem_prev][s] + inst.d[s][rem_next]);

  const int ins_prev =
      (to_pos == 0) ? 0 : tour[(to_pos - 1 < from_pos) ? (to_pos - 1) : to_pos];
  const int ins_next =
      (to_pos == k - 1) ? 0 : tour[(to_pos < from_pos) ? to_pos : (to_pos + 1)];
  const long long ins_delta =
      inst.d[ins_prev][s] + inst.d[s][ins_next] - inst.d[ins_prev][ins_next];

  return rem_delta + ins_delta;
}

void apply_insert(const Instance& inst, Solution& sol, int shelf, int pos) {
  sol.cost += insertDelta(inst, sol, shelf, pos);
  sol.tour.insert(sol.tour.begin() + pos, shelf);
  if (static_cast<int>(sol.covered.size()) < inst.N + 1) {
    sol.covered.resize(inst.N + 1, 0);
  }
  for (int i = 1; i <= inst.N; ++i) {
    sol.covered[i] += inst.Q[i][shelf];
  }
}

void apply_remove(const Instance& inst, Solution& sol, int pos) {
  const int shelf = sol.tour[pos];
  sol.cost += removeDelta(inst, sol, pos);
  sol.tour.erase(sol.tour.begin() + pos);
  for (int i = 1; i <= inst.N; ++i) {
    sol.covered[i] -= inst.Q[i][shelf];
  }
}

// ============================================================================
// Independent Solution Checker
// ============================================================================

VerificationResult verify_solution(const Instance& inst, const Solution& sol) {
  VerificationResult vr;
  if (sol.tour.empty()) {
    vr.valid = false;
    vr.message = "Tour is empty (K must be >= 1)";
    return vr;
  }

  std::vector<char> seen(inst.M + 1, 0);
  std::vector<long long> cov(inst.N + 1, 0);
  for (int s : sol.tour) {
    if (s < 1 || s > inst.M) {
      vr.valid = false;
      vr.message = "Shelf ID out of range: " + std::to_string(s);
      return vr;
    }
    if (seen[s]) {
      vr.valid = false;
      vr.message = "Duplicate shelf in tour: " + std::to_string(s);
      return vr;
    }
    seen[s] = 1;
    for (int i = 1; i <= inst.N; ++i) {
      cov[i] += inst.Q[i][s];
    }
  }

  for (int i = 1; i <= inst.N; ++i) {
    if (cov[i] < inst.q[i]) {
      vr.valid = false;
      vr.message = "Demand not satisfied for product " + std::to_string(i);
      return vr;
    }
  }

  long long computed = inst.d[0][sol.tour.front()];
  for (size_t idx = 0; idx + 1 < sol.tour.size(); ++idx) {
    computed += inst.d[sol.tour[idx]][sol.tour[idx + 1]];
  }
  computed += inst.d[sol.tour.back()][0];
  vr.computed_cost = computed;

  if (sol.cost != computed) {
    vr.valid = false;
    vr.message = "Cost mismatch: stored=" + std::to_string(sol.cost) +
                 " computed=" + std::to_string(computed);
    return vr;
  }

  vr.valid = true;
  vr.message = "OK";
  return vr;
}

// ============================================================================
// Preprocessing (Matching Python Specification)
// ============================================================================

PreprocessResult preprocess(const Instance& orig) {
  PreprocessResult res;
  res.orig_to_reduced.assign(orig.M + 1, 0);
  res.reduced_to_orig.assign(1, 0);
  res.feasible = true;
  res.num_removed_shelves = 0;
  res.num_propagation_rounds = 0;

  bool any_positive_q = false;
  for (int i = 1; i <= orig.N; ++i) {
    long long total_supply = 0;
    for (int j = 1; j <= orig.M; ++j) {
      total_supply += orig.Q[i][j];
    }
    if (total_supply < orig.q[i]) {
      res.feasible = false;
      res.reduced.N = orig.N;
      res.reduced.M = 0;
      res.reduced.Q.assign(orig.N + 1, std::vector<int>(1, 0));
      res.reduced.d.assign(1, std::vector<long long>(1, 0));
      res.reduced.q = orig.q;
      res.reduced.is_symmetric = true;
      return res;
    }
    if (orig.q[i] > 0) {
      any_positive_q = true;
    }
  }

  std::vector<char> removed(orig.M + 1, 0);
  std::vector<char> is_mandatory(orig.M + 1, 0);
  std::vector<long long> r(orig.N + 1, 0);
  for (int i = 1; i <= orig.N; ++i) {
    r[i] = orig.q[i];
  }

  // Mandatory shelf detection with capped supply min(Q[i][j], r[i]) and
  // propagation loop guard.
  while (true) {
    ++res.num_propagation_rounds;
    std::vector<long long> rem_supply(orig.N + 1, 0);
    for (int i = 1; i <= orig.N; ++i) {
      if (r[i] <= 0) {
        continue;
      }
      for (int j = 1; j <= orig.M; ++j) {
        if (!removed[j] && !is_mandatory[j]) {
          rem_supply[i] += std::min<long long>(orig.Q[i][j], r[i]);
        }
      }
    }

    std::vector<int> newly_mandatory;
    for (int j = 1; j <= orig.M; ++j) {
      if (removed[j] || is_mandatory[j]) {
        continue;
      }
      bool must_take = false;
      for (int i = 1; i <= orig.N; ++i) {
        if (r[i] <= 0) {
          continue;
        }
        const long long cap_q = std::min<long long>(orig.Q[i][j], r[i]);
        if (cap_q > 0 && rem_supply[i] - cap_q < r[i]) {
          must_take = true;
          break;
        }
      }
      if (must_take) {
        newly_mandatory.push_back(j);
      }
    }

    if (newly_mandatory.empty()) {
      break;
    }

    for (int j : newly_mandatory) {
      is_mandatory[j] = 1;
      res.mandatory_orig.push_back(j);
      for (int i = 1; i <= orig.N; ++i) {
        if (r[i] > 0) {
          r[i] = std::max<long long>(0, r[i] - orig.Q[i][j]);
        }
      }
    }
  }

  // Remove useless free shelves ONLY when they cannot act as a strict shortcut
  // between any pair (u, v) with u != v.
  if (any_positive_q) {
    for (int w = 1; w <= orig.M; ++w) {
      if (is_mandatory[w]) {
        continue;
      }
      bool has_useful = false;
      for (int i = 1; i <= orig.N; ++i) {
        if (r[i] > 0 && orig.Q[i][w] > 0) {
          has_useful = true;
          break;
        }
      }
      if (has_useful) {
        continue;
      }
      bool shortcut_free = true;
      for (int u = 0; u <= orig.M && shortcut_free; ++u) {
        for (int v = 0; v <= orig.M; ++v) {
          if (u == v) {
            continue;
          }
          if (orig.d[u][w] + orig.d[w][v] < orig.d[u][v]) {
            shortcut_free = false;
            break;
          }
        }
      }
      if (shortcut_free) {
        removed[w] = 1;
      }
    }
  }

  for (int j = 1; j <= orig.M; ++j) {
    if (!removed[j]) {
      const int red_id = static_cast<int>(res.reduced_to_orig.size());
      res.reduced_to_orig.push_back(j);
      res.orig_to_reduced[j] = red_id;
    }
  }

  const int M_red = static_cast<int>(res.reduced_to_orig.size()) - 1;
  res.reduced.N = orig.N;
  res.reduced.M = M_red;
  res.reduced.q = orig.q;
  res.reduced.Q.assign(orig.N + 1, std::vector<int>(M_red + 1, 0));
  for (int i = 1; i <= orig.N; ++i) {
    for (int j = 1; j <= M_red; ++j) {
      const int orig_j = res.reduced_to_orig[j];
      res.reduced.Q[i][j] = std::min(orig.Q[i][orig_j], orig.q[i]);
    }
  }

  res.reduced.d.assign(M_red + 1, std::vector<long long>(M_red + 1, 0));
  for (int u = 0; u <= M_red; ++u) {
    const int orig_u = (u == 0) ? 0 : res.reduced_to_orig[u];
    for (int v = 0; v <= M_red; ++v) {
      const int orig_v = (v == 0) ? 0 : res.reduced_to_orig[v];
      res.reduced.d[u][v] = orig.d[orig_u][orig_v];
    }
  }
  res.reduced.detect_symmetry();

  std::sort(res.mandatory_orig.begin(), res.mandatory_orig.end());
  for (int orig_j : res.mandatory_orig) {
    const int red_j = res.orig_to_reduced[orig_j];
    if (red_j > 0) {
      res.mandatory_reduced.push_back(red_j);
    }
  }
  res.num_removed_shelves = orig.M - M_red;
  return res;
}

Solution map_solution_to_original(const Solution& reduced_sol,
                                  const PreprocessResult& prep,
                                  const Instance& orig) {
  Solution mapped(orig.N);
  mapped.tour.reserve(reduced_sol.tour.size());
  for (int red_j : reduced_sol.tour) {
    mapped.tour.push_back(prep.reduced_to_orig[red_j]);
  }
  mapped.sync(orig);
  return mapped;
}

// ============================================================================
// Greedy & Hybrid Local Search Algorithms
// ============================================================================

namespace {

std::vector<char> make_mask(int M, const std::vector<int>& shelves) {
  std::vector<char> mask(M + 1, 0);
  for (int s : shelves) {
    if (s >= 1 && s <= M) {
      mask[s] = 1;
    }
  }
  return mask;
}

bool has_positive_demand(const Instance& inst) {
  for (int i = 1; i <= inst.N; ++i) {
    if (inst.q[i] > 0) {
      return true;
    }
  }
  return false;
}

}  // namespace

Solution two_stage_greedy(const Instance& inst,
                          const std::vector<int>& mandatory) {
  Solution sol(inst.N);
  std::vector<char> selected(inst.M + 1, 0);
  std::vector<int> chosen;
  for (int s : mandatory) {
    if (s >= 1 && s <= inst.M && !selected[s]) {
      selected[s] = 1;
      chosen.push_back(s);
      for (int i = 1; i <= inst.N; ++i) {
        sol.covered[i] += inst.Q[i][s];
      }
    }
  }

  auto needs_more = [&]() {
    for (int i = 1; i <= inst.N; ++i) {
      if (sol.covered[i] < inst.q[i]) {
        return true;
      }
    }
    return false;
  };

  while (needs_more()) {
    int best_j = -1;
    long long best_cov = 0;
    for (int j = 1; j <= inst.M; ++j) {
      if (selected[j]) {
        continue;
      }
      long long cov = 0;
      for (int i = 1; i <= inst.N; ++i) {
        const long long rem = static_cast<long long>(inst.q[i]) - sol.covered[i];
        if (rem > 0 && inst.Q[i][j] > 0) {
          cov += std::min<long long>(rem, inst.Q[i][j]);
        }
      }
      if (cov > best_cov) {
        best_cov = cov;
        best_j = j;
      }
    }
    if (best_j == -1) {
      break;
    }
    selected[best_j] = 1;
    chosen.push_back(best_j);
    for (int i = 1; i <= inst.N; ++i) {
      sol.covered[i] += inst.Q[i][best_j];
    }
  }

  if (chosen.empty() && !has_positive_demand(inst) && inst.M >= 1) {
    int best_j = 1;
    long long best_rt = inst.d[0][1] + inst.d[1][0];
    for (int j = 2; j <= inst.M; ++j) {
      const long long rt = inst.d[0][j] + inst.d[j][0];
      if (rt < best_rt) {
        best_rt = rt;
        best_j = j;
      }
    }
    chosen.push_back(best_j);
  }

  // Order via Nearest Neighbor starting at depot 0.
  std::vector<char> placed(chosen.size(), 0);
  int cur = 0;
  sol.tour.reserve(chosen.size());
  for (size_t step = 0; step < chosen.size(); ++step) {
    size_t best_idx = 0;
    long long best_dist = std::numeric_limits<long long>::max();
    for (size_t idx = 0; idx < chosen.size(); ++idx) {
      if (!placed[idx]) {
        const long long dist = inst.d[cur][chosen[idx]];
        if (dist < best_dist) {
          best_dist = dist;
          best_idx = idx;
        }
      }
    }
    placed[best_idx] = 1;
    cur = chosen[best_idx];
    sol.tour.push_back(cur);
  }

  sol.sync(inst);
  run_two_opt(inst, sol, true);
  return sol;
}

Solution joint_greedy(const Instance& inst,
                      const std::vector<int>& mandatory) {
  Solution sol(inst.N);
  std::vector<char> in_tour(inst.M + 1, 0);

  std::vector<double> total_supply(inst.N + 1, 0.0);
  for (int i = 1; i <= inst.N; ++i) {
    for (int j = 1; j <= inst.M; ++j) {
      total_supply[i] += inst.Q[i][j];
    }
  }

  for (int s : mandatory) {
    if (s >= 1 && s <= inst.M && !in_tour[s]) {
      int best_pos = 0;
      long long best_delta = std::numeric_limits<long long>::max();
      const int limit = static_cast<int>(sol.tour.size());
      for (int p = 0; p <= limit; ++p) {
        const long long delta = insertDelta(inst, sol, s, p);
        if (delta < best_delta) {
          best_delta = delta;
          best_pos = p;
        }
      }
      apply_insert(inst, sol, s, best_pos);
      in_tour[s] = 1;
    }
  }

  if (sol.tour.empty() && !has_positive_demand(inst) && inst.M >= 1) {
    int best_j = 1;
    long long best_rt = inst.d[0][1] + inst.d[1][0];
    for (int j = 2; j <= inst.M; ++j) {
      const long long rt = inst.d[0][j] + inst.d[j][0];
      if (rt < best_rt) {
        best_rt = rt;
        best_j = j;
      }
    }
    apply_insert(inst, sol, best_j, 0);
    return sol;
  }

  auto needs_more = [&]() {
    for (int i = 1; i <= inst.N; ++i) {
      if (sol.covered[i] < inst.q[i]) {
        return true;
      }
    }
    return false;
  };

  while (needs_more()) {
    int best_j = -1;
    int best_pos = 0;
    double best_score = std::numeric_limits<double>::infinity();
    long long best_delta_tie = std::numeric_limits<long long>::max();

    for (int j = 1; j <= inst.M; ++j) {
      if (in_tour[j]) {
        continue;
      }
      double wcov = 0.0;
      for (int i = 1; i <= inst.N; ++i) {
        const long long rem = static_cast<long long>(inst.q[i]) - sol.covered[i];
        if (rem > 0 && inst.Q[i][j] > 0) {
          const double gain =
              static_cast<double>(std::min<long long>(rem, inst.Q[i][j]));
          wcov += gain / std::max(1.0, total_supply[i]);
        }
      }
      if (wcov <= 0.0) {
        continue;
      }

      const int limit = static_cast<int>(sol.tour.size());
      for (int p = 0; p <= limit; ++p) {
        const long long delta = insertDelta(inst, sol, j, p);
        const double score = static_cast<double>(std::max(1LL, delta)) / wcov;
        if (score < best_score ||
            (score == best_score && delta < best_delta_tie)) {
          best_score = score;
          best_delta_tie = delta;
          best_j = j;
          best_pos = p;
        }
      }
    }

    if (best_j == -1) {
      break;
    }
    apply_insert(inst, sol, best_j, best_pos);
    in_tour[best_j] = 1;
  }

  return sol;
}

bool run_two_opt(const Instance& inst, Solution& sol, bool first_improvement) {
  const int k = static_cast<int>(sol.tour.size());
  if (k < 2) {
    return false;
  }

  bool any_improved = false;
  std::vector<long long> fwd;
  std::vector<long long> bwd;

  while (true) {
    build_tour_prefix_sums(inst, sol.tour, fwd, bwd);
    long long best_delta = 0;
    int best_l = -1;
    int best_r = -1;
    bool found = false;

    for (int l = 0; l < k - 1 && !found; ++l) {
      for (int r = l + 1; r < k; ++r) {
        const long long delta = twoOptDelta(inst, sol.tour, l, r, fwd, bwd);
        if (delta < best_delta) {
          best_delta = delta;
          best_l = l;
          best_r = r;
          if (first_improvement) {
            found = true;
            break;
          }
        }
      }
    }

    if (best_l == -1) {
      break;
    }
    std::reverse(sol.tour.begin() + best_l, sol.tour.begin() + best_r + 1);
    sol.cost += best_delta;
    any_improved = true;
  }

  return any_improved;
}

void hybrid_local_search(const Instance& inst,
                         Solution& sol,
                         const std::vector<int>& mandatory,
                         const LocalSearchConfig& cfg) {
  if (sol.tour.empty()) {
    return;
  }
  sol.sync(inst);

  std::vector<char> is_mandatory = make_mask(inst.M, mandatory);
  std::vector<char> in_tour = make_mask(inst.M, sol.tour);

  int iter = 0;
  while (iter < cfg.max_iterations) {
    ++iter;
    bool improved = false;
    const int k = static_cast<int>(sol.tour.size());

    // 1. Drop-Redundant (shelf move, allow delta <= 0)
    if (cfg.enable_shelf_moves && k > 1) {
      int best_pos = -1;
      long long best_delta = 1;
      for (int pos = 0; pos < k; ++pos) {
        const int s = sol.tour[pos];
        if (is_mandatory[s]) {
          continue;
        }
        bool still_feasible = true;
        for (int i = 1; i <= inst.N; ++i) {
          if (sol.covered[i] - inst.Q[i][s] < inst.q[i]) {
            still_feasible = false;
            break;
          }
        }
        if (!still_feasible) {
          continue;
        }
        const long long delta = removeDelta(inst, sol, pos);
        if (delta <= 0 && delta < best_delta) {
          best_delta = delta;
          best_pos = pos;
          if (cfg.first_improvement) {
            break;
          }
        }
      }
      if (best_pos != -1) {
        const int dropped = sol.tour[best_pos];
        apply_remove(inst, sol, best_pos);
        in_tour[dropped] = 0;
        improved = true;
        continue;
      }
    }

    // 2. 2-opt (route move)
    if (run_two_opt(inst, sol, cfg.first_improvement)) {
      improved = true;
      continue;
    }

    // 3. Relocate (route move)
    if (k > 1) {
      int best_from = -1;
      int best_to = -1;
      long long best_delta = 0;
      bool found = false;
      for (int from_pos = 0; from_pos < k && !found; ++from_pos) {
        for (int to_pos = 0; to_pos < k; ++to_pos) {
          if (to_pos == from_pos) {
            continue;
          }
          const long long delta =
              relocateDelta(inst, sol.tour, from_pos, to_pos);
          if (delta < best_delta) {
            best_delta = delta;
            best_from = from_pos;
            best_to = to_pos;
            if (cfg.first_improvement) {
              found = true;
              break;
            }
          }
        }
      }
      if (best_from != -1) {
        const int s = sol.tour[best_from];
        sol.tour.erase(sol.tour.begin() + best_from);
        sol.tour.insert(sol.tour.begin() + best_to, s);
        sol.cost += best_delta;
        improved = true;
        continue;
      }
    }

    // 4. 1-for-1 Shelf Swap (shelf move, strictly improving)
    if (cfg.enable_shelf_moves) {
      int best_pos = -1;
      int best_new = -1;
      long long best_delta = 0;
      bool found = false;
      for (int pos = 0; pos < k && !found; ++pos) {
        const int old_s = sol.tour[pos];
        if (is_mandatory[old_s]) {
          continue;
        }
        const int prev = (k == 1 || pos == 0) ? 0 : sol.tour[pos - 1];
        const int next = (k == 1 || pos == k - 1) ? 0 : sol.tour[pos + 1];
        const long long old_edges = inst.d[prev][old_s] + inst.d[old_s][next];
        for (int new_s = 1; new_s <= inst.M; ++new_s) {
          if (in_tour[new_s]) {
            continue;
          }
          const long long new_edges = inst.d[prev][new_s] + inst.d[new_s][next];
          const long long delta = new_edges - old_edges;
          if (delta >= best_delta) {
            continue;
          }
          bool still_feasible = true;
          for (int i = 1; i <= inst.N; ++i) {
            if (sol.covered[i] - inst.Q[i][old_s] + inst.Q[i][new_s] <
                inst.q[i]) {
              still_feasible = false;
              break;
            }
          }
          if (!still_feasible) {
            continue;
          }
          best_delta = delta;
          best_pos = pos;
          best_new = new_s;
          if (cfg.first_improvement) {
            found = true;
            break;
          }
        }
      }
      if (best_pos != -1) {
        const int old_s = sol.tour[best_pos];
        sol.tour[best_pos] = best_new;
        sol.cost += best_delta;
        in_tour[old_s] = 0;
        in_tour[best_new] = 1;
        for (int i = 1; i <= inst.N; ++i) {
          sol.covered[i] += inst.Q[i][best_new] - inst.Q[i][old_s];
        }
        improved = true;
        continue;
      }
    }

    if (!improved) {
      break;
    }
  }
}

}  // namespace warehouse
