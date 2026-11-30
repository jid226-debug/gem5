# ECE 401 Project: Dynamic Branch Prediction with Perceptrons in gem5 (RISC-V)

This fork of gem5 reproduces the central idea of

> D. A. Jiménez and C. Lin, "Dynamic Branch Prediction with Perceptrons,"
> *Proc. 7th International Symposium on High-Performance Computer
> Architecture (HPCA)*, pp. 197–206, 2001.

on a RISC-V (RV64GC) system in **gem5 26.0.0.0**. We implemented the
perceptron predictor as a new gem5 conditional branch predictor
(`PerceptronBP`), fixed gem5's gshare predictor so it can serve as the
paper's main baseline, and compared gshare, bi-mode and the perceptron
across hardware budgets of 1–64 KB, as in the paper's Figure 3.

## What we changed (our own source changes)

All changes are on the `perceptron` branch; `git diff stable..perceptron`
lists every line.

| File | Change |
|---|---|
| `src/cpu/pred/perceptron_core.hh` | **New.** Simulator-independent perceptron table: output (dot product), training rule, saturating weights, paper's θ and weight-width formulas. |
| `src/cpu/pred/perceptron.hh`, `perceptron.cc` | **New.** `PerceptronBP`, a gem5 `ConditionalPredictor`: speculative global history with squash repair, training at commit, statistics and a `Perceptron` debug flag. |
| `src/cpu/pred/gshare.hh`, `gshare.cc` | **Ported.** gem5 26.0's `GshareBP` still derived from `BPredUnit`, whose `lookup`/`update` are no longer virtual, so it never predicted anything. We ported it to `ConditionalPredictor` and added `global_history_bits` (the paper tunes gshare's history length per budget). |
| `src/cpu/pred/BranchPredictor.py`, `SConscript` | Register `PerceptronBP` (parameters: `globalHistoryLength`, `budgetBytes`, `numPerceptrons`, `threshold`, `weightBits`), the new gshare parameter, and the `Perceptron` debug flag. |
| `ece401/` | Configs, workloads, tests, experiment and plotting scripts, results. |

Reused, unmodified gem5 code: the O3 and atomic CPU models, `BPredUnit`
(BTB, RAS, indirect predictor), `BiModeBP`, `TournamentBP` (the default O3
predictor), the standard library, caches and memory.

## Installation (Ubuntu 24.04, natively or in WSL2 on Windows)

```bash
# 1. Dependencies (gem5's required packages + RISC-V compiler + plotting)
sudo apt update
sudo apt install -y build-essential git m4 scons zlib1g zlib1g-dev \
    libprotobuf-dev protobuf-compiler libprotoc-dev libgoogle-perftools-dev \
    python3-dev pre-commit python3-pydot gcc-riscv64-linux-gnu \
    python3-matplotlib python3-numpy

# 2. Get this repository on the perceptron branch
git clone -b perceptron https://github.com/jid226-debug/gem5.git
cd gem5

# 3. Build gem5 for RISC-V (the first build takes 30-60 minutes)
scons build/RISCV/gem5.opt -j$(nproc)
```

If the build is killed for lack of memory, rerun it with a smaller `-j`. If
the final link step is killed, link with lld, which needs far less memory:
`sudo apt install lld`, then add `--linker=lld` to the `scons` command.

Optional: `sudo apt install clang lld` to rebuild the RISC-V workloads
exactly as committed (`make -C ece401/workloads`).

## Run everything

From the repository root:

```bash
bash ece401/scripts/run_tests.sh                          # unit + targeted tests
python3 ece401/scripts/check_repro.py                     # matches our results?
python3 ece401/scripts/run_experiments.py --suite all --jobs $(nproc)
python3 ece401/scripts/collect_stats.py                   # -> results/summary.csv
python3 ece401/scripts/make_plots.py                      # -> results/figures, tables
bash ece401/scripts/demo.sh                               # 1-minute live demo
```

`check_repro.py` re-runs three published configurations (`--o3` adds an
O3 run) and checks that your build reproduces them exactly; gem5 is
deterministic, so any difference means a different build or input.

`--suite all` runs 924 simulations, about 1.5 CPU-hours in all (roughly 12
minutes with `--jobs 8`, 45 minutes with `--jobs 2`). Finished runs are
skipped, so the script can be interrupted and restarted; a run counts as
finished only when its program printed `RESULT: PASS`, so a run cut off
part-way is simulated again. `--only qsort,lzss` restricts a suite to some
workloads. Suites:

| Suite | What it reproduces | Runs |
|---|---|---|
| `tests` | Targeted tests: XOR, AND, long-distance correlation (paper §3.4, §5.2, §5.6) | 18 |
| `sweep` | **Paper Figure 3**: 6 workloads × {gshare, bi-mode, perceptron} × {1, 2, 4, 8, 16, 32, 64} KB with the paper's Table 1 history lengths, atomic CPU | 126 |
| `histlen` | Paper Figure 7: accuracy vs. history length at a 512 KB budget (gshare h = 2–20, perceptron h = 2–62) | 138 |
| `retune` | History lengths re-tuned for these workloads at every budget: gshare h = 4, 6, …, 18 (up to its index width), perceptron h = 12, 16, 22, 28, 34, 40, 48, 59. Checks how much the paper's SPEC-tuned Table 1 favors one predictor | 600 |
| `o3` | IPC on the O3 baseline: gem5 default (Tournament) vs. the three predictors at 4 and 16 KB | 42 |

## Running a single configuration

```bash
build/RISCV/gem5.opt -d m5out ece401/configs/bp_config.py \
    --cpu atomic --bp perceptron --budget-kb 4 ece401/workloads/bin/qsort.riscv
python3 ece401/scripts/bp_summary.py m5out
```

Options: `--cpu {atomic,o3}`, `--bp {perceptron,gshare,bimode,tournament,local,default}`,
`--budget-kb N`, `--hist H` (default: the paper's Table 1 value for the
budget), `--theta T`, `--weight-bits B`, `--perceptrons N`.
Add `--debug-flags=Perceptron` (before the config path) to trace every
prediction and training step.

## Methodology

* **Baseline system** (`--cpu o3`): one RISC-V O3 core at 3 GHz, 32 KiB L1
  I/D, 256 KiB private L2, single-channel DDR3-1600, syscall-emulation (SE)
  mode, gem5's default predictor `TournamentBP` (Alpha 21264 style).
* **Accuracy experiments** (`--cpu atomic`): the atomic CPU predicts and
  then immediately updates every committed control instruction, the same
  information the paper's trace-driven simulator used.
* **Metric:** direction mispredictions of committed conditional branches,
  from `branchPred.condWrongBasePred` / `condCorrectBasePred` (gem5's
  `condIncorrect` counts every mispredicted branch type, including BTB
  misses, so we do not use it). Aggregates use 1 − harmonic mean of the
  per-workload accuracies, as in the paper; MPKI is mispredictions per 1000
  instructions.
* **Budgets** count predictor storage only, as in the paper:
  gshare = budget / 2 bits counters; bi-mode = two direction tables of
  budget / 8 counters plus a budget / 4 choice table; perceptron =
  N × (h + 1) × weight bits ≤ budget. History lengths come from the paper's
  Table 1; θ = ⌊1.93h + 14⌋.
* **Weight width:** the paper's text says 1 + ⌊log₂θ⌋ bits, but the widths it
  reports (7 bits at h = 12, 9 bits at h = 62) are one bit wider. We use the
  reported widths (one sign bit plus the bits of θ), which can represent ±θ.
* **Workloads** (`ece401/workloads/src`) are small integer programs in the
  spirit of the paper's SPEC CPU2000 integer suite (SPEC is licensed and not
  available to us): quicksort, LZSS compression, a bytecode interpreter,
  Dijkstra on a random graph, N-queens backtracking, and a string hash
  table. They run without a C library (a 100-line runtime makes the system
  calls), so every simulated instruction is benchmark code, like the
  paper's traces, which excluded library code. Each program checks its own
  output and prints `RESULT: PASS`.
* **Prebuilt binaries** in `ece401/workloads/bin` (Ubuntu clang 18.1.3) make
  the results reproducible bit-for-bit. Rebuild with `make -C
  ece401/workloads` (uses `clang` + `lld`, or `riscv64-linux-gnu-gcc`).

## Results

`ece401/results/summary.csv` has one row per run. `make_plots.py` turns it
into these figures (`ece401/results/figures/`) and tables
(`ece401/results/tables/`, each as `.csv` and `.md`):

| Figure | Table | Content |
|---|---|---|
| `fig3_budget_sweep.png` | `budget_sweep` | Misprediction rate and MPKI vs. budget (paper Figure 3) |
| `fig45_per_workload.png` | `per_workload` | Each workload at 4 and 16 KB (paper Figures 4 and 5) |
| `fig7_history_length.png` | `history_length` | Accuracy vs. history length at 512 KB (paper Figure 7) |
| `fig_retune.png` | `retune`, `retune_grid` | Table 1 vs. history lengths re-tuned for these workloads |
| `fig_targeted_tests.png` | `targeted_tests` | XOR, AND and long-history tests |
| `fig_o3_ipc.png` | `o3_ipc` | IPC on the O3 core vs. gem5's default predictor |

Aggregates over workloads are 1 − harmonic mean of the per-workload
accuracies, as in the paper. Columns named "reduction" give how many fewer
mispredictions the perceptron makes, as a share of the other predictor's.

## Repository layout

```
ece401/
  configs/bp_config.py         gem5 config: CPU model, predictor, budget
  scripts/run_tests.sh         unit + targeted functional tests
  scripts/check_repro.py       re-runs a few published configurations
  scripts/run_experiments.py   all experiment suites (parallel)
  scripts/collect_stats.py     stats.txt -> results/summary.csv
  scripts/make_plots.py        figures and tables
  scripts/bp_summary.py        summary of one run
  scripts/demo.sh              presentation demo
  tests/unit/                  perceptron core unit tests
  workloads/                   RISC-V programs, runtime, Makefile, binaries
  results/                     summary.csv, figures/, tables/
```
