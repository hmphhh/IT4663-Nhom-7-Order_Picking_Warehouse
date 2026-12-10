# Order Picking Route in Warehouse

- **Học phần:** IT4663 — Tối ưu lập kế hoạch
- **Nhóm:** Nhóm 7

---

## 1. Phát biểu Bài toán

- **Cửa kho:** Đỉnh `0`, là điểm xuất phát và quay về của lộ trình.
- **Kệ hàng và sản phẩm:** $M$ kệ hàng $1, \dots, M$ với $1 \le M \le 1000$ và $N$ loại sản phẩm $1, \dots, N$ với $1 \le N \le 50$.
- **Tồn kho và nhu cầu:** $Q[i][j] \ge 0$ là số lượng sản phẩm $i$ trên kệ $j$; $q[i] \ge 0$ là tổng số lượng sản phẩm $i$ cần thu gom.
- **Ma trận khoảng cách:** $d(u, v) \ge 0$ là khoảng cách di chuyển từ điểm $u$ đến điểm $v$ với $0 \le u, v \le M$.

Trên dãy kệ phân biệt $x = (x_1, x_2, \dots, x_K)$ với $x_k \in \{1, \dots, M\}$ và mỗi kệ ghé thăm tối đa 1 lần:

$$\sum_{k=1}^{K} Q[i][x_k] \ge q[i], \quad \forall i = 1, \dots, N$$

**Hàm mục tiêu:**

$$\min \; \text{cost}(x) = d(0, x_1) + \sum_{k=1}^{K-1} d(x_k, x_{k+1}) + d(x_K, 0)$$

### Input

- Dòng 1: $N$ và $M$ với $1 \le N \le 50$, $1 \le M \le 1000$.
- Dòng $1 + i$ với $i = 1, \dots, N$: Hàng thứ $i$ của ma trận $Q$.
- Dòng $N + 2 + u$ với $u = 0, \dots, M$: Hàng thứ $u$ của ma trận $d$.
- Dòng $N + M + 3$: $q[1], \dots, q[N]$.

### Output

- Dòng 1: Số kệ được ghé thăm $K$.
- Dòng 2: Thứ tự các kệ ghé thăm $x_1, \dots, x_K$, không gồm `0`.

---

## 2. Kiến trúc Thuật toán

### 2.1. Tiền xử lý và Phương pháp Chính xác

1. **Tiền xử lý rút gọn không gian:** Cắt trần $Q'[i][j] = \min(Q[i][j], q[i])$, cố định kệ bắt buộc (điều kiện này luôn hội tụ sau 1 vòng) và chỉ loại kệ vô dụng khi kệ đó không phải đường tắt, nên vẫn chính xác khi $d$ không thỏa bất đẳng thức tam giác.
2. **MILP cơ sở và cải tiến:** Cài đặt bằng Python OR-Tools SCIP/HiGHS; so sánh MTZ cơ sở với mô hình cải tiến (tiền xử lý, bỏ biến $t_j$, mặt phẳng cắt GSEC ở nút gốc và vòng cắt chu trình con lặp) và biến thể giữ MTZ. Chi tiết: `python/milp/README.md`.
3. **CP-SAT:** Cài đặt bằng OR-Tools CP-SAT với ràng buộc toàn cục `AddCircuit`, gắn cung tự lặp cho kệ không thăm và truyền nghiệm khởi tạo qua `AddHint`.

### 2.2. Heuristic và Hybrid Local Search

1. **Two-Stage Greedy:** Pha 1 chọn tập kệ đủ nhu cầu theo Set Multi-Cover, pha 2 dựng lộ trình Nearest Neighbor rồi cải thiện bằng `2-opt`.
2. **Joint Single-Stage Greedy:** Chọn đồng thời cặp kệ $j$ và vị trí chèn $p$ tối thiểu hóa tỷ số $\Delta\text{dist}(j, p) / \text{WeightedUsefulCoverage}(j)$ với trọng số ưu tiên sản phẩm khan hiếm.
3. **Hybrid Local Search:** Khai thác tuần tự các lân cận trên tập kệ gồm `Drop-Redundant`, `1-for-1 Shelf Swap` và trên lộ trình gồm `2-opt`, `Relocate` với cập nhật Delta $O(1)$.

### 2.3. Coverage-Aware ALNS

- **3 toán tử Destroy:** `Random Removal`, `Worst-Detour Removal` và `Segment Removal`.
- **2 toán tử Repair:** `Coverage-Aware Cheapest Insertion` và `Bottleneck-First Insertion`.
- **Cơ chế thích nghi và chấp nhận:** Cập nhật trọng số toán tử theo từng segment, tiêu chuẩn chấp nhận kiểu Simulated Annealing và hậu tối ưu bằng Hybrid Local Search sau bước repair.

---

## 3. Cấu trúc Thư mục

```text
IT4663-Nhom-7-Order_Picking_Warehouse/
├── README.md
├── data/                 # Bộ dữ liệu thử nghiệm theo 3 kịch bản kho hàng
├── requirements.txt      # Thư viện Python: ortools, numpy, pytest
├── python/               # Chạy lệnh trong thư mục này: python -m milp ..., python -m preprocess ...
│   ├── common/           # Đọc/ghi instance và nghiệm, tính quãng đường (dùng chung)
│   ├── preprocess/       # Tiền xử lý rút gọn không gian kệ và lan truyền kệ bắt buộc
│   ├── milp/             # Mô hình MILP cơ sở MTZ và MILP cải tiến cắt chu trình con
│   ├── cpsat/            # Mô hình OR-Tools CP-SAT AddCircuit và brute-force kiểm chứng
│   ├── benchmark/        # Bộ sinh test, trình kiểm tra hợp lệ và script benchmark CSV
│   └── tests/            # Unit test Python (pytest python -q từ gốc repo)
├── cpp/
│   ├── include/          # Header dùng chung: core.hpp, alns.hpp
│   └── src/              # C++17: Greedy, Hybrid Local Search, Coverage-Aware ALNS, Ablation
└── results/              # Kết quả CSV, log hội tụ và biểu đồ thực nghiệm
```
