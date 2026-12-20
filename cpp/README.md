# Hướng dẫn biên dịch và chạy — Phần C (Order Picking Route in Warehouse)

Thư mục này chứa mã nguồn C++17 cho **Phần C (Nguyễn Quý Duy)**: thư viện lõi dùng chung (`core.hpp`), tiền xử lý (kèm điều kiện đường tắt và 1 lượt kiểm tra kệ bắt buộc), Two-Stage Greedy, Joint Single-Stage Greedy, Hybrid Local Search (Delta $O(1)$), Demo CLI và bộ kiểm thử tự động.

## 1. Yêu cầu môi trường
- Trình biên dịch hỗ trợ **C++17**: `g++` (MSYS2 / MinGW-w64 / Linux / macOS) hoặc `clang++`.
- Kiểm tra trên PowerShell / terminal:
  ```powershell
  g++ --version
  ```

## 2. Cách biên dịch

### Cách 1: Dùng `Makefile` (Linux / macOS / MSYS2 / Git Bash)
```bash
cd cpp
make          # Tự động biên dịch warehouse_cli, test_suite (và alns_cli, alns_test nếu có src/alns.cpp)
make test     # Chạy test_suite (và alns_test nếu có)
```

### Cách 2: Dùng script PowerShell trên Windows
```powershell
cd cpp
.\build.ps1   # Tự động biên dịch warehouse_cli.exe, test_suite.exe (và alns_cli.exe, alns_test.exe nếu có)
```

### Cách 3: Biên dịch thủ công bằng `g++`
```powershell
# Biên dịch Demo CLI
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude src/core.cpp src/preprocess.cpp src/greedy.cpp src/local_search.cpp src/main.cpp -o warehouse_cli.exe

# Biên dịch bộ kiểm thử tự động
g++ -std=c++17 -O2 -Wall -Wextra -Iinclude src/core.cpp src/preprocess.cpp src/greedy.cpp src/local_search.cpp tests/test_suite.cpp -o test_suite.exe
```

## 3. Chạy bộ kiểm thử tự động
```powershell
.\test_suite.exe
```
Bộ test chạy độc lập (không phụ thuộc thư mục `cpp/data/`) và kiểm tra:
1. Ví dụ chuẩn trong `project topic.pdf` (kiểm chứng tối ưu `== 42`).
2. Độ chính xác tuyệt đối của 4 công thức Delta $O(1)$ trên cả ma trận đối xứng và bất đối xứng.
3. Tiền xử lý 1 lượt kiểm tra kệ bắt buộc.
4. Tiền xử lý giữ nguyên kệ đường tắt (khi $d$ vi phạm bất đẳng thức tam giác) và trường hợp mọi $q[i] = 0$.
5. Joint Greedy với $\Delta \le 0$ trên ma trận phi-metric (chặn $\max(1, \Delta)$ khớp `alns.cpp`).
6. Các trường hợp biên (nghiệm 1 kệ, vô nghiệm) và hiệu năng quy mô lớn nhất đề bài ($N=50, M=1000$).

## 4. Chạy Demo CLI (`warehouse_cli`)

### 4.1. So sánh cả 3 thuật toán ở chế độ chi tiết
```powershell
.\warehouse_cli.exe --input ..\data\sample_slide.txt --method all --verbose
```

### 4.2. Chạy từng phương pháp cho Ablation #1, #2 hoặc script benchmark của Quang (B)
```powershell
# Two-Stage Greedy (nhận cả two_stage và two-stage)
.\warehouse_cli.exe --input ..\data\sample_slide.txt --method two_stage --csv --instance-name sample_slide --scenario dense

# Joint Single-Stage Greedy
.\warehouse_cli.exe --input ..\data\sample_slide.txt --method joint --csv --instance-name sample_slide --scenario dense

# Joint Greedy + Hybrid Local Search (nhận cả hybrid_ls và hybrid-ls)
.\warehouse_cli.exe --input ..\data\sample_slide.txt --method hybrid_ls --output out.txt
```
*(Lưu ý: lời giải 2 dòng chuẩn đề bài được in ra `stdout` hoặc `--output`; log `--verbose` và dòng `--csv` được in ra `stderr`.)*

### 4.3. Xuất metadata tiền xử lý để đối chiếu với `python -m preprocess` của Hoàng (A)
```powershell
.\warehouse_cli.exe --input ..\data\sample_slide.txt --dump-prep prep_meta.txt --verbose
```

### 4.4. Các cờ phục vụ thực nghiệm / Ablation Study
- `--no-preprocess`: Tắt tiền xử lý.
- `--no-shelf-moves`: Tắt `Drop-Redundant` & `1-for-1 Shelf Swap` trong Hybrid LS.
- `--best-improvement`: Dùng Best Neighbor thay cho First Neighbor.

## 5. Tích hợp với Phần D (ALNS — Nguyễn Hoàng Gia)
`include/core.hpp` được giữ nguyên hoàn toàn khớp với bản trên repo nhóm. Chỉ cần biên dịch `src/alns.cpp` cùng 4 file lõi:
- `src/core.cpp`
- `src/preprocess.cpp`
- `src/greedy.cpp`
- `src/local_search.cpp`

`Makefile` và `build.ps1` sẽ tự động phát hiện và biên dịch thêm `alns_cli` và `alns_test` khi các file của Phần D có mặt trong `cpp/src/` và `cpp/tests/`.
