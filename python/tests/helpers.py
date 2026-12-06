"""Sinh instance ngẫu nhiên và brute-force, CHỈ dùng cho unit test của bộ giải Exact.

Bộ sinh test chính thức và brute-force kiểm chứng của nhóm thuộc phần hạ tầng dữ liệu;
các hàm ở đây chỉ đủ để kiểm tra mô hình trên instance rất nhỏ.
"""

from __future__ import annotations

import itertools
import random
from typing import List, Optional, Tuple

from common.instance import Instance, route_cost


def random_instance(
    M: int,
    N: int,
    seed: int,
    metric: bool = True,
    symmetric: bool = True,
    density: float = 0.4,
    scarce: bool = False,
    max_q: int = 5,
) -> Instance:
    rng = random.Random(seed)
    Q = [[0] + [rng.randint(1, max_q) if rng.random() < density else 0 for _ in range(M)]
         for _ in range(N)]
    for i in range(N):  # mỗi sản phẩm có ở ít nhất 1 kệ
        if sum(Q[i]) == 0:
            Q[i][rng.randint(1, M)] = rng.randint(1, max_q)
    if metric:
        pts = [(rng.randint(0, 20), rng.randint(0, 20)) for _ in range(M + 1)]
        d = [[abs(a[0] - b[0]) + abs(a[1] - b[1]) for b in pts] for a in pts]
        if not symmetric:  # lối đi một chiều: cộng thêm phạt theo hướng, vẫn thỏa tam giác
            h = [rng.randint(0, 6) for _ in range(M + 1)]
            d = [[d[u][v] + max(0, h[v] - h[u]) if u != v else 0 for v in range(M + 1)]
                 for u in range(M + 1)]
    else:
        d = [[0 if u == v else rng.randint(1, 30) for v in range(M + 1)] for u in range(M + 1)]
        if symmetric:
            for u in range(M + 1):
                for v in range(u):
                    d[u][v] = d[v][u]
    total = [sum(row) for row in Q]
    if scarce:
        q = [max(0, t - rng.randint(0, 2)) for t in total]
    else:
        q = [rng.randint(0, max(0, t // 2)) for t in total]
    return Instance(N=N, M=M, Q=Q, d=d, q=q, name=f"rand_M{M}_N{N}_s{seed}")


def brute_force(inst: Instance) -> Tuple[Optional[int], List[int]]:
    """Tối ưu bằng vét cạn: mọi tập kệ đủ hàng, mọi hoán vị. Dùng cho M <= 7."""
    best, best_route = None, []
    shelves = range(1, inst.M + 1)
    for K in range(1, inst.M + 1):
        for subset in itertools.combinations(shelves, K):
            if any(sum(inst.Q[i][j] for j in subset) < inst.q[i] for i in range(inst.N)):
                continue
            for perm in itertools.permutations(subset):
                c = route_cost(inst, perm)
                if best is None or c < best:
                    best, best_route = c, list(perm)
    return best, best_route
