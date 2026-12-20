#include "core.hpp"

#include <algorithm>
#include <vector>

namespace warehouse {

namespace {

// Returns true iff no pair (u, v) in 0..M has d(u, w) + d(w, v) < d(u, v)
// (matches python/preprocess/reduce.py::_shortcut_free).
bool is_shortcut_free(const Instance& orig, int w) {
    const int M = orig.M;
    const auto& dw = orig.d[w];

    if (orig.is_symmetric) {
        for (int u = 0; u <= M; ++u) {
            if (u == w) continue;
            const auto& du = orig.d[u];
            const long long duw = du[w];
            for (int v = u + 1; v <= M; ++v) {
                if (v == w) continue;
                if (duw + dw[v] < du[v]) {
                    return false;
                }
            }
        }
    } else {
        for (int u = 0; u <= M; ++u) {
            if (u == w) continue;
            const auto& du = orig.d[u];
            const long long duw = du[w];
            for (int v = 0; v <= M; ++v) {
                if (v == w || v == u) continue;
                if (duw + dw[v] < du[v]) {
                    return false;
                }
            }
        }
    }
    return true;
}

}  // namespace

PreprocessResult preprocess(const Instance& orig) {
    PreprocessResult res;
    const int N = orig.N;
    const int M = orig.M;

    if (M <= 0) {
        res.feasible = false;
        return res;
    }

    // Step 1: Check feasibility against total warehouse stock and cap Q against q
    std::vector<int> rem_q = orig.q;
    std::vector<std::vector<int>> Qcap(N + 1, std::vector<int>(M + 1, 0));
    std::vector<long long> total_supply(N + 1, 0);
    bool any_positive_demand = false;

    for (int i = 1; i <= N; ++i) {
        if (orig.q[i] > 0) {
            any_positive_demand = true;
        }
        long long raw_total = 0;
        for (int j = 1; j <= M; ++j) {
            raw_total += orig.Q[i][j];
            Qcap[i][j] = std::min(orig.Q[i][j], orig.q[i]);
            total_supply[i] += Qcap[i][j];
        }
        if (raw_total < orig.q[i]) {
            res.feasible = false;
            return res;
        }
    }

    // Shelf status: 0 = removed, 1 = free (active), 2 = mandatory
    std::vector<int> status(M + 1, 1);

    // Step 2: Single-pass mandatory shelf check (provably terminates in 1 pass)
    std::vector<int> mandatory_shelves;
    if (any_positive_demand) {
        for (int j = 1; j <= M; ++j) {
            bool is_mand = false;
            for (int i = 1; i <= N; ++i) {
                if (rem_q[i] > 0 && total_supply[i] - Qcap[i][j] < rem_q[i]) {
                    is_mand = true;
                    break;
                }
            }
            if (is_mand) {
                mandatory_shelves.push_back(j);
            }
        }
    }

    if (!mandatory_shelves.empty()) {
        res.num_propagation_rounds = 1;
        for (int j : mandatory_shelves) {
            status[j] = 2;
            for (int i = 1; i <= N; ++i) {
                rem_q[i] = std::max(0, rem_q[i] - Qcap[i][j]);
            }
        }
    } else {
        res.num_propagation_rounds = 0;
    }

    // Step 3: Remove useless free shelves (zero contribution to rem_q) ONLY if shortcut-free.
    // When all q[i] == 0, keep all shelves because any valid tour must visit >= 1 shelf.
    if (any_positive_demand) {
        for (int j = 1; j <= M; ++j) {
            if (status[j] != 1) continue;
            bool useless = true;
            for (int i = 1; i <= N; ++i) {
                if (std::min(orig.Q[i][j], rem_q[i]) > 0) {
                    useless = false;
                    break;
                }
            }
            if (useless && is_shortcut_free(orig, j)) {
                status[j] = 0;
            }
        }
    }

    // Build reduced instance keeping all mandatory (status==2) and active free (status==1) shelves
    res.orig_to_reduced.assign(M + 1, 0);
    res.reduced_to_orig.clear();
    res.reduced_to_orig.push_back(0);  // index 0 -> depot 0

    for (int j = 1; j <= M; ++j) {
        if (status[j] != 0) {
            int new_id = static_cast<int>(res.reduced_to_orig.size());
            res.reduced_to_orig.push_back(j);
            res.orig_to_reduced[j] = new_id;
            if (status[j] == 2) {
                res.mandatory_orig.push_back(j);
                res.mandatory_reduced.push_back(new_id);
            }
        } else {
            ++res.num_removed_shelves;
        }
    }

    const int Mr = static_cast<int>(res.reduced_to_orig.size()) - 1;
    res.reduced.N = N;
    res.reduced.M = Mr;
    res.reduced.q = orig.q;

    // Store demand-capped Q' in the reduced instance: Q'[i][j_r] = min(orig.Q[i][orig_j], orig.q[i])
    res.reduced.Q.assign(N + 1, std::vector<int>(Mr + 1, 0));
    for (int i = 1; i <= N; ++i) {
        for (int jr = 1; jr <= Mr; ++jr) {
            int orig_j = res.reduced_to_orig[jr];
            res.reduced.Q[i][jr] = std::min(orig.Q[i][orig_j], orig.q[i]);
        }
    }

    res.reduced.d.assign(Mr + 1, std::vector<long long>(Mr + 1, 0));
    for (int ur = 0; ur <= Mr; ++ur) {
        int orig_u = res.reduced_to_orig[ur];
        for (int vr = 0; vr <= Mr; ++vr) {
            int orig_v = res.reduced_to_orig[vr];
            res.reduced.d[ur][vr] = orig.d[orig_u][orig_v];
        }
    }
    res.reduced.detect_symmetry();
    res.feasible = true;
    return res;
}

Solution map_solution_to_original(const Solution& reduced_sol,
                                  const PreprocessResult& prep,
                                  const Instance& orig) {
    Solution orig_sol(orig.N);
    orig_sol.tour.reserve(reduced_sol.tour.size());
    for (int jr : reduced_sol.tour) {
        orig_sol.tour.push_back(prep.reduced_to_orig[jr]);
    }
    orig_sol.sync(orig);
    return orig_sol;
}

}  // namespace warehouse
