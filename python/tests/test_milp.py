import functools
from pathlib import Path

import pytest

from common.instance import (Instance, check_route, format_instance, format_solution, read_instance,
                            parse_instance, parse_solution, route_cost)
from milp.milp_base import solve_base
from milp.milp_improved import solve_improved
from preprocess.reduce import preprocess, reduced_instance

from tests.helpers import brute_force, random_instance

SOLVERS = {
    "base": solve_base,
    "improved": solve_improved,
    "improved_mtz": functools.partial(solve_improved, keep_mtz=True),
}

# 3 sản phẩm, 4 kệ; kệ 4 chứa đủ mọi thứ và ở gần cửa -> nghiệm tối ưu chỉ có 1 kệ.
ONE_SHELF = """3 4
1 0 2 3
0 1 0 3
1 1 0 3
0 5 5 5 2
5 0 1 2 6
5 1 0 1 6
5 2 1 0 6
2 6 6 6 0
2 1 2
"""


def make(Qrows, d, q):
    M = len(Qrows[0])
    return Instance(N=len(Qrows), M=M, Q=[[0] + r for r in Qrows], d=d, q=q)


def test_io_roundtrip():
    inst = parse_instance(ONE_SHELF)
    assert (inst.N, inst.M) == (3, 4)
    assert parse_instance(format_instance(inst)).Q == inst.Q
    assert parse_solution(format_solution([4, 2])) == [4, 2]
    with pytest.raises(ValueError):
        parse_instance(ONE_SHELF + " 7")


def test_route_cost_and_check():
    inst = parse_instance(ONE_SHELF)
    assert route_cost(inst, [4]) == 4
    assert check_route(inst, [4]) == []
    assert check_route(inst, [1, 1])  # lặp kệ
    assert check_route(inst, [2])  # thiếu hàng


@pytest.mark.parametrize("method", SOLVERS)
def test_single_shelf_tour(method):
    """Hồi quy cho lỗi x_0j + x_j0 <= 1: tour 0 -> j -> 0 phải còn khả thi."""
    res = SOLVERS[method](parse_instance(ONE_SHELF), time_limit_s=20)
    assert res.status == "OPTIMAL"
    assert res.route == [4] and res.obj == 4


@pytest.mark.parametrize("method", SOLVERS)
def test_zero_demand_still_visits_one_shelf(method):
    inst = make([[1, 2]], [[0, 3, 1], [3, 0, 2], [1, 2, 0]], [0])
    res = SOLVERS[method](inst, time_limit_s=20)
    assert res.route == [2] and res.obj == 2


@pytest.mark.parametrize("method", SOLVERS)
def test_infeasible_instance(method):
    inst = make([[1, 1]], [[0, 1, 1], [1, 0, 1], [1, 1, 0]], [5])
    assert SOLVERS[method](inst, time_limit_s=10).status == "INFEASIBLE"


def test_preprocess_mandatory_single_round():
    # Sản phẩm 1 chỉ có ở kệ 1 -> kệ 1 bắt buộc. Sản phẩm 2 có tổng tồn kho đúng bằng
    # nhu cầu ở kệ 1 + kệ 2 -> kệ 2 cũng bắt buộc. Sản phẩm 3 có ở kệ 3 và kệ 4 -> không
    # kệ nào bắt buộc. Theo chứng minh trong preprocess.py, lan truyền dừng sau 1 vòng.
    Q = [[4, 0, 0, 0],
         [3, 2, 0, 0],
         [0, 0, 1, 1]]
    q = [4, 5, 1]
    d = [[0 if u == v else 1 for v in range(5)] for u in range(5)]
    pre = preprocess(make(Q, d, q))
    assert pre.mandatory == [1, 2]
    assert pre.rounds == 1
    assert sorted(pre.candidates) == [1, 2, 3, 4]


def test_preprocess_removes_useless_only_when_not_shortcut():
    # Kệ 2 không có hàng cần. Với d metric -> bị loại.
    Q = [[3, 0, 3]]
    metric = [[0, 2, 1, 2], [2, 0, 1, 2], [1, 1, 0, 1], [2, 2, 1, 0]]
    pre = preprocess(make(Q, metric, [3]))
    assert pre.removed == [2] and 2 not in pre.candidates

    # d không metric: đi 1 -> 2 -> 3 (1 + 1) rẻ hơn đi thẳng 1 -> 3 (10) -> phải giữ kệ 2.
    nonmetric = [[0, 1, 1, 10], [1, 0, 1, 10], [1, 1, 0, 1], [10, 10, 1, 0]]
    inst = make([[3, 0, 3]], nonmetric, [6])
    pre = preprocess(inst)
    assert pre.kept_useless == [2] and 2 in pre.candidates
    best, _ = brute_force(inst)
    res = solve_improved(inst, time_limit_s=20)
    # 0 -> 1 -> 2 -> 3 -> 0 = 1 + 1 + 1 + 10 = 13 nhờ đi tắt qua kệ 2;
    # nếu loại kệ 2 thì tour tốt nhất 0 -> 1 -> 3 -> 0 = 21.
    assert res.obj == best == 13
    assert route_cost(inst, [1, 3]) == 21


def test_reduced_instance_mapping():
    inst = random_instance(M=7, N=3, seed=11)
    pre = preprocess(inst)
    R = reduced_instance(inst, pre)
    assert R.M == len(pre.candidates)
    for k, j in enumerate(pre.candidates, start=1):
        assert R.d[0][k] == inst.d[0][j]
        for i in range(inst.N):
            assert R.Q[i][k] == min(inst.Q[i][j], inst.q[i])


CASES = (
    [dict(metric=True, symmetric=True, seed=s) for s in range(8)]
    + [dict(metric=True, symmetric=False, seed=100 + s) for s in range(5)]
    + [dict(metric=False, symmetric=True, seed=200 + s) for s in range(5)]
    + [dict(metric=False, symmetric=False, seed=300 + s) for s in range(5)]
    + [dict(metric=True, symmetric=True, scarce=True, seed=400 + s) for s in range(5)]
)


@pytest.mark.parametrize("case", CASES, ids=lambda c: "-".join(f"{k}={v}" for k, v in c.items()))
@pytest.mark.parametrize("method", SOLVERS)
def test_matches_brute_force(method, case):
    inst = random_instance(M=6, N=3, **case)
    best, _ = brute_force(inst)
    res = SOLVERS[method](inst, time_limit_s=30)
    assert res.status == "OPTIMAL"
    assert check_route(inst, res.route) == []
    assert res.obj == route_cost(inst, res.route) == best
    assert res.lower_bound is not None and res.lower_bound <= best + 1e-6
    if res.lp_bound is not None:
        assert res.lp_bound <= best + 1e-6


@pytest.mark.parametrize("seed", range(3))
def test_improved_lp_bound_at_least_base(seed):
    """Cận LP của mô hình cải tiến (có GSEC) không yếu hơn cận LP của MTZ."""
    inst = random_instance(M=12, N=4, seed=500 + seed)
    base = solve_base(inst, time_limit_s=30)
    imp = solve_improved(inst, time_limit_s=30)
    assert base.obj == imp.obj
    assert imp.lp_bound >= base.lp_bound - 1e-6


def test_highs_backend():
    inst = random_instance(M=6, N=3, seed=7)
    best, _ = brute_force(inst)
    assert solve_improved(inst, solver_name="HIGHS", time_limit_s=30).obj == best


@pytest.mark.parametrize("method", SOLVERS)
def test_official_sample(method):
    """Instance mẫu của đề bài (N = 6, M = 5), tối ưu 42 đã kiểm chứng bằng brute-force."""
    inst = read_instance(Path(__file__).parent.parent / "milp" / "examples" / "sample.txt")
    assert brute_force(inst)[0] == 42
    res = SOLVERS[method](inst, time_limit_s=20)
    assert res.status == "OPTIMAL" and res.obj == 42
    assert check_route(inst, res.route) == []
