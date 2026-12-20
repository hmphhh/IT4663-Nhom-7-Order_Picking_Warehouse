#include "core.hpp"

#include <chrono>
#include <iomanip>
#include <iostream>
#include <string>
#include <vector>

using namespace warehouse;

namespace {

void print_usage(const char* prog) {
    std::cerr
        << "Usage: " << prog << " [options]\n"
        << "Options:\n"
        << "  --input <file>        Input instance file (default: stdin)\n"
        << "  --output <file>       Output solution file in problem format (default: stdout)\n"
        << "  --method <name>       Algorithm: two_stage | joint | hybrid_ls | all (default: hybrid_ls)\n"
        << "                        (aliases: two-stage, hybrid-ls)\n"
        << "  --no-preprocess       Disable preprocessing\n"
        << "  --no-shelf-moves      Disable Drop-Redundant & 1-for-1 Shelf Swap in Hybrid LS\n"
        << "  --best-improvement    Use Best Neighbor instead of First Neighbor in Hybrid LS\n"
        << "  --dump-prep <file>    Save preprocessing mapping & mandatory shelves to file\n"
        << "  --csv                 Print benchmark CSV line(s) to stderr\n"
        << "  --instance-name <s>   Instance name for CSV output (default: input path or stdin)\n"
        << "  --scenario <s>        Scenario label for CSV output (default: unknown)\n"
        << "  --verbose             Print detailed summary and route info to stderr\n"
        << "  --help                Show this help message\n";
}

struct RunResult {
    std::string method_name;
    std::string config_name;
    Solution sol;
    double time_s = 0.0;
    VerificationResult ver;
};

RunResult run_single(const Instance& orig,
                     const PreprocessResult* prep,
                     const std::string& method,
                     bool use_preprocess,
                     const LocalSearchConfig& ls_cfg) {
    RunResult out;
    out.method_name = method;
    out.config_name = use_preprocess ? "prep" : "no_prep";
    if (method == "hybrid_ls") {
        out.config_name += ls_cfg.enable_shelf_moves ? "+shelf" : "+no_shelf";
        out.config_name += ls_cfg.first_improvement ? "+first" : "+best";
    }

    const Instance& work_inst = (use_preprocess && prep != nullptr) ? prep->reduced : orig;
    const std::vector<int> empty_mand;
    const std::vector<int>& mand =
        (use_preprocess && prep != nullptr) ? prep->mandatory_reduced : empty_mand;

    auto t0 = std::chrono::steady_clock::now();

    Solution work_sol;
    if (method == "two_stage") {
        work_sol = two_stage_greedy(work_inst, mand);
    } else if (method == "joint") {
        work_sol = joint_greedy(work_inst, mand);
    } else {
        work_sol = joint_greedy(work_inst, mand);
        hybrid_local_search(work_inst, work_sol, mand, ls_cfg);
    }

    out.sol = (use_preprocess && prep != nullptr)
                  ? map_solution_to_original(work_sol, *prep, orig)
                  : work_sol;

    auto t1 = std::chrono::steady_clock::now();
    out.time_s = std::chrono::duration<double>(t1 - t0).count();
    out.ver = verify_solution(orig, out.sol);
    return out;
}

}  // namespace

int main(int argc, char** argv) {
    std::string input_path;
    std::string output_path;
    std::string method = "hybrid_ls";
    std::string dump_prep_path;
    std::string instance_name;
    std::string scenario = "unknown";
    bool use_preprocess = true;
    bool print_csv = false;
    bool verbose = false;
    LocalSearchConfig ls_cfg;

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--input" && i + 1 < argc) {
            input_path = argv[++i];
        } else if (arg == "--output" && i + 1 < argc) {
            output_path = argv[++i];
        } else if (arg == "--method" && i + 1 < argc) {
            method = argv[++i];
        } else if (arg == "--no-preprocess") {
            use_preprocess = false;
        } else if (arg == "--no-shelf-moves") {
            ls_cfg.enable_shelf_moves = false;
        } else if (arg == "--best-improvement") {
            ls_cfg.first_improvement = false;
        } else if (arg == "--dump-prep" && i + 1 < argc) {
            dump_prep_path = argv[++i];
        } else if (arg == "--csv") {
            print_csv = true;
        } else if (arg == "--instance-name" && i + 1 < argc) {
            instance_name = argv[++i];
        } else if (arg == "--scenario" && i + 1 < argc) {
            scenario = argv[++i];
        } else if (arg == "--verbose") {
            verbose = true;
        } else if (arg == "--help" || arg == "-h") {
            print_usage(argv[0]);
            return 0;
        } else {
            std::cerr << "Unknown argument: " << arg << "\n";
            print_usage(argv[0]);
            return 1;
        }
    }

    if (method == "two-stage") {
        method = "two_stage";
    } else if (method == "hybrid-ls") {
        method = "hybrid_ls";
    }

    if (method != "two_stage" && method != "joint" && method != "hybrid_ls" && method != "all") {
        std::cerr << "Invalid --method: " << method << "\n";
        return 1;
    }

    if (instance_name.empty()) {
        instance_name = input_path.empty() ? "stdin" : input_path;
    }

    Instance orig;
    try {
        orig = input_path.empty() ? read_instance(std::cin) : read_instance_file(input_path);
    } catch (const std::exception& ex) {
        std::cerr << "Error reading input: " << ex.what() << "\n";
        return 1;
    }

    PreprocessResult prep;
    double prep_time_s = 0.0;
    if (use_preprocess || !dump_prep_path.empty()) {
        auto tp0 = std::chrono::steady_clock::now();
        prep = preprocess(orig);
        auto tp1 = std::chrono::steady_clock::now();
        prep_time_s = std::chrono::duration<double>(tp1 - tp0).count();

        if (!dump_prep_path.empty()) {
            write_preprocess_meta(dump_prep_path, prep);
        }
        if (!prep.feasible) {
            std::cerr << "Instance is INFEASIBLE (total warehouse stock < demand).\n";
            return 2;
        }
    }

    if (verbose) {
        std::cerr << "============================================================\n";
        std::cerr << "Order Picking Route in Warehouse — Part C Solver (C++17)\n";
        std::cerr << "============================================================\n";
        std::cerr << "Instance : " << instance_name << " (N=" << orig.N << ", M=" << orig.M
                  << ", " << (orig.is_symmetric ? "symmetric" : "asymmetric") << ")\n";
        if (use_preprocess) {
            std::cerr << "Preproc  : M " << orig.M << " -> " << prep.reduced.M
                      << " (removed=" << prep.num_removed_shelves
                      << ", mandatory=" << prep.mandatory_orig.size()
                      << ", rounds=" << prep.num_propagation_rounds
                      << ", time=" << std::fixed << std::setprecision(3)
                      << prep_time_s * 1000.0 << " ms)\n";
        } else {
            std::cerr << "Preproc  : DISABLED\n";
        }
    }

    std::vector<std::string> methods_to_run;
    if (method == "all") {
        methods_to_run = {"two_stage", "joint", "hybrid_ls"};
    } else {
        methods_to_run = {method};
    }

    std::vector<RunResult> results;
    for (const auto& m : methods_to_run) {
        results.push_back(run_single(orig, use_preprocess ? &prep : nullptr, m, use_preprocess,
                                     ls_cfg));
    }

    // Pick best valid solution for standard output
    const RunResult* best = &results.front();
    for (const auto& r : results) {
        if (r.ver.valid && (!best->ver.valid || r.sol.cost < best->sol.cost)) {
            best = &r;
        }
    }

    if (verbose) {
        std::cerr << "------------------------------------------------------------\n";
        std::cerr << std::left << std::setw(14) << "Method" << std::setw(10) << "Shelves"
                  << std::setw(12) << "Cost" << std::setw(12) << "Time(ms)"
                  << "Status\n";
        for (const auto& r : results) {
            std::cerr << std::left << std::setw(14) << r.method_name << std::setw(10)
                      << r.sol.tour.size() << std::setw(12) << r.sol.cost << std::setw(12)
                      << std::fixed << std::setprecision(3) << (r.time_s * 1000.0)
                      << (r.ver.valid ? "OK" : ("INVALID: " + r.ver.message)) << "\n";
        }
        std::cerr << "------------------------------------------------------------\n";
        std::cerr << "Best tour (" << best->method_name << ", cost=" << best->sol.cost << "): 0";
        for (int s : best->sol.tour) std::cerr << " -> " << s;
        std::cerr << " -> 0\n";
    }

    if (print_csv) {
        // Schema: instance,scenario,M,N,method,config,seed,obj,lower_bound,gap_pct,time_s,status
        for (const auto& r : results) {
            double total_time = r.time_s + (use_preprocess ? prep_time_s : 0.0);
            std::cerr << instance_name << "," << scenario << "," << orig.M << "," << orig.N << ","
                      << r.method_name << "," << r.config_name << ",0," << r.sol.cost << ",,"
                      << "," << std::fixed << std::setprecision(6) << total_time << ","
                      << (r.ver.valid ? "FEASIBLE" : "INVALID") << "\n";
        }
    }

    if (!output_path.empty()) {
        write_solution_file(output_path, best->sol);
    } else {
        write_solution(std::cout, best->sol);
    }

    return best->ver.valid ? 0 : 3;
}
