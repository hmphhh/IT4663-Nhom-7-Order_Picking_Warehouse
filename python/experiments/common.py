"""Shared CSV schema, locked I/O, subprocess runner, and summary statistics."""

from __future__ import annotations

import csv
from pathlib import Path
import subprocess
import tempfile
import threading
import time
from typing import Any

import numpy as np
import pandas as pd

CSV_FIELDS = ["instance", "scenario", "M", "N", "method", "config", "seed", "obj", "lower_bound", "gap_pct", "time_s", "status"]
COMPLETED_STATUSES = frozenset({"FEASIBLE", "OPTIMAL", "INFEASIBLE"})
FEASIBLE_STATUSES = frozenset({"FEASIBLE", "OPTIMAL"})
KNOWN_SCENARIOS = ("sparse", "dense", "scarce")


def infer_scenario(path: Path) -> str:
    for text in (path.stem.lower(), *(p.lower() for p in path.parent.parts[::-1])):
        for scen in KNOWN_SCENARIOS:
            if scen in text:
                return scen
    return "unknown"


def parse_seeds(spec: str) -> list[int]:
    seeds: list[int] = []
    for tok in (p.strip() for p in spec.split(",") if p.strip()):
        if ".." in tok:
            a, b = (int(x) for x in tok.split(".."))
            seeds.extend(range(a, b + (1 if b >= a else -1), 1 if b >= a else -1))
        else:
            seeds.append(int(tok))
    if not seeds:
        raise ValueError(f"No seeds parsed from: {spec!r}")
    return seeds


def read_csv_rows(csv_path: Path) -> list[dict[str, str]]:
    if not csv_path.exists() or csv_path.stat().st_size == 0:
        return []
    with csv_path.open("r", newline="", encoding="utf-8") as fh:
        return [dict(row) for row in csv.DictReader(fh)]


def append_csv_row(csv_path: Path, row: dict[str, Any], lock: threading.Lock | None = None) -> None:
    norm = {f: "" if row.get(f) is None else row.get(f, "") for f in CSV_FIELDS}

    def _write() -> None:
        csv_path.parent.mkdir(parents=True, exist_ok=True)
        need_hdr = not csv_path.exists() or csv_path.stat().st_size == 0
        with csv_path.open("a", newline="", encoding="utf-8") as fh:
            w = csv.DictWriter(fh, fieldnames=CSV_FIELDS)
            if need_hdr:
                w.writeheader()
            w.writerow(norm)

    if lock is not None:
        with lock:
            _write()
    else:
        _write()


def completed_keys(csv_path: Path) -> set[tuple[str, str, str]]:
    """Completed (instance, config, seed) keys; ERROR and NO_SOLUTION are retried."""
    return {
        ((r.get("instance") or "").strip(), (r.get("config") or "").strip(), (r.get("seed") or "").strip())
        for r in read_csv_rows(csv_path)
        if (r.get("status") or "").strip() in COMPLETED_STATUSES
    }


def load_results_df(csv_path: Path) -> pd.DataFrame:
    rows = read_csv_rows(csv_path)
    if not rows:
        return pd.DataFrame(columns=CSV_FIELDS)
    df = pd.DataFrame(rows).reindex(columns=CSV_FIELDS, fill_value="")
    for col in ("instance", "scenario", "method", "config", "seed", "status"):
        df[col] = df[col].fillna("").astype(str)
    for col in ("M", "N", "obj", "lower_bound", "gap_pct", "time_s"):
        df[col] = pd.to_numeric(df[col], errors="coerce")
    return df


def feasible_df(df: pd.DataFrame) -> pd.DataFrame:
    if df.empty:
        return df.copy()
    work = df.copy()
    for col in ("obj", "M", "time_s"):
        work[col] = pd.to_numeric(work[col], errors="coerce")
    return work[work["status"].isin(FEASIBLE_STATUSES) & work["obj"].notna()].copy()


def _sample_std(s: pd.Series) -> float:
    return float(s.std(ddof=1)) if len(s) > 1 else 0.0


def compute_reference_map(df: pd.DataFrame, ref_csv: Path | None = None) -> dict[str, float]:
    feas = feasible_df(load_results_df(ref_csv) if ref_csv is not None else df)
    if feas.empty:
        return {}
    return {str(k): float(v) for k, v in feas.groupby("instance", sort=False)["obj"].min().items()}


def summarize_per_instance(df: pd.DataFrame) -> pd.DataFrame:
    cols = ["instance", "scenario", "M", "N", "config", "count", "mean_obj", "best_obj", "std_obj", "median_obj", "mean_time_s"]
    feas = feasible_df(df)
    if feas.empty:
        return pd.DataFrame(columns=cols)
    recs = []
    for (inst, scen, m_val, n_val, cfg), g in feas.groupby(["instance", "scenario", "M", "N", "config"], sort=True, dropna=False):
        objs, times = g["obj"].astype(float), g["time_s"].astype(float)
        recs.append({
            "instance": str(inst), "scenario": str(scen),
            "M": int(m_val) if pd.notna(m_val) else m_val, "N": int(n_val) if pd.notna(n_val) else n_val,
            "config": str(cfg), "count": len(objs), "mean_obj": float(objs.mean()),
            "best_obj": float(objs.min()), "std_obj": _sample_std(objs),
            "median_obj": float(objs.median()), "mean_time_s": float(times.mean()) if times.notna().any() else float("nan"),
        })
    return pd.DataFrame(recs, columns=cols).sort_values(["scenario", "M", "instance", "config"]).reset_index(drop=True)


def summarize_by_scenario(
    df: pd.DataFrame, ref_map: dict[str, float] | None = None, baseline_config: str = "two_stage_baseline"
) -> pd.DataFrame:
    """Scale-free relative metrics by (scenario, config); never averages raw obj across M."""
    cols = ["scenario", "config", "count", "mean_rel_gap_pct", "best_rel_gap_pct", "std_rel_gap_pct", "mean_imp_vs_baseline_pct"]
    feas = feasible_df(df)
    if feas.empty:
        return pd.DataFrame(columns=cols)
    refs = ref_map if ref_map is not None else compute_reference_map(feas)
    base_df = feas[feas["config"] == baseline_config]
    base_map = {str(k): float(v) for k, v in base_df.groupby("instance", sort=False)["obj"].mean().items()} if not base_df.empty else {}

    def _pct(num_fn, lookup: dict[str, float], row: pd.Series) -> float:
        ref, obj = lookup.get(str(row["instance"])), float(row["obj"])
        if ref is None:
            return float("nan")
        return (0.0 if obj == 0.0 else float("nan")) if ref == 0.0 else num_fn(obj, ref) / ref * 100.0

    feas["rel_gap_pct"] = feas.apply(lambda r: _pct(lambda o, ref: o - ref, refs, r), axis=1)
    feas["imp_vs_baseline_pct"] = feas.apply(lambda r: _pct(lambda o, b: b - o, base_map, r), axis=1)
    recs = []
    for (scen, cfg), g in feas.groupby(["scenario", "config"], sort=True, dropna=False):
        gaps, imps = g["rel_gap_pct"].dropna().astype(float), g["imp_vs_baseline_pct"].dropna().astype(float)
        recs.append({
            "scenario": str(scen), "config": str(cfg), "count": len(g),
            "mean_rel_gap_pct": float(gaps.mean()) if not gaps.empty else float("nan"),
            "best_rel_gap_pct": float(gaps.min()) if not gaps.empty else float("nan"),
            "std_rel_gap_pct": _sample_std(gaps) if not gaps.empty else float("nan"),
            "mean_imp_vs_baseline_pct": float(imps.mean()) if not imps.empty else float("nan"),
        })
    return pd.DataFrame(recs, columns=cols).sort_values(["scenario", "mean_rel_gap_pct", "config"]).reset_index(drop=True)


def run_alns_subprocess(
    *, alns_bin: Path, input_path: Path, instance_name: str, scenario: str,
    method: str, config_name: str, seed: str, extra_args: list[str], timeout_s: float | None = None,
) -> dict[str, Any]:
    n_val: int | str = ""
    m_val: int | str = ""
    try:
        for line in input_path.read_text(encoding="utf-8").splitlines():
            parts = line.split()
            if len(parts) >= 2:
                n_val, m_val = int(parts[0]), int(parts[1])
                break
    except Exception:
        pass

    t0 = time.perf_counter()
    with tempfile.TemporaryDirectory(prefix="alns_run_") as tmp_dir:
        tmp_csv = Path(tmp_dir) / "result.csv"
        cmd = [str(alns_bin), str(input_path), "--method", method, "--instance", instance_name,
               "--scenario", scenario, "--config", config_name, "--csv", str(tmp_csv), *extra_args]
        if seed != "":
            cmd.extend(["--seed", str(seed)])
        try:
            proc = subprocess.run(cmd, capture_output=True, text=True, timeout=timeout_s, check=False)
            rows = read_csv_rows(tmp_csv)
            if rows and proc.returncode in (0, 2, 3):
                return rows[-1]
        except Exception:
            pass
    return {
        "instance": instance_name, "scenario": scenario, "M": m_val, "N": n_val,
        "method": method, "config": config_name, "seed": seed, "obj": "",
        "lower_bound": "", "gap_pct": "", "time_s": f"{time.perf_counter() - t0:.6f}", "status": "ERROR",
    }


def df_to_markdown(df: pd.DataFrame, float_fmt: str = ".2f") -> str:
    if df.empty:
        return "_No rows._"
    cols = list(df.columns)
    lines = ["| " + " | ".join(map(str, cols)) + " |", "| " + " | ".join("---" for _ in cols) + " |"]
    for _, row in df.iterrows():
        cells = [
            ("nan" if np.isnan(row[c]) else format(float(row[c]), float_fmt))
            if isinstance(row[c], (float, np.floating)) else str(row[c])
            for c in cols
        ]
        lines.append("| " + " | ".join(cells) + " |")
    return "\n".join(lines)
