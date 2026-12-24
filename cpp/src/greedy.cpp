#include "core.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <vector>

namespace warehouse {

// ============================================================================
// Two-Stage Greedy Baseline
// Stage 1: Set Multi-Cover Greedy
// Stage 2: Nearest Neighbor TSP + 2-opt
// ============================================================================

Solution two_stage_greedy(const Instance& inst, const std::vector<int>& mandatory) {
    const int N = inst.N;
    const int M = inst.M;

    std::vector<bool> selected_flag(M + 1, false);
    std::vector<int> selected_shelves;
    std::vector<long long> covered(N + 1, 0);

    // Seed with mandatory shelves
    for (int j : mandatory) {
        if (j >= 1 && j <= M && !selected_flag[j]) {
            selected_flag[j] = true;
            selected_shelves.push_back(j);
            for (int i = 1; i <= N; ++i) {
                covered[i] += inst.Q[i][j];
            }
        }
    }

    auto all_covered = [&]() -> bool {
        for (int i = 1; i <= N; ++i) {
            if (covered[i] < inst.q[i]) return false;
        }
        return true;
    };

    // Stage 1: Greedy Set Multi-Cover
    while (!all_covered()) {
        int best_shelf = -1;
        long long best_useful = 0;

        for (int j = 1; j <= M; ++j) {
            if (selected_flag[j]) continue;
            long long useful = 0;
            for (int i = 1; i <= N; ++i) {
                long long deficit = inst.q[i] - covered[i];
                if (deficit > 0 && inst.Q[i][j] > 0) {
                    useful += std::min<long long>(inst.Q[i][j], deficit);
                }
            }
            if (useful > best_useful) {
                best_useful = useful;
                best_shelf = j;
            } else if (useful > 0 && useful == best_useful && best_shelf != -1) {
                // Tie-break by closer distance to depot
                if (inst.d[0][j] < inst.d[0][best_shelf]) {
                    best_shelf = j;
                }
            }
        }

        if (best_shelf == -1) {
            break;  // Infeasible instance
        }

        selected_flag[best_shelf] = true;
        selected_shelves.push_back(best_shelf);
        for (int i = 1; i <= N; ++i) {
            covered[i] += inst.Q[i][best_shelf];
        }
    }

    // Ensure at least one shelf is visited (e.g., when all q[i] == 0)
    if (selected_shelves.empty() && M > 0) {
        int best_shelf = 1;
        long long best_roundtrip = inst.d[0][1] + inst.d[1][0];
        for (int j = 2; j <= M; ++j) {
            long long rt = inst.d[0][j] + inst.d[j][0];
            if (rt < best_roundtrip) {
                best_roundtrip = rt;
                best_shelf = j;
            }
        }
        selected_shelves.push_back(best_shelf);
    }

    // Stage 2a: Nearest Neighbor TSP starting from depot (0)
    Solution sol(N);
    const int K = static_cast<int>(selected_shelves.size());
    std::vector<bool> visited(K, false);
    sol.tour.reserve(K);

    int curr = 0;
    for (int step = 0; step < K; ++step) {
        int best_idx = -1;
        long long best_dist = std::numeric_limits<long long>::max();
        for (int idx = 0; idx < K; ++idx) {
            if (visited[idx]) continue;
            int shelf = selected_shelves[idx];
            if (inst.d[curr][shelf] < best_dist) {
                best_dist = inst.d[curr][shelf];
                best_idx = idx;
            }
        }
        visited[best_idx] = true;
        curr = selected_shelves[best_idx];
        sol.tour.push_back(curr);
    }

    sol.sync(inst);

    // Stage 2b: 2-opt route improvement
    run_two_opt(inst, sol, /*first_improvement=*/true);

    return sol;
}

// ============================================================================
// Joint Single-Stage Greedy
// Select (shelf j, insertion pos p) minimizing:
//     DeltaDist(j, p) / WeightedUsefulCoverage(j)
// where product weight w[i] = 1 / max(1, remaining_supply[i])
// ============================================================================

Solution joint_greedy(const Instance& inst, const std::vector<int>& mandatory) {
    const int N = inst.N;
    const int M = inst.M;

    Solution sol(N);
    std::vector<bool> in_tour(M + 1, false);
    std::vector<long long> rem_supply(N + 1, 0);

    for (int i = 1; i <= N; ++i) {
        for (int j = 1; j <= M; ++j) {
            rem_supply[i] += inst.Q[i][j];
        }
    }

    // Seed tour with mandatory shelves via Cheapest Insertion
    for (int j : mandatory) {
        if (j < 1 || j > M || in_tour[j]) continue;
        int best_pos = 0;
        long long best_delta = std::numeric_limits<long long>::max();
        const int k = static_cast<int>(sol.tour.size());
        for (int p = 0; p <= k; ++p) {
            long long delta = insertDelta(inst, sol, j, p);
            if (delta < best_delta) {
                best_delta = delta;
                best_pos = p;
            }
        }
        apply_insert(inst, sol, j, best_pos);
        in_tour[j] = true;
        for (int i = 1; i <= N; ++i) {
            rem_supply[i] -= inst.Q[i][j];
        }
    }

    std::vector<long long> deficit(N + 1, 0);
    std::vector<double> weight(N + 1, 0.0);

    auto has_unmet_demand = [&]() -> bool {
        for (int i = 1; i <= N; ++i) {
            if (sol.covered[i] < inst.q[i]) return true;
        }
        return false;
    };

    // Main Joint Greedy loop
    while (has_unmet_demand()) {
        for (int i = 1; i <= N; ++i) {
            deficit[i] = std::max<long long>(0, inst.q[i] - sol.covered[i]);
            if (deficit[i] > 0) {
                weight[i] = 1.0 / static_cast<double>(std::max<long long>(1, rem_supply[i]));
            } else {
                weight[i] = 0.0;
            }
        }

        int best_shelf = -1;
        int best_pos = -1;
        double best_score = std::numeric_limits<double>::infinity();
        long long best_delta_tie = std::numeric_limits<long long>::max();
        double best_wuc_tie = -1.0;

        const int k = static_cast<int>(sol.tour.size());

        for (int j = 1; j <= M; ++j) {
            if (in_tour[j]) continue;

            double wuc = 0.0;
            for (int i = 1; i <= N; ++i) {
                if (deficit[i] > 0 && inst.Q[i][j] > 0) {
                    long long contrib = std::min<long long>(inst.Q[i][j], deficit[i]);
                    wuc += weight[i] * static_cast<double>(contrib);
                }
            }
            if (wuc <= 0.0) continue;

            // Find cheapest insertion position for shelf j
            int shelf_best_pos = 0;
            long long shelf_best_delta = std::numeric_limits<long long>::max();
            for (int p = 0; p <= k; ++p) {
                long long delta = insertDelta(inst, sol, j, p);
                if (delta < shelf_best_delta) {
                    shelf_best_delta = delta;
                    shelf_best_pos = p;
                }
            }

            // Clamp delta to >= 1 so zero/negative deltas (non-metric d) don't invert the ratio
            // (matches max(1, delta) convention used in ALNS repair operators).
            const long long eff_delta = std::max<long long>(1, shelf_best_delta);
            double score = static_cast<double>(eff_delta) / wuc;
            bool better = false;
            if (score < best_score - 1e-12) {
                better = true;
            } else if (std::abs(score - best_score) <= 1e-12) {
                if (shelf_best_delta < best_delta_tie ||
                    (shelf_best_delta == best_delta_tie && wuc > best_wuc_tie)) {
                    better = true;
                }
            }

            if (better) {
                best_score = score;
                best_shelf = j;
                best_pos = shelf_best_pos;
                best_delta_tie = shelf_best_delta;
                best_wuc_tie = wuc;
            }
        }

        if (best_shelf == -1) {
            break;  // Infeasible instance
        }

        apply_insert(inst, sol, best_shelf, best_pos);
        in_tour[best_shelf] = true;
        for (int i = 1; i <= N; ++i) {
            rem_supply[i] -= inst.Q[i][best_shelf];
        }
    }

    // Ensure at least one shelf is visited (e.g., when all q[i] == 0)
    if (sol.tour.empty() && M > 0) {
        int best_shelf = 1;
        long long best_delta = insertDelta(inst, sol, 1, 0);
        for (int j = 2; j <= M; ++j) {
            long long delta = insertDelta(inst, sol, j, 0);
            if (delta < best_delta) {
                best_delta = delta;
                best_shelf = j;
            }
        }
        apply_insert(inst, sol, best_shelf, 0);
    }

    return sol;
}

}  // namespace warehouse
