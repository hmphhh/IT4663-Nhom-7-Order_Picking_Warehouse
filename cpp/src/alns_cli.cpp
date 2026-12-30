#include "alns.hpp"

#include <cctype>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;
using namespace warehouse;

namespace {

void print_usage(ostream& os, const char* prog) {
  os << "Usage: " << prog << " <input_path> [options]\n"
     << "  --method <alns|two_stage|joint>   --out <path>          --log <csv>\n"
     << "  --time <sec> (5.0)                --max-iters <i> (0)   --seed <u64> (42)\n"
     << "  --no-shelf-moves                  --no-preprocess\n"
     << "  --init-temp-ratio <f>             --min-temp-ratio <f>\n"
     << "  --min-destroy <f>                 --max-destroy <f>\n"
     << "  --segment-size <i>                --reaction-factor <f>\n"
     << "  --worst-detour-p <f>              --max-repair-candidates <i>\n"
     << "  --ls-max-iters <i> (10000)        --repair-noise <f> (0.30)\n"
     << "  --csv <path>  --instance <name>   --scenario <name>     --config <name>\n";
}

bool parse_double(const string& s, double& out) {
  try {
    size_t pos = 0;
    double v = stod(s, &pos);
    if (pos != s.size() || !isfinite(v)) {
      return false;
    }
    out = v;
    return true;
  } catch (const exception&) {
    return false;
  }
}

bool parse_int(const string& s, int& out) {
  try {
    size_t pos = 0;
    long long v = stoll(s, &pos);
    if (pos != s.size() || v < numeric_limits<int>::min() ||
        v > numeric_limits<int>::max()) {
      return false;
    }
    out = static_cast<int>(v);
    return true;
  } catch (const exception&) {
    return false;
  }
}

bool parse_u64(const string& s, uint64_t& out) {
  if (s.empty()) {
    return false;
  }
  for (unsigned char c : s) {
    if (!isdigit(c)) {
      return false;
    }
  }
  try {
    size_t pos = 0;
    unsigned long long v = stoull(s, &pos);
    if (pos != s.size()) {
      return false;
    }
    out = static_cast<uint64_t>(v);
    return true;
  } catch (const exception&) {
    return false;
  }
}

string csv_quote(const string& s) {
  if (s.find_first_of(",\"\n\r") == string::npos) {
    return s;
  }
  string out = "\"";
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

void ensure_parent_dir(const string& path) {
  filesystem::path parent = filesystem::path(path).parent_path();
  if (!parent.empty()) {
    filesystem::create_directories(parent);
  }
}

void append_csv(const string& csv_path,
                const string& inst,
                const string& scen,
                int M,
                int N,
                const string& method,
                const string& cfg,
                const string& seed,
                const string& obj,
                double time_s,
                const string& status) {
  ensure_parent_dir(csv_path);
  bool need_hdr =
      !filesystem::exists(csv_path) || filesystem::file_size(csv_path) == 0;
  ofstream out(csv_path, ios::app);
  if (!out) {
    throw runtime_error("Cannot open CSV file: " + csv_path);
  }
  if (need_hdr) {
    out << "instance,scenario,M,N,method,config,seed,obj,lower_bound,gap_pct,"
           "time_s,status\n";
  }
  out << csv_quote(inst) << ',' << csv_quote(scen) << ',' << M << ',' << N
      << ',' << csv_quote(method) << ',' << csv_quote(cfg) << ','
      << csv_quote(seed) << ',' << csv_quote(obj) << ",,," << fixed
      << setprecision(6) << time_s << ',' << csv_quote(status) << '\n';
}

bool has_sufficient_supply(const Instance& inst) {
  for (int i = 1; i <= inst.N; ++i) {
    long long total = 0;
    for (int j = 1; j <= inst.M; ++j) {
      total += inst.Q[i][j];
    }
    if (total < inst.q[i]) {
      return false;
    }
  }
  return true;
}

string auto_config(const string& method, bool use_prep, const AlnsConfig& cfg) {
  if (method == "two_stage") {
    return "two_stage_baseline";
  }
  if (method == "joint") {
    return "joint_greedy";
  }
  if (!use_prep) {
    return "alns_no_preprocess";
  }
  if (!cfg.enable_shelf_moves) {
    return "alns_no_shelf_moves";
  }
  return "alns_full";
}

}  // namespace

int main(int argc, char* argv[]) {
  string input_path;
  string output_path;
  string log_path;
  string csv_path;
  string instance_name;
  string scenario;
  string config_name;
  string method = "alns";
  bool use_preprocess = true;
  bool time_set = false;
  AlnsConfig cfg;

  auto next_val = [&](int& i, string& val) -> bool {
    if (i + 1 >= argc) {
      cerr << "Error: missing value for " << argv[i] << '\n';
      return false;
    }
    val = argv[++i];
    return true;
  };

  auto check_d = [&](int& i, double& dst, double lo, double hi,
                     bool strict_lo) -> bool {
    const char* flag = argv[i];
    string v;
    if (!next_val(i, v) || !parse_double(v, dst) ||
        (strict_lo ? dst <= lo : dst < lo) || dst > hi) {
      cerr << "Error: invalid value for " << flag << ": " << v << '\n';
      return false;
    }
    return true;
  };

  auto check_i = [&](int& i, int& dst) -> bool {
    const char* flag = argv[i];
    string v;
    if (!next_val(i, v) || !parse_int(v, dst) || dst < 0) {
      cerr << "Error: invalid value for " << flag << ": " << v << '\n';
      return false;
    }
    return true;
  };

  constexpr double INF = numeric_limits<double>::infinity();
  for (int i = 1; i < argc; ++i) {
    string a = argv[i];
    string v;
    if (a == "--method") {
      if (!next_val(i, v) ||
          (v != "alns" && v != "two_stage" && v != "joint")) {
        cerr << "Error: invalid --method: " << v << '\n';
        return 1;
      }
      method = v;
    } else if (a == "--out") {
      if (!next_val(i, output_path)) {
        return 1;
      }
    } else if (a == "--log") {
      if (!next_val(i, log_path)) {
        return 1;
      }
    } else if (a == "--csv") {
      if (!next_val(i, csv_path)) {
        return 1;
      }
    } else if (a == "--instance") {
      if (!next_val(i, instance_name)) {
        return 1;
      }
    } else if (a == "--scenario") {
      if (!next_val(i, scenario)) {
        return 1;
      }
    } else if (a == "--config") {
      if (!next_val(i, config_name)) {
        return 1;
      }
    } else if (a == "--no-shelf-moves") {
      cfg.enable_shelf_moves = false;
    } else if (a == "--no-preprocess") {
      use_preprocess = false;
    } else if (a == "--time") {
      if (!check_d(i, cfg.time_limit_s, 0.0, INF, false)) {
        return 1;
      }
      time_set = true;
    } else if (a == "--max-iters") {
      if (!check_i(i, cfg.max_iterations)) {
        return 1;
      }
    } else if (a == "--seed") {
      if (!next_val(i, v) || !parse_u64(v, cfg.seed)) {
        cerr << "Error: invalid --seed: " << v << '\n';
        return 1;
      }
    } else if (a == "--init-temp-ratio") {
      if (!check_d(i, cfg.init_temp_ratio, 0.0, INF, true)) {
        return 1;
      }
    } else if (a == "--min-temp-ratio") {
      if (!check_d(i, cfg.min_temp_ratio, 0.0, INF, true)) {
        return 1;
      }
    } else if (a == "--min-destroy") {
      if (!check_d(i, cfg.min_destroy_frac, 0.0, 1.0, true)) {
        return 1;
      }
    } else if (a == "--max-destroy") {
      if (!check_d(i, cfg.max_destroy_frac, 0.0, 1.0, true)) {
        return 1;
      }
    } else if (a == "--segment-size") {
      if (!check_i(i, cfg.segment_size)) {
        return 1;
      }
    } else if (a == "--reaction-factor") {
      if (!check_d(i, cfg.reaction_factor, 0.0, 1.0, false)) {
        return 1;
      }
    } else if (a == "--worst-detour-p") {
      if (!check_d(i, cfg.worst_detour_p, 0.0, INF, true)) {
        return 1;
      }
    } else if (a == "--max-repair-candidates") {
      if (!check_i(i, cfg.max_repair_candidates)) {
        return 1;
      }
    } else if (a == "--ls-max-iters") {
      if (!check_i(i, cfg.ls_max_iterations)) {
        return 1;
      }
    } else if (a == "--repair-noise") {
      if (!check_d(i, cfg.repair_noise, 0.0, 0.99, false)) {
        return 1;
      }
    } else if (a == "--help" || a == "-h") {
      print_usage(cerr, argv[0]);
      return 0;
    } else if (!a.empty() && a[0] == '-') {
      cerr << "Error: unknown option: " << a << '\n';
      return 1;
    } else if (input_path.empty()) {
      input_path = a;
    } else {
      cerr << "Error: unexpected positional argument: " << a << '\n';
      return 1;
    }
  }

  if (input_path.empty()) {
    cerr << "Error: missing <input_path>\n";
    print_usage(cerr, argv[0]);
    return 1;
  }
  if (cfg.min_destroy_frac > cfg.max_destroy_frac) {
    cerr << "Error: --min-destroy > --max-destroy\n";
    return 1;
  }
  if (method == "alns" && cfg.max_iterations > 0 && !time_set) {
    cfg.time_limit_s = 0.0;
  }
  if (method == "alns" && cfg.time_limit_s == 0.0 && cfg.max_iterations == 0) {
    cerr << "Error: --time 0 requires --max-iters > 0 for method=alns\n";
    return 1;
  }

  if (instance_name.empty()) {
    instance_name = filesystem::path(input_path).stem().string();
  }
  if (config_name.empty()) {
    config_name = auto_config(method, use_preprocess, cfg);
  }
  const string seed_str = (method == "alns") ? to_string(cfg.seed) : "";

  try {
    Instance orig = read_instance_file(input_path);
    const auto t0 = chrono::steady_clock::now();
    auto elapsed = [&]() {
      return chrono::duration<double>(chrono::steady_clock::now() - t0).count();
    };

    if (!has_sufficient_supply(orig)) {
      if (!csv_path.empty()) {
        append_csv(csv_path, instance_name, scenario, orig.M, orig.N, method,
                   config_name, seed_str, "", elapsed(), "INFEASIBLE");
      }
      cerr << "Error: instance is infeasible\n";
      return 3;
    }

    PreprocessResult prep;
    double prep_s = 0.0;
    if (use_preprocess) {
      prep = preprocess(orig);
      prep_s = elapsed();
      if (!prep.feasible) {
        if (!csv_path.empty()) {
          append_csv(csv_path, instance_name, scenario, orig.M, orig.N, method,
                     config_name, seed_str, "", elapsed(), "INFEASIBLE");
        }
        cerr << "Error: instance is infeasible\n";
        return 3;
      }
    }

    const vector<int> no_mandatory;
    const Instance& work_inst = use_preprocess ? prep.reduced : orig;
    const vector<int>& work_mand =
        use_preprocess ? prep.mandatory_reduced : no_mandatory;
    AlnsResult res;
    Solution final_sol;

    if (method == "two_stage") {
      Solution s = two_stage_greedy(work_inst, work_mand);
      final_sol = use_preprocess ? map_solution_to_original(s, prep, orig) : s;
    } else if (method == "joint") {
      Solution s = joint_greedy(work_inst, work_mand);
      final_sol = use_preprocess ? map_solution_to_original(s, prep, orig) : s;
    } else {
      AlnsConfig run_cfg = cfg;
      if (run_cfg.time_limit_s > 0.0) {
        if (prep_s >= run_cfg.time_limit_s) {
          run_cfg.time_limit_s = 0.0;
          run_cfg.max_iterations = 0;  // avoid flipping into iter-only mode
        } else {
          run_cfg.time_limit_s -= prep_s;
        }
      }
      res = solve_alns(work_inst, run_cfg, work_mand);
      final_sol =
          use_preprocess ? map_solution_to_original(res.best, prep, orig)
                         : res.best;
      for (auto& pt : res.log) {
        pt.time_s += prep_s;
      }
    }

    VerificationResult vr = verify_solution(orig, final_sol);
    const double total_s = elapsed();
    if (!vr.valid) {
      if (!csv_path.empty()) {
        append_csv(csv_path, instance_name, scenario, orig.M, orig.N, method,
                   config_name, seed_str, "", total_s, "NO_SOLUTION");
      }
      cerr << "Error: invalid solution: " << vr.message << '\n';
      return 2;
    }

    if (!output_path.empty()) {
      ensure_parent_dir(output_path);
      write_solution_file(output_path, final_sol);
    }
    if (!log_path.empty()) {
      ensure_parent_dir(log_path);
      write_convergence_csv(log_path, res.log);
    }
    if (!csv_path.empty()) {
      append_csv(csv_path, instance_name, scenario, orig.M, orig.N, method,
                 config_name, seed_str, to_string(final_sol.cost), total_s,
                 "FEASIBLE");
    }

    write_solution(cout, final_sol);
    cerr << "method=" << method << " config=" << config_name
         << " cost=" << final_sol.cost << " initial=" << res.initial_cost
         << " iters=" << res.iterations << " prep_s=" << prep_s
         << " time_s=" << total_s << " valid=1\n";
    return 0;
  } catch (const exception& e) {
    cerr << "Error: " << e.what() << '\n';
    return 1;
  }
}
