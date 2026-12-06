#pragma once

#include <iosfwd>
#include <string>
#include <vector>

namespace warehouse {

// ============================================================================
// Core Data Structures (Shared interface between Part C and Part D)
// ============================================================================

struct Instance {
    int N = 0;  // Number of products (1..N)
    int M = 0;  // Number of shelves  (1..M), depot is point 0

    // Q[i][j]: amount of product i (1..N) on shelf j (1..M)
    std::vector<std::vector<int>> Q;

    // d[u][v]: travel distance from point u to point v (0 <= u, v <= M)
    std::vector<std::vector<long long>> d;

    // q[i]: required demand of product i (1..N)
    std::vector<int> q;

    // True if d[u][v] == d[v][u] for all 0 <= u, v <= M
    bool is_symmetric = true;

    void detect_symmetry();
};

struct Solution {
    // Sequence of visited shelves (1..M), implicitly starting and ending at 0
    std::vector<int> tour;

    // covered[i]: total amount of product i (1..N) collected by shelves in tour
    std::vector<long long> covered;

    // Total travel distance of tour: 0 -> tour[0] -> ... -> tour[k-1] -> 0
    long long cost = 0;

    Solution() = default;
    explicit Solution(int N);

    void clear(int N);
    bool is_feasible(const Instance& inst) const;
    long long recompute_cost(const Instance& inst) const;
    void recompute_coverage(const Instance& inst);
    void sync(const Instance& inst);
};

struct PreprocessResult {
    Instance reduced;
    std::vector<int> reduced_to_orig;    // 1-indexed: reduced_to_orig[1..M'] -> original shelf id
    std::vector<int> orig_to_reduced;    // 1-indexed: orig_to_reduced[1..M] -> reduced id (0 if removed)
    std::vector<int> mandatory_reduced;  // mandatory shelves in reduced IDs
    std::vector<int> mandatory_orig;     // mandatory shelves in original IDs
    bool feasible = true;
    int num_removed_shelves = 0;
    int num_propagation_rounds = 0;
};

struct LocalSearchConfig {
    bool enable_shelf_moves = true;   // Toggle Drop-Redundant & 1-for-1 Shelf Swap (for Ablation #3)
    bool first_improvement = true;    // true = First Neighbor, false = Best Neighbor
    int max_iterations = 10000;
};

struct VerificationResult {
    bool valid = true;
    long long computed_cost = 0;
    std::string message;
};

// ============================================================================
// I/O Functions
// ============================================================================

Instance read_instance(std::istream& in);
Instance read_instance_file(const std::string& path);

void write_solution(std::ostream& out, const Solution& sol);
void write_solution_file(const std::string& path, const Solution& sol);

void write_preprocess_meta(const std::string& path, const PreprocessResult& prep);

// ============================================================================
// O(1) Delta Evaluation & Solution Mutation Helpers
// ============================================================================

// Delta cost of inserting `shelf` at index `pos` in [0, sol.tour.size()]
long long insertDelta(const Instance& inst, const Solution& sol, int shelf, int pos);

// Delta cost of removing shelf at index `pos` in [0, sol.tour.size() - 1]
long long removeDelta(const Instance& inst, const Solution& sol, int pos);

// Helper: build prefix sums for asymmetric 2-opt O(1) delta
void build_tour_prefix_sums(const Instance& inst,
                            const std::vector<int>& tour,
                            std::vector<long long>& fwd,
                            std::vector<long long>& bwd);

// Delta cost of reversing tour[l..r] (0 <= l < r < tour.size()) in O(1)
long long twoOptDelta(const Instance& inst,
                      const std::vector<int>& tour,
                      int l,
                      int r,
                      const std::vector<long long>& fwd,
                      const std::vector<long long>& bwd);

// Delta cost of removing tour[from_pos] and inserting it at `to_pos` in the (k-1)-element tour
long long relocateDelta(const Instance& inst,
                        const std::vector<int>& tour,
                        int from_pos,
                        int to_pos);

// Mutate Solution while keeping tour, covered[], and cost synchronized
void apply_insert(const Instance& inst, Solution& sol, int shelf, int pos);
void apply_remove(const Instance& inst, Solution& sol, int pos);

// Independent solution checker
VerificationResult verify_solution(const Instance& inst, const Solution& sol);

// ============================================================================
// Preprocessing (C++ Port matching Member A's Python specification)
// ============================================================================

PreprocessResult preprocess(const Instance& orig);

Solution map_solution_to_original(const Solution& reduced_sol,
                                  const PreprocessResult& prep,
                                  const Instance& orig);

// ============================================================================
// Greedy & Hybrid Local Search Algorithms (Part C)
// ============================================================================

// Two-Stage Greedy baseline: Set Multi-Cover -> Nearest Neighbor -> 2-opt
Solution two_stage_greedy(const Instance& inst,
                          const std::vector<int>& mandatory = {});

// Joint Single-Stage Greedy: min DeltaDist(j, p) / WeightedUsefulCoverage(j)
Solution joint_greedy(const Instance& inst,
                      const std::vector<int>& mandatory = {});

// Standalone 2-opt route improvement (used by Two-Stage Greedy & Hybrid LS)
bool run_two_opt(const Instance& inst, Solution& sol, bool first_improvement = true);

// Hybrid Local Search (VND): Drop-Redundant, 2-opt, Relocate, 1-for-1 Shelf Swap
void hybrid_local_search(const Instance& inst,
                         Solution& sol,
                         const std::vector<int>& mandatory = {},
                         const LocalSearchConfig& cfg = {});

}  // namespace warehouse
