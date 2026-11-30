#!/usr/bin/env python3
"""Print the branch-prediction summary of one gem5 run.

python3 ece401/scripts/bp_summary.py [m5out]
"""

import os
import sys

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import collect_stats  # noqa: E402

BP, CORE, CP = collect_stats.BP, collect_stats.CORE, collect_stats.CP
WRONG = ("condWrongBasePred", "condWrongOverridden")
RIGHT = ("condCorrectBasePred", "condCorrectOverridden")

outdir = sys.argv[1] if len(sys.argv) > 1 else "m5out"
s = collect_stats.read_stats(os.path.join(outdir, "stats.txt"))
insts = s.get("simInsts", 0)
wrong = sum(s.get(BP + k, 0) for k in WRONG)
right = sum(s.get(BP + k, 0) for k in RIGHT)
print(f"instructions            {insts:,.0f}")
print(f"conditional branches    {wrong + right:,.0f}")
print(f"mispredicted            {wrong:,.0f}")
if wrong + right:
    print(f"misprediction rate      {100 * wrong / (wrong + right):.2f}%")
if insts:
    print(f"MPKI                    {1000 * wrong / insts:.3f}")
if CORE + "ipc" in s:
    print(f"IPC                     {s[CORE + 'ipc']:.3f}")
if CP + "trainings" in s:
    print(
        f"perceptron trainings    {s[CP + 'trainings']:,.0f} "
        f"({100 * s.get(CP + 'trainingRate', 0):.1f}% of commits)"
    )
    print(f"avg |y| at commit       {s.get(CP + 'avgOutputMagnitude', 0):.1f}")
    print(f"weight saturations      {s.get(CP + 'weightSaturations', 0):,.0f}")
