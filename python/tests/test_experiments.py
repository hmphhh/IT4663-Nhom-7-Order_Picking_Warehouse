import json
import os
from pathlib import Path
import random
import subprocess
import sys

import numpy as np
import pandas as pd
import pytest

REPO_ROOT = Path(__file__).resolve().parents[2]
ALNS_BIN = REPO_ROOT / "cpp" / "build" / "alns_cli_mock"
PYTHON_DIR = REPO_ROOT / "python"
if str(PYTHON_DIR) not in sys.path:
    sys.path.insert(0, str(PYTHON_DIR))

from experiments.common import (
    CSV_FIELDS,
    append_csv_row,
    completed_keys,
    compute_reference_map,
    read_csv_rows,
    summarize_by_scenario,
    summarize_per_instance,
)
from experiments.run_tuning import config_to_cli_args


def _require_bin() -> None:
    if not ALNS_BIN.exists():
        pytest.skip(f"Missing {ALNS_BIN}; run: make -C cpp alns-cli-mock")


def _make_instance(n: int = 6, m: int = 16, seed: int = 1, scenario: str = "sparse") -> str:
    rng = random.Random(seed)
    coords = [(0, 0)] + [(rng.randint(1, 40), rng.randint(1, 40)) for _ in range(m)]
    dist = [[0 if u == v else max(1, abs(coords[u][0] - coords[v][0]) + abs(coords[u][1] - coords[v][1])) for v in range(m + 1)] for u in range(m + 1)]
    prob = 0.35 if scenario == "sparse" else (1.0 if scenario == "dense" else 0.25)
    q_mat, demands = [], []
    for _ in range(n):
        row = [rng.randint(1, 5) if rng.random() < prob else 0 for _ in range(m)]
        if sum(row) == 0:
            row[rng.randrange(m)] = 5
        tot = sum(row)
        demands.append(max(1, int(tot * (0.7 if scenario == "scarce" else 0.3))))
        q_mat.append(row)
    return "\n".join([f"{n} {m}", *(" ".join(map(str, r)) for r in q_mat), *(" ".join(map(str, r)) for r in dist), " ".join(map(str, demands))]) + "\n"


def _run_mod(module: str, args: list[str]) -> subprocess.CompletedProcess[str]:
    env = os.environ.copy()
    env["PYTHONPATH"] = f"{PYTHON_DIR}:{env['PYTHONPATH']}" if env.get("PYTHONPATH") else str(PYTHON_DIR)
    return subprocess.run([sys.executable, "-m", module, *args], capture_output=True, text=True, env=env, check=False)


def test_summaries_scale_free_and_completed_keys_retries_error(tmp_path: Path) -> None:
    df = pd.DataFrame([
        {"instance": "M500_sparse", "scenario": "sparse", "M": 500, "N": 20, "method": "two_stage", "config": "two_stage_baseline", "seed": "", "obj": 1000.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 0.1, "status": "FEASIBLE"},
        {"instance": "M500_sparse", "scenario": "sparse", "M": 500, "N": 20, "method": "alns", "config": "alns_full", "seed": "1", "obj": 900.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 1.0, "status": "FEASIBLE"},
        {"instance": "M500_sparse", "scenario": "sparse", "M": 500, "N": 20, "method": "alns", "config": "alns_full", "seed": "2", "obj": 920.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 1.2, "status": "FEASIBLE"},
        {"instance": "M1000_sparse", "scenario": "sparse", "M": 1000, "N": 30, "method": "two_stage", "config": "two_stage_baseline", "seed": "", "obj": 5000.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 0.4, "status": "FEASIBLE"},
        {"instance": "M1000_sparse", "scenario": "sparse", "M": 1000, "N": 30, "method": "alns", "config": "alns_full", "seed": "1", "obj": 4500.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 2.0, "status": "FEASIBLE"},
        {"instance": "M1000_sparse", "scenario": "sparse", "M": 1000, "N": 30, "method": "alns", "config": "alns_full", "seed": "2", "obj": 4600.0, "lower_bound": np.nan, "gap_pct": np.nan, "time_s": 2.4, "status": "FEASIBLE"},
    ])
    per_inst = summarize_per_instance(df)
    assert per_inst.loc[(per_inst["instance"] == "M500_sparse") & (per_inst["config"] == "alns_full"), "mean_obj"].item() == pytest.approx(910.0)
    assert per_inst.loc[(per_inst["instance"] == "M1000_sparse") & (per_inst["config"] == "alns_full"), "best_obj"].item() == pytest.approx(4500.0)

    by_scen = summarize_by_scenario(df, ref_map=compute_reference_map(df))
    assert "mean_obj" not in by_scen.columns
    alns_row = by_scen[(by_scen["scenario"] == "sparse") & (by_scen["config"] == "alns_full")].iloc[0]
    assert alns_row["mean_rel_gap_pct"] == pytest.approx((0.0 + 20 / 900 * 100 + 0.0 + 100 / 4500 * 100) / 4.0)
    assert alns_row["mean_imp_vs_baseline_pct"] == pytest.approx(9.0)

    csv_p = tmp_path / "status.csv"
    for cfg, seed, st in [("a", "1", "FEASIBLE"), ("a", "2", "INFEASIBLE"), ("a", "3", "ERROR"), ("a", "4", "NO_SOLUTION")]:
        append_csv_row(csv_p, {"instance": "i", "config": cfg, "seed": seed, "status": st})
    assert completed_keys(csv_p) == {("i", "a", "1"), ("i", "a", "2")}


def test_run_tuning_parallel_and_resume(tmp_path: Path) -> None:
    _require_bin()
    inst, csv_p, grid_p = tmp_path / "inst_sparse.txt", tmp_path / "tuning.csv", tmp_path / "grid.json"
    inst.write_text(_make_instance(seed=7, scenario="sparse"), encoding="utf-8")
    assert config_to_cli_args({"ls_max_iters": 5, "repair_noise": 0.25}) == ["--ls-max-iters", "5", "--repair-noise", "0.25"]
    grid_p.write_text(json.dumps([
        {"name": "cfg_a", "init_temp_ratio": 0.05, "max_repair_candidates": 0},
        {"name": "cfg_b", "init_temp_ratio": 0.10, "max_repair_candidates": 4, "ls_max_iters": 5, "repair_noise": 0.25},
    ]), encoding="utf-8")

    args = [str(inst), "--alns-bin", str(ALNS_BIN), "--csv", str(csv_p), "--grid", str(grid_p),
            "--seeds", "1,2", "--time-limit", "0", "--max-iters", "20", "--jobs", "2"]
    r1 = _run_mod("experiments.run_tuning", args)
    assert r1.returncode == 0, r1.stderr
    assert "Tuning Ranking" in r1.stdout
    rows1 = read_csv_rows(csv_p)
    assert len(rows1) == 4 and list(rows1[0].keys()) == CSV_FIELDS

    r2 = _run_mod("experiments.run_tuning", [*args, "--resume"])
    assert r2.returncode == 0, r2.stderr
    assert len(read_csv_rows(csv_p)) == 4


def test_run_ablation_all_5_configs_conv_summary_resume(tmp_path: Path) -> None:
    _require_bin()
    inst = tmp_path / "toy_dense.txt"
    csv_p, conv_d, sum_p = tmp_path / "abl.csv", tmp_path / "conv", tmp_path / "summary.md"
    inst.write_text(_make_instance(seed=11, scenario="dense"), encoding="utf-8")

    args = [str(inst), "--alns-bin", str(ALNS_BIN), "--csv", str(csv_p), "--seeds", "1,2",
            "--time-limit", "0", "--max-iters", "15", "--jobs", "2", "--conv-dir", str(conv_d), "--summary-out", str(sum_p)]
    r1 = _run_mod("experiments.run_ablation", args)
    assert r1.returncode == 0, r1.stderr
    rows = read_csv_rows(csv_p)
    assert len(rows) == 8  # 2 greedy + 3 ALNS * 2 seeds
    assert {r["config"] for r in rows} == {"two_stage_baseline", "joint_greedy", "alns_no_shelf_moves", "alns_no_preprocess", "alns_full"}
    assert (conv_d / "toy_dense_seed1.csv").is_file() and (conv_d / "toy_dense_seed2.csv").is_file()
    md = sum_p.read_text(encoding="utf-8")
    assert "Per-Scenario Summary" in md and "Per-Instance Summary" in md

    r2 = _run_mod("experiments.run_ablation", [*args, "--resume"])
    assert r2.returncode == 0, r2.stderr
    assert len(read_csv_rows(csv_p)) == 8


def test_plot_alns_results_charts_and_error_guards(tmp_path: Path) -> None:
    pytest.importorskip("matplotlib")
    c1, c2 = tmp_path / "s1.csv", tmp_path / "s2.csv"
    c1.write_text("time_s,iteration,best_cost\n0.0,0,100\n0.5,10,80\n1.0,20,75\n", encoding="utf-8")
    c2.write_text("time_s,iteration,best_cost\n0.0,0,110\n0.4,10,85\n1.0,20,70\n", encoding="utf-8")
    fig2, tbl2 = tmp_path / "fig2.png", tmp_path / "tbl2.md"
    r_conv = _run_mod("experiments.plot_alns_results", ["convergence", str(c1), str(c2), "--out", str(fig2), "--table-out", str(tbl2)])
    assert r_conv.returncode == 0, r_conv.stderr
    assert fig2.read_bytes().startswith(b"\x89PNG") and tbl2.is_file()

    abl_csv = tmp_path / "abl.csv"
    for scen, m_val, base, full in [("sparse", 500, 1000, 900), ("sparse", 1000, 5000, 4500), ("dense", 1000, 4000, 3800)]:
        append_csv_row(abl_csv, {"instance": f"{scen}_{m_val}", "scenario": scen, "M": m_val, "N": 20, "method": "two_stage", "config": "two_stage_baseline", "seed": "", "obj": base, "time_s": 0.1, "status": "FEASIBLE"})
        append_csv_row(abl_csv, {"instance": f"{scen}_{m_val}", "scenario": scen, "M": m_val, "N": 20, "method": "alns", "config": "alns_full", "seed": "1", "obj": full, "time_s": 1.0, "status": "FEASIBLE"})

    fig3_rel, fig3_obj = tmp_path / "fig3_rel.png", tmp_path / "fig3_obj.png"
    r_rel = _run_mod("experiments.plot_alns_results", ["ablation", "--csv", str(abl_csv), "--out", str(fig3_rel), "--metric", "rel_gap_pct"])
    assert r_rel.returncode == 0 and fig3_rel.read_bytes().startswith(b"\x89PNG"), r_rel.stderr

    r_obj_ok = _run_mod("experiments.plot_alns_results", ["ablation", "--csv", str(abl_csv), "--out", str(fig3_obj), "--metric", "obj", "--filter-M", "1000"])
    assert r_obj_ok.returncode == 0 and fig3_obj.read_bytes().startswith(b"\x89PNG"), r_obj_ok.stderr

    r_mixed = _run_mod("experiments.plot_alns_results", ["ablation", "--csv", str(abl_csv), "--out", str(tmp_path / "bad.png"), "--metric", "obj"])
    assert r_mixed.returncode == 2 and "mixed M" in r_mixed.stderr

    r_missing_ref = _run_mod("experiments.plot_alns_results", ["ablation", "--csv", str(abl_csv), "--out", str(tmp_path / "bad2.png"), "--ref-csv", str(tmp_path / "missing.csv")])
    assert r_missing_ref.returncode == 2 and "reference CSV not found" in r_missing_ref.stderr
