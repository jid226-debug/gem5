#!/usr/bin/env python3
"""Run the ECE 401 branch-prediction experiments with gem5.

Usage (from the gem5 repository root):
    python3 ece401/scripts/run_experiments.py --suite all --jobs 8

Suites:
  tests    targeted tests (XOR, AND, long history) at 1 KB and 4 KB
  sweep    paper Figure 3: 6 workloads x {gshare, bi-mode, perceptron}
           x budgets 1-64 KB on the atomic CPU (prediction accuracy)
  histlen  paper Figure 7: accuracy vs. history length at a 512 KB budget
  o3       IPC on the O3 baseline: gem5's default predictor vs. gshare,
           bi-mode and perceptron at 4 KB and 16 KB
  retune   history lengths re-tuned on our workloads: gshare and perceptron
           at each budget over a range of history lengths (the paper tuned
           Table 1 on SPEC CPU2000; this checks how much that choice matters)
  all      everything above

Each run writes to results/raw/<suite>/<workload>/<config>/ (stats.txt,
config.ini, simout, simerr, run.json). Finished runs are skipped, so the
script can be interrupted and restarted.
"""

import argparse
import concurrent.futures as cf
import json
import os
import subprocess
import sys
import time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ECE = os.path.join(ROOT, "ece401")
BIN = os.path.join(ECE, "workloads", "bin")
CONFIG = os.path.join(ECE, "configs", "bp_config.py")

TESTS = ["t_xor", "t_and", "t_longhist"]
WORKLOADS = ["qsort", "lzss", "interp", "dijkstra", "nqueens", "hashmap"]
PREDICTORS = ["gshare", "bimode", "perceptron"]
BUDGETS_KB = [1, 2, 4, 8, 16, 32, 64]


def jobs_for(suite):
    """Yield (suite, workload, name, bp_config_args) tuples."""
    if suite in ("tests", "all"):
        for t in TESTS:
            for kb in (1, 4):
                for bp in PREDICTORS:
                    yield (
                        "tests",
                        t,
                        f"{bp}-{kb}KB",
                        [
                            "--cpu",
                            "atomic",
                            "--bp",
                            bp,
                            "--budget-kb",
                            str(kb),
                        ],
                    )
    if suite in ("sweep", "all"):
        for w in WORKLOADS:
            for kb in BUDGETS_KB:
                for bp in PREDICTORS:
                    yield (
                        "sweep",
                        w,
                        f"{bp}-{kb}KB",
                        [
                            "--cpu",
                            "atomic",
                            "--bp",
                            bp,
                            "--budget-kb",
                            str(kb),
                        ],
                    )
    if suite in ("histlen", "all"):
        for w in WORKLOADS:
            for h in (2, 4, 8, 12, 16, 20, 24, 28, 32, 40, 48, 56, 62):
                yield (
                    "histlen",
                    w,
                    f"perceptron-512KB-h{h}",
                    [
                        "--cpu",
                        "atomic",
                        "--bp",
                        "perceptron",
                        "--budget-kb",
                        "512",
                        "--hist",
                        str(h),
                    ],
                )
            for h in (2, 4, 6, 8, 10, 12, 14, 16, 18, 20):
                yield (
                    "histlen",
                    w,
                    f"gshare-512KB-h{h}",
                    [
                        "--cpu",
                        "atomic",
                        "--bp",
                        "gshare",
                        "--budget-kb",
                        "512",
                        "--hist",
                        str(h),
                    ],
                )
    if suite in ("o3", "all"):
        for w in WORKLOADS:
            yield ("o3", w, "default", ["--cpu", "o3", "--bp", "default"])
            for kb in (4, 16):
                for bp in PREDICTORS:
                    yield (
                        "o3",
                        w,
                        f"{bp}-{kb}KB",
                        ["--cpu", "o3", "--bp", bp, "--budget-kb", str(kb)],
                    )
    if suite in ("retune", "all"):
        yield from retune_jobs()


GSHARE_RETUNE_H = (4, 6, 8, 10, 12, 14, 16, 18)
PERCEPTRON_RETUNE_H = (12, 16, 22, 28, 34, 40, 48, 59)


def retune_jobs():
    for w in WORKLOADS:
        for kb in BUDGETS_KB:
            max_gshare = 12 + kb.bit_length() - 1  # log2(kb * 4096)
            for h in GSHARE_RETUNE_H:
                if h <= max_gshare:
                    yield (
                        "retune",
                        w,
                        f"gshare-{kb}KB-h{h}",
                        [
                            "--cpu",
                            "atomic",
                            "--bp",
                            "gshare",
                            "--budget-kb",
                            str(kb),
                            "--hist",
                            str(h),
                        ],
                    )
            for h in PERCEPTRON_RETUNE_H:
                yield (
                    "retune",
                    w,
                    f"perceptron-{kb}KB-h{h}",
                    [
                        "--cpu",
                        "atomic",
                        "--bp",
                        "perceptron",
                        "--budget-kb",
                        str(kb),
                        "--hist",
                        str(h),
                    ],
                )


def program_passed(outdir):
    """True if the simulated program finished and checked its own result.
    A run killed part-way still leaves a stats.txt (gem5 dumps statistics
    when it is terminated), so stats.txt alone does not mean finished."""
    for name in ("simout.txt", "simout"):
        path = os.path.join(outdir, name)
        if os.path.exists(path):
            with open(path, errors="replace") as f:
                return "RESULT: PASS" in f.read()
    return False


def finished(outdir):
    stats = os.path.join(outdir, "stats.txt")
    return (
        os.path.exists(stats)
        and os.path.getsize(stats) > 0
        and program_passed(outdir)
    )


def run_one(gem5, out_root, job):
    suite, workload, name, cfg_args = job
    outdir = os.path.join(out_root, suite, workload, name)
    stats = os.path.join(outdir, "stats.txt")
    if finished(outdir):
        return job, "skipped", 0.0
    os.makedirs(outdir, exist_ok=True)
    binary = os.path.join(BIN, workload + ".riscv")
    cmd = [gem5, "-d", outdir, "-re", CONFIG] + cfg_args + [binary]
    with open(os.path.join(outdir, "run.json"), "w") as f:
        json.dump(
            {
                "suite": suite,
                "workload": workload,
                "name": name,
                "args": cfg_args,
                "command": cmd,
            },
            f,
            indent=1,
        )
    start = time.time()
    proc = subprocess.run(
        cmd, cwd=ROOT, stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL
    )
    elapsed = time.time() - start
    passed = program_passed(outdir)
    status = (
        "ok"
        if proc.returncode == 0 and passed
        else (
            f"FAILED (exit {proc.returncode}, program "
            f"{'passed' if passed else 'did not pass'})"
        )
    )
    if status != "ok" and os.path.exists(stats):
        os.rename(stats, stats + ".failed")
    return job, status, elapsed


def main():
    ap = argparse.ArgumentParser(
        description=__doc__, formatter_class=argparse.RawTextHelpFormatter
    )
    ap.add_argument(
        "--suite",
        default="all",
        choices=["tests", "sweep", "histlen", "o3", "retune", "all"],
    )
    ap.add_argument(
        "--gem5", default=os.path.join(ROOT, "build", "RISCV", "gem5.opt")
    )
    ap.add_argument("--jobs", type=int, default=os.cpu_count() or 1)
    ap.add_argument("--out", default=os.path.join(ECE, "results", "raw"))
    ap.add_argument(
        "--only", default="", help="comma-separated workloads to restrict to"
    )
    args = ap.parse_args()

    if not os.path.exists(args.gem5):
        sys.exit(f"gem5 binary not found: {args.gem5}")
    jobs = list(jobs_for(args.suite))
    if args.only:
        keep = set(args.only.split(","))
        jobs = [j for j in jobs if j[1] in keep]
    print(f"{len(jobs)} runs, {args.jobs} at a time -> {args.out}")
    failures = 0
    done = 0
    t0 = time.time()
    with cf.ThreadPoolExecutor(max_workers=args.jobs) as pool:
        futures = [pool.submit(run_one, args.gem5, args.out, j) for j in jobs]
        for fut in cf.as_completed(futures):
            job, status, elapsed = fut.result()
            done += 1
            if status.startswith("FAILED"):
                failures += 1
            if status != "skipped":
                print(
                    f"[{done}/{len(jobs)}] {job[0]}/{job[1]}/{job[2]}: "
                    f"{status} ({elapsed:.1f}s)",
                    flush=True,
                )
    print(f"finished in {time.time() - t0:.0f}s, {failures} failed")
    sys.exit(1 if failures else 0)


if __name__ == "__main__":
    main()
