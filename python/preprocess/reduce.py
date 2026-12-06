"""Tiền xử lý rút gọn chính xác (Novelty 1 trong proposal).

Ba bước, lặp đến điểm bất động:
    1. Cắt trần Q'[i][j] = min(Q[i][j], r[i]) với r là nhu cầu còn lại.
    2. Kệ bắt buộc: nếu sum_{k tự do, k != j} Q'[i][k] < r[i] với một sản phẩm i nào đó
       thì mọi nghiệm khả thi đều phải thăm j -> cố định y_j = 1, trừ phần hàng của j
       khỏi nhu cầu còn lại và lặp lại.
    3. Kệ vô dụng: kệ tự do không đóng góp cho sản phẩm nào còn thiếu (Q'[i][j] = 0
       với mọi i) chỉ bị loại khi nó KHÔNG phải đường tắt, tức là
       d(u, v) <= d(u, w) + d(w, v) với mọi u, v. Nếu ma trận d không thỏa bất đẳng
       thức tam giác, đi vòng qua một kệ vô dụng có thể làm tour ngắn hơn, nên loại kệ
       đó sẽ làm mất nghiệm tối ưu. Kiểm tra này làm cho bước 3 chính xác với mọi d.

Bước 2 luôn chính xác (chỉ dựa trên tính khả thi phủ hàng). Lưu ý: vòng lặp của bước 2
luôn dừng sau đúng 1 vòng. Gọi F là tập kệ đã cố định và r[i] = q[i] - sum_{k ∈ F} Q[i][k].
Với kệ tự do j:
    sum_{k tự do, k != j} Q[i][k] < r[i]   <=>   sum_{k != j} Q[i][k] < q[i]
(cộng sum_{k ∈ F} Q[i][k] vào hai vế), nên điều kiện bắt buộc của j không phụ thuộc vào
các kệ đã cố định trước đó. Cắt trần min(Q, r) cũng không đổi kết quả: nếu có kệ k != j
với Q[i][k] >= r[i] thì cả hai vế đều nói j không bắt buộc. Vòng lặp được giữ lại để
an toàn nếu sau này bổ sung quy tắc rút gọn khác (ví dụ loại kệ bị trội). Bước 3 chính xác nhờ
kiểm tra đường tắt: lấy một tour tối ưu bất kỳ, lần lượt bỏ các kệ vô dụng đã bị loại
ra khỏi tour; mỗi lần bỏ, quãng đường không tăng và lượng hàng vẫn đủ.
"""

from __future__ import annotations

import json
from dataclasses import asdict, dataclass
from typing import List

import numpy as np

from common.instance import Instance


@dataclass
class PreprocessResult:
    candidates: List[int]  # kệ giữ lại (số hiệu gốc, tăng dần), gồm cả kệ bắt buộc
    mandatory: List[int]  # kệ bắt buộc (tập con của candidates)
    removed: List[int]  # kệ bị loại vì vô dụng và không phải đường tắt
    kept_useless: List[int]  # kệ vô dụng nhưng là đường tắt nên phải giữ
    rounds: int  # số vòng lặp lan truyền kệ bắt buộc
    infeasible: bool  # tổng tồn kho không đủ nhu cầu

    def to_json(self) -> str:
        return json.dumps(asdict(self), ensure_ascii=False)


def _shortcut_free(dd: np.ndarray, w: int) -> bool:
    """True nếu không có cặp (u, v) nào mà đi u -> w -> v ngắn hơn đi thẳng u -> v."""
    via = dd[:, w][:, None] + dd[w, :][None, :]
    return bool((via >= dd).all())


def preprocess(inst: Instance, remove_useless: bool = True) -> PreprocessResult:
    N, M, Q, q = inst.N, inst.M, inst.Q, inst.q

    free = set(range(1, M + 1))
    mandatory: List[int] = []
    r = list(q)  # nhu cầu còn lại sau khi trừ phần của kệ bắt buộc

    total0 = [inst.total_stock(i) for i in range(N)]
    if any(total0[i] < q[i] for i in range(N)):
        return PreprocessResult(
            candidates=sorted(free), mandatory=[], removed=[], kept_useless=[],
            rounds=0, infeasible=True,
        )

    rounds = 0
    while True:
        active = [i for i in range(N) if r[i] > 0]
        if not active:
            break
        tot = {i: sum(min(Q[i][k], r[i]) for k in free) for i in active}
        new = [
            j for j in sorted(free)
            if any(tot[i] - min(Q[i][j], r[i]) < r[i] for i in active)
        ]
        if not new:
            break
        rounds += 1
        for j in new:
            free.discard(j)
            mandatory.append(j)
        for i in range(N):
            r[i] = max(0, q[i] - sum(Q[i][j] for j in mandatory))

    removed: List[int] = []
    kept_useless: List[int] = []
    # Khi mọi q = 0, mọi kệ đều vô dụng nhưng nghiệm vẫn phải có K >= 1:
    # trường hợp suy biến này giữ nguyên tất cả kệ cho mô hình tự chọn.
    if remove_useless and any(v > 0 for v in q):
        useless = [
            j for j in sorted(free)
            if all(min(Q[i][j], r[i]) == 0 for i in range(N))
        ]
        if useless:
            dd = np.array(inst.d, dtype=np.int64)
            np.fill_diagonal(dd, 0)
            for w in useless:
                if _shortcut_free(dd, w):
                    removed.append(w)
                    free.discard(w)
                else:
                    kept_useless.append(w)

    candidates = sorted(free | set(mandatory))
    return PreprocessResult(
        candidates=candidates,
        mandatory=sorted(mandatory),
        removed=removed,
        kept_useless=kept_useless,
        rounds=rounds,
        infeasible=False,
    )


def reduced_instance(inst: Instance, pre: PreprocessResult) -> Instance:
    """Instance chỉ gồm các kệ giữ lại, Q cắt trần theo q gốc; kệ thứ k (1-based)
    của instance rút gọn ứng với kệ gốc pre.candidates[k-1]."""
    cand = pre.candidates
    nodes = [0] + cand
    Q = [[0] + [min(inst.Q[i][j], inst.q[i]) for j in cand] for i in range(inst.N)]
    d = [[inst.d[u][v] for v in nodes] for u in nodes]
    return Instance(N=inst.N, M=len(cand), Q=Q, d=d, q=list(inst.q), name=inst.name + "_reduced")
