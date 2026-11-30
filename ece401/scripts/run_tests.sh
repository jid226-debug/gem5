#!/usr/bin/env bash
# ECE 401 functional tests for the perceptron predictor.
#   1. Unit tests of the perceptron core (no gem5 needed).
#   2. Targeted gem5 runs whose expected behavior follows from the paper:
#      - AND of two branches is linearly separable: perceptron and gshare
#        both learn it (~1.0 mispredictions per iteration, from the two
#        random branches).
#      - XOR is not: gshare learns it (~1.0), the perceptron cannot (~1.5).
#      - A branch correlated with one 21 branches back: only a predictor
#        with >= 21 history bits learns it (perceptron at 4 KB, h = 28:
#        ~0.5; gshare h = 8 and perceptron at 1 KB, h = 12: ~1.0).
# Usage (from the gem5 repository root): bash ece401/scripts/run_tests.sh
set -u
ROOT=$(cd "$(dirname "$0")/../.." && pwd)
cd "$ROOT"
GEM5=${GEM5:-build/RISCV/gem5.opt}
OUT=${OUT:-/tmp/ece401_tests}
pass=0; fail=0
ok()  { echo "  PASS  $*"; pass=$((pass + 1)); }
bad() { echo "  FAIL  $*"; fail=$((fail + 1)); }

echo "== 1. Perceptron core unit tests"
if g++ -std=c++17 -O2 -Wall -Wextra -I src \
       ece401/tests/unit/test_perceptron_core.cc \
       -o /tmp/test_perceptron_core && /tmp/test_perceptron_core; then
    ok "unit tests"
else
    bad "unit tests"
fi

echo "== 2. Targeted gem5 tests (atomic CPU)"
run() {   # run <test> <bp> <budget_kb> -> prints mispredictions/iteration
    local d="$OUT/$1-$2-$3KB"
    mkdir -p "$d"
    "$GEM5" -d "$d" -re ece401/configs/bp_config.py --cpu atomic --bp "$2" \
        --budget-kb "$3" "ece401/workloads/bin/$1.riscv" >/dev/null 2>&1
    if ! grep -q "RESULT: PASS" "$d"/simout* 2>/dev/null; then
        echo "nan"; return
    fi
    python3 - "$d" <<'PY'
import sys
sys.path.insert(0, "ece401/scripts")
from collect_stats import BP, read_stats
s = read_stats(sys.argv[1] + "/stats.txt")
keys = ("condWrongBasePred", "condWrongOverridden")
print(f"{sum(s.get(BP + k, 0) for k in keys) / 20000:.3f}")
PY
}
check() {   # check <label> <value> <op> <limit>
    if [ "$2" = nan ]; then bad "$1: run failed"; return; fi
    if python3 -c "import sys; sys.exit(0 if $2 $3 $4 else 1)"; then
        ok "$1 = $2 (expect $3 $4)"
    else
        bad "$1 = $2 (expect $3 $4)"
    fi
}
check "AND, perceptron 4KB" "$(run t_and perceptron 4)" "<" 1.15
check "AND, gshare 4KB"     "$(run t_and gshare 4)"     "<" 1.15
check "XOR, gshare 4KB"     "$(run t_xor gshare 4)"     "<" 1.15
check "XOR, perceptron 4KB" "$(run t_xor perceptron 4)" ">" 1.35
check "long history, perceptron 4KB (h=28)" "$(run t_longhist perceptron 4)" "<" 0.65
check "long history, gshare 4KB (h=8)"      "$(run t_longhist gshare 4)"     ">" 0.90
check "long history, perceptron 1KB (h=12)" "$(run t_longhist perceptron 1)" ">" 0.90

echo "== $pass passed, $fail failed"
[ "$fail" -eq 0 ]
