#!/usr/bin/env bash
# Short live demo for the presentation (about 1 minute):
#   gshare vs. perceptron on the XOR test and the long-history test, then
#   a few lines of the perceptron's own debug trace.
# Usage (from the gem5 repository root): bash ece401/scripts/demo.sh
set -e
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
GEM5=${GEM5:-build/RISCV/gem5.opt}
for t in t_xor t_longhist; do
  for bp in gshare perceptron; do
    d=/tmp/ece401_demo/$t-$bp
    echo "=== $t with $bp (4 KB budget)"
    "$GEM5" -d "$d" -re ece401/configs/bp_config.py --cpu atomic --bp $bp \
        --budget-kb 4 ece401/workloads/bin/$t.riscv
    grep -h "RESULT\|PerceptronBP:\|GshareBP:" "$d"/simout* "$d"/simerr* || true
    python3 ece401/scripts/bp_summary.py "$d" | sed -n '2,5p'
  done
done
echo "=== perceptron debug trace (first lines)"
"$GEM5" --debug-flags=Perceptron -d /tmp/ece401_demo/trace \
    ece401/configs/bp_config.py --cpu atomic --bp perceptron --budget-kb 4 \
    ece401/workloads/bin/t_xor.riscv 2>&1 | grep "commit PC" | sed -n '2000,2008p'
