"""Phần dùng chung cho hai mô hình MILP: kết quả, đọc tour từ biến x, tìm chu trình con."""

from __future__ import annotations

import time
from dataclasses import dataclass, field
from typing import Dict, List, Optional, Tuple

from ortools.linear_solver import pywraplp

STATUS_NAME = {
    pywraplp.Solver.OPTIMAL: "OPTIMAL",
    pywraplp.Solver.FEASIBLE: "FEASIBLE",
    pywraplp.Solver.INFEASIBLE: "INFEASIBLE",
    pywraplp.Solver.UNBOUNDED: "UNBOUNDED",
    pywraplp.Solver.ABNORMAL: "ABNORMAL",
    pywraplp.Solver.NOT_SOLVED: "NOT_SOLVED",
}

EPS = 1e-6


@dataclass
class SolveResult:
    method: str
    status: str  # OPTIMAL | FEASIBLE | NO_SOLUTION | INFEASIBLE
    route: List[int]  # số hiệu kệ gốc, không gồm điểm 0
    obj: Optional[int]
    lower_bound: Optional[float]
    lp_bound: Optional[float]
    time_s: float
    stats: Dict[str, object] = field(default_factory=dict)

    @property
    def gap_pct(self) -> Optional[float]:
        if self.obj is None or self.lower_bound is None:
            return None
        if self.obj == 0:
            return 0.0
        return max(0.0, (self.obj - self.lower_bound) / self.obj * 100.0)


class Timer:
    def __init__(self, limit_s: float):
        self.start = time.perf_counter()
        self.limit_s = limit_s

    def elapsed(self) -> float:
        return time.perf_counter() - self.start

    def remaining(self) -> float:
        return max(0.0, self.limit_s - self.elapsed())


def make_solver(name: str) -> pywraplp.Solver:
    solver = pywraplp.Solver.CreateSolver(name)
    if solver is None:
        raise RuntimeError(f"OR-Tools không có bộ giải {name}")
    return solver


def successors(x: Dict[Tuple[int, int], pywraplp.Variable]) -> Dict[int, int]:
    """Đọc nghiệm nguyên: succ[u] = v nếu x_uv = 1."""
    return {u: v for (u, v), var in x.items() if var.solution_value() > 0.5}


def split_cycles(succ: Dict[int, int]) -> Tuple[List[int], List[List[int]]]:
    """Tách nghiệm thành tour chứa điểm 0 và các chu trình con không chứa 0.

    Trả về (route, subtours): route là dãy đỉnh sau 0 (không gồm 0)."""
    route: List[int] = []
    seen = {0}
    u = succ.get(0)
    while u is not None and u != 0:
        if u in seen:  # không xảy ra với nghiệm thỏa ràng buộc bậc
            break
        route.append(u)
        seen.add(u)
        u = succ.get(u)
    subtours: List[List[int]] = []
    for start in succ:
        if start in seen:
            continue
        cyc = []
        u = start
        while u not in seen:
            seen.add(u)
            cyc.append(u)
            u = succ[u]
        subtours.append(cyc)
    return route, subtours
