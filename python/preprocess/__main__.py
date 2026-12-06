"""CLI tiền xử lý (chạy trong thư mục python/).

    python -m preprocess INSTANCE [--out-instance reduced.txt] [--out-map map.json]

Không có --out-*: in file ánh xạ JSON ra stdout. Thống kê in ra stderr.
"""

from __future__ import annotations

import argparse
import sys
from pathlib import Path

from common.instance import format_instance, read_instance

from .reduce import preprocess, reduced_instance


def main(argv=None) -> int:
    ap = argparse.ArgumentParser(prog="python -m preprocess")
    ap.add_argument("instance")
    ap.add_argument("--out-instance", help="ghi instance rút gọn (cùng định dạng input)")
    ap.add_argument("--out-map", help="ghi ánh xạ kệ và danh sách kệ bắt buộc (JSON)")
    a = ap.parse_args(argv)

    inst = read_instance(a.instance)
    pre = preprocess(inst)
    if pre.infeasible:
        print("Instance vô nghiệm: tổng tồn kho không đủ nhu cầu", file=sys.stderr)
        return 1
    print(f"M={inst.M} -> M'={len(pre.candidates)}; bắt buộc={len(pre.mandatory)}; "
          f"loại={len(pre.removed)}; vô dụng nhưng là đường tắt={len(pre.kept_useless)}; "
          f"số vòng lan truyền={pre.rounds}", file=sys.stderr)
    if a.out_instance:
        Path(a.out_instance).write_text(format_instance(reduced_instance(inst, pre)))
    if a.out_map:
        Path(a.out_map).write_text(pre.to_json() + "\n")
    if not a.out_instance and not a.out_map:
        print(pre.to_json())
    return 0


if __name__ == "__main__":
    sys.exit(main())
