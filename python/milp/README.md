# Bộ giải chính xác (Exact MILP) — Order Picking Route

Phần việc của **Trần Tuấn Hoàng** trong bài tập lớn IT4663, nhóm 7. Phần này nằm ở 3 thư mục trong `python/`:

- **Tiền xử lý rút gọn chính xác** (`python/preprocess/`): bản Python chuẩn. Bản port C++ `preprocess()` trong `core.hpp` đối chiếu kết quả với bản này.
- **MILP cơ sở** theo mô hình MTZ (`python/milp/`).
- **MILP cải tiến**, gồm 2 biến thể `improved` và `improved_mtz`.
- **Cận dưới** (LP relaxation và cận tốt nhất của bộ giải) để tính %Gap cho cả nhóm.
- CLI giải 1 instance hoặc chạy benchmark, xuất CSV theo schema chung.
- **Đọc/ghi instance và nghiệm** (`python/common/`): dùng chung cho mọi module Python của nhóm.

Tất cả viết bằng Python 3.10+ và OR-Tools (`pywraplp`, các bộ giải SCIP / HiGHS / CBC / GLOP).

---

## 1. Cài đặt

```bash
python3 -m venv .venv
source .venv/bin/activate
pip install -r requirements.txt   # requirements.txt ở thư mục gốc repo
```

## 2. Cách dùng

Các lệnh chạy **trong thư mục `python/`** (hoặc từ gốc repo với `PYTHONPATH=python`).

```bash
cd python

# Giải 1 instance; nghiệm in ra stdout đúng định dạng đề bài, thống kê in ra stderr
python -m milp solve milp/examples/sample.txt
python -m milp solve INPUT.txt --method base --solver SCIP --time-limit 60 --out sol.txt

# Tiền xử lý: in thống kê, ghi instance rút gọn và ánh xạ kệ (JSON)
python -m preprocess INPUT.txt --out-instance reduced.txt --out-map map.json

# Benchmark nhiều instance, nối kết quả vào CSV
python -m milp bench ../data/*.txt --methods base,improved,improved_mtz \
    --time-limit 60 --scenario dense --csv ../results/exact.csv
```

| Tham số | Ý nghĩa |
| :--- | :--- |
| `--method` | `base`: MILP cơ sở; `improved`: tiền xử lý + GSEC; `improved_mtz`: tiền xử lý + MTZ + GSEC ở nút gốc |
| `--solver` | `SCIP` (mặc định), `HIGHS`, `CBC` |
| `--time-limit` | Tổng thời gian (giây) cho cả quá trình: LP, vòng cắt, MILP |
| `--csv` | Nối kết quả vào file CSV theo schema chung của nhóm |

**Schema CSV:** `instance, scenario, M, N, method, config, seed, obj, lower_bound, gap_pct, time_s, status`

- `status` nhận một trong các giá trị:
  - `OPTIMAL`: đã chứng minh tối ưu.
  - `FEASIBLE`: có nghiệm nhưng hết giờ trước khi chứng minh tối ưu.
  - `NO_SOLUTION`: hết giờ mà chưa có nghiệm.
  - `INFEASIBLE`: instance vô nghiệm.
  - `ERROR`: lần chạy bị lỗi (chỉ có trong `bench`; lỗi in ra stderr, benchmark vẫn chạy tiếp).
- `gap_pct` = (obj − lower_bound) / obj × 100.
- Bộ giải Exact là tất định nên cột `seed` để trống.

**File ánh xạ của tiền xử lý** (`--out-map`) có các trường:

| Trường | Ý nghĩa |
| :--- | :--- |
| `candidates` | Kệ giữ lại, theo số hiệu gốc. Kệ thứ k của instance rút gọn là `candidates[k-1]`. |
| `mandatory` | Kệ bắt buộc phải ghé. |
| `removed` | Kệ bị loại. |
| `kept_useless` | Kệ vô dụng nhưng là đường tắt nên phải giữ. |
| `rounds` | Số vòng lặp lan truyền kệ bắt buộc. |
| `infeasible` | Instance vô nghiệm. |

Bản port C++ của tiền xử lý cần cho ra đúng `candidates` và `mandatory` như file này. Ánh xạ sang `PreprocessResult` trong `core.hpp`:

| JSON (Python) | `PreprocessResult` (C++) |
| :--- | :--- |
| `candidates[k-1]` | `reduced_to_orig[k]` |
| `mandatory` | `mandatory_orig` |
| `len(removed)` | `num_removed_shelves` |
| `rounds` | `num_propagation_rounds` |
| `not infeasible` | `feasible` |

Bản C++ cần thêm phép kiểm tra đường tắt khi loại kệ vô dụng (mục 4.2). `PreprocessResult` hiện chưa có trường tương ứng với `kept_useless`.

---

## 3. Cấu trúc mã nguồn

| File (trong `python/`) | Nội dung |
| :--- | :--- |
| `common/instance.py` | Đọc/ghi input và output, tính quãng đường, kiểm tra nghiệm hợp lệ |
| `preprocess/reduce.py` | Tiền xử lý rút gọn, tạo instance rút gọn |
| `preprocess/__main__.py` | CLI `python -m preprocess` |
| `milp/milp_base.py` | MILP cơ sở MTZ và LP relaxation của nó |
| `milp/milp_improved.py` | MILP cải tiến: GSEC, mặt phẳng cắt ở nút gốc, vòng lặp nguyên |
| `milp/warmstart.py` | Heuristic nhỏ để có nghiệm khởi tạo và để sửa nghiệm còn chu trình con. Không phải phần Heuristic/ALNS C++ của nhóm. |
| `milp/result.py` | `SolveResult`, đọc tour từ biến x, tách chu trình con |
| `milp/__main__.py` | CLI `python -m milp` |
| `milp/examples/sample.txt` | Instance mẫu của đề bài (N = 6, M = 5), tối ưu = 42 |
| `milp/examples/tiny.txt` | Instance 4 kệ, tối ưu chỉ ghé 1 kệ |
| `tests/` | Unit test (pytest), brute-force và bộ sinh instance nhỏ dành riêng cho test |
| `conftest.py` | Để pytest thêm `python/` vào `sys.path` |

---

## 4. Mô hình

Ký hiệu:

- Đỉnh $0$ là cửa kho, các kệ là $1..M$.
- $V = \{0, \dots, M\}$ là tập mọi đỉnh.
- $A = \{(u,v) : u \ne v \in V\}$ là tập mọi cung.

### 4.1 MILP cơ sở (`base`)

**Biến:**

- $y_j \in \{0,1\}$: kệ $j$ được ghé.
- $x_{uv} \in \{0,1\}$: đi thẳng từ $u$ sang $v$.
- $t_j \in [1, M]$: thứ tự ghé, dùng để khử chu trình con.
- Quy ước $y_0 = 1$.

**Bài toán:**

$$\min \sum_{(u,v) \in A} d(u,v)\, x_{uv}$$

với các ràng buộc

| # | Ràng buộc | Phạm vi |
| :-: | :--- | :--- |
| (1) | $\sum_{v} x_{uv} = y_u$ và $\sum_{v} x_{vu} = y_u$ | mọi $u \in V$ |
| (2) | $\sum_{j} Q[i][j]\, y_j \ge q[i]$ | mọi sản phẩm $i$ |
| (3) | $t_u - t_v + M x_{uv} \le M - 1$ | mọi $u \ne v \in \{1..M\}$ |
| (4) | $\sum_j y_j \ge 1$ | |

Ràng buộc (4) đến từ yêu cầu $K \ge 1$ của đề bài. Nó chỉ có tác dụng khi mọi $q[i] = 0$; thiếu nó, mô hình sẽ trả tour rỗng.

**Kích thước mô hình:** $O(M^2)$ biến và $O(M^2)$ ràng buộc. Với $M = 200$ đã có khoảng 40 000 biến. Ở $M \ge 500$ chỉ riêng việc dựng mô hình trong Python đã không khả thi, vì vậy Exact chỉ dùng cho nhóm test nhỏ và vừa ($M \le 200$).

**LP relaxation:** nới $x, y$ thành biến liên tục trong $[0,1]$ rồi giải bằng GLOP, cho cận dưới `lp_bound`.

### 4.2 Tiền xử lý rút gọn (`preprocess/reduce.py`)

1. **Cắt trần:** thay $Q[i][j]$ bằng $Q'[i][j] = \min(Q[i][j], q[i])$. Tập nghiệm khả thi không đổi.
2. **Kệ bắt buộc:** kệ $j$ bắt buộc nếu tồn tại sản phẩm $i$ sao cho $\sum_{k \ne j} Q[i][k] < q[i]$. Khi đó cố định $y_j = 1$. Bước này luôn chính xác.
   - Proposal mô tả bước này là "lan truyền đến điểm bất động". Thực tế **vòng lặp luôn dừng sau đúng 1 vòng.**
   - Chứng minh: gọi $F$ là tập kệ đã cố định và $r[i] = q[i] - \sum_{k \in F} Q[i][k]$. Với kệ tự do $j$, cộng $\sum_{k \in F} Q[i][k]$ vào hai vế cho thấy $\sum_{k \text{ tự do}, k \ne j} Q[i][k] < r[i] \iff \sum_{k \ne j} Q[i][k] < q[i]$. Vậy điều kiện bắt buộc của $j$ không phụ thuộc vào các kệ đã cố định trước.
   - Đã kiểm tra thực nghiệm trên 6 000 instance ngẫu nhiên: số vòng tối đa là 1.
   - Khi viết báo cáo nên trình bày bước này là "một lượt kiểm tra" thay vì "lan truyền".
3. **Loại kệ vô dụng:** kệ không chứa sản phẩm nào còn thiếu chỉ bị loại khi nó **không phải đường tắt**, tức là với mọi $u, v$:

$$d(u,v) \le d(u,w) + d(w,v)$$

   - Đề bài không bảo đảm $d$ thỏa bất đẳng thức tam giác. Nếu $d$ không thỏa, đi vòng qua một kệ vô dụng có thể làm tour ngắn hơn, và loại kệ đó sẽ làm mất nghiệm tối ưu.
   - Test `test_preprocess_removes_useless_only_when_not_shortcut` có một ví dụ như vậy: tour tốt nhất là 13 nhờ đi tắt qua kệ vô dụng; nếu loại kệ đó, tour tốt nhất là 21.
   - Chi phí kiểm tra là $O(M^2)$ cho mỗi kệ vô dụng, tính bằng numpy.
4. **Trường hợp suy biến:** nếu mọi $q[i] = 0$ thì không loại kệ nào, vì vẫn phải ghé ít nhất 1 kệ.

### 4.3 MILP cải tiến (`improved`)

Mô hình chạy trên instance rút gọn, với $y_j = 1$ cố định cho kệ bắt buộc và $Q$ đã cắt trần. Các thay đổi so với MILP cơ sở:

- **Bỏ biến MTZ $t_j$.** Chu trình con bị loại bằng **GSEC tổng quát**:

$$\sum_{i,j \in S} x_{ij} \le \sum_{i \in S} y_i - y_k, \qquad S \subseteq \{1..n\},\ k \in S$$

  hoặc dạng lát cắt tương đương (dưới ràng buộc bậc):

$$\sum_{i \in S,\ j \notin S} x_{ij} \ge y_k$$

  Mỗi lát cắt được thêm theo dạng có ít số hạng hơn.
- **GSEC với $|S| = 2$ thêm ngay từ đầu:** $x_{uv} + x_{vu} \le y_u$ và $x_{uv} + x_{vu} \le y_v$, **chỉ với $u, v$ là kệ**. Không áp cho điểm $0$, vì tour $0 \to j \to 0$ cần đồng thời $x_{0j} = x_{j0} = 1$. Test `test_single_shelf_tour` kiểm tra đúng trường hợp này.
- **Mặt phẳng cắt ở nút gốc** (slide IP: Cutting plane):
  - Giải LP relaxation bằng GLOP.
  - Với mỗi kệ $k$ có $y_k > 0$, tính luồng cực đại từ $k$ về $0$ trên đồ thị với dung lượng $x^*$. Nếu luồng nhỏ hơn $y_k$, lát cắt nhỏ nhất cho tập $S$ có GSEC bị vi phạm.
  - Thêm các GSEC đó vào và giải lại, tối đa 50 vòng hoặc 25% thời gian.
  - Giá trị LP cuối cùng là `lp_bound` của mô hình cải tiến, luôn không nhỏ hơn cận LP của MTZ (có test kiểm tra).
- **Vòng lặp nguyên** (slide IP tr.58–59):
  1. Giải MILP.
  2. Tìm chu trình con không chứa $0$ trong nghiệm.
  3. Thêm GSEC cho mọi $k \in S$ rồi giải lại, đến khi nghiệm không còn chu trình con.
  - Mỗi mô hình trung gian là nới lỏng của bài toán gốc, nên cận của nó là cận dưới hợp lệ.
- **Nghiệm khởi tạo:** nghiệm tham lam (chèn rẻ nhất theo tỷ số chi phí / lượng hàng hữu ích, bỏ kệ dư thừa, Relocate) dùng làm hint và cận trên ban đầu.
  - Nếu hết giờ khi nghiệm còn chu trình con, dựng lại tour qua đúng tập kệ đó để luôn trả được nghiệm khả thi.
  - Vì $d$ nguyên, nếu $\lceil \text{cận dưới} \rceil \ge$ giá trị nghiệm thì nghiệm đã tối ưu.

**Ràng buộc không thêm:** $x_{uv} \le y_u$ và $x_{uv} \le y_v$ (có trong bảng phân công) **không được thêm**, vì chúng suy ra trực tiếp từ ràng buộc bậc $\sum_v x_{uv} = y_u$ với $x \ge 0$, kể cả ở LP relaxation, nên không làm mô hình chặt hơn.

### 4.4 Biến thể `improved_mtz`

Giống `improved`, nhưng **giữ thêm MTZ** trên instance rút gọn. GSEC chỉ dùng như mặt phẳng cắt ở nút gốc, và MILP chỉ giải 1 lần.

Lý do có biến thể này: trên kho dày, tiền xử lý không loại được kệ nào, và vòng lặp nguyên của `improved` phải giải lại MILP từ đầu nhiều lần. `pywraplp` không hỗ trợ lazy constraint callback, nên không thể thêm GSEC ngay trong cây Branch-and-Bound. Xem kết quả ở mục 6.

---

## 5. Kiểm thử

```bash
python -m pytest python -q        # chạy từ gốc repo
```

105 test, mất khoảng 15 giây, gồm:

- **Đọc/ghi và kiểm tra nghiệm:** đọc/ghi I/O, tính quãng đường, phát hiện kệ lặp và thiếu hàng.
- **Trường hợp biên** cho cả 3 phương pháp:
  - tour chỉ 1 kệ (hồi quy lỗi $x_{0j} + x_{j0} \le 1$);
  - mọi $q = 0$;
  - instance vô nghiệm.
- **Tiền xử lý:**
  - kệ bắt buộc;
  - chỉ loại kệ vô dụng khi không phải đường tắt;
  - ánh xạ chỉ số của instance rút gọn.
- **So với brute-force** trên 28 instance $M = 6$ thuộc nhiều loại: $d$ metric đối xứng, metric bất đối xứng (lối đi một chiều), không metric, và nhu cầu khan hiếm. Cả 3 phương pháp đều phải cho đúng giá trị tối ưu, và cận dưới cùng cận LP không được vượt quá giá trị tối ưu.
- **Instance mẫu của đề bài:** cả 3 phương pháp đều ra tối ưu 42, khớp với brute-force.
- **So sánh cận LP:** cận LP của `improved` không nhỏ hơn cận LP của `base`.
- **Chạy với HiGHS.**

`tests/helpers.py` có bộ sinh instance nhỏ và brute-force chỉ dùng cho unit test. Bộ sinh dữ liệu và brute-force chính thức của nhóm thuộc phần hạ tầng dữ liệu.

---

## 6. Kết quả chạy thử sơ bộ

> **Lưu ý:** bảng dưới chạy trên **bộ instance tạm** do một script sinh tạm tạo ra (kho dạng lưới lối đi, khoảng cách theo lối đi), **không phải bộ dữ liệu chính thức của nhóm**. Bảng chỉ dùng để chọn cấu hình. Số liệu Chương 4 phải chạy lại trên bộ dữ liệu chính thức bằng lệnh `bench`.
>
> Cấu hình: SCIP, giới hạn 60 s mỗi lần chạy, cùng một máy.

| Instance | N | M → M' | Tham lam | `base` | `improved` | `improved_mtz` |
| :--- | :-: | :-: | :-: | :--- | :--- | :--- |
| M20_sparse | 8 | 20 → 7 | 32 | **32 / 32.0 / 0.0% / 28.5s** | **32 / 32.0 / 0.0% / 0.0s** | **32 / 32.0 / 0.0% / 0.0s** |
| M20_dense | 8 | 20 → 20 | 24 | **20 / 20.0 / 0.0% / 14.7s** | **20 / 20.0 / 0.0% / 51.2s** | **20 / 20.0 / 0.0% / 14.0s** |
| M20_scarce | 8 | 20 → 8 | 32 | 32 / 30.0 / 6.2% / 60.0s | **32 / 32.0 / 0.0% / 0.0s** | **32 / 32.0 / 0.0% / 0.0s** |
| M50_sparse | 15 | 50 → 26 | 46 | 54 / 24.1 / 55.4% / 60.0s | **46 / 46.0 / 0.0% / 0.3s** | **46 / 46.0 / 0.0% / 0.3s** |
| M50_dense | 15 | 50 → 50 | 40 | 52 / 15.7 / 69.8% / 60.0s | 40 / 22.0 / 45.0% / 60.1s | 40 / 19.2 / 51.9% / 60.0s |
| M50_scarce | 15 | 50 → 28 | 84 | 84 / 57.0 / 32.1% / 60.0s | **80 / 80.0 / 0.0% / 8.9s** | 80 / 76.0 / 5.0% / 60.0s |
| M100_sparse | 25 | 100 → 75 | 90 | 124 / 33.0 / 73.4% / 60.0s | 90 / 58.0 / 35.6% / 60.0s | 90 / 47.2 / 47.6% / 60.0s |
| M100_dense | 25 | 100 → 100 | 52 | 72 / 20.9 / 71.0% / 60.0s | 52 / 28.8 / 44.6% / 60.0s | 52 / 28.1 / 45.9% / 60.0s |
| M100_scarce | 25 | 100 → 80 | 152 | — / 75.5 / — / 60.0s | 152 / 142.0 / 6.6% / 60.0s | 152 / 138.0 / 9.2% / 60.0s |
| M200_sparse | 40 | 200 → 168 | 184 | 208 / 28.3 / 86.4% / 60.1s | 184 / 48.3 / 73.7% / 60.0s | 184 / 46.8 / 74.5% / 60.0s |
| M200_dense | 40 | 200 → 200 | 148 | 162 / 43.5 / 73.1% / 60.1s | 148 / 44.7 / 69.8% / 60.1s | 148 / 44.4 / 70.0% / 60.1s |
| M200_scarce | 40 | 200 → 179 | 276 | — / 172.1 / — / 60.0s | 276 / 258.0 / 6.5% / 60.1s | 276 / 255.0 / 7.6% / 60.0s |

Mỗi ô ghi: giá trị nghiệm / cận dưới / %Gap / thời gian. Ô **in đậm** là đã chứng minh tối ưu. Cột *Tham lam* là giá trị nghiệm khởi tạo trong `milp/warmstart.py`. M' là số kệ còn lại sau tiền xử lý.

**Nhận xét:**

- **Kho thưa và kho khan hiếm, $M \le 50$:**
  - Tiền xử lý loại được 45–65% số kệ, và nhiều kệ còn lại là kệ bắt buộc.
  - `improved` chứng minh tối ưu trong dưới 10 s.
  - `base` hết 60 s với gap 6–55%, hoặc mất 28 s mới xong.
- **Kho dày:** tiền xử lý không loại được kệ nào.
  - Ở $M = 20$, `improved` chậm hơn `base` (51 s so với 15 s) vì phải giải lại MILP 11 lần. `improved_mtz` chỉ giải 1 lần nên nhanh ngang `base`.
  - Từ $M = 50$ trở lên, cả 3 phương pháp đều hết giờ. Hai bản cải tiến cho nghiệm tốt hơn `base` (40 so với 52 ở $M = 50$) và cận dưới chặt hơn.
- **$M \ge 100$, và $M = 50$ kho dày:** nghiệm của hai bản cải tiến **trùng đúng với nghiệm tham lam khởi tạo**. Trong 60 s, MILP không tìm được nghiệm nào tốt hơn. Phần hơn `base` ở quy mô này đến từ nghiệm khởi tạo và cận dưới chặt hơn, không phải từ việc MILP tìm ra nghiệm tốt hơn. Khi viết Chương 4 cần nói rõ điều này.
- **Kho khan hiếm, $M \ge 100$:** `base` không tìm được nghiệm khả thi nào trong 60 s. Bản cải tiến đạt gap khoảng 6.5% nhờ cố định 63 và 168 kệ bắt buộc.
- **So sánh `improved` với `improved_mtz`:**
  - `improved` cho cận dưới tốt hơn hoặc bằng ở mọi instance chưa giải xong.
  - Ở $M = 50$ kho khan hiếm, `improved` chứng minh tối ưu trong 8.9 s, còn `improved_mtz` hết 60 s.
  - `improved_mtz` chỉ hơn ở kho dày nhỏ.
  - Đề xuất: dùng `improved` làm phương pháp chính, và đưa `improved_mtz` vào báo cáo như một phân tích về ảnh hưởng của MTZ.

---

## 7. Lưu ý kỹ thuật

- **OR-Tools 9.15 + HiGHS:** gọi `SetHint` thì bị segfault. Vì vậy với HiGHS, `improved` không dùng hint, chỉ giữ nghiệm tham lam làm cận trên.
- **HiGHS in banner thẳng ra stdout** từ mã C++. CLI tạm chuyển file descriptor 1 sang stderr trong lúc giải, nên stdout chỉ chứa nghiệm đúng định dạng đề bài.
- **Thời gian giải lại:** `pywraplp` không có lazy constraint callback, nên vòng GSEC phải giải lại MILP mỗi lần thêm cắt. Muốn thêm GSEC trong lúc Branch-and-Bound (branch-and-cut thực sự) thì phải dùng thư viện khác như PySCIPOpt. Việc này nằm ngoài phạm vi proposal, vốn chỉ dùng OR-Tools.
- **Giới hạn quy mô:** Exact không chạy được với $M \ge 500$, vì mô hình có $O(M^2)$ biến (xem mục 4.1).
