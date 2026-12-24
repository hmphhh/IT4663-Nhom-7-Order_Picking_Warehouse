#include "core.hpp"

#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>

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
    if (inst.M > 0 && tour.empty()) {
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
    for (size_t i = 0; i + 1 < tour.size(); ++i) {
        total += inst.d[tour[i]][tour[i + 1]];
    }
    total += inst.d[tour.back()][0];
    return total;
}

void Solution::recompute_coverage(const Instance& inst) {
    covered.assign(inst.N + 1, 0);
    for (int shelf : tour) {
        for (int i = 1; i <= inst.N; ++i) {
            covered[i] += inst.Q[i][shelf];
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
    if (!(in >> inst.N >> inst.M)) {
        throw std::runtime_error("Failed to read N and M from input.");
    }
    if (inst.N < 0 || inst.M < 0) {
        throw std::runtime_error("Invalid N or M (must be non-negative).");
    }

    inst.Q.assign(inst.N + 1, std::vector<int>(inst.M + 1, 0));
    for (int i = 1; i <= inst.N; ++i) {
        for (int j = 1; j <= inst.M; ++j) {
            if (!(in >> inst.Q[i][j])) {
                throw std::runtime_error("Failed to read Q[" + std::to_string(i) + "][" +
                                         std::to_string(j) + "].");
            }
            if (inst.Q[i][j] < 0) {
                throw std::runtime_error("Negative value in Q[" + std::to_string(i) + "][" +
                                         std::to_string(j) + "].");
            }
        }
    }

    inst.d.assign(inst.M + 1, std::vector<long long>(inst.M + 1, 0));
    for (int u = 0; u <= inst.M; ++u) {
        for (int v = 0; v <= inst.M; ++v) {
            if (!(in >> inst.d[u][v])) {
                throw std::runtime_error("Failed to read d[" + std::to_string(u) + "][" +
                                         std::to_string(v) + "].");
            }
            if (inst.d[u][v] < 0) {
                throw std::runtime_error("Negative value in d[" + std::to_string(u) + "][" +
                                         std::to_string(v) + "].");
            }
        }
    }

    inst.q.assign(inst.N + 1, 0);
    for (int i = 1; i <= inst.N; ++i) {
        if (!(in >> inst.q[i])) {
            throw std::runtime_error("Failed to read q[" + std::to_string(i) + "].");
        }
        if (inst.q[i] < 0) {
            throw std::runtime_error("Negative value in q[" + std::to_string(i) + "].");
        }
    }

    inst.detect_symmetry();
    return inst;
}

Instance read_instance_file(const std::string& path) {
    std::ifstream fin(path);
    if (!fin.is_open()) {
        throw std::runtime_error("Cannot open input file: " + path);
    }
    return read_instance(fin);
}

void write_solution(std::ostream& out, const Solution& sol) {
    out << sol.tour.size() << "\n";
    for (size_t i = 0; i < sol.tour.size(); ++i) {
        if (i > 0) out << ' ';
        out << sol.tour[i];
    }
    out << "\n";
}

void write_solution_file(const std::string& path, const Solution& sol) {
    std::ofstream fout(path);
    if (!fout.is_open()) {
        throw std::runtime_error("Cannot open output file: " + path);
    }
    write_solution(fout, sol);
}

void write_preprocess_meta(const std::string& path, const PreprocessResult& prep) {
    std::ofstream fout(path);
    if (!fout.is_open()) {
        throw std::runtime_error("Cannot open preprocess metadata file: " + path);
    }
    fout << "feasible " << (prep.feasible ? 1 : 0) << "\n";
    fout << "reduced_M " << prep.reduced.M << "\n";
    fout << "removed_shelves " << prep.num_removed_shelves << "\n";
    fout << "propagation_rounds " << prep.num_propagation_rounds << "\n";

    fout << "mandatory_orig " << prep.mandatory_orig.size() << "\n";
    for (size_t i = 0; i < prep.mandatory_orig.size(); ++i) {
        if (i > 0) fout << ' ';
        fout << prep.mandatory_orig[i];
    }
    fout << "\n";

    fout << "reduced_to_orig " << prep.reduced.M << "\n";
    for (int j = 1; j <= prep.reduced.M; ++j) {
        fout << j << ' ' << prep.reduced_to_orig[j] << "\n";
    }
}

// ============================================================================
// O(1) Delta Evaluation & Solution Mutation Helpers
// ============================================================================

long long insertDelta(const Instance& inst, const Solution& sol, int shelf, int pos) {
    const int k = static_cast<int>(sol.tour.size());
    if (k == 0) {
        return inst.d[0][shelf] + inst.d[shelf][0];
    }
    const int u = (pos == 0) ? 0 : sol.tour[pos - 1];
    const int v = (pos == k) ? 0 : sol.tour[pos];
    return inst.d[u][shelf] + inst.d[shelf][v] - inst.d[u][v];
}

long long removeDelta(const Instance& inst, const Solution& sol, int pos) {
    const int k = static_cast<int>(sol.tour.size());
    const int x = sol.tour[pos];
    if (k == 1) {
        return -(inst.d[0][x] + inst.d[x][0]);
    }
    const int u = (pos == 0) ? 0 : sol.tour[pos - 1];
    const int v = (pos == k - 1) ? 0 : sol.tour[pos + 1];
    return inst.d[u][v] - inst.d[u][x] - inst.d[x][v];
}

void build_tour_prefix_sums(const Instance& inst,
                            const std::vector<int>& tour,
                            std::vector<long long>& fwd,
                            std::vector<long long>& bwd) {
    const int k = static_cast<int>(tour.size());
    fwd.assign(k, 0);
    bwd.assign(k, 0);
    for (int i = 1; i < k; ++i) {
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
    const int a = (l == 0) ? 0 : tour[l - 1];
    const int b = tour[l];
    const int c = tour[r];
    const int e = (r == k - 1) ? 0 : tour[r + 1];

    long long delta = (inst.d[a][c] + inst.d[b][e]) - (inst.d[a][b] + inst.d[c][e]);
    if (!inst.is_symmetric) {
        delta += (bwd[r] - bwd[l]) - (fwd[r] - fwd[l]);
    }
    return delta;
}

long long relocateDelta(const Instance& inst,
                        const std::vector<int>& tour,
                        int from_pos,
                        int to_pos) {
    if (from_pos == to_pos) {
        return 0;
    }
    const int k = static_cast<int>(tour.size());
    const int x = tour[from_pos];

    // Removal delta from current tour
    const int u = (from_pos == 0) ? 0 : tour[from_pos - 1];
    const int v = (from_pos == k - 1) ? 0 : tour[from_pos + 1];
    const long long rem = inst.d[u][v] - inst.d[u][x] - inst.d[x][v];

    // Insertion delta into (k-1)-element tour at index to_pos
    const int u_new = (to_pos == 0)
                          ? 0
                          : ((to_pos - 1 < from_pos) ? tour[to_pos - 1] : tour[to_pos]);
    const int v_new = (to_pos == k - 1)
                          ? 0
                          : ((to_pos < from_pos) ? tour[to_pos] : tour[to_pos + 1]);
    const long long ins = inst.d[u_new][x] + inst.d[x][v_new] - inst.d[u_new][v_new];

    return rem + ins;
}

void apply_insert(const Instance& inst, Solution& sol, int shelf, int pos) {
    sol.cost += insertDelta(inst, sol, shelf, pos);
    sol.tour.insert(sol.tour.begin() + pos, shelf);
    if (static_cast<int>(sol.covered.size()) < inst.N + 1) {
        sol.covered.assign(inst.N + 1, 0);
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

VerificationResult verify_solution(const Instance& inst, const Solution& sol) {
    VerificationResult res;
    if (inst.M > 0 && sol.tour.empty()) {
        res.valid = false;
        res.message = "Tour must visit at least one shelf";
        return res;
    }

    std::vector<bool> seen(inst.M + 1, false);
    std::vector<long long> cov(inst.N + 1, 0);

    for (int shelf : sol.tour) {
        if (shelf < 1 || shelf > inst.M) {
            res.valid = false;
            res.message = "Invalid shelf ID in tour: " + std::to_string(shelf);
            return res;
        }
        if (seen[shelf]) {
            res.valid = false;
            res.message = "Duplicate shelf visited: " + std::to_string(shelf);
            return res;
        }
        seen[shelf] = true;
        for (int i = 1; i <= inst.N; ++i) {
            cov[i] += inst.Q[i][shelf];
        }
    }

    for (int i = 1; i <= inst.N; ++i) {
        if (cov[i] < inst.q[i]) {
            res.valid = false;
            res.message = "Product " + std::to_string(i) + " under-covered: got " +
                          std::to_string(cov[i]) + ", need " + std::to_string(inst.q[i]);
            return res;
        }
    }

    res.computed_cost = sol.recompute_cost(inst);
    if (res.computed_cost != sol.cost) {
        res.valid = false;
        res.message = "Stored cost (" + std::to_string(sol.cost) +
                      ") mismatches recomputed cost (" + std::to_string(res.computed_cost) + ")";
        return res;
    }

    res.valid = true;
    res.message = "OK";
    return res;
}

}  // namespace warehouse
