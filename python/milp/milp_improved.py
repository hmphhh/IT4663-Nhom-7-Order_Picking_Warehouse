"""MILP cải tiến: tiền xử lý + ràng buộc tăng cường + cắt chu trình con tổng quát (GSEC).

Khác với MILP cơ sở:
    1. Chạy trên instance rút gọn (preprocess.py): bỏ kệ vô dụng, cắt trần Q, cố định
       y_j = 1 cho kệ bắt buộc.
    2. Bỏ hẳn biến MTZ t_j. Chu trình con bị loại bằng GSEC dạng tổng quát
           sum_{i,j ∈ S} x_ij <= sum_{i ∈ S} y_i - y_k      S ⊆ kệ, k ∈ S
       hoặc dạng lát cắt tương đương (dưới ràng buộc bậc)
           sum_{i ∈ S, j ∉ S} x_ij >= y_k.
       Mỗi lát cắt được thêm theo dạng có ít số hạng hơn.
    3. GSEC với |S| = 2 thêm ngay từ đầu: x_uv + x_vu <= y_u và <= y_v với u, v là kệ.
       Không áp cho điểm 0, vì tour 0 -> j -> 0 cần đồng thời x_0j = x_j0 = 1.
    4. Pha mặt phẳng cắt ở nút gốc (slide IP: Cutting plane): giải nới lỏng LP bằng
       GLOP, tách GSEC bị vi phạm bằng luồng cực đại từ k về 0, thêm vào, giải lại.
       Giá trị LP cuối cùng là cận dưới LP của mô hình cải tiến.
    5. Vòng lặp nguyên (slide IP tr.59): giải MILP, tìm chu trình con trong nghiệm,
       thêm GSEC, giải lại cho đến khi nghiệm không còn chu trình con.
    6. Biến thể `keep_mtz=True` (phương pháp `improved_mtz`): giữ thêm ràng buộc MTZ trên
       instance rút gọn, còn GSEC chỉ dùng như mặt phẳng cắt ở nút gốc. Khi đó MILP chỉ
       giải 1 lần (MTZ đã loại chu trình con), tránh phải giải lại nhiều lần trên kho dày.
    7. Nghiệm tham lam (warmstart.py) làm hint và cận trên ban đầu; khi hết giờ mà
       nghiệm còn chu trình con, dựng lại tour qua đúng tập kệ đó để có nghiệm khả thi.

Ràng buộc x_uv <= y_u, x_uv <= y_v không được thêm: chúng suy ra trực tiếp từ ràng buộc
bậc sum_v x_uv = y_u với x >= 0, kể cả ở nới lỏng LP, nên không làm chặt mô hình.
"""

from __future__ import annotations

import math
from typing import Dict, List, Sequence, Set, Tuple

from ortools.graph.python import max_flow
from ortools.linear_solver import pywraplp

from .result import EPS, STATUS_NAME, SolveResult, Timer, make_solver, split_cycles, successors
from common.instance import Instance, route_cost
from preprocess.reduce import PreprocessResult, preprocess, reduced_instance
from .warmstart import build_route, greedy_route

Cut = Tuple[Tuple[int, ...], int]  # (S, k) theo chỉ số của instance rút gọn

FLOW_SCALE = 1_000_000


class _Model:
    """Mô hình trên instance rút gọn R (kệ 1..n, điểm 0)."""

    def __init__(self, R: Instance, mandatory: Set[int], solver: pywraplp.Solver, integer: bool,
                 mtz: bool = False):
        self.R, self.solver = R, solver
        n = R.M
        self.n = n
        self.nodes = list(range(n + 1))
        shelves = range(1, n + 1)
        var = solver.BoolVar if integer else (lambda name: solver.NumVar(0.0, 1.0, name))

        self.y = {j: var(f"y_{j}") for j in shelves}
        for j in mandatory:
            self.y[j].SetLb(1.0)
        self.x = {(u, v): var(f"x_{u}_{v}") for u in self.nodes for v in self.nodes if u != v}
        x, y = self.x, self.y

        for u in self.nodes:
            yu = 1 if u == 0 else y[u]
            solver.Add(sum(x[u, v] for v in self.nodes if v != u) == yu)
            solver.Add(sum(x[v, u] for v in self.nodes if v != u) == yu)
        for i in range(R.N):
            if R.q[i] > 0:
                solver.Add(sum(R.Q[i][j] * y[j] for j in shelves if R.Q[i][j] > 0) >= R.q[i])
        solver.Add(sum(y.values()) >= 1)
        for u in shelves:
            for v in shelves:
                if u < v:
                    solver.Add(x[u, v] + x[v, u] <= y[u])
                    solver.Add(x[u, v] + x[v, u] <= y[v])
        if mtz and n >= 2:
            t = {j: solver.NumVar(1.0, float(n), f"t_{j}") for j in shelves}
            for u in shelves:
                for v in shelves:
                    if u != v:
                        solver.Add(t[u] - t[v] + n * x[u, v] <= n - 1)
        solver.Minimize(sum(R.d[u][v] * x[u, v] for (u, v) in x))

    def add_cut(self, S: Sequence[int], k: int) -> None:
        x, y = self.x, self.y
        Sset = set(S)
        inside = len(S) * (len(S) - 1)
        crossing = len(S) * (self.n + 1 - len(S))
        if inside <= crossing:
            self.solver.Add(
                sum(x[i, j] for i in S for j in S if i != j)
                <= sum(y[i] for i in S) - y[k]
            )
        else:
            self.solver.Add(
                sum(x[i, j] for i in S for j in self.nodes if j not in Sset) >= y[k]
            )


def _separate_fractional(model: _Model, known: Set[Tuple[int, ...]]) -> List[Cut]:
    """Tách GSEC dạng lát cắt từ nghiệm LP phân số bằng luồng cực đại k -> 0."""
    xs = {a: v.solution_value() for a, v in model.x.items()}
    arcs = [(u, v, int(round(val * FLOW_SCALE))) for (u, v), val in xs.items() if val > EPS]
    cuts: List[Cut] = []
    covered: Set[int] = set()
    for k in range(1, model.n + 1):
        yk = model.y[k].solution_value()
        if yk <= 1e-4 or k in covered:
            continue
        mf = max_flow.SimpleMaxFlow()
        for u, v, cap in arcs:
            mf.add_arc_with_capacity(u, v, cap)
        if mf.solve(k, 0) != mf.OPTIMAL:
            continue
        if mf.optimal_flow() < yk * FLOW_SCALE - 1e-4 * FLOW_SCALE:
            S = tuple(sorted(s for s in mf.get_source_side_min_cut() if s != 0))
            if not S or S in known:
                continue
            known.add(S)
            covered.update(S)
            cuts.append((S, k))
    return cuts


def _root_cutting_plane(R, mandatory, cuts: List[Cut], known, timer: Timer, max_rounds: int,
                        time_budget_s: float):
    solver = make_solver("GLOP")
    model = _Model(R, mandatory, solver, integer=False)
    for S, k in cuts:
        model.add_cut(S, k)
    lp, rounds = None, 0
    t_end = timer.elapsed() + time_budget_s
    while rounds < max_rounds:
        solver.SetTimeLimit(int(max(1.0, t_end - timer.elapsed()) * 1000))
        if solver.Solve() != pywraplp.Solver.OPTIMAL:
            break
        lp = solver.Objective().Value()
        if timer.elapsed() >= t_end:
            break
        new = _separate_fractional(model, known)
        if not new:
            break
        rounds += 1
        for S, k in new:
            model.add_cut(S, k)
            cuts.append((S, k))
    return lp, rounds


def solve_improved(
    inst: Instance,
    solver_name: str = "SCIP",
    time_limit_s: float = 60.0,
    root_cuts: bool = True,
    root_max_rounds: int = 50,
    root_time_frac: float = 0.25,
    use_hint: bool = True,
    keep_mtz: bool = False,
    verbose: bool = False,
) -> SolveResult:
    timer = Timer(time_limit_s)
    method = "milp_improved_mtz" if keep_mtz else "milp_improved"
    pre: PreprocessResult = preprocess(inst)
    if pre.infeasible:
        return SolveResult(method, "INFEASIBLE", [], None, None, None, timer.elapsed())

    R = reduced_instance(inst, pre)
    to_orig = [0] + pre.candidates
    to_red = {orig: k for k, orig in enumerate(to_orig)}
    mandatory = {to_red[j] for j in pre.mandatory}

    stats: Dict[str, object] = {
        "solver": solver_name,
        "M_reduced": R.M,
        "n_mandatory": len(pre.mandatory),
        "n_removed": len(pre.removed),
        "preprocess_rounds": pre.rounds,
    }

    # Cận trên ban đầu từ nghiệm tham lam trên instance rút gọn.
    best_route = greedy_route(R, range(1, R.M + 1), sorted(mandatory))
    best_obj = route_cost(R, best_route)
    stats["greedy_obj"] = best_obj

    cuts: List[Cut] = []
    known: Set[Tuple[int, ...]] = set()
    lp = None
    if root_cuts:
        lp, rounds = _root_cutting_plane(
            R, mandatory, cuts, known, timer, root_max_rounds, root_time_frac * time_limit_s
        )
        stats["root_rounds"] = rounds
        stats["root_cuts"] = len(cuts)

    solver = make_solver(solver_name)
    if verbose:
        solver.EnableOutput()
    model = _Model(R, mandatory, solver, integer=True, mtz=keep_mtz)
    for S, k in cuts:
        model.add_cut(S, k)

    lb = lp
    iters, int_cuts = 0, 0
    status_name = "FEASIBLE"
    while True:
        # pywraplp + HiGHS bị segfault khi gọi SetHint (OR-Tools 9.15), nên chỉ dùng
        # hint với các bộ giải khác; cận trên tham lam vẫn được giữ trong best_obj.
        if use_hint and solver_name.upper() != "HIGHS":
            succ = {}
            seq = [0] + best_route + [0]
            for a, b in zip(seq, seq[1:]):
                succ[a] = b
            hint_vars, hint_vals = [], []
            for (u, v), var in model.x.items():
                hint_vars.append(var)
                hint_vals.append(1.0 if succ.get(u) == v else 0.0)
            on = set(best_route)
            for j, var in model.y.items():
                hint_vars.append(var)
                hint_vals.append(1.0 if j in on else 0.0)
            solver.SetHint(hint_vars, hint_vals)

        remaining = timer.remaining()
        if remaining < 0.5:
            break
        solver.SetTimeLimit(int(remaining * 1000))
        status = solver.Solve()
        iters += 1

        if status not in (pywraplp.Solver.OPTIMAL, pywraplp.Solver.FEASIBLE):
            if status == pywraplp.Solver.INFEASIBLE:
                # Không thể xảy ra vì instance khả thi; giữ lại để phát hiện lỗi mô hình.
                raise RuntimeError("MILP cải tiến báo vô nghiệm trên instance khả thi")
            break

        bound = solver.Objective().Value() if status == pywraplp.Solver.OPTIMAL \
            else solver.Objective().BestBound()
        # Mô hình hiện tại là nới lỏng của bài toán gốc (thiếu một số GSEC) nên
        # cận của nó là cận dưới hợp lệ.
        if math.isfinite(bound):
            lb = bound if lb is None else max(lb, bound)

        route, subtours = split_cycles(successors(model.x))
        if not subtours:
            obj = route_cost(R, route)
            if obj < best_obj:
                best_route, best_obj = route, obj
            if status == pywraplp.Solver.OPTIMAL:
                status_name = "OPTIMAL"
                break
            # Hết giờ với nghiệm khả thi nhưng chưa chứng minh tối ưu.
            break

        # Còn chu trình con: sửa thành tour khả thi để cập nhật cận trên,
        # rồi thêm GSEC cho từng chu trình con với mọi k ∈ S.
        visited = route + [j for cyc in subtours for j in cyc]
        repaired = build_route(R, visited)
        rep_obj = route_cost(R, repaired)
        if rep_obj < best_obj:
            best_route, best_obj = repaired, rep_obj
        added = 0
        for cyc in subtours:
            S = tuple(sorted(cyc))
            if S in known:
                continue
            known.add(S)
            for k in S:
                model.add_cut(S, k)
                int_cuts += 1
                added += 1
        if added == 0:
            # Chỉ xảy ra khi bộ giải trả nghiệm vi phạm cắt đã có (lỗi số học):
            # dừng để tránh lặp vô hạn, giữ nghiệm tốt nhất đã sửa.
            break

    # d nguyên nên giá trị tối ưu nguyên: cận dưới 19.2 với nghiệm 20 đã chứng minh tối ưu.
    if lb is not None and math.ceil(lb - 1e-6) >= best_obj:
        status_name = "OPTIMAL"
        lb = float(best_obj)
    stats.update({"milp_iterations": iters, "integer_cuts": int_cuts,
                  "n_vars": solver.NumVariables(), "n_cons": solver.NumConstraints()})

    route_orig = [to_orig[j] for j in best_route]
    return SolveResult(
        method=method, status=status_name, route=route_orig,
        obj=route_cost(inst, route_orig), lower_bound=lb, lp_bound=lp,
        time_s=timer.elapsed(), stats=stats,
    )
