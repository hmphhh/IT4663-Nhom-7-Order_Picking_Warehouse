#include "alns.hpp"

#include <cstdlib>
#include <iostream>
#include <string>

using namespace std;
using namespace warehouse;

int main(int argc, char* argv[]) {
  if (argc < 2) {
    cerr << "Usage: " << argv[0]
         << " <input_path> [--out <output_path>] [--time <sec>] [--seed <u64>]"
            " [--log <csv_path>] [--no-shelf-moves] [--no-preprocess]\n";
    return 1;
  }

  string input_path = argv[1];
  string output_path;
  string log_path;
  bool use_preprocess = true;
  AlnsConfig cfg;

  for (int i = 2; i < argc; ++i) {
    string arg = argv[i];
    if (arg == "--out" && i + 1 < argc) {
      output_path = argv[++i];
    } else if (arg == "--time" && i + 1 < argc) {
      cfg.time_limit_s = stod(argv[++i]);
    } else if (arg == "--seed" && i + 1 < argc) {
      cfg.seed = stoull(argv[++i]);
    } else if (arg == "--log" && i + 1 < argc) {
      log_path = argv[++i];
    } else if (arg == "--no-shelf-moves") {
      cfg.enable_shelf_moves = false;
    } else if (arg == "--no-preprocess") {
      use_preprocess = false;
    }
  }

  Instance orig = read_instance_file(input_path);
  AlnsResult res;
  Solution final_sol;
  if (use_preprocess) {
    PreprocessResult prep = preprocess(orig);
    res = solve_alns(prep.reduced, cfg, prep.mandatory_reduced);
    final_sol = map_solution_to_original(res.best, prep, orig);
  } else {
    res = solve_alns(orig, cfg);
    final_sol = res.best;
  }

  if (!output_path.empty()) {
    write_solution_file(output_path, final_sol);
  }
  if (!log_path.empty()) {
    write_convergence_csv(log_path, res.log);
  }

  write_solution(cout, final_sol);
  VerificationResult vr = verify_solution(orig, final_sol);
  cerr << "cost=" << final_sol.cost << " initial=" << res.initial_cost
       << " iters=" << res.iterations << " time_s=" << res.elapsed_s
       << " valid=" << (vr.valid ? 1 : 0) << '\n';
  return vr.valid ? 0 : 2;
}
