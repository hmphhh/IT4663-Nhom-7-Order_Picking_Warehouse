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
// 1-for-1 Shelf Swap (exact best insertion position via O(1) top-3 edge cache)
// Removing tour[pos] invalidates only original edges `pos` and `pos + 1`, and
// creates one bridge edge (u -> v). Caching the top-3 cheapest original-tour
// insertion edges lazily per outside shelf lets every (pos, new_shelf) query
// find the exact best insertion position in O(1) instead of O(k).
// ============================================================================

struct Top3InsertCache {
    struct Entry {
        long long delta = std::numeric_limits<long long>::max();
        int edge = -1;  // insertion index in [0, k] of the original k-element tour
    };

    bool computed = false;
    Entry top[3];

    void compute(const Instance& inst, const std::vector<int>& tour, int shelf) {
        const int k = static_cast<int>(tour.size());
        top[0] = Entry{};
        top[1] = Entry{};
        top[2] = Entry{};
        for (int e = 0; e <= k; ++e) {
            const int u = (e == 0) ? 0 : tour[e - 1];
            const int v = (e == k) ? 0 : tour[e];
            const long long delta = inst.d[u][shelf] + inst.d[shelf][v] - inst.d[u][v];
            if (delta < top[0].delta) {
                top[2] = top[1];
                top[1] = top[0];
                top[0] = {delta, e};
            } else if (delta < top[1].delta) {
                top[2] = top[1];
                top[1] = {delta, e};
            } else if (delta < top[2].delta) {
                top[2] = {delta, e};
            }
        }
        computed = true;
    }
};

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

    // Lazy cache of top-3 original-tour insertion edges per outside shelf
    std::vector<Top3InsertCache> ins_cache;
    if (k >= 2) {
        ins_cache.resize(inst.M + 1);
    }

    for (int pos = 0; pos < k; ++pos) {
        int old_shelf = sol.tour[pos];
        if (is_mandatory[old_shelf]) continue;

        long long rem_delta = removeDelta(inst, sol, pos);
        const int u_bridge = (pos == 0) ? 0 : sol.tour[pos - 1];
        const int v_bridge = (pos == k - 1) ? 0 : sol.tour[pos + 1];
        const long long d_uv = inst.d[u_bridge][v_bridge];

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

            // Find exact best insertion position in the (k-1)-element tour in O(1)
            int shelf_ins_pos = 0;
            long long shelf_ins_delta = std::numeric_limits<long long>::max();

            if (k == 1) {
                shelf_ins_pos = 0;
                shelf_ins_delta = inst.d[0][new_shelf] + inst.d[new_shelf][0];
            } else {
                // Candidate 1: new bridge edge u_bridge -> v_bridge at index `pos`
                shelf_ins_pos = pos;
                shelf_ins_delta =
                    inst.d[u_bridge][new_shelf] + inst.d[new_shelf][v_bridge] - d_uv;

                // Candidate 2: best surviving original edge from cached top-3
                auto& cache = ins_cache[new_shelf];
                if (!cache.computed) {
                    cache.compute(inst, sol.tour, new_shelf);
                }
                for (int t = 0; t < 3; ++t) {
                    const int e = cache.top[t].edge;
                    if (e == -1 || e == pos || e == pos + 1) continue;
                    if (cache.top[t].delta < shelf_ins_delta) {
                        shelf_ins_delta = cache.top[t].delta;
                        shelf_ins_pos = (e < pos) ? e : (e - 1);
                    }
                    break;  // top[] is sorted ascending, so first valid entry is optimal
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
