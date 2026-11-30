#!/usr/bin/env python3
"""Check that this gem5 build reproduces the published results exactly.

Re-runs a few configurations from ece401/results/summary.csv in a
temporary directory and compares the simulated instruction count and the
number of mispredicted conditional branches (and IPC for O3 runs) with the
published row. gem5 is deterministic, so they must match exactly.

    python3 ece401/scripts/check_repro.py          # 3 atomic runs, ~15 s
    python3 ece401/scripts/check_repro.py --o3     # plus one O3 run, ~40 s
"""

import argparse
import csv
import os
import sys
import tempfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import collect_stats  # noqa: E402
import run_experiments  # noqa: E402

QUICK = [
    ("sweep", "qsort", "perceptron-4KB"),
    ("sweep", "qsort", "gshare-4KB"),
    ("sweep", "qsort", "bimode-4KB"),
]
O3 = [("o3", "qsort", "perceptron-4KB")]


def published_rows():
    path = os.path.join(run_experiments.ECE, "results", "summary.csv")
    with open(path) as f:
        return {
            (r["suite"], r["workload"], r["name"]): r
            for r in csv.DictReader(f)
        }


def main():
    ap = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    ap.add_argument("--o3", action="store_true", help="also check an O3 run")
    ap.add_argument(
        "--gem5",
        default=os.path.join(
            run_experiments.ROOT, "build", "RISCV", "gem5.opt"
        ),
    )
    args = ap.parse_args()
    if not os.path.exists(args.gem5):
        sys.exit(f"gem5 binary not found: {args.gem5}")

    published = published_rows()
    wanted = QUICK + (O3 if args.o3 else [])
    jobs = {
        (j[0], j[1], j[2]): j
        for suite in {w[0] for w in wanted}
        for j in run_experiments.jobs_for(suite)
    }
    failures = 0
    with tempfile.TemporaryDirectory(prefix="ece401_repro_") as tmp:
        for key in wanted:
            job, status, elapsed = run_experiments.run_one(
                args.gem5, tmp, jobs[key]
            )
            label = "/".join(key)
            if status != "ok":
                print(f"FAIL  {label}: {status}")
                failures += 1
                continue
            new = collect_stats.parse_run(os.path.join(tmp, *key))
            old = published[key]
            fields = ["sim_insts", "cond_branches", "cond_mispred"]
            if key[0] == "o3":
                fields.append("ipc")
            diffs = [
                f"{f} {old[f]} -> {new[f]}"
                for f in fields
                if str(new[f]) != old[f]
            ]
            if diffs:
                print(f"FAIL  {label}: " + "; ".join(diffs))
                failures += 1
            else:
                print(
                    f"PASS  {label}: {int(new['cond_mispred']):,} of "
                    f"{int(new['cond_branches']):,} conditional branches "
                    f"mispredicted, as published ({elapsed:.0f} s)"
                )
    print(
        "reproduced exactly"
        if not failures
        else f"{failures} configuration(s) differ"
    )
    return 1 if failures else 0


if __name__ == "__main__":
    sys.exit(main())
