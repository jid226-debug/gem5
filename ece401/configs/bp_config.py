# ECE 401 project: run one RISC-V program on gem5 with a chosen branch
# predictor and hardware budget.
#
#   build/RISCV/gem5.opt [-d OUTDIR] ece401/configs/bp_config.py \
#       --cpu atomic --bp perceptron --budget-kb 4 \
#       ece401/workloads/bin/qsort.riscv
#
# --cpu atomic : AtomicSimpleCPU, no caches. Every committed branch is
#                predicted and then immediately trained, like the paper's
#                trace-driven simulator. Fast; used for accuracy (MPKI).
# --cpu o3     : out-of-order core (gem5 O3) with 32 KiB L1s and a 256 KiB
#                L2, the project baseline. Used for IPC.
#
# Table sizes follow the paper's hardware budgets (storage only):
#   gshare     : budget_bits / 2 two-bit counters; history length from the
#                paper's Table 1 unless --hist is given.
#   bimode     : gem5 BiModeBP; two direction tables of budget_bits / 8
#                counters and a choice table of budget_bits / 4 counters
#                (history length = log2 of the direction table, fixed by
#                gem5's implementation).
#   perceptron : PerceptronBP with budgetBytes = budget; h from Table 1.
#   tournament : gem5's default O3 predictor (fixed size, ~7.25 KiB); the
#                budget is ignored.

import argparse
import os

import m5
from m5.objects import (
    BiModeBP,
    BranchPredictor,
    GshareBP,
    LocalBP,
    PerceptronBP,
    TournamentBP,
)

from gem5.components.boards.simple_board import SimpleBoard
from gem5.components.cachehierarchies.classic.no_cache import NoCache
from gem5.components.cachehierarchies.classic.private_l1_private_l2_cache_hierarchy import (
    PrivateL1PrivateL2CacheHierarchy,
)
from gem5.components.memory import SingleChannelDDR3_1600
from gem5.components.processors.cpu_types import CPUTypes
from gem5.components.processors.simple_processor import SimpleProcessor
from gem5.isas import ISA
from gem5.resources.resource import BinaryResource
from gem5.simulate.simulator import Simulator

# Best history lengths from Table 1 of Jimenez & Lin (HPCA 2001):
# budget (KB) -> (gshare, bi-mode, perceptron)
PAPER_TABLE1 = {
    1: (6, 7, 12),
    2: (8, 9, 22),
    4: (8, 11, 28),
    8: (11, 13, 34),
    16: (14, 14, 36),
    32: (15, 15, 59),
    64: (15, 16, 59),
    128: (16, 17, 62),
    256: (17, 17, 62),
    512: (18, 19, 62),
}


def paper_history(bp, budget_kb):
    """History length the paper found best for this budget."""
    col = {"gshare": 0, "bimode": 1, "perceptron": 2}[bp]
    if budget_kb in PAPER_TABLE1:
        return PAPER_TABLE1[budget_kb][col]
    # Budgets not in the table: use the closest smaller one.
    smaller = [k for k in PAPER_TABLE1 if k <= budget_kb]
    return PAPER_TABLE1[max(smaller) if smaller else 1][col]


def make_conditional_predictor(args):
    bits = int(args.budget_kb * 8192)
    if args.bp == "perceptron":
        h = args.hist or paper_history("perceptron", args.budget_kb)
        return PerceptronBP(
            globalHistoryLength=h,
            budgetBytes=bits // 8,
            numPerceptrons=args.perceptrons,
            threshold=args.theta,
            weightBits=args.weight_bits,
        )
    if args.bp == "gshare":
        entries = bits // 2
        h = args.hist or paper_history("gshare", args.budget_kb)
        return GshareBP(
            global_predictor_size=entries,
            global_counter_bits=2,
            global_history_bits=h,
        )
    if args.bp == "bimode":
        return BiModeBP(
            globalPredictorSize=bits // 8,
            globalCtrBits=2,
            choicePredictorSize=bits // 4,
            choiceCtrBits=2,
        )
    if args.bp == "local":
        return LocalBP(localPredictorSize=bits // 2, localCtrBits=2)
    if args.bp == "tournament":
        return TournamentBP()
    raise ValueError(args.bp)


parser = argparse.ArgumentParser(
    description="Run one RISC-V program on gem5 with a chosen branch "
    "predictor and hardware budget (ECE 401 perceptron project)."
)
parser.add_argument(
    "--cpu",
    choices=["atomic", "o3"],
    default="atomic",
    help="atomic: accuracy runs, no caches; o3: the baseline core (IPC)",
)
parser.add_argument(
    "--bp",
    choices=[
        "perceptron",
        "gshare",
        "bimode",
        "tournament",
        "local",
        "default",
    ],
    default="perceptron",
    help="'default' leaves gem5's stock O3 predictor untouched (baseline)",
)
parser.add_argument(
    "--budget-kb",
    type=float,
    default=4,
    help="predictor storage budget in KB (default 4)",
)
parser.add_argument(
    "--hist",
    type=int,
    default=0,
    help="history length (0: paper Table 1 value)",
)
parser.add_argument(
    "--theta",
    type=int,
    default=-1,
    help="perceptron threshold (-1: floor(1.93h + 14))",
)
parser.add_argument(
    "--weight-bits",
    type=int,
    default=0,
    help="perceptron weight width (0: automatic)",
)
parser.add_argument(
    "--perceptrons",
    type=int,
    default=0,
    help="number of perceptrons (0: fill the budget)",
)
parser.add_argument(
    "--inst-shift",
    type=int,
    default=1,
    help="PC bits dropped before indexing (RISC-V "
    "compressed instructions are 2-byte aligned)",
)
parser.add_argument(
    "--latency",
    type=int,
    default=0,
    help="prediction latency in cycles (O3 only)",
)
parser.add_argument("binary", help="RISC-V program to run")
parser.add_argument(
    "args", nargs=argparse.REMAINDER, help="arguments for the program"
)
args = parser.parse_args()

cpu_type = CPUTypes.ATOMIC if args.cpu == "atomic" else CPUTypes.O3
processor = SimpleProcessor(
    cpu_type=cpu_type, isa=ISA.RISCV, num_cores=1, clk_freq="3GHz"
)

if args.bp != "default":
    cpred = make_conditional_predictor(args)
    cpred.defaultLatency = args.latency
    for core in processor.get_cores():
        core.get_simobject().branchPred = BranchPredictor(
            instShiftAmt=args.inst_shift, conditionalBranchPred=cpred
        )
elif args.cpu == "atomic":
    raise SystemExit("--bp default only makes sense with --cpu o3")

if args.cpu == "atomic":
    cache_hierarchy = NoCache()
else:
    cache_hierarchy = PrivateL1PrivateL2CacheHierarchy(
        l1d_size="32KiB", l1i_size="32KiB", l2_size="256KiB"
    )

board = SimpleBoard(
    clk_freq="3GHz",
    processor=processor,
    memory=SingleChannelDDR3_1600(size="2GiB"),
    cache_hierarchy=cache_hierarchy,
)
board.set_se_binary_workload(
    BinaryResource(local_path=os.path.abspath(args.binary)),
    arguments=args.args,
)

print(
    f"ECE401 config: cpu={args.cpu} bp={args.bp} budget={args.budget_kb}KB "
    f"hist={args.hist or 'paper'} binary={os.path.basename(args.binary)}"
)
Simulator(board=board).run()
print(f"ECE401 done: exited at tick {m5.curTick()}")
