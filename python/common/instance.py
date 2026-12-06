"""Đọc/ghi instance và nghiệm, tính quãng đường, kiểm tra nghiệm hợp lệ.

Quy ước chỉ số:
    - Điểm 0 là cửa kho, kệ j nằm tại điểm j với j = 1..M.
    - Q[i][j] với i = 0..N-1 (sản phẩm) và j = 1..M (kệ); cột 0 của Q luôn bằng 0
      để có thể đánh chỉ số kệ trực tiếp theo số hiệu gốc.
    - d[u][v] với u, v = 0..M.
"""

from __future__ import annotations

from dataclasses import dataclass, field
from pathlib import Path
from typing import Iterable, List, Sequence, TextIO


@dataclass
class Instance:
    N: int
    M: int
    Q: List[List[int]]  # N hàng, M+1 cột (cột 0 = 0)
    d: List[List[int]]  # (M+1) x (M+1)
    q: List[int]  # N phần tử
    name: str = field(default="")

    def total_stock(self, i: int) -> int:
        return sum(self.Q[i][1:])

    def is_feasible_instance(self) -> bool:
        return all(self.total_stock(i) >= self.q[i] for i in range(self.N))


def parse_instance(text: str, name: str = "") -> Instance:
    """Đọc instance theo định dạng đề bài, chỉ dựa vào thứ tự token (bỏ qua xuống dòng)."""
    tok = text.split()
    pos = 0

    def nxt() -> int:
        nonlocal pos
        if pos >= len(tok):
            raise ValueError("Input thiếu dữ liệu")
        v = int(tok[pos])
        pos += 1
        return v

    N, M = nxt(), nxt()
    if N < 1 or M < 1:
        raise ValueError(f"N, M phải >= 1 (nhận N={N}, M={M})")
    Q = [[0] + [nxt() for _ in range(M)] for _ in range(N)]
    d = [[nxt() for _ in range(M + 1)] for _ in range(M + 1)]
    q = [nxt() for _ in range(N)]
    if pos != len(tok):
        raise ValueError(f"Input thừa {len(tok) - pos} token")
    for row in Q:
        if any(v < 0 for v in row):
            raise ValueError("Q chứa số âm")
    if any(v < 0 for row in d for v in row) or any(v < 0 for v in q):
        raise ValueError("d hoặc q chứa số âm")
    return Instance(N=N, M=M, Q=Q, d=d, q=q, name=name)


def read_instance(path: str | Path) -> Instance:
    path = Path(path)
    return parse_instance(path.read_text(), name=path.stem)


def format_instance(inst: Instance) -> str:
    lines = [f"{inst.N} {inst.M}"]
    lines += [" ".join(map(str, row[1:])) for row in inst.Q]
    lines += [" ".join(map(str, row)) for row in inst.d]
    lines.append(" ".join(map(str, inst.q)))
    return "\n".join(lines) + "\n"


def write_instance(inst: Instance, out: TextIO) -> None:
    out.write(format_instance(inst))


def format_solution(route: Sequence[int]) -> str:
    return f"{len(route)}\n{' '.join(map(str, route))}\n"


def parse_solution(text: str) -> List[int]:
    tok = text.split()
    if not tok:
        raise ValueError("Output rỗng")
    K = int(tok[0])
    route = [int(t) for t in tok[1:]]
    if len(route) != K:
        raise ValueError(f"K={K} nhưng có {len(route)} kệ")
    return route


def route_cost(inst: Instance, route: Sequence[int]) -> int:
    """Tổng quãng đường 0 -> x1 -> ... -> xK -> 0."""
    if not route:
        return 0
    cost = inst.d[0][route[0]] + inst.d[route[-1]][0]
    for a, b in zip(route, route[1:]):
        cost += inst.d[a][b]
    return cost


def check_route(inst: Instance, route: Sequence[int]) -> List[str]:
    """Trả về danh sách lỗi; rỗng nghĩa là nghiệm hợp lệ.

    Đây là kiểm tra nội bộ dùng chung cho các module Python; trình kiểm tra độc lập
    của nhóm nằm trong python/benchmark/.
    """
    errors: List[str] = []
    if not 1 <= len(route) <= inst.M:
        errors.append(f"K={len(route)} nằm ngoài [1, {inst.M}]")
    bad = [x for x in route if not 1 <= x <= inst.M]
    if bad:
        errors.append(f"Kệ ngoài phạm vi: {bad[:10]}")
    if len(set(route)) != len(route):
        errors.append("Có kệ được thăm nhiều hơn 1 lần")
    if not bad:
        for i in range(inst.N):
            got = sum(inst.Q[i][x] for x in route)
            if got < inst.q[i]:
                errors.append(f"Sản phẩm {i + 1}: lấy được {got} < q={inst.q[i]}")
    return errors


def covered_amounts(inst: Instance, shelves: Iterable[int]) -> List[int]:
    shelves = list(shelves)
    return [sum(inst.Q[i][j] for j in shelves) for i in range(inst.N)]
