"""Parallel 5-config ablation runner for Order Picking Warehouse heuristics/ALNS."""

from __future__ import annotations

import argparse
from concurrent.futures import ThreadPoolExecutor, as_completed
from dataclasses import dataclass
from pathlib import Path
import shlex
import threading
from typing import Any

from experiments.common import (
    append_csv_row,
    completed_keys,
    df_to_markdown,
    infer_scenario,
    load_results_df,
    parse_seeds,
    run_alns_subprocess,
    summarize_by_scenario,
    summarize_per_instance,
)


@dataclass(frozen=True)
class AblationTask:
    input_path: Path
    instance_name: str
    scenario: str
    method: str
    config_name: str
    seed: str
    extra_flags: tuple[str, ...]
    log_path: Path | None = None


def build_tasks(instances: list[Path], seeds: list[int], conv_dir: Path | None) -> list[AblationTask]:
    tasks: list[AblationTask] = []
    for inst in instances:
        name, scen = inst.stem, infer_scenario(inst)
        tasks.append(AblationTask(inst, name, scen, "two_stage", "two_stage_baseline", "", ()))
        tasks.append(AblationTask(inst, name, scen, "joint", "joint_greedy", "", ()))
        for cfg_name, flags in (
            ("alns_no_shelf_moves", ("--no-shelf-moves",)),
            ("alns_no_preprocess", ("--no-preprocess",)),
            ("alns_full", ()),
        ):
            for seed in seeds:
                log_p = conv_dir / f"{name}_seed{seed}.csv" if (conv_dir and cfg_name == "alns_full") else None
                tasks.append(AblationTask(inst, name, scen, "alns", cfg_name, str(seed), flags, log_p))
    return tasks


def write_summary_markdown(csv_path: Path, summary_out: Path) -> None:
    df = load_results_df(csv_path)
    status_counts = df["status"].value_counts().to_dict() if not df.empty else {}
    lines = [
        "# Ablation Experiment Summary",
        "",
        f"- Source CSV: `{csv_path}`",
        f"- Total rows: `{len(df)}`",
        f"- Status counts: `{status_counts}`",
        "",
        "## Per-Scenario Summary (Scale-Free Relative Metrics)",
        "",
        df_to_markdown(summarize_by_scenario(df), float_fmt=".3f"),
        "",
        "## Per-Instance Summary (Raw Objective Metrics)",
        "",
        df_to_markdown(summarize_per_instance(df), float_fmt=".3f"),
        "",
    ]
    summary_out.parent.mkdir(parents=True, exist_ok=True)
    summary_out.write_text("\n".join(lines), encoding="utf-8")


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Run 5-config ablation benchmark.")
    p.add_argument("instances", nargs="+", type=Path)
    p.add_argument("--alns-bin", required=True, type=Path)
    p.add_argument("--csv", required=True, type=Path)
    p.add_argument("--seeds", type=str, default="1..10")
    p.add_argument("--time-limit", type=float, default=60.0)
    p.add_argument("--max-iters", type=int, default=0)
    p.add_argument("--jobs", type=int, default=1, help="Parallel workers; use 1 (or < physical cores) for wall-clock time-limited runs to avoid CPU contention.")
    p.add_argument("--resume", action="store_true")
    p.add_argument("--conv-dir", type=Path, default=None)
    p.add_argument("--summary-out", type=Path, default=None)
    p.add_argument("--alns-extra-args", type=str, default="")
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    if args.jobs < 1:
        raise ValueError("--jobs must be >= 1")
    seeds = parse_seeds(args.seeds)
    alns_extra = shlex.split(args.alns_extra_args) if args.alns_extra_args else []
    done = completed_keys(args.csv) if args.resume else set()
    lock = threading.Lock()
    if args.conv_dir is not None:
        args.conv_dir.mkdir(parents=True, exist_ok=True)

    all_tasks = build_tasks(args.instances, seeds, args.conv_dir)
    tasks = [t for t in all_tasks if (t.instance_name, t.config_name, t.seed) not in done]
    print(f"[ablation] tasks={len(tasks)} skipped={len(all_tasks) - len(tasks)} instances={len(args.instances)} seeds={seeds} jobs={args.jobs}")
    timeout_s = max(60.0, args.time_limit * 3.0 + 30.0) if args.time_limit > 0 else None

    def _run_one(task: AblationTask) -> dict[str, Any]:
        extra = list(task.extra_flags)
        if task.method == "alns":
            extra.extend(["--time", str(args.time_limit), "--max-iters", str(args.max_iters), *alns_extra])
            if task.log_path is not None:
                extra.extend(["--log", str(task.log_path)])
        row = run_alns_subprocess(
            alns_bin=args.alns_bin, input_path=task.input_path, instance_name=task.instance_name,
            scenario=task.scenario, method=task.method, config_name=task.config_name,
            seed=task.seed, extra_args=extra, timeout_s=timeout_s,
        )
        append_csv_row(args.csv, row, lock=lock)
        return row

    errors = 0
    if tasks:
        with ThreadPoolExecutor(max_workers=args.jobs) as pool:
            for fut in as_completed(pool.submit(_run_one, t) for t in tasks):
                if fut.result().get("status") == "ERROR":
                    errors += 1

    if args.summary_out is not None:
        write_summary_markdown(args.csv, args.summary_out)
    if errors:
        print(f"[ablation] WARNING: {errors} run(s) recorded status=ERROR")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
