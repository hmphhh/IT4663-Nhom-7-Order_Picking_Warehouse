"""Heuristic đơn giản phục vụ bộ giải Exact.

Không phải phần Heuristic/ALNS của nhóm (phần đó viết bằng C++). Module này chỉ để:
    - tạo nghiệm khởi tạo (hint) cho MILP, giúp bộ giải có cận trên sớm;
    - sửa nghiệm còn chu trình con thành tour khả thi khi hết giờ giữa vòng cắt.
Mọi phép tính chi phí đều theo cung có hướng nên đúng cả khi d bất đối xứng.
"""

from __future__ import annotations

from typing import Iterable, List, Sequence

from common.instance import Instance


def _best_insertion(d, route: Sequence[int], j: int):
    """Vị trí chèn rẻ nhất của j vào tour 0 -> route -> 0. Trả về (delta, pos)."""
    best, best_pos = None, 0
    prev = 0
    for pos in range(len(route) + 1):
        nxt = route[pos] if pos < len(route) else 0
        delta = d[prev][j] + d[j][nxt] - d[prev][nxt]
        if best is None or delta < best:
            best, best_pos = delta, pos
        prev = nxt
    return best, best_pos


def _relocate(inst: Instance, route: List[int]) -> List[int]:
    """Lặp phép Relocate (lấy 1 kệ ra, chèn vào vị trí tốt nhất) đến khi không cải thiện."""
    d = inst.d
    improved = True
    while improved and len(route) > 1:
        improved = False
        for idx in range(len(route)):
            j = route[idx]
            prev = route[idx - 1] if idx > 0 else 0
            nxt = route[idx + 1] if idx + 1 < len(route) else 0
            saving = d[prev][j] + d[j][nxt] - d[prev][nxt]
            rest = route[:idx] + route[idx + 1:]
            delta, pos = _best_insertion(d, rest, j)
            if delta < saving:
                route = rest[:pos] + [j] + rest[pos:]
                improved = True
                break
    return route


def build_route(inst: Instance, shelves: Iterable[int]) -> List[int]:
    """Dựng tour qua đúng tập kệ cho trước: cheapest insertion rồi Relocate."""
    route: List[int] = []
    pending = list(dict.fromkeys(shelves))
    while pending:
        best = None
        for j in pending:
            delta, pos = _best_insertion(inst.d, route, j)
            if best is None or delta < best[0]:
                best = (delta, pos, j)
        _, pos, j = best
        route.insert(pos, j)
        pending.remove(j)
    return _relocate(inst, route)


def greedy_route(inst: Instance, allowed: Iterable[int], fixed: Iterable[int] = ()) -> List[int]:
    """Nghiệm tham lam: bắt đầu từ các kệ bắt buộc, mỗi bước thêm kệ có tỷ số
    (chi phí chèn) / (lượng hàng hữu ích) nhỏ nhất, sau đó bỏ kệ dư thừa."""
    d, N, Q = inst.d, inst.N, inst.Q
    allowed = list(allowed)
    route = build_route(inst, fixed)
    fixed_set = set(fixed)
    need = [inst.q[i] - sum(Q[i][j] for j in route) for i in range(N)]
    pool = [j for j in allowed if j not in set(route)]

    while any(v > 0 for v in need):
        best = None
        for j in pool:
            useful = sum(min(Q[i][j], need[i]) for i in range(N) if need[i] > 0)
            if useful == 0:
                continue
            delta, pos = _best_insertion(d, route, j)
            ratio = (delta + 1e-9) / useful
            if best is None or ratio < best[0]:
                best = (ratio, pos, j)
        if best is None:
            raise ValueError("Không đủ hàng trong tập kệ được phép")
        _, pos, j = best
        route.insert(pos, j)
        pool.remove(j)
        for i in range(N):
            need[i] -= Q[i][j]

    if not route:  # mọi q = 0 nhưng vẫn phải thăm ít nhất 1 kệ
        j = min(allowed, key=lambda s: d[0][s] + d[s][0])
        return [j]

    # Drop-Redundant: bỏ kệ không bắt buộc nếu vẫn đủ hàng, ưu tiên kệ tiết kiệm nhiều nhất.
    have = [sum(Q[i][j] for j in route) for i in range(N)]
    changed = True
    while changed and len(route) > 1:
        changed = False
        best = None
        for idx, j in enumerate(route):
            if j in fixed_set:
                continue
            if any(have[i] - Q[i][j] < inst.q[i] for i in range(N)):
                continue
            prev = route[idx - 1] if idx > 0 else 0
            nxt = route[idx + 1] if idx + 1 < len(route) else 0
            saving = d[prev][j] + d[j][nxt] - d[prev][nxt]
            if best is None or saving > best[0]:
                best = (saving, idx)
        if best is not None and best[0] >= 0:
            j = route.pop(best[1])
            for i in range(N):
                have[i] -= Q[i][j]
            changed = True
    return _relocate(inst, route)

