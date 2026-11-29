"""ECE 401 baseline: one RISC-V out-of-order (O3) core, private L1/L2 caches, DDR3.

Usage:
    ~/gem5/build/RISCV/gem5.opt baseline_o3.py <static RISC-V binary> [program args...]
Results are written to ./m5out/ (stats.txt, config.ini).
"""

import argparse
import os

from gem5.components.boards.simple_board import SimpleBoard
from gem5.components.cachehierarchies.classic.private_l1_private_l2_cache_hierarchy import (
    PrivateL1PrivateL2CacheHierarchy,
)
from gem5.components.memory import SingleChannelDDR3_1600
from gem5.components.processors.cpu_types import CPUTypes
from gem5.components.processors.simple_processor import SimpleProcessor
from gem5.isas import ISA
from gem5.resources.resource import BinaryResource
from gem5.simulate.simulator import Simulator

parser = argparse.ArgumentParser(description="ECE 401 RISC-V O3 baseline")
parser.add_argument("binary", help="statically linked RISC-V program")
parser.add_argument("args", nargs=argparse.REMAINDER, help="arguments for the program")
args = parser.parse_args()

processor = SimpleProcessor(cpu_type=CPUTypes.O3, isa=ISA.RISCV, num_cores=1, clk_freq="3GHz")

board = SimpleBoard(
    clk_freq="3GHz",
    processor=processor,
    memory=SingleChannelDDR3_1600(size="2GiB"),
    cache_hierarchy=PrivateL1PrivateL2CacheHierarchy(
        l1d_size="32KiB", l1i_size="32KiB", l2_size="256KiB"
    ),
)

board.set_se_binary_workload(
    BinaryResource(local_path=os.path.abspath(args.binary)),
    arguments=args.args,
)

Simulator(board=board).run()
