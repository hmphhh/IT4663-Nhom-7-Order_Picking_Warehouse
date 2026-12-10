"""CLI của bộ giải Exact (chạy trong thư mục python/).

    python -m milp solve INSTANCE [--method base|improved|improved_mtz] [--solver SCIP]
                             [--time-limit 60]
    python -m milp bench INSTANCE... [--methods base,improved,improved_mtz] [--csv results.csv]

Tiền xử lý có CLI riêng: python -m preprocess INSTANCE ...

Lệnh solve in nghiệm ra stdout đúng định dạng output của đề bài (K rồi dãy kệ);
thông tin thống kê in ra stderr để không lẫn vào output.
"""

from __future__ import annotations

import argparse
import contextlib
import csv
import functools
import json
import os
import sys
from pathlib import Path
from typing import List

from common.instance import check_route, format_solution, read_instance

from .milp_base import solve_base
from .milp_improved import solve_improved
from .result import SolveResult

CSV_FIELDS = ["instance", "scenario", "M", "N", "method", "config", "seed",
              "obj", "lower_bound", "gap_pct", "time_s", "status"]

METHODS = {
    "base": solve_base,
    "improved": solve_improved,
    "improved_mtz": functools.partial(solve_improved, keep_mtz=True),
}


@contextlib.contextmanager
def _stdout_to_stderr():
    """Một số bộ giải (HiGHS) in banner thẳng ra file descriptor 1 từ mã C++.
    Chuyển tạm fd 1 sang stderr để stdout chỉ chứa nghiệm đúng định dạng đề bài."""
    sys.stdout.flush()
    saved = os.dup(1)
    try:
        os.dup2(2, 1)
        yield
    finally:
        sys.stdout.flush()
        os.dup2(saved, 1)
        os.close(saved)


def _run(inst, method: str, solver: str, time_limit: float, verbose: bool) -> SolveResult:
    with _stdout_to_stderr():
        res = METHODS[method](inst, solver_name=solver, time_limit_s=time_limit, verbose=verbose)
    if res.route:
        errors = check_route(inst, res.route)
        if errors:
            raise RuntimeError(f"{method} trả nghiệm sai: {errors}")
    return res


def _summary(res: SolveResult) -> str:
    def f(v):
        return "-" if v is None else (f"{v:.2f}" if isinstance(v, float) else str(v))
    return (f"[{res.method}] status={res.status} obj={f(res.obj)} lb={f(res.lower_bound)} "
            f"lp={f(res.lp_bound)} gap={f(res.gap_pct)}% time={res.time_s:.2f}s "
            f"stats={json.dumps(res.stats, ensure_ascii=False)}")


def _csv_row(path: str, inst, res: SolveResult, scenario: str, solver: str, tl: float) -> dict:
    return {
        "instance": Path(path).stem, "scenario": scenario, "M": inst.M, "N": inst.N,
        "method": res.method, "config": f"{solver};tl={tl:g}", "seed": "",
        "obj": "" if res.obj is None else res.obj,
        "lower_bound": "" if res.lower_bound is None else f"{res.lower_bound:.4f}",
        "gap_pct": "" if res.gap_pct is None else f"{res.gap_pct:.4f}",
        "time_s": f"{res.time_s:.3f}", "status": res.status,
    }


def _append_csv(csv_path: str, rows: List[dict]) -> None:
    p = Path(csv_path)
    new = not p.exists() or p.stat().st_size == 0
    p.parent.mkdir(parents=True, exist_ok=True)
    with p.open("a", newline="") as fh:
        w = csv.DictWriter(fh, fieldnames=CSV_FIELDS)
        if new:
            w.writeheader()
        w.writerows(rows)


def cmd_solve(a) -> int:
    inst = read_instance(a.instance)
    res = _run(inst, a.method, a.solver, a.time_limit, a.verbose)
    print(_summary(res), file=sys.stderr)
    if not res.route:
        print(f"Không tìm được nghiệm ({res.status})", file=sys.stderr)
        return 1
    text = format_solution(res.route)
    if a.out:
        Path(a.out).write_text(text)
    else:
        sys.stdout.write(text)
    if a.csv:
        _append_csv(a.csv, [_csv_row(a.instance, inst, res, a.scenario, a.solver, a.time_limit)])
    return 0


def cmd_bench(a) -> int:
    rows = []
    for path in a.instances:
        inst = read_instance(path)
        for method in a.methods.split(","):
            try:
                res = _run(inst, method, a.solver, a.time_limit, False)
            except Exception as exc:  # 1 lần chạy lỗi không được làm dừng cả benchmark dài
                print(f"{Path(path).stem}: [{method}] LỖI: {exc!r}", file=sys.stderr)
                res = SolveResult(f"milp_{method}", "ERROR", [], None, None, None, 0.0)
            print(f"{Path(path).stem}: {_summary(res)}", file=sys.stderr)
            rows.append(_csv_row(path, inst, res, a.scenario, a.solver, a.time_limit))
            if a.csv:
                _append_csv(a.csv, rows[-1:])
    if not a.csv:
        w = csv.DictWriter(sys.stdout, fieldnames=CSV_FIELDS)
        w.writeheader()
        w.writerows(rows)
    return 0


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m milp")
    sub = ap.add_subparsers(dest="cmd", required=True)

    s = sub.add_parser("solve", help="giải 1 instance")
    s.add_argument("instance")
    s.add_argument("--method", choices=sorted(METHODS), default="improved")
    s.add_argument("--solver", default="SCIP", help="SCIP | HIGHS | CBC")
    s.add_argument("--time-limit", type=float, default=60.0)
    s.add_argument("--out", help="ghi nghiệm ra file thay vì stdout")
    s.add_argument("--csv", help="nối 1 dòng kết quả vào file CSV")
    s.add_argument("--scenario", default="")
    s.add_argument("--verbose", action="store_true", help="in log của bộ giải")
    s.set_defaults(func=cmd_solve)

    b = sub.add_parser("bench", help="chạy nhiều instance, xuất CSV")
    b.add_argument("instances", nargs="+")
    b.add_argument("--methods", default="base,improved,improved_mtz")
    b.add_argument("--solver", default="SCIP")
    b.add_argument("--time-limit", type=float, default=60.0)
    b.add_argument("--csv", help="nối kết quả vào file CSV (mặc định in ra stdout)")
    b.add_argument("--scenario", default="")
    b.set_defaults(func=cmd_bench)

    a = ap.parse_args(argv)
    return a.func(a)


if __name__ == "__main__":
    sys.exit(main())
