# C++ ALNS Module & CLI (`cpp/`)

Hướng dẫn biên dịch, chạy kiểm thử và thực nghiệm cho **Part D (Coverage-Aware ALNS)**.

## 1. Các target `make -C cpp`

| Target | Mô tả |
|---|---|
| `make -C cpp test-alns-mock` | Biên dịch và chạy C++ unit tests (`cpp/build/alns_test_mock`) với stub tạm. |
| `make -C cpp alns-cli-mock` | Biên dịch CLI (`cpp/build/alns_cli_mock`) với stub tạm. |
| `make -C cpp test-alns` | Biên dịch và chạy C++ unit tests liên kết các file core của Part C (`CORE_SRCS`: `cpp/src/core.cpp`, `cpp/src/preprocess.cpp`, `cpp/src/greedy.cpp`, `cpp/src/local_search.cpp`). |
| `make -C cpp alns-cli` | Biên dịch CLI (`cpp/build/alns_cli`) liên kết các file core của Part C (`CORE_SRCS`: `cpp/src/core.cpp`, `cpp/src/preprocess.cpp`, `cpp/src/greedy.cpp`, `cpp/src/local_search.cpp`). |
| `make -C cpp clean` | Xóa thư mục `cpp/build/`. |

> **Lưu ý:** `cpp/tests/mock_core.cpp` chỉ là stub tạm để phát triển và kiểm thử độc lập Part D cho đến khi 4 file core của Part C (`cpp/src/core.cpp`, `cpp/src/preprocess.cpp`, `cpp/src/greedy.cpp`, `cpp/src/local_search.cpp`) được merge vào nhánh chính. (`CORE_SRCS` tương thích cả bố cục 1 file và 4 file.)

## 2. Các cờ chính của `alns_cli`

```bash
./cpp/build/alns_cli_mock <input_path> [options]
```

| Cờ | Mặc định | Ý nghĩa |
|---|---|---|
| `--method <alns\|two_stage\|joint>` | `alns` | Chọn thuật toán giải. |
| `--time <sec>` | `5.0` | Giới hạn thời gian (giây). `--time 0` yêu cầu `--max-iters > 0`. |
| `--max-iters <i>` | `0` | Số vòng lặp tối đa. Nếu đặt mà không truyền `--time`, tự chuyển sang chế độ tất định (`time_limit_s = 0`). |
| `--seed <u64>` | `42` | Hạt giống RNG (chỉ dùng cho `alns`). |
| `--no-shelf-moves` | tắt | Tắt Drop-Redundant & 1-for-1 Shelf Swap (ablation). |
| `--no-preprocess` | tắt | Bỏ qua bước tiền xử lý (ablation; vẫn kiểm tra `sum_j Q[i][j] >= q[i]`). |
| `--max-repair-candidates <i>` | `0` | `0`: xét mọi kệ; `> 0`: giữ hợp của top-C theo `wcov` và top-C kệ gần tour/depot nhất. |
| `--ls-max-iters <i>` | `10000` | Giới hạn số vòng lặp của `hybrid_local_search` mỗi lần gọi (hữu ích để giảm chi phí trên instance lớn `M = 1000`). |
| `--csv <path>` | — | Append kết quả vào CSV chuẩn 12 cột (tự quote RFC-4180). |
| `--log <csv>` | — | Xuất log hội tụ (`time_s,iteration,best_cost`). |

Mã thoát: `0` (hợp lệ), `1` (lỗi tham số/runtime), `2` (nghiệm không hợp lệ), `3` (`INFEASIBLE`).

## 3. Chạy thực nghiệm & kiểm thử Python

Cài dependencies cho scripts thực nghiệm:

```bash
pip install -r python/experiments/requirements.txt
```

Chạy tuning, ablation, vẽ biểu đồ (từ thư mục gốc repo):

```bash
# Parameter tuning
PYTHONPATH=python python3 -m experiments.run_tuning data/inst_*.txt \
  --alns-bin cpp/build/alns_cli_mock --csv results/tuning.csv --seeds 1,2,3 --time-limit 5 --jobs 1

# 5-config ablation + log hội tụ + bảng Markdown
PYTHONPATH=python python3 -m experiments.run_ablation data/inst_*.txt \
  --alns-bin cpp/build/alns_cli_mock --csv results/ablation.csv --seeds 1..10 \
  --time-limit 60 --jobs 1 --conv-dir results/conv --summary-out results/ablation_summary.md

# Vẽ Chart 2 (hội tụ) và Chart 3 (ablation)
PYTHONPATH=python python3 -m experiments.plot_alns_results convergence \
  results/conv/inst_seed*.csv --out results/fig_conv.png --table-out results/tbl_conv.md
PYTHONPATH=python python3 -m experiments.plot_alns_results ablation \
  --csv results/ablation.csv --out results/fig_ablation.png --metric rel_gap_pct

# Unit & integration tests
pytest python/tests/ -v
```
