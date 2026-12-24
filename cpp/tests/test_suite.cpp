#include "core.hpp"

#include <algorithm>
#include <cassert>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <random>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace warehouse;

namespace {

Instance load_sample_slide_instance() {
    for (const char* path : {"data/sample_slide.txt", "../data/sample_slide.txt"}) {
        std::ifstream fin(path);
        if (fin.is_open()) {
            return read_instance(fin);
        }
    }
    // Standalone fallback (exact sample from project topic.pdf, p. 15) so tests
    // run cleanly even when cpp/data/ does not exist in the repository.
    const std::string embedded =
        "6 5\n"
        "3 2 2 4 2\n"
        "4 3 7 3 5\n"
        "6 7 2 5 4\n"
        "2 3 3 2 1\n"
        "2 5 7 6 1\n"
        "7 2 1 6 5\n"
        "0 16 10 13 13 19\n"
        "16 0 8 3 19 5\n"
        "10 8 0 7 23 11\n"
        "13 3 7 0 16 6\n"
        "13 19 23 16 0 22\n"
        "19 5 11 6 22 0\n"
        "8 7 4 8 11 13\n";
    std::istringstream iss(embedded);
    return read_instance(iss);
}

Instance make_random_instance(int N, int M, bool symmetric, uint32_t seed) {
    std::mt19937 rng(seed);
    Instance inst;
    inst.N = N;
    inst.M = M;
    inst.Q.assign(N + 1, std::vector<int>(M + 1, 0));
    inst.d.assign(M + 1, std::vector<long long>(M + 1, 0));
    inst.q.assign(N + 1, 0);

    std::uniform_int_distribution<int> stock_dist(0, 10);
    std::uniform_int_distribution<int> coord_dist(0, 1000);
    std::uniform_int_distribution<int> asym_dist(1, 100);

    for (int i = 1; i <= N; ++i) {
        long long total = 0;
        for (int j = 1; j <= M; ++j) {
            int v = (rng() % 3 == 0) ? stock_dist(rng) : 0;
            inst.Q[i][j] = v;
            total += v;
        }
        if (total == 0) {
            int j = static_cast<int>(rng() % M) + 1;
            inst.Q[i][j] = 5;
            total = 5;
        }
        inst.q[i] = std::max(1, static_cast<int>(total / 4));
    }

    if (symmetric) {
        std::vector<int> x(M + 1), y(M + 1);
        for (int u = 0; u <= M; ++u) {
            x[u] = coord_dist(rng);
            y[u] = coord_dist(rng);
        }
        for (int u = 0; u <= M; ++u) {
            for (int v = 0; v <= M; ++v) {
                if (u == v) continue;
                inst.d[u][v] = std::abs(x[u] - x[v]) + std::abs(y[u] - y[v]);
            }
        }
    } else {
        for (int u = 0; u <= M; ++u) {
            for (int v = 0; v <= M; ++v) {
                if (u == v) continue;
                inst.d[u][v] = asym_dist(rng);
            }
        }
    }

    inst.detect_symmetry();
    return inst;
}

void test_sample_slide() {
    Instance inst = load_sample_slide_instance();
    assert(inst.N == 6 && inst.M == 5);
    assert(inst.is_symmetric);

    auto prep = preprocess(inst);
    assert(prep.feasible);

    Solution s_two = map_solution_to_original(two_stage_greedy(prep.reduced, prep.mandatory_reduced),
                                              prep, inst);
    Solution s_joint =
        map_solution_to_original(joint_greedy(prep.reduced, prep.mandatory_reduced), prep, inst);
    Solution s_ls = joint_greedy(prep.reduced, prep.mandatory_reduced);
    hybrid_local_search(prep.reduced, s_ls, prep.mandatory_reduced);
    s_ls = map_solution_to_original(s_ls, prep, inst);

    assert(verify_solution(inst, s_two).valid);
    assert(verify_solution(inst, s_joint).valid);
    assert(verify_solution(inst, s_ls).valid);

    // Proven optimum on the slide sample is 42 (MILP & brute-force).
    assert(s_joint.cost == 42);
    assert(s_ls.cost == 42);
    std::cout << "[PASS] test_sample_slide (two_stage=" << s_two.cost
              << ", joint=" << s_joint.cost << ", hybrid_ls=" << s_ls.cost << ")\n";
}

void test_delta_consistency(bool symmetric) {
    Instance inst = make_random_instance(8, 12, symmetric, symmetric ? 101 : 202);
    Solution sol = joint_greedy(inst);
    assert(verify_solution(inst, sol).valid);

    // Check insertDelta
    for (int shelf = 1; shelf <= inst.M; ++shelf) {
        if (std::find(sol.tour.begin(), sol.tour.end(), shelf) != sol.tour.end()) continue;
        for (int pos = 0; pos <= static_cast<int>(sol.tour.size()); ++pos) {
            long long delta = insertDelta(inst, sol, shelf, pos);
            Solution copy = sol;
            apply_insert(inst, copy, shelf, pos);
            assert(copy.cost == sol.cost + delta);
            assert(copy.cost == copy.recompute_cost(inst));
        }
    }

    // Check removeDelta
    for (int pos = 0; pos < static_cast<int>(sol.tour.size()); ++pos) {
        long long delta = removeDelta(inst, sol, pos);
        Solution copy = sol;
        apply_remove(inst, copy, pos);
        assert(copy.cost == sol.cost + delta);
        assert(copy.cost == copy.recompute_cost(inst));
    }

    // Check twoOptDelta
    std::vector<long long> fwd, bwd;
    build_tour_prefix_sums(inst, sol.tour, fwd, bwd);
    int k = static_cast<int>(sol.tour.size());
    for (int l = 0; l < k - 1; ++l) {
        for (int r = l + 1; r < k; ++r) {
            long long delta = twoOptDelta(inst, sol.tour, l, r, fwd, bwd);
            Solution copy = sol;
            std::reverse(copy.tour.begin() + l, copy.tour.begin() + r + 1);
            assert(sol.cost + delta == copy.recompute_cost(inst));
        }
    }

    // Check relocateDelta
    for (int from = 0; from < k; ++from) {
        for (int to = 0; to < k; ++to) {
            long long delta = relocateDelta(inst, sol.tour, from, to);
            Solution copy = sol;
            int x = copy.tour[from];
            copy.tour.erase(copy.tour.begin() + from);
            copy.tour.insert(copy.tour.begin() + to, x);
            assert(sol.cost + delta == copy.recompute_cost(inst));
        }
    }

    // Check Hybrid LS maintains exact cost
    hybrid_local_search(inst, sol);
    assert(verify_solution(inst, sol).valid);

    std::cout << "[PASS] test_delta_consistency (" << (symmetric ? "symmetric" : "asymmetric")
              << ", final_cost=" << sol.cost << ")\n";
}

void test_preprocessing_single_pass() {
    // 2 products, 4 shelves (metric d = 10 everywhere, so no shortcuts):
    // Shelf 1: [5, 0], Shelf 2: [0, 3], Shelf 3: [0, 0] (useless), Shelf 4: [10, 0]
    // Demand: q = [6, 3]
    // Single pass: Shelf 2 is mandatory for prod 2, Shelf 4 is mandatory for prod 1.
    // After marking 2 & 4 mandatory: rem_q = [0, 0] -> Shelf 1 is useless and non-shortcut, removed!
    Instance inst;
    inst.N = 2;
    inst.M = 4;
    inst.Q = {
        {0, 0, 0, 0, 0},
        {0, 5, 0, 0, 10},
        {0, 0, 3, 0, 0},
    };
    inst.q = {0, 6, 3};
    inst.d.assign(5, std::vector<long long>(5, 10));
    for (int i = 0; i <= 4; ++i) inst.d[i][i] = 0;
    inst.detect_symmetry();

    auto prep = preprocess(inst);
    assert(prep.feasible);
    assert(prep.num_propagation_rounds == 1);
    assert(prep.reduced.M == 2);
    assert(prep.mandatory_orig == std::vector<int>({2, 4}));
    assert(prep.num_removed_shelves == 2);

    Solution sol = joint_greedy(prep.reduced, prep.mandatory_reduced);
    hybrid_local_search(prep.reduced, sol, prep.mandatory_reduced);
    Solution orig_sol = map_solution_to_original(sol, prep, inst);
    assert(verify_solution(inst, orig_sol).valid);
    assert(orig_sol.tour.size() == 2);
    std::cout << "[PASS] test_preprocessing_single_pass\n";
}

void test_preprocessing_shortcut_and_zero_demand() {
    // Part A: Zero-stock shelf that acts as a shortcut MUST NOT be removed.
    // Shelf 1 has required stock (mandatory), Shelf 2 has 0 stock but d(0,2)+d(2,1) = 2 < d(0,1) = 100,
    // Shelf 3 has 0 stock and is NOT a shortcut (distance 100 everywhere).
    Instance shortcut_inst;
    shortcut_inst.N = 1;
    shortcut_inst.M = 3;
    shortcut_inst.Q = {
        {0, 0, 0, 0},
        {0, 5, 0, 0},
    };
    shortcut_inst.q = {0, 5};
    shortcut_inst.d = {
        {0, 100, 1, 100},
        {100, 0, 1, 100},
        {1, 1, 0, 100},
        {100, 100, 100, 0},
    };
    shortcut_inst.detect_symmetry();

    auto prep_sc = preprocess(shortcut_inst);
    assert(prep_sc.feasible);
    assert(prep_sc.num_removed_shelves == 1);  // Only shelf 3 removed; shelf 2 kept as shortcut
    assert(prep_sc.reduced.M == 2);
    assert(prep_sc.reduced_to_orig == std::vector<int>({0, 1, 2}));
    assert(prep_sc.mandatory_orig == std::vector<int>({1}));

    // Part B: All demands q[i] == 0 -> NO shelf should be removed, and tour must visit >= 1 shelf.
    Instance zero_q;
    zero_q.N = 2;
    zero_q.M = 3;
    zero_q.Q = {
        {0, 0, 0, 0},
        {0, 4, 0, 2},
        {0, 0, 0, 3},
    };
    zero_q.q = {0, 0, 0};
    zero_q.d = {
        {0, 20, 5, 15},
        {20, 0, 25, 30},
        {5, 25, 0, 20},
        {15, 30, 20, 0},
    };
    zero_q.detect_symmetry();

    auto prep_z = preprocess(zero_q);
    assert(prep_z.feasible);
    assert(prep_z.reduced.M == 3);
    assert(prep_z.num_removed_shelves == 0);
    assert(prep_z.mandatory_orig.empty());

    // Empty tour must NOT be considered feasible when M > 0, even if all q[i] == 0
    Solution empty_sol(zero_q.N);
    assert(!empty_sol.is_feasible(zero_q));
    assert(!verify_solution(zero_q, empty_sol).valid);

    Solution s_two = map_solution_to_original(two_stage_greedy(prep_z.reduced, prep_z.mandatory_reduced),
                                              prep_z, zero_q);
    Solution s_joint = map_solution_to_original(joint_greedy(prep_z.reduced, prep_z.mandatory_reduced),
                                                prep_z, zero_q);
    Solution s_ls = joint_greedy(prep_z.reduced, prep_z.mandatory_reduced);
    hybrid_local_search(prep_z.reduced, s_ls, prep_z.mandatory_reduced);
    s_ls = map_solution_to_original(s_ls, prep_z, zero_q);

    assert(verify_solution(zero_q, s_two).valid && s_two.tour == std::vector<int>({2}) && s_two.cost == 10);
    assert(verify_solution(zero_q, s_joint).valid && s_joint.tour == std::vector<int>({2}) && s_joint.cost == 10);
    assert(verify_solution(zero_q, s_ls).valid && s_ls.tour == std::vector<int>({2}) && s_ls.cost == 10);

    // Part C: Asymmetric one-way shortcut shelf MUST NOT be removed.
    // d(0, 2) + d(2, 1) = 2 + 2 = 4 < d(0, 1) = 100 (forward shortcut only),
    // while reverse direction d(1, 2) + d(2, 0) = 80 + 80 = 160 >= d(1, 0) = 10.
    // Shelf 3 has 0 stock and is not a shortcut in either direction -> removed.
    Instance asym_sc;
    asym_sc.N = 1;
    asym_sc.M = 3;
    asym_sc.Q = {
        {0, 0, 0, 0},
        {0, 5, 0, 0},
    };
    asym_sc.q = {0, 5};
    asym_sc.d = {
        {0, 100, 2, 100},
        {10, 0, 80, 100},
        {80, 2, 0, 100},
        {100, 100, 100, 0},
    };
    asym_sc.detect_symmetry();
    assert(!asym_sc.is_symmetric);

    auto prep_asc = preprocess(asym_sc);
    assert(prep_asc.feasible);
    assert(prep_asc.num_removed_shelves == 1);  // Only shelf 3 removed; asymmetric shortcut shelf 2 kept
    assert(prep_asc.reduced.M == 2);
    assert(prep_asc.reduced_to_orig == std::vector<int>({0, 1, 2}));
    assert(prep_asc.mandatory_orig == std::vector<int>({1}));

    std::cout << "[PASS] test_preprocessing_shortcut_and_zero_demand\n";
}

void test_local_search_configs() {
    // 1. Test first_improvement = false (Best Neighbor) on symmetric & asymmetric instances
    for (bool sym : {true, false}) {
        Instance inst = make_random_instance(12, 30, sym, sym ? 777 : 888);
        auto prep = preprocess(inst);
        assert(prep.feasible);

        Solution init = joint_greedy(prep.reduced, prep.mandatory_reduced);
        assert(verify_solution(prep.reduced, init).valid);

        Solution sol_best = init;
        LocalSearchConfig cfg_best;
        cfg_best.enable_shelf_moves = true;
        cfg_best.first_improvement = false;
        hybrid_local_search(prep.reduced, sol_best, prep.mandatory_reduced, cfg_best);
        assert(verify_solution(prep.reduced, sol_best).valid);
        assert(sol_best.cost <= init.cost);

        // 2. Test enable_shelf_moves = false: shelf set MUST remain unchanged, cost must not worsen
        Solution sol_noshelf = init;
        LocalSearchConfig cfg_noshelf;
        cfg_noshelf.enable_shelf_moves = false;
        cfg_noshelf.first_improvement = false;
        hybrid_local_search(prep.reduced, sol_noshelf, prep.mandatory_reduced, cfg_noshelf);
        assert(verify_solution(prep.reduced, sol_noshelf).valid);
        assert(sol_noshelf.cost <= init.cost);

        std::vector<int> orig_set = init.tour;
        std::vector<int> after_set = sol_noshelf.tour;
        std::sort(orig_set.begin(), orig_set.end());
        std::sort(after_set.begin(), after_set.end());
        assert(orig_set == after_set);
    }

    // 3. Crafted instance verifying cached 1-for-1 shelf swap (both first & best improvement)
    // chooses the optimal best-position insertion (not just in-place).
    // Tour starts as [1, 2] covering prod 1 (need 4): Q = [0, 2, 2, 2], shelf 3 is right next to depot & shelf 1.
    Instance swap_inst;
    swap_inst.N = 1;
    swap_inst.M = 3;
    swap_inst.Q = {
        {0, 0, 0, 0},
        {0, 2, 2, 2},
    };
    swap_inst.q = {0, 4};
    swap_inst.d = {
        {0, 10, 50, 2},
        {10, 0, 50, 3},
        {50, 50, 0, 50},
        {2, 3, 50, 0},
    };
    swap_inst.detect_symmetry();

    for (bool first_imp : {true, false}) {
        Solution sol(swap_inst.N);
        sol.tour = {1, 2};
        sol.sync(swap_inst);  // 0->1->2->0 = 10+50+50 = 110

        // With shelf moves disabled, cannot swap shelf 2 -> 3 (cost remains 110)
        Solution sol_no = sol;
        LocalSearchConfig cfg_no;
        cfg_no.enable_shelf_moves = false;
        cfg_no.first_improvement = first_imp;
        hybrid_local_search(swap_inst, sol_no, {}, cfg_no);
        assert(verify_solution(swap_inst, sol_no).valid);
        assert(sol_no.cost == 110);

        // With shelf moves enabled, must swap shelf 2 -> 3 to reach optimal cost 0->3->1->0 = 15
        Solution sol_yes = sol;
        LocalSearchConfig cfg_yes;
        cfg_yes.enable_shelf_moves = true;
        cfg_yes.first_improvement = first_imp;
        hybrid_local_search(swap_inst, sol_yes, {}, cfg_yes);
        assert(verify_solution(swap_inst, sol_yes).valid);
        assert(sol_yes.cost == 15);
    }

    std::cout << "[PASS] test_local_search_configs\n";
}

void test_joint_greedy_non_metric_delta() {
    // Non-metric instance where inserting shelf 2 or 3 into tour [1] both yield negative delta.
    // With eff_delta = max(1, delta), shelf 3 (higher WUC = 5 vs 1) must be chosen over shelf 2!
    Instance inst;
    inst.N = 1;
    inst.M = 3;
    inst.Q = {
        {0, 0, 0, 0},
        {0, 1, 1, 5},
    };
    inst.q = {0, 6};
    inst.d = {
        {0, 50, 1, 2},
        {50, 0, 1, 2},
        {1, 1, 0, 50},
        {2, 2, 50, 0},
    };
    inst.detect_symmetry();

    // Seed with shelf 1 (mandatory if we had q=7; here pass mandatory={1} directly to test step 2)
    Solution sol = joint_greedy(inst, {1});
    assert(verify_solution(inst, sol).valid);
    assert(sol.tour.size() == 2);
    assert(std::find(sol.tour.begin(), sol.tour.end(), 3) != sol.tour.end());
    std::cout << "[PASS] test_joint_greedy_non_metric_delta (cost=" << sol.cost << ")\n";
}

void test_edge_cases() {
    // Single-shelf solution (0 -> j -> 0) and one zero-demand product
    Instance inst;
    inst.N = 2;
    inst.M = 2;
    inst.Q = {
        {0, 0, 0},
        {0, 10, 1},
        {0, 0, 5},
    };
    inst.q = {0, 5, 0};  // Product 2 has demand 0
    inst.d = {
        {0, 7, 100},
        {7, 0, 50},
        {100, 50, 0},
    };
    inst.detect_symmetry();

    auto prep = preprocess(inst);
    assert(prep.feasible);
    Solution sol = joint_greedy(prep.reduced, prep.mandatory_reduced);
    hybrid_local_search(prep.reduced, sol, prep.mandatory_reduced);
    Solution orig_sol = map_solution_to_original(sol, prep, inst);
    assert(verify_solution(inst, orig_sol).valid);
    assert(orig_sol.tour.size() == 1 && orig_sol.tour[0] == 1);
    assert(orig_sol.cost == 14);

    // Infeasible instance
    inst.q[1] = 100;
    auto prep_inf = preprocess(inst);
    assert(!prep_inf.feasible);

    // Negative values in Q, d, q must be rejected by read_instance
    auto expect_throw = [](const std::string& text) {
        std::istringstream iss(text);
        bool threw = false;
        try {
            (void)read_instance(iss);
        } catch (const std::runtime_error&) {
            threw = true;
        }
        assert(threw);
    };
    expect_throw("1 1\n-1\n0 1\n1 0\n1\n");   // negative Q
    expect_throw("1 1\n5\n0 -2\n2 0\n1\n");   // negative d
    expect_throw("1 1\n5\n0 2\n2 0\n-3\n");   // negative q

    std::cout << "[PASS] test_edge_cases\n";
}

void test_large_scale_performance() {
    Instance inst = make_random_instance(50, 1000, true, 42);
    auto t0 = std::chrono::steady_clock::now();
    auto prep = preprocess(inst);
    assert(prep.feasible);

    Solution s_two = two_stage_greedy(prep.reduced, prep.mandatory_reduced);
    Solution s_joint = joint_greedy(prep.reduced, prep.mandatory_reduced);
    Solution s_ls = s_joint;
    hybrid_local_search(prep.reduced, s_ls, prep.mandatory_reduced);
    auto t1 = std::chrono::steady_clock::now();

    double ms = std::chrono::duration<double, std::milli>(t1 - t0).count();
    Solution orig_two = map_solution_to_original(s_two, prep, inst);
    Solution orig_joint = map_solution_to_original(s_joint, prep, inst);
    Solution orig_ls = map_solution_to_original(s_ls, prep, inst);

    assert(verify_solution(inst, orig_two).valid);
    assert(verify_solution(inst, orig_joint).valid);
    assert(verify_solution(inst, orig_ls).valid);
    assert(orig_ls.cost <= orig_joint.cost);

    std::cout << "[PASS] test_large_scale_performance (N=50, M=1000: two_stage=" << orig_two.cost
              << ", joint=" << orig_joint.cost << ", hybrid_ls=" << orig_ls.cost
              << ", total_time=" << ms << " ms)\n";
}

}  // namespace

int main() {
    test_sample_slide();
    test_delta_consistency(true);
    test_delta_consistency(false);
    test_preprocessing_single_pass();
    test_preprocessing_shortcut_and_zero_demand();
    test_local_search_configs();
    test_joint_greedy_non_metric_delta();
    test_edge_cases();
    test_large_scale_performance();
    std::cout << "ALL TESTS PASSED!\n";
    return 0;
}
