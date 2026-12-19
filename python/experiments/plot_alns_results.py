"""Convergence (Chart 2) and ablation (Chart 3) plotting and Markdown table CLI."""

from __future__ import annotations

import argparse
from pathlib import Path
import sys
from typing import Any

import numpy as np
import pandas as pd

from experiments.common import (
    KNOWN_SCENARIOS,
    compute_reference_map,
    df_to_markdown,
    feasible_df,
    load_results_df,
    summarize_by_scenario,
    summarize_per_instance,
)

CONFIG_ORDER = ("two_stage_baseline", "joint_greedy", "alns_no_shelf_moves", "alns_no_preprocess", "alns_full")
CONFIG_LABELS = {
    "two_stage_baseline": "Two-Stage Baseline",
    "joint_greedy": "Joint Greedy",
    "alns_no_shelf_moves": "ALNS (no shelf moves)",
    "alns_no_preprocess": "ALNS (no preprocess)",
    "alns_full": "ALNS (full)",
}
REQUIRED_CONV_COLS = ("time_s", "iteration", "best_cost")


def _ordered(values: list[str], preferred: tuple[str, ...]) -> list[str]:
    present = set(values)
    return [v for v in preferred if v in present] + sorted(present.difference(preferred))


def aggregate_convergence_curves(paths: list[Path], num_points: int = 100) -> pd.DataFrame:
    if not paths or num_points < 1:
        raise ValueError("Need at least one convergence CSV and num_points >= 1.")
    series: list[tuple[np.ndarray, np.ndarray]] = []
    for p in paths:
        df = pd.read_csv(p)
        missing = [c for c in REQUIRED_CONV_COLS if c not in df.columns]
        if missing:
            raise ValueError(f"{p} missing columns: {missing}")
        w = df[list(REQUIRED_CONV_COLS)].apply(pd.to_numeric, errors="coerce").dropna(subset=["time_s", "best_cost"])
        if w.empty:
            raise ValueError(f"{p} contains no valid rows.")
        w["iteration"] = w["iteration"].fillna(0.0)
        w = w.sort_values(["time_s", "iteration"], kind="mergesort")
        series.append((w["time_s"].to_numpy(float), w["best_cost"].to_numpy(float)))

    grid = np.linspace(0.0, max(0.0, max(float(t[-1]) for t, _ in series)), num_points)
    mat = np.array([c[np.clip(np.searchsorted(t, grid, side="right") - 1, 0, len(c) - 1)] for t, c in series], float)
    return pd.DataFrame({
        "time_s": grid, "mean_cost": mat.mean(0), "min_cost": mat.min(0), "max_cost": mat.max(0),
        "std_cost": mat.std(0, ddof=1) if len(series) > 1 else np.zeros(num_points, float),
    })


def summarize_ablation_obj_by_scenario(df: pd.DataFrame) -> pd.DataFrame:
    cols = ["scenario", "M", "config", "count", "mean_obj", "best_obj", "std_obj", "median_obj", "mean_time_s"]
    feas = feasible_df(df)
    if feas.empty:
        return pd.DataFrame(columns=cols)
    for scen, g in feas.groupby("scenario", sort=True):
        if g["M"].isna().any():
            raise ValueError(f"Cannot average raw 'obj' with missing M in scenario '{scen}'.")
        ms = sorted({int(m) if float(m).is_integer() else float(m) for m in g["M"].unique()})
        if len(ms) > 1:
            raise ValueError(f"Cannot average raw 'obj' across mixed M={ms} in '{scen}'. Pass --filter-M or use --metric rel_gap_pct.")
    recs = []
    for (scen, m_val, cfg), g in feas.groupby(["scenario", "M", "config"], sort=True, dropna=False):
        objs, times = g["obj"].astype(float), g["time_s"].astype(float)
        recs.append({
            "scenario": str(scen), "M": int(m_val), "config": str(cfg), "count": len(objs),
            "mean_obj": float(objs.mean()), "best_obj": float(objs.min()),
            "std_obj": float(objs.std(ddof=1)) if len(objs) > 1 else 0.0,
            "median_obj": float(objs.median()), "mean_time_s": float(times.mean()) if times.notna().any() else float("nan"),
        })
    res = pd.DataFrame(recs, columns=cols)
    sr = {s: i for i, s in enumerate(_ordered(res["scenario"].tolist(), KNOWN_SCENARIOS))}
    cr = {c: i for i, c in enumerate(_ordered(res["config"].tolist(), CONFIG_ORDER))}
    return res.assign(_sr=res["scenario"].map(sr), _cr=res["config"].map(cr)).sort_values(["_sr", "_cr"]).drop(columns=["_sr", "_cr"]).reset_index(drop=True)


def _import_pyplot() -> Any:
    try:
        import matplotlib
        matplotlib.use("Agg")
        import matplotlib.pyplot as plt
        return plt
    except ImportError as exc:
        print("ERROR: matplotlib is required for plotting (pip install matplotlib), or pass --tables-only.", file=sys.stderr)
        raise SystemExit(2) from exc


def plot_convergence(agg_df: pd.DataFrame, out_path: Path, title: str, num_seeds: int) -> None:
    plt = _import_pyplot()
    fig, ax = plt.subplots(figsize=(8.0, 4.8))
    t = agg_df["time_s"].to_numpy(float)
    ax.fill_between(t, agg_df["min_cost"], agg_df["max_cost"], alpha=0.22, color="#1f77b4", label="Min–Max range", step="post")
    ax.step(t, agg_df["mean_cost"], where="post", color="#1f77b4", linewidth=2.0, label=f"Mean best cost (n={num_seeds})")
    ax.set(xlabel="Time (s)", ylabel="Best Tour Cost", title=title)
    ax.grid(True, linestyle="--", linewidth=0.6, alpha=0.6)
    ax.legend(loc="upper right", frameon=True)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.tight_layout()
    fig.savefig(out_path, dpi=300, bbox_inches="tight")
    plt.close(fig)


def plot_ablation(scen_df: pd.DataFrame, out_path: Path, metric: str) -> None:
    plt = _import_pyplot()
    if scen_df.empty:
        raise ValueError("No feasible rows available to plot.")
    if metric == "rel_gap_pct":
        val_col, err_col, ylabel = "mean_rel_gap_pct", "std_rel_gap_pct", "Mean Relative Gap to Reference (%)"
        title = "Ablation Study by Scenario (Scale-Free Relative Gap)"
    else:
        val_col, err_col, ylabel = "mean_obj", "std_obj", "Mean Objective Cost"
        m_vals = sorted({int(m) for m in scen_df["M"].dropna().unique()})
        title = f"Ablation Study by Scenario (Raw Objective, M={', '.join(map(str, m_vals))})"

    scenarios = _ordered(scen_df["scenario"].astype(str).unique().tolist(), KNOWN_SCENARIOS)
    configs = _ordered(scen_df["config"].astype(str).unique().tolist(), CONFIG_ORDER)
    x, total_w = np.arange(len(scenarios), dtype=float), 0.78
    bar_w = total_w / max(1, len(configs))
    palette = ["#7f8c8d", "#3498db", "#e67e22", "#9b59b6", "#2ecc71", "#e74c3c", "#1abc9c"]
    lookup = scen_df.set_index(["scenario", "config"])

    fig, ax = plt.subplots(figsize=(9.2, 5.2))
    for idx, cfg in enumerate(configs):
        offsets = x - total_w / 2.0 + (idx + 0.5) * bar_w
        heights, errors = [], []
        for scen in scenarios:
            if (scen, cfg) in lookup.index:
                r = lookup.loc[(scen, cfg)]
                h = float(r[val_col]) if pd.notna(r[val_col]) else float("nan")
                e = float(r[err_col]) if pd.notna(r[err_col]) else float("nan")
                errors.append(e if (np.isfinite(e) and e > 0.0) else float("nan"))
                heights.append(h)
            else:
                heights.append(float("nan")); errors.append(float("nan"))
        ax.bar(offsets, heights, width=bar_w * 0.92, yerr=errors, capsize=3,
               color=palette[idx % len(palette)], label=CONFIG_LABELS.get(cfg, cfg),
               edgecolor="#2c3e50", linewidth=0.5)

    ax.set_xticks(x)
    ax.set_xticklabels(scenarios)
    ax.set(xlabel="Scenario", ylabel=ylabel, title=title)
    ax.grid(True, axis="y", linestyle="--", linewidth=0.6, alpha=0.6)
    ax.legend(loc="upper center", bbox_to_anchor=(0.5, -0.14), ncol=min(3, len(configs)), fontsize=9, frameon=True)
    out_path.parent.mkdir(parents=True, exist_ok=True)
    fig.tight_layout()
    fig.savefig(out_path, dpi=300, bbox_inches="tight")
    plt.close(fig)


def _write_md(path: Path, text: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(text, encoding="utf-8")


def _cmd_convergence(args: argparse.Namespace) -> int:
    try:
        agg_df = aggregate_convergence_curves(args.conv_csvs, num_points=args.num_points)
    except Exception as exc:
        print(f"ERROR: {exc}", file=sys.stderr)
        return 2
    if args.table_out is not None:
        _write_md(args.table_out, f"# {args.title}\n\n- Curves: `{len(args.conv_csvs)}`\n\n{df_to_markdown(agg_df, '.3f')}\n")
    if not args.tables_only:
        plot_convergence(agg_df, args.out, args.title, len(args.conv_csvs))
    return 0


def _cmd_ablation(args: argparse.Namespace) -> int:
    df = load_results_df(args.csv)
    if args.filter_M is not None:
        df = df[df["M"] == args.filter_M].copy()
    if feasible_df(df).empty:
        print(f"ERROR: No feasible rows found in {args.csv}.", file=sys.stderr)
        return 2
    per_inst_df = summarize_per_instance(df)
    if args.metric == "rel_gap_pct":
        if args.ref_csv is not None and not args.ref_csv.is_file():
            print(f"ERROR: reference CSV not found: {args.ref_csv}", file=sys.stderr)
            return 2
        ref_map = compute_reference_map(df, ref_csv=args.ref_csv)
        if args.ref_csv is not None and not ref_map:
            print(f"ERROR: reference CSV has no valid feasible rows: {args.ref_csv}", file=sys.stderr)
            return 2
        scen_df = summarize_by_scenario(df, ref_map=ref_map)
    else:
        try:
            scen_df = summarize_ablation_obj_by_scenario(df)
        except ValueError as exc:
            print(f"ERROR: {exc}", file=sys.stderr)
            return 2
    if args.table_out is not None:
        body = f"# Ablation Tables\n\n- Source: `{args.csv}` | Metric: `{args.metric}`\n\n## Per-Scenario\n\n{df_to_markdown(scen_df, '.3f')}\n\n## Per-Instance\n\n{df_to_markdown(per_inst_df, '.3f')}\n"
        _write_md(args.table_out, body)
    if not args.tables_only:
        plot_ablation(scen_df, args.out, metric=args.metric)
    return 0


def build_parser() -> argparse.ArgumentParser:
    p = argparse.ArgumentParser(description="Plot convergence (Chart 2) and ablation (Chart 3) results.")
    sub = p.add_subparsers(dest="command", required=True)
    pc = sub.add_parser("convergence")
    pc.add_argument("conv_csvs", nargs="+", type=Path)
    pc.add_argument("--out", required=True, type=Path)
    pc.add_argument("--table-out", type=Path, default=None)
    pc.add_argument("--title", type=str, default="ALNS Convergence Curve")
    pc.add_argument("--num-points", type=int, default=100)
    pc.add_argument("--tables-only", action="store_true")
    pc.set_defaults(func=_cmd_convergence)

    pa = sub.add_parser("ablation")
    pa.add_argument("--csv", required=True, type=Path)
    pa.add_argument("--out", required=True, type=Path)
    pa.add_argument("--ref-csv", type=Path, default=None)
    pa.add_argument("--metric", choices=("rel_gap_pct", "obj"), default="rel_gap_pct")
    pa.add_argument("--filter-M", dest="filter_M", type=int, default=None)
    pa.add_argument("--table-out", type=Path, default=None)
    pa.add_argument("--tables-only", action="store_true")
    pa.set_defaults(func=_cmd_ablation)
    return p


def main(argv: list[str] | None = None) -> int:
    args = build_parser().parse_args(argv)
    return int(args.func(args))


if __name__ == "__main__":
    raise SystemExit(main())
