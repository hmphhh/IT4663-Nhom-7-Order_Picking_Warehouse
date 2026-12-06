"""MILP cơ sở theo mô hình MTZ (mục "Mô hình MILP cơ sở" trong proposal).

Biến:
    y_j ∈ {0,1}    kệ j được thăm (y_0 = 1 là hằng số)
    x_uv ∈ {0,1}   đi thẳng từ u đến v, u != v ∈ {0..M}
    t_j ∈ [1, M]   thứ tự thăm, khử chu trình con theo MTZ
Ràng buộc:
    (1) sum_v x_uv = y_u, sum_v x_vu = y_u            với mọi u
    (2) sum_j Q[i][j] y_j >= q[i]                      với mọi sản phẩm i
    (3) t_u - t_v + M x_uv <= M - 1                    với mọi u != v ∈ {1..M}
    (4) sum_j y_j >= 1                                 (đề bài yêu cầu K >= 1; chỉ có
                                                        tác dụng khi mọi q[i] = 0)
Mô hình chạy trên dữ liệu gốc, không tiền xử lý, không nghiệm khởi tạo: đây là mốc
đối chứng cho MILP cải tiến.
"""

from __future__ import annotations

import math

from ortools.linear_solver import pywraplp

from .result import STATUS_NAME, SolveResult, Timer, make_solver, split_cycles, successors
from common.instance import Instance, route_cost


def _build(inst: Instance, solver: pywraplp.Solver, integer: bool):
    M = inst.M
    shelves = range(1, M + 1)
    nodes = range(0, M + 1)
    var = solver.BoolVar if integer else (lambda name: solver.NumVar(0.0, 1.0, name))

    y = {j: var(f"y_{j}") for j in shelves}
    x = {(u, v): var(f"x_{u}_{v}") for u in nodes for v in nodes if u != v}
    t = {j: solver.NumVar(1.0, float(M), f"t_{j}") for j in shelves}

    def yv(u):
        return 1 if u == 0 else y[u]

    for u in nodes:
        solver.Add(sum(x[u, v] for v in nodes if v != u) == yv(u))
        solver.Add(sum(x[v, u] for v in nodes if v != u) == yv(u))
    for i in range(inst.N):
        if inst.q[i] > 0:
            solver.Add(sum(inst.Q[i][j] * y[j] for j in shelves if inst.Q[i][j] > 0) >= inst.q[i])
    solver.Add(sum(y.values()) >= 1)
    if M >= 2:
        for u in shelves:
            for v in shelves:
                if u != v:
                    solver.Add(t[u] - t[v] + M * x[u, v] <= M - 1)

    solver.Minimize(sum(inst.d[u][v] * x[u, v] for (u, v) in x))
    return x, y


def lp_relaxation(inst: Instance, time_limit_s: float = 60.0):
    """Cận dưới từ nới lỏng tuyến tính của mô hình MTZ (giải bằng GLOP)."""
    solver = make_solver("GLOP")
    solver.SetTimeLimit(int(time_limit_s * 1000))
    _build(inst, solver, integer=False)
    status = solver.Solve()
    if status == pywraplp.Solver.OPTIMAL:
        return solver.Objective().Value()
    return None


def solve_base(
    inst: Instance,
    solver_name: str = "SCIP",
    time_limit_s: float = 60.0,
    with_lp: bool = True,
    verbose: bool = False,
) -> SolveResult:
    timer = Timer(time_limit_s)
    if not inst.is_feasible_instance():
        return SolveResult("milp_base", "INFEASIBLE", [], None, None, None, timer.elapsed())

    lp = lp_relaxation(inst, time_limit_s) if with_lp else None

    solver = make_solver(solver_name)
    if verbose:
        solver.EnableOutput()
    x, _ = _build(inst, solver, integer=True)
    n_vars, n_cons = solver.NumVariables(), solver.NumConstraints()
    solver.SetTimeLimit(int(max(1.0, timer.remaining()) * 1000))
    status = solver.Solve()
    name = STATUS_NAME.get(status, str(status))

    route, obj, lb = [], None, None
    if status in (pywraplp.Solver.OPTIMAL, pywraplp.Solver.FEASIBLE):
        route, subtours = split_cycles(successors(x))
        assert not subtours, "MTZ phải loại hết chu trình con"
        obj = route_cost(inst, route)
        lb = obj if status == pywraplp.Solver.OPTIMAL else solver.Objective().BestBound()
        if not math.isfinite(lb):
            lb = None
    elif status == pywraplp.Solver.INFEASIBLE:
        name = "INFEASIBLE"
    else:
        name = "NO_SOLUTION"
        bound = solver.Objective().BestBound()
        lb = bound if math.isfinite(bound) else None

    if lb is not None and lp is not None:
        lb = max(lb, lp)
    # d nguyên nên giá trị tối ưu nguyên: làm tròn lên cận dưới để công nhận tối ưu.
    if obj is not None and lb is not None and math.ceil(lb - 1e-6) >= obj:
        name, lb = "OPTIMAL", float(obj)
    return SolveResult(
        method="milp_base", status=name, route=route, obj=obj, lower_bound=lb,
        lp_bound=lp, time_s=timer.elapsed(),
        stats={"solver": solver_name, "n_vars": n_vars, "n_cons": n_cons},
    )
