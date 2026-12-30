"""Parallel parameter tuning runner for Coverage-Aware ALNS."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
import itertools
import json
from pathlib import Path
import threading
from typing import Any

import numpy as np
import pandas as pd

from experiments.common import (
    append_csv_row,
    completed_keys,
    infer_scenario,
    load_results_df,
    parse_seeds,
    run_alns_subprocess,
    summarize_by_scenario,
)

PARAM_FLAG_MAP: dict[str, str] = {
    "init_temp_ratio": "--init-temp-ratio",
    "min_temp_ratio": "--min-temp-ratio",
    "min_destroy": "--min-destroy",
    "max_destroy": "--max-destroy",
    "segment_size": "--segment-size",
    "reaction_factor": "--reaction-factor",
    "worst_detour_p": "--worst-detour-p",
    "max_repair_candidates": "--max-repair-candidates",
    "ls_max_iters": "--ls-max-iters",
    "repair_noise": "--repair-noise",
}


def default_tuning_grid() -> list[dict[str, Any]]:
    return [
        {
            "name": f"it{it:g}_mt{mt:g}_c{c}",
            "init_temp_ratio": it,
            "min_temp_ratio": mt,
            "max_repair_candidates": c,
        }
        for it, mt, c in itertools.product((0.05, 0.10), (0.001, 0.005), (0, 32))
    ]


def config_to_cli_args(cfg: dict[str, Any]) -> list[str]:
    args: list[str] = []
    for key, val in cfg.items():
        if key == "name":
            continue
        k = key.replace("-", "_")
        if k in ("no_shelf_moves", "no_preprocess"):
            if val:
                args.append(f"--{k.replace('_', '-')}")
        elif k in PARAM_FLAG_MAP:
            args.extend([PARAM_FLAG_MAP[k], str(val)])
        else:
            raise ValueError(f"Unknown tuning parameter key: {key!r}")
    return args


def load_grid(grid_path: Path | None) -> list[dict[str, Any]]:
    if grid_path is None:
        return default_tuning_grid()
    raw = json.loads(grid_path.read_text(encoding="utf-8"))
    if not isinstance(raw, list) or not raw:
        raise ValueError(f"--grid must be a non-empty JSON list: {grid_path}")
    configs: list[dict[str, Any]] = []
    for idx, item in enumerate(raw):
        if not isinstance(item, dict):
            raise ValueError(f"Grid entry {idx} is not a JSON object: {item!r}")
        cfg = dict(item)
        config_to_cli_args(cfg)  # validate keys upfront
        if not cfg.get("name"):
            parts = [f"{k}={v}" for k, v in sorted(cfg.items()) if k != "name"]
            cfg["name"] = "_".join(parts) if parts else f"cfg_{idx}"
        configs.append(cfg)
    return configs


def rank_configs(df: pd.DataFrame) -> pd.DataFrame:
    cols = ["rank", "config", "count", "mean_rel_gap_pct", "best_rel_gap_pct", "std_rel_gap_pct"]
    if df.empty:
        return pd.DataFrame(columns=cols)
    ranked = summarize_by_scenario(df.assign(scenario="all"))
    if ranked.empty:
        return pd.DataFrame(columns=cols)
    ranked = ranked.drop(columns=["scenario", "mean_imp_vs_baseline_pct"]).reset_index(drop=True)
    ranked.insert(0, "rank", np.arange(1, len(ranked) + 1))
    return ranked[cols]


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Run ALNS parameter tuning grid.")
    p.add_argument("instances", nargs="+", type=Path)
    p.add_argument("--alns-bin", required=True, type=Path)
    p.add_argument("--csv", required=True, type=Path)
    p.add_argument("--grid", type=Path, default=None)
    p.add_argument("--seeds", type=str, default="1,2,3")
    p.add_argument("--time-limit", type=float, default=5.0)
    p.add_argument("--max-iters", type=int, default=0)
    p.add_argument("--jobs", type=int, default=1, help="Parallel workers; use 1 (or < physical cores) for wall-clock time-limited runs to avoid CPU contention.")
    p.add_argument("--resume", action="store_true")
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.jobs < 1:
        raise ValueError("--jobs must be >= 1")
    seeds = parse_seeds(args.seeds)
    grid = load_grid(args.grid)
    done = completed_keys(args.csv) if args.resume else set()
    lock = threading.Lock()

    tasks = [
        (inst, inst.stem, infer_scenario(inst), cfg, str(seed))
        for inst in args.instances
        for cfg in grid
        for seed in seeds
        if (inst.stem, str(cfg["name"]), str(seed)) not in done
    ]
    print(f"[tuning] tasks={len(tasks)} configs={len(grid)} instances={len(args.instances)} seeds={seeds} jobs={args.jobs}")
    timeout_s = max(60.0, args.time_limit * 3.0 + 30.0) if args.time_limit > 0 else None

    def _run_one(task: tuple[Path, str, str, dict[str, Any], str]) -> dict[str, Any]:
        inst, name, scen, cfg, seed_str = task
        extra = ["--time", str(args.time_limit), "--max-iters", str(args.max_iters), *config_to_cli_args(cfg)]
        row = run_alns_subprocess(
            alns_bin=args.alns_bin, input_path=inst, instance_name=name, scenario=scen,
            method="alns", config_name=str(cfg["name"]), seed=seed_str, extra_args=extra, timeout_s=timeout_s,
        )
        append_csv_row(args.csv, row, lock=lock)
        return row

    errors = 0
    if tasks:
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for fut in as_completed(pool.submit(_run_one, t) for t in tasks):
                if fut.result().get("status") == "ERROR":
                    errors += 1

    df = load_results_df(args.csv)
    ranked = rank_configs(df)
    print("\n=== Tuning Ranking (scale-free mean_rel_gap_pct) ===")
    print("No feasible rows available." if ranked.empty else ranked.to_string(index=False))
    by_scen = summarize_by_scenario(df)
    if not by_scen.empty:
        print("\n=== By Scenario ===\n" + by_scen.to_string(index=False))
    if errors:
        print(f"\n[tuning] WARNING: {errors} run(s) recorded status=ERROR")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
