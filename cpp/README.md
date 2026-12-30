# C++17 Heuristic, Local Search & ALNS Module (`cpp/`)

Thư mục này chứa toàn bộ mã nguồn C++17 của nhóm:
- **Part C (Nguyễn Quý Duy):** Thư viện lõi (`core.hpp`, `core.cpp`), tiền xử lý (`preprocess.cpp`), Two-Stage Greedy & Joint Single-Stage Greedy (`greedy.cpp`), Hybrid Local Search (`local_search.cpp`), Demo CLI (`main.cpp`) và unit tests (`tests/test_suite.cpp`).
- **Part D (Nguyễn Hoàng Gia):** Coverage-Aware ALNS (`alns.hpp`, `alns.cpp`), ALNS CLI (`alns_cli.cpp`) và unit tests (`tests/alns_test.cpp`).

Tất cả file thực thi được xuất vào thư mục `cpp/build/` (đã nằm trong `.gitignore`).

---

## 1. Biên dịch và kiểm thử

### Dùng `make` (Linux / macOS / MSYS2 / Git Bash)

| Target (`make -C cpp ...`) | Mô tả |
| :--- | :--- |
| `make -C cpp` (hoặc `all`) | Biên dịch tất cả binary bản thật vào `cpp/build/` (`warehouse_cli`, `test_suite`, và `alns_cli`, `alns_test` khi có `src/alns.cpp`). |
| `make -C cpp warehouse-cli` | Biên dịch Demo CLI của Part C (`cpp/build/warehouse_cli`). |
| `make -C cpp test-core` | Biên dịch và chạy bộ kiểm thử Part C (`cpp/build/test_suite`). |
| `make -C cpp alns-cli` | Biên dịch ALNS CLI (`cpp/build/alns_cli`) liên kết lõi thật của Part C. |
| `make -C cpp test-alns` | Biên dịch và chạy bộ kiểm thử ALNS (`cpp/build/alns_test`) liên kết lõi thật của Part C. |
| `make -C cpp alns-cli-mock` / `test-alns-mock` | Biên dịch/chạy ALNS với stub tạm (`tests/mock_core.cpp`, nếu có). |
| `make -C cpp test` | Chạy toàn bộ unit tests (`test-core` và `test-alns` nếu có). |
| `make -C cpp clean` | Xóa thư mục `cpp/build/`. |

### Dùng Windows PowerShell
```powershell
cd cpp
.\build.ps1
.\build\test_suite.exe
.\build\alns_test.exe   # nếu có Part D
```

---

## 2. Sử dụng `warehouse_cli` (Part C — Greedy & Hybrid Local Search)

```powershell
# So sánh cả 3 thuật toán ở chế độ chi tiết
.\build\warehouse_cli.exe --input ..\data\sample_slide.txt --method all --verbose

# Chạy từng thuật toán và ghi kết quả vào file CSV chuẩn 12 cột
.\build\warehouse_cli.exe --input ..\data\sample_slide.txt --method two_stage --csv ..\results\part_c.csv --scenario dense
.\build\warehouse_cli.exe --input ..\data\sample_slide.txt --method joint --csv ..\results\part_c.csv --scenario dense
.\build\warehouse_cli.exe --input ..\data\sample_slide.txt --method hybrid_ls --output out.txt

# Xuất metadata tiền xử lý để đối chiếu với python -m preprocess
.\build\warehouse_cli.exe --input ..\data\sample_slide.txt --dump-prep prep_meta.txt --verbose
```

| Cờ chính | Mặc định | Ý nghĩa |
| :--- | :--- | :--- |
| `--input <file>` | `stdin` | File dữ liệu đầu vào. |
| `--output <file>` (alias `--out`) | `stdout` | File xuất nghiệm 2 dòng chuẩn đề bài. |
| `--method <two_stage\|joint\|hybrid_ls\|all>` | `hybrid_ls` | Chọn thuật toán (cũng nhận `two-stage`, `hybrid-ls`). |
| `--no-preprocess` | tắt | Bỏ qua bước tiền xử lý (vẫn kiểm tra đủ hàng $\sum_j Q[i][j] \ge q[i]$). |
| `--no-shelf-moves` | tắt | Tắt `Drop-Redundant` & `1-for-1 Shelf Swap` trong Hybrid LS. |
| `--best-improvement` | tắt | Dùng Best Neighbor thay cho First Neighbor trong Hybrid LS. |
| `--dump-prep <file>` | — | Xuất ánh xạ kệ & danh sách kệ bắt buộc. |
| `--csv <path>` | — | Append kết quả vào CSV chuẩn 12 cột (tự ghi header, RFC-4180 quote, `seed` rỗng). |
| `--instance-name <s>` (alias `--instance`) | tên file | Tên instance ghi vào CSV. |
| `--scenario <s>` | `unknown` | Nhãn kịch bản ghi vào CSV. |

**Mã thoát thống nhất (khớp `alns_cli`):** `0` (hợp lệ), `1` (lỗi tham số/file/runtime), `2` (nghiệm không hợp lệ), `3` (`INFEASIBLE`).

---

## 3. Sử dụng `alns_cli` & Thực nghiệm Python (Part D — Coverage-Aware ALNS)

```bash
./cpp/build/alns_cli <input_path> [options]
```

| Cờ chính | Mặc định | Ý nghĩa |
| :--- | :--- | :--- |
| `--method <alns\|two_stage\|joint>` | `alns` | Chọn thuật toán giải. |
| `--time <sec>` | `5.0` | Giới hạn thời gian (giây). `--time 0` yêu cầu `--max-iters > 0`. |
| `--max-iters <i>` | `0` | Số vòng lặp tối đa (nếu không truyền `--time` thì chạy chế độ tất định). |
| `--seed <u64>` | `42` | Hạt giống RNG (chỉ dùng cho `alns`). |
| `--no-shelf-moves` / `--no-preprocess` | tắt | Cờ phục vụ Ablation Study. |
| `--repair-noise <r>` | `0.30` | Biên độ nhiễu nhân $U(1-r, 1+r)$ cho bước repair ($r \in [0, 0.99]$). |
| `--max-repair-candidates <i>` | `0` | Giới hạn số ứng viên trong bước repair (`0`: xét mọi kệ). |
| `--ls-max-iters <i>` | `10000` | Giới hạn số vòng lặp `hybrid_local_search` mỗi lần gọi. |
| `--csv <path>` / `--log <csv>` | — | Append CSV chuẩn 12 cột / xuất log hội tụ (`time_s,iteration,best_cost`). |

Chạy script tuning, ablation, vẽ biểu đồ và pytest (từ thư mục gốc repo, khi nhánh `part-d-alns` đã merge):
```bash
pip install -r python/experiments/requirements.txt

PYTHONPATH=python python3 -m experiments.run_ablation data/inst_*.txt \
  --alns-bin cpp/build/alns_cli --csv results/ablation.csv --seeds 1..10 \
  --time-limit 60 --jobs 1 --conv-dir results/conv --summary-out results/ablation_summary.md

pytest python/tests/ -v
```
