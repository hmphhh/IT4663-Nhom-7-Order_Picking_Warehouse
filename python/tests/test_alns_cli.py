import csv
from pathlib import Path
import subprocess

import pytest

ALNS_BIN = Path(__file__).resolve().parents[2] / "cpp" / "build" / "alns_cli_mock"
CSV_HEADER = ["instance", "scenario", "M", "N", "method", "config", "seed", "obj", "lower_bound", "gap_pct", "time_s", "status"]


def _require_bin() -> None:
    if not ALNS_BIN.exists():
        pytest.skip(f"Missing {ALNS_BIN}; run: make -C cpp alns-cli-mock")

SAMPLE = "\n".join([
    "6 5", "3 2 2 4 2", "4 3 7 3 5", "6 7 2 5 4", "2 3 3 2 1", "2 5 7 6 1", "7 2 1 6 5",
    "0 16 10 13 13 19", "16 0 8 3 19 5", "10 8 0 7 23 11", "13 3 7 0 16 6", "13 19 23 16 0 22", "19 5 11 6 22 0",
    "8 7 4 8 11 13",
]) + "\n"

INFEASIBLE = "2 2\n1 1\n5 5\n0 10 20\n10 0 15\n20 15 0\n5 1\n"


def _parse_solution(stdout: str, m: int) -> list[int]:
    lines = [ln.strip() for ln in stdout.splitlines() if ln.strip()]
    assert len(lines) == 2
    k = int(lines[0])
    shelves = [int(t) for t in lines[1].split()]
    assert k >= 1 and len(shelves) == k and len(set(shelves)) == k
    assert all(1 <= s <= m for s in shelves)
    return shelves


def _read_csv(path: Path) -> tuple[list[str], list[dict[str, str]]]:
    with path.open("r", newline="", encoding="utf-8") as fh:
        rows = list(csv.reader(fh))
    return rows[0], [dict(zip(rows[0], r)) for r in rows[1:]]


def test_sample_alns_csv_and_convergence_log(tmp_path: Path) -> None:
    _require_bin()
    inst, csv_p, log_p = tmp_path / "sample.txt", tmp_path / "res.csv", tmp_path / "conv.csv"
    inst.write_text(SAMPLE, encoding="utf-8")
    proc = subprocess.run(
        [str(ALNS_BIN), str(inst), "--time", "0.3", "--seed", "42", "--csv", str(csv_p),
         "--log", str(log_p), "--scenario", "sparse", "--config", "alns_full"],
        capture_output=True, text=True, check=False,
    )
    assert proc.returncode == 0, proc.stderr
    _parse_solution(proc.stdout, m=5)
    hdr, rows = _read_csv(csv_p)
    assert hdr == CSV_HEADER and len(rows) == 1
    r = rows[0]
    assert (r["instance"], r["scenario"], r["M"], r["N"], r["method"], r["config"], r["seed"], r["obj"], r["status"]) == (
        "sample", "sparse", "5", "6", "alns", "alns_full", "42", "42", "FEASIBLE"
    )
    assert r["lower_bound"] == "" and r["gap_pct"] == "" and float(r["time_s"]) >= 0.0

    chdr, crows = _read_csv(log_p)
    assert chdr == ["time_s", "iteration", "best_cost"] and len(crows) >= 1
    times = [float(x["time_s"]) for x in crows]
    costs = [int(x["best_cost"]) for x in crows]
    assert all(times[i] <= times[i + 1] and costs[i] >= costs[i + 1] for i in range(len(crows) - 1))


def test_greedy_methods(tmp_path: Path) -> None:
    _require_bin()
    inst, csv_p = tmp_path / "sample.txt", tmp_path / "greedy.csv"
    inst.write_text(SAMPLE, encoding="utf-8")
    for method in ("two_stage", "joint"):
        proc = subprocess.run([str(ALNS_BIN), str(inst), "--method", method, "--csv", str(csv_p)],
                              capture_output=True, text=True, check=False)
        assert proc.returncode == 0, proc.stderr
        _parse_solution(proc.stdout, m=5)
    hdr, rows = _read_csv(csv_p)
    assert hdr == CSV_HEADER and [r["method"] for r in rows] == ["two_stage", "joint"]
    assert all(r["seed"] == "" and r["status"] == "FEASIBLE" and int(r["obj"]) >= 42 for r in rows)


def test_infeasible_and_exhausted_budget(tmp_path: Path) -> None:
    _require_bin()
    inf_p, csv_p, sample_p = tmp_path / "inf.txt", tmp_path / "inf.csv", tmp_path / "sample.txt"
    inf_p.write_text(INFEASIBLE, encoding="utf-8")
    sample_p.write_text(SAMPLE, encoding="utf-8")

    p1 = subprocess.run([str(ALNS_BIN), str(inf_p), "--csv", str(csv_p)], capture_output=True, text=True, check=False)
    assert p1.returncode == 3 and p1.stdout == ""
    hdr, rows = _read_csv(csv_p)
    assert hdr == CSV_HEADER and rows[0]["status"] == "INFEASIBLE" and rows[0]["obj"] == ""

    p_noprep = subprocess.run([str(ALNS_BIN), str(inf_p), "--no-preprocess", "--csv", str(csv_p)],
                              capture_output=True, text=True, check=False)
    assert p_noprep.returncode == 3 and p_noprep.stdout == ""
    hdr, rows = _read_csv(csv_p)
    assert hdr == CSV_HEADER and len(rows) == 2 and rows[1]["status"] == "INFEASIBLE" and rows[1]["obj"] == ""

    p2 = subprocess.run([str(ALNS_BIN), str(sample_p), "--time", "1e-9", "--max-iters", "500"],
                        capture_output=True, text=True, check=False)
    assert p2.returncode == 0 and "iters=0" in p2.stderr
    _parse_solution(p2.stdout, m=5)


def test_determinism_and_invalid_flags(tmp_path: Path) -> None:
    _require_bin()
    inst = tmp_path / "sample.txt"
    inst.write_text(SAMPLE, encoding="utf-8")
    cmd = [str(ALNS_BIN), str(inst), "--max-iters", "50", "--time", "0", "--seed", "123",
           "--init-temp-ratio", "0.1", "--min-temp-ratio", "0.001", "--max-repair-candidates", "4",
           "--min-destroy", "0.15", "--max-destroy", "0.30", "--segment-size", "25",
           "--reaction-factor", "0.25", "--worst-detour-p", "2.5", "--ls-max-iters", "5",
           "--repair-noise", "0.25"]
    r1 = subprocess.run(cmd, capture_output=True, text=True, check=False)
    r2 = subprocess.run(cmd, capture_output=True, text=True, check=False)
    assert r1.returncode == 0 and r2.returncode == 0 and r1.stdout == r2.stdout
    _parse_solution(r1.stdout, m=5)

    # --max-iters without --time should run deterministic iteration-only mode.
    cmd_iter = [str(ALNS_BIN), str(inst), "--max-iters", "30", "--seed", "77"]
    ri1 = subprocess.run(cmd_iter, capture_output=True, text=True, check=False)
    ri2 = subprocess.run(cmd_iter, capture_output=True, text=True, check=False)
    assert ri1.returncode == 0 and ri2.returncode == 0
    assert ri1.stdout == ri2.stdout and "iters=30" in ri1.stderr and "iters=30" in ri2.stderr

    # --time 0 without --max-iters must fail.
    p_zero = subprocess.run([str(ALNS_BIN), str(inst), "--time", "0"], capture_output=True, text=True, check=False)
    assert p_zero.returncode == 1 and p_zero.stderr.strip()

    for bad in (["--bogus"], ["--init-temp-ratio", "0"], ["--min-destroy", "0.5", "--max-destroy", "0.2"],
                ["--reaction-factor", "1.1"], ["--worst-detour-p", "0"], ["--seed", "-1"], ["--seed", ""], ["--seed", "42 "],
                ["--ls-max-iters", "-1"], ["--ls-max-iters", "abc"],
                ["--repair-noise", "-0.1"], ["--repair-noise", "1.0"]):
        p = subprocess.run([str(ALNS_BIN), str(inst), *bad], capture_output=True, text=True, check=False)
        assert p.returncode == 1 and p.stderr.strip(), f"Expected rc=1 for {bad}"


def test_csv_quoting_instance_with_comma(tmp_path: Path) -> None:
    _require_bin()
    inst, csv_p = tmp_path / "sample.txt", tmp_path / "quoted.csv"
    inst.write_text(SAMPLE, encoding="utf-8")
    proc = subprocess.run(
        [str(ALNS_BIN), str(inst), "--max-iters", "10", "--instance", "inst,1", "--csv", str(csv_p)],
        capture_output=True, text=True, check=False,
    )
    assert proc.returncode == 0, proc.stderr
    with csv_p.open("r", newline="", encoding="utf-8") as fh:
        rows = list(csv.reader(fh))
    assert rows[0] == CSV_HEADER and len(rows) == 2 and len(rows[1]) == 12
    assert rows[1][0] == "inst,1"


def test_zero_demand_instance_cli(tmp_path: Path) -> None:
    _require_bin()
    inst, csv_p = tmp_path / "zero_demand.txt", tmp_path / "zero.csv"
    inst.write_text(
        "\n".join([
            "2 3",
            "2 1 3",
            "1 4 2",
            "0 10 3 8",
            "10 0 5 5",
            "3 5 0 5",
            "8 5 5 0",
            "0 0",
        ]) + "\n",
        encoding="utf-8",
    )
    proc = subprocess.run(
        [str(ALNS_BIN), str(inst), "--max-iters", "10", "--seed", "42", "--csv", str(csv_p)],
        capture_output=True, text=True, check=False,
    )
    assert proc.returncode == 0, proc.stderr
    shelves = _parse_solution(proc.stdout, m=3)
    assert len(shelves) >= 1
    hdr, rows = _read_csv(csv_p)
    assert hdr == CSV_HEADER and len(rows) == 1
    assert rows[0]["status"] == "FEASIBLE" and rows[0]["obj"] == "6"
