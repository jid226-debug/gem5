#!/usr/bin/env python3
"""Collect gem5 stats from results/raw/** into results/summary.csv.

Metric (same as the paper): direction mispredictions of committed
conditional branches. gem5 26.0 counts these per committed conditional
branch in branchPred.condWrongBasePred / condCorrectBasePred (plus the
*Overridden variants, zero here). Note that branchPred.condIncorrect is NOT
used: in gem5 26.0 it counts every mispredicted branch of any type,
including BTB misses.

    MPKI         = conditional mispredictions per 1000 instructions
    mispred_rate = conditional mispredictions / committed cond. branches
"""

import csv
import glob
import json
import os
import re
import sys

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RESULTS = os.path.join(ROOT, "ece401", "results")
CORE = "board.processor.cores.core."
BP = CORE + "branchPred."
CP = BP + "conditionalBranchPred."

FIELDS = [
    "suite",
    "workload",
    "name",
    "cpu",
    "bp",
    "budget_kb",
    "hist",
    "sim_insts",
    "cond_branches",
    "cond_mispred",
    "mispred_rate",
    "mpki",
    "ipc",
    "cycles",
    "storage_bits",
    "perceptrons",
    "theta",
    "weight_bits",
    "trainings",
    "training_rate",
    "weight_saturations",
    "avg_abs_y",
]


def read_stats(path):
    stats = {}
    with open(path) as f:
        for line in f:
            if line.startswith("----------"):
                if "End Simulation Statistics" in line:
                    break
                continue
            parts = line.split()
            if len(parts) >= 2:
                try:
                    stats[parts[0]] = float(parts[1])
                except ValueError:
                    pass
    return stats


def arg_value(args, flag, default=""):
    return args[args.index(flag) + 1] if flag in args else default


def finished(outdir):
    """A run counts only if gem5 wrote statistics and the program printed
    RESULT: PASS (a run killed part-way leaves a partial stats.txt)."""
    stats = os.path.join(outdir, "stats.txt")
    if not (os.path.exists(stats) and os.path.getsize(stats) > 0):
        return False
    for name in ("simout.txt", "simout"):
        path = os.path.join(outdir, name)
        if os.path.exists(path):
            with open(path, errors="replace") as f:
                return "RESULT: PASS" in f.read()
    return False


def parse_run(outdir):
    with open(os.path.join(outdir, "run.json")) as f:
        run = json.load(f)
    s = read_stats(os.path.join(outdir, "stats.txt"))
    a = run["args"]
    row = {k: "" for k in FIELDS}
    row.update(
        suite=run["suite"],
        workload=run["workload"],
        name=run["name"],
        cpu=arg_value(a, "--cpu"),
        bp=arg_value(a, "--bp"),
        budget_kb=arg_value(a, "--budget-kb"),
        hist=arg_value(a, "--hist", ""),
    )
    insts = s.get("simInsts", 0)
    wrong = s.get(BP + "condWrongBasePred", 0) + s.get(
        BP + "condWrongOverridden", 0
    )
    right = s.get(BP + "condCorrectBasePred", 0) + s.get(
        BP + "condCorrectOverridden", 0
    )
    row.update(
        sim_insts=int(insts),
        cond_branches=int(wrong + right),
        cond_mispred=int(wrong),
    )
    if wrong + right:
        row["mispred_rate"] = wrong / (wrong + right)
    if insts:
        row["mpki"] = 1000.0 * wrong / insts
    if CORE + "ipc" in s and row["cpu"] == "o3":
        row["ipc"] = s[CORE + "ipc"]
        row["cycles"] = int(s.get(CORE + "numCycles", 0))
    for key, stat in (
        ("trainings", "trainings"),
        ("training_rate", "trainingRate"),
        ("weight_saturations", "weightSaturations"),
        ("avg_abs_y", "avgOutputMagnitude"),
    ):
        if CP + stat in s:
            row[key] = s[CP + stat]

    # Sizes reported by the predictors themselves at start-up.
    simerr = next(
        (
            p
            for p in (
                os.path.join(outdir, "simerr.txt"),
                os.path.join(outdir, "simerr"),
            )
            if os.path.exists(p)
        ),
        None,
    )
    if simerr:
        with open(simerr, errors="replace") as f:
            text = f.read()
        m = re.search(
            r"PerceptronBP: h=(\d+), theta=(-?\d+), (\d+)-bit "
            r"weights, (\d+) perceptrons, (\d+) bits",
            text,
        )
        if m:
            row.update(
                hist=row["hist"] or m.group(1),
                theta=m.group(2),
                weight_bits=m.group(3),
                perceptrons=m.group(4),
                storage_bits=m.group(5),
            )
        m = re.search(
            r"GshareBP: (\d+) counters x (\d+) bits, (\d+) "
            r"history bits",
            text,
        )
        if m:
            row.update(
                hist=row["hist"] or m.group(3),
                storage_bits=int(m.group(1)) * int(m.group(2)),
            )
    if row["bp"] == "bimode" and row["budget_kb"]:
        bits = int(float(row["budget_kb"]) * 8192)
        row["storage_bits"] = bits
        row["hist"] = row["hist"] or (bits // 8).bit_length() - 1
    return row


def main():
    rows = []
    missing = 0
    for run_json in sorted(
        glob.glob(os.path.join(RESULTS, "raw", "*", "*", "*", "run.json"))
    ):
        outdir = os.path.dirname(run_json)
        if not finished(outdir):
            missing += 1
            continue
        rows.append(parse_run(outdir))
    out = os.path.join(RESULTS, "summary.csv")
    with open(out, "w", newline="") as f:
        w = csv.DictWriter(f, fieldnames=FIELDS)
        w.writeheader()
        w.writerows(rows)
    print(
        f"wrote {len(rows)} runs to {out}"
        + (
            f" ({missing} unfinished or failed runs left out)"
            if missing
            else ""
        )
    )


if __name__ == "__main__":
    sys.exit(main())
