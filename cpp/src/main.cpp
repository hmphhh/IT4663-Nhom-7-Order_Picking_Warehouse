#include "core.hpp"

#include <chrono>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace warehouse;

namespace {

void print_usage(const char* prog) {
    std::cerr
        << "Usage: " << prog << " [options]\n"
        << "Options:\n"
        << "  --input <file>          Input instance file (default: stdin)\n"
        << "  --output <file>         Output solution file in problem format (alias: --out)\n"
        << "  --method <name>         Algorithm: two_stage | joint | hybrid_ls | all (default: hybrid_ls)\n"
        << "                          (aliases: two-stage, hybrid-ls)\n"
        << "  --no-preprocess         Disable preprocessing\n"
        << "  --no-shelf-moves        Disable Drop-Redundant & 1-for-1 Shelf Swap in Hybrid LS\n"
        << "  --best-improvement      Use Best Neighbor instead of First Neighbor in Hybrid LS\n"
        << "  --dump-prep <file>      Save preprocessing mapping & mandatory shelves to file\n"
        << "  --csv <path>            Append benchmark CSV row(s) with header to file\n"
        << "  --instance-name <s>     Instance name for CSV output (alias: --instance)\n"
        << "  --scenario <s>          Scenario label for CSV output (default: unknown)\n"
        << "  --verbose               Print detailed summary and route info to stderr\n"
        << "  --help                  Show this help message\n"
        << "Exit codes: 0 = OK, 1 = CLI/I/O error, 2 = invalid solution, 3 = INFEASIBLE\n";
}

std::string csv_quote(const std::string& s) {
    if (s.find_first_of(",\"\n\r") == std::string::npos) {
        return s;
    }
    std::string out = "\"";
    for (char c : s) {
        if (c == '"') {
            out += "\"\"";
        } else {
            out += c;
        }
    }
    out += '"';
    return out;
}

void ensure_parent_dir(const std::string& path) {
    std::filesystem::path parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
}

void append_csv(const std::string& csv_path,
                const std::string& inst,
                const std::string& scen,
                int M,
                int N,
                const std::string& method,
                const std::string& cfg,
                const std::string& seed,
                const std::string& obj,
                double time_s,
                const std::string& status) {
    ensure_parent_dir(csv_path);
    bool need_hdr =
        !std::filesystem::exists(csv_path) || std::filesystem::file_size(csv_path) == 0;
    std::ofstream out(csv_path, std::ios::app);
    if (!out) {
        throw std::runtime_error("Cannot open CSV file: " + csv_path);
    }
    if (need_hdr) {
        out << "instance,scenario,M,N,method,config,seed,obj,lower_bound,gap_pct,"
               "time_s,status\n";
    }
    out << csv_quote(inst) << ',' << csv_quote(scen) << ',' << M << ',' << N << ','
        << csv_quote(method) << ',' << csv_quote(cfg) << ',' << csv_quote(seed) << ','
        << csv_quote(obj) << ",,," << std::fixed << std::setprecision(6) << time_s << ','
        << csv_quote(status) << '\n';
}

std::string make_config_name(const std::string& method,
                             bool use_preprocess,
                             const LocalSearchConfig& ls_cfg) {
    std::string cfg = use_preprocess ? "prep" : "no_prep";
    if (method == "hybrid_ls") {
        cfg += ls_cfg.enable_shelf_moves ? "+shelf" : "+no_shelf";
        cfg += ls_cfg.first_improvement ? "+first" : "+best";
    }
    return cfg;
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
    out.config_name = make_config_name(method, use_preprocess, ls_cfg);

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
    std::string csv_path;
    std::string instance_name;
    std::string scenario = "unknown";
    bool use_preprocess = true;
    bool verbose = false;
    LocalSearchConfig ls_cfg;

    auto next_val = [&](int& i, std::string& dst) -> bool {
        if (i + 1 >= argc) {
            std::cerr << "Error: missing value for " << argv[i] << "\n";
            return false;
        }
        dst = argv[++i];
        return true;
    };

    for (int i = 1; i < argc; ++i) {
        std::string arg = argv[i];
        if (arg == "--input") {
            if (!next_val(i, input_path)) return 1;
        } else if (arg == "--output" || arg == "--out") {
            if (!next_val(i, output_path)) return 1;
        } else if (arg == "--method") {
            if (!next_val(i, method)) return 1;
        } else if (arg == "--no-preprocess") {
            use_preprocess = false;
        } else if (arg == "--no-shelf-moves") {
            ls_cfg.enable_shelf_moves = false;
        } else if (arg == "--best-improvement") {
            ls_cfg.first_improvement = false;
        } else if (arg == "--dump-prep") {
            if (!next_val(i, dump_prep_path)) return 1;
        } else if (arg == "--csv") {
            if (!next_val(i, csv_path)) return 1;
        } else if (arg == "--instance-name" || arg == "--instance") {
            if (!next_val(i, instance_name)) return 1;
        } else if (arg == "--scenario") {
            if (!next_val(i, scenario)) return 1;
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
        instance_name = input_path.empty()
                            ? "stdin"
                            : std::filesystem::path(input_path).stem().string();
    }

    std::vector<std::string> methods_to_run;
    if (method == "all") {
        methods_to_run = {"two_stage", "joint", "hybrid_ls"};
    } else {
        methods_to_run = {method};
    }

    try {
        Instance orig =
            input_path.empty() ? read_instance(std::cin) : read_instance_file(input_path);

        // Always check basic feasibility even when --no-preprocess is set
        bool enough = orig.M > 0;
        for (int i = 1; i <= orig.N && enough; ++i) {
            long long total = 0;
            for (int j = 1; j <= orig.M; ++j) {
                total += orig.Q[i][j];
            }
            enough = (total >= orig.q[i]);
        }
        if (!enough) {
            if (!csv_path.empty()) {
                for (const auto& m : methods_to_run) {
                    append_csv(csv_path, instance_name, scenario, orig.M, orig.N, m,
                               make_config_name(m, use_preprocess, ls_cfg), "", "", 0.0,
                               "INFEASIBLE");
                }
            }
            std::cerr << "INFEASIBLE\n";
            return 3;
        }

        PreprocessResult prep;
        double prep_time_s = 0.0;
        if (use_preprocess || !dump_prep_path.empty()) {
            auto tp0 = std::chrono::steady_clock::now();
            prep = preprocess(orig);
            auto tp1 = std::chrono::steady_clock::now();
            prep_time_s = std::chrono::duration<double>(tp1 - tp0).count();

            if (!dump_prep_path.empty()) {
                ensure_parent_dir(dump_prep_path);
                write_preprocess_meta(dump_prep_path, prep);
            }
            if (!prep.feasible) {
                if (!csv_path.empty()) {
                    for (const auto& m : methods_to_run) {
                        append_csv(csv_path, instance_name, scenario, orig.M, orig.N, m,
                                   make_config_name(m, use_preprocess, ls_cfg), "", "", prep_time_s,
                                   "INFEASIBLE");
                    }
                }
                std::cerr << "INFEASIBLE\n";
                return 3;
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

        std::vector<RunResult> results;
        for (const auto& m : methods_to_run) {
            results.push_back(
                run_single(orig, use_preprocess ? &prep : nullptr, m, use_preprocess, ls_cfg));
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
                          << (r.ver.valid ? "OK" : ("NO_SOLUTION: " + r.ver.message)) << "\n";
            }
            std::cerr << "------------------------------------------------------------\n";
            std::cerr << "Best tour (" << best->method_name << ", cost=" << best->sol.cost
                      << "): 0";
            for (int s : best->sol.tour) std::cerr << " -> " << s;
            std::cerr << " -> 0\n";
        }

        if (!csv_path.empty()) {
            for (const auto& r : results) {
                double total_time = r.time_s + (use_preprocess ? prep_time_s : 0.0);
                std::string obj_str = r.ver.valid ? std::to_string(r.sol.cost) : "";
                std::string status_str = r.ver.valid ? "FEASIBLE" : "NO_SOLUTION";
                append_csv(csv_path, instance_name, scenario, orig.M, orig.N, r.method_name,
                           r.config_name, "", obj_str, total_time, status_str);
            }
        }

        if (!best->ver.valid) {
            std::cerr << "Error: invalid solution: " << best->ver.message << "\n";
            return 2;
        }

        if (!output_path.empty()) {
            ensure_parent_dir(output_path);
            write_solution_file(output_path, best->sol);
        } else {
            write_solution(std::cout, best->sol);
        }
        return 0;
    } catch (const std::exception& ex) {
        std::cerr << "Error: " << ex.what() << "\n";
        return 1;
    }
}
