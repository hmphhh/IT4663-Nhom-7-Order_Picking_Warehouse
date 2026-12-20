#include "core.hpp"

#include <algorithm>
#include <limits>
#include <utility>
#include <vector>

namespace warehouse {

// ============================================================================
// 2-opt Route Improvement (O(1) Delta for both symmetric and asymmetric d)
// ============================================================================

bool run_two_opt(const Instance& inst, Solution& sol, bool first_improvement) {
    const int k = static_cast<int>(sol.tour.size());
    if (k < 2) {
        return false;
    }

    bool any_improved = false;
    std::vector<long long> fwd, bwd;

    while (true) {
        if (!inst.is_symmetric) {
            build_tour_prefix_sums(inst, sol.tour, fwd, bwd);
        }

        bool improved_pass = false;
        long long best_delta = 0;
        int best_l = -1;
        int best_r = -1;

        for (int l = 0; l < k - 1; ++l) {
            for (int r = l + 1; r < k; ++r) {
                long long delta = twoOptDelta(inst, sol.tour, l, r, fwd, bwd);
                if (delta < best_delta) {
                    best_delta = delta;
                    best_l = l;
                    best_r = r;
                    if (first_improvement) {
                        std::reverse(sol.tour.begin() + l, sol.tour.begin() + r + 1);
                        sol.cost += delta;
                        improved_pass = true;
                        any_improved = true;
                        break;
                    }
                }
            }
            if (improved_pass) break;
        }

        if (!first_improvement && best_l != -1) {
            std::reverse(sol.tour.begin() + best_l, sol.tour.begin() + best_r + 1);
            sol.cost += best_delta;
            improved_pass = true;
            any_improved = true;
        }

        if (!improved_pass) {
            break;
        }
    }

    return any_improved;
}

namespace {

// ============================================================================
// Drop-Redundant Shelf Move (O(1) Delta, O(N) feasibility check)
// ============================================================================

bool run_drop_redundant(const Instance& inst,
                        Solution& sol,
                        const std::vector<bool>& is_mandatory,
                        bool first_improvement) {
    bool any_improved = false;

    while (sol.tour.size() > 1) {
        const int k = static_cast<int>(sol.tour.size());
        int best_pos = -1;
        long long best_delta = 1;  // Accept delta <= 0 (strictly shrinks tour without raising cost)

        for (int pos = 0; pos < k; ++pos) {
            int shelf = sol.tour[pos];
            if (is_mandatory[shelf]) continue;

            bool redundant = true;
            for (int i = 1; i <= inst.N; ++i) {
                if (sol.covered[i] - inst.Q[i][shelf] < inst.q[i]) {
                    redundant = false;
                    break;
                }
            }
            if (!redundant) continue;

            long long delta = removeDelta(inst, sol, pos);
            if (delta <= 0 && delta < best_delta) {
                best_delta = delta;
                best_pos = pos;
                if (first_improvement) {
                    apply_remove(inst, sol, pos);
                    any_improved = true;
                    break;
                }
            }
        }

        if (first_improvement) {
            if (best_pos == -1) break;
        } else {
            if (best_pos == -1) break;
            apply_remove(inst, sol, best_pos);
            any_improved = true;
        }
    }

    return any_improved;
}

// ============================================================================
// Relocate Route Move (O(1) Delta)
// ============================================================================

bool run_relocate(const Instance& inst, Solution& sol, bool first_improvement) {
    const int k = static_cast<int>(sol.tour.size());
    if (k < 2) {
        return false;
    }

    bool any_improved = false;

    while (true) {
        bool improved_pass = false;
        long long best_delta = 0;
        int best_from = -1;
        int best_to = -1;

        for (int from_pos = 0; from_pos < k; ++from_pos) {
            for (int to_pos = 0; to_pos < k; ++to_pos) {
                if (to_pos == from_pos) continue;
                long long delta = relocateDelta(inst, sol.tour, from_pos, to_pos);
                if (delta < best_delta) {
                    best_delta = delta;
                    best_from = from_pos;
                    best_to = to_pos;
                    if (first_improvement) {
                        int shelf = sol.tour[from_pos];
                        sol.tour.erase(sol.tour.begin() + from_pos);
                        sol.tour.insert(sol.tour.begin() + to_pos, shelf);
                        sol.cost += delta;
                        improved_pass = true;
                        any_improved = true;
                        break;
                    }
                }
            }
            if (improved_pass) break;
        }

        if (!first_improvement && best_from != -1) {
            int shelf = sol.tour[best_from];
            sol.tour.erase(sol.tour.begin() + best_from);
            sol.tour.insert(sol.tour.begin() + best_to, shelf);
            sol.cost += best_delta;
            improved_pass = true;
            any_improved = true;
        }

        if (!improved_pass) {
            break;
        }
    }

    return any_improved;
}

// ============================================================================
// 1-for-1 Shelf Swap (with best insertion position, O(1) Delta per position)
// ============================================================================

bool run_shelf_swap(const Instance& inst,
                    Solution& sol,
                    const std::vector<bool>& is_mandatory,
                    bool first_improvement) {
    const int k = static_cast<int>(sol.tour.size());
    if (k == 0) {
        return false;
    }

    std::vector<bool> in_tour(inst.M + 1, false);
    for (int s : sol.tour) {
        in_tour[s] = true;
    }

    long long best_delta = 0;
    int best_rem_pos = -1;
    int best_add_shelf = -1;
    int best_ins_pos = -1;

    std::vector<std::pair<int, long long>> deficit_list;
    deficit_list.reserve(inst.N);

    for (int pos = 0; pos < k; ++pos) {
        int old_shelf = sol.tour[pos];
        if (is_mandatory[old_shelf]) continue;

        long long rem_delta = removeDelta(inst, sol, pos);

        // Identify only products that become under-covered if old_shelf is removed
        deficit_list.clear();
        for (int i = 1; i <= inst.N; ++i) {
            long long after_rem = sol.covered[i] - inst.Q[i][old_shelf];
            if (after_rem < inst.q[i]) {
                deficit_list.emplace_back(i, inst.q[i] - after_rem);
            }
        }

        // Try replacing old_shelf with each outside shelf new_shelf
        for (int new_shelf = 1; new_shelf <= inst.M; ++new_shelf) {
            if (in_tour[new_shelf]) continue;

            bool feasible_swap = true;
            for (const auto& [prod, need] : deficit_list) {
                if (inst.Q[prod][new_shelf] < need) {
                    feasible_swap = false;
                    break;
                }
            }
            if (!feasible_swap) continue;

            // Find best insertion position for new_shelf in the (k-1)-element tour
            int shelf_ins_pos = 0;
            long long shelf_ins_delta = std::numeric_limits<long long>::max();

            if (k == 1) {
                shelf_ins_pos = 0;
                shelf_ins_delta = inst.d[0][new_shelf] + inst.d[new_shelf][0];
            } else {
                for (int ins_pos = 0; ins_pos <= k - 1; ++ins_pos) {
                    const int u_new = (ins_pos == 0)
                                          ? 0
                                          : ((ins_pos - 1 < pos) ? sol.tour[ins_pos - 1]
                                                                 : sol.tour[ins_pos]);
                    const int v_new = (ins_pos == k - 1)
                                          ? 0
                                          : ((ins_pos < pos) ? sol.tour[ins_pos]
                                                             : sol.tour[ins_pos + 1]);
                    const long long ins_delta =
                        inst.d[u_new][new_shelf] + inst.d[new_shelf][v_new] - inst.d[u_new][v_new];
                    if (ins_delta < shelf_ins_delta) {
                        shelf_ins_delta = ins_delta;
                        shelf_ins_pos = ins_pos;
                    }
                }
            }

            const long long total_delta = rem_delta + shelf_ins_delta;
            if (total_delta < best_delta) {
                best_delta = total_delta;
                best_rem_pos = pos;
                best_add_shelf = new_shelf;
                best_ins_pos = shelf_ins_pos;
                if (first_improvement) {
                    apply_remove(inst, sol, best_rem_pos);
                    apply_insert(inst, sol, best_add_shelf, best_ins_pos);
                    return true;
                }
            }
        }
    }

    if (!first_improvement && best_rem_pos != -1) {
        apply_remove(inst, sol, best_rem_pos);
        apply_insert(inst, sol, best_add_shelf, best_ins_pos);
        return true;
    }

    return false;
}

}  // namespace

// ============================================================================
// Hybrid Local Search (Variable Neighborhood Descent)
// Order: Drop-Redundant -> 2-opt -> Relocate -> 1-for-1 Shelf Swap
// ============================================================================

void hybrid_local_search(const Instance& inst,
                         Solution& sol,
                         const std::vector<int>& mandatory,
                         const LocalSearchConfig& cfg) {
    std::vector<bool> is_mandatory(inst.M + 1, false);
    for (int j : mandatory) {
        if (j >= 1 && j <= inst.M) {
            is_mandatory[j] = true;
        }
    }

    for (int iter = 0; iter < cfg.max_iterations; ++iter) {
        if (cfg.enable_shelf_moves &&
            run_drop_redundant(inst, sol, is_mandatory, cfg.first_improvement)) {
            continue;
        }
        if (run_two_opt(inst, sol, cfg.first_improvement)) {
            continue;
        }
        if (run_relocate(inst, sol, cfg.first_improvement)) {
            continue;
        }
        if (cfg.enable_shelf_moves &&
            run_shelf_swap(inst, sol, is_mandatory, cfg.first_improvement)) {
            continue;
        }
        break;
    }
}

}  // namespace warehouse
