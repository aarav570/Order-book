#!/usr/bin/env python3
"""Evaluate one submission: python3 evaluate.py <repo> --week N [--cases DIR] [--sanitize]

Runs student code. Use a container or VM for submissions you do not trust.
"""
import argparse
import subprocess
import sys
import tempfile
from pathlib import Path

REQUIRED = ["CMakeLists.txt", "README.md", "TEAM.md", "include/orderbook",
            "src/main.cpp", "tests/unit_tests.cpp", "bench/benchmark.cpp",
            "docs/design.md"]


def run(cmd, timeout):
    try:
        return subprocess.run(cmd, capture_output=True, text=True,
                              errors="replace", timeout=timeout)
    except subprocess.TimeoutExpired:
        return subprocess.CompletedProcess(cmd, 124, "", "timeout")


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("repo", type=Path)
    ap.add_argument("--week", type=int, choices=[1, 2, 3, 4], required=True)
    ap.add_argument("--cases", type=Path, help="hidden cases with week1/, week2/ ...")
    ap.add_argument("--sanitize", action="store_true")
    args = ap.parse_args()
    repo = args.repo.resolve()
    cases = (args.cases or Path(__file__).resolve().parent / "tests/cases").resolve()
    results = {}

    required = REQUIRED + (["docs/report.md"] if args.week == 4 else [])
    missing = [p for p in required if not (repo / p).exists()]
    results["layout"] = not missing
    for p in missing:
        print("missing:", p)

    with tempfile.TemporaryDirectory() as build:
        flag = "-DSANITIZE=" + ("ON" if args.sanitize else "OFF")
        step = run(["cmake", "-S", str(repo), "-B", build, flag], 120)
        if step.returncode == 0:
            step = run(["cmake", "--build", build, "-j"], 600)
        results["build"] = step.returncode == 0
        if not results["build"]:
            print(step.stdout[-2000:], step.stderr[-2000:])
        else:
            test = run(["ctest", "--test-dir", build, "--output-on-failure"], 300)
            results["unit tests"] = test.returncode == 0

            # Cumulative: every week re-runs all earlier cases.
            files = [f for w in range(1, args.week + 1)
                     for f in sorted((cases / f"week{w}").glob("*.in"))]
            passed = 0
            for f in files:
                got = run([str(Path(build) / "orderbook"), str(f)], 10)
                ok = (got.returncode == 0 and
                      got.stdout.split() == f.with_suffix(".out").read_text().split())
                passed += ok
                print("PASS" if ok else "FAIL", f.relative_to(cases))
            results[f"cases {passed}/{len(files)}"] = bool(files) and passed == len(files)

            if args.week >= 3:
                bench = run([str(Path(build) / "orderbook_bench")], 600)
                print(bench.stdout[-3000:])
                results["benchmark runs"] = (bench.returncode == 0 and
                                             "not implemented" not in bench.stdout)

    print("\nSummary")
    for name, ok in results.items():
        print(f"  {'PASS' if ok else 'FAIL'}  {name}")
    sys.exit(0 if all(results.values()) else 1)


if __name__ == "__main__":
    main()
