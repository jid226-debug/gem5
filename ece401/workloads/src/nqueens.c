/* Workload: backtracking search (N-queens) with array-based conflict
 * checks; deep recursion and correlated branches, in the spirit of game-
 * tree and constraint search in 186.crafty / 197.parser. */
#include "rt.h"

#ifndef NQ
#define NQ 9
#endif

static int col[NQ], diag1[2 * NQ], diag2[2 * NQ];
static long solutions, nodes;

static void
place(int row)
{
    if (row == NQ) {
        solutions++;
        return;
    }
    for (int c = 0; c < NQ; c++) {
        nodes++;
        if (col[c] || diag1[row + c] || diag2[row - c + NQ]) {
            continue;
        }
        col[c] = diag1[row + c] = diag2[row - c + NQ] = 1;
        place(row + 1);
        col[c] = diag1[row + c] = diag2[row - c + NQ] = 0;
    }
}

int
main(void)
{
    static const long known[] = {1,  1,  0,   0,   2,    10,   4,
                                 40, 92, 352, 724, 2680, 14200};
    long total = 0;
    int ok = 1;
    for (int pass = 0; pass < 2; pass++) { /* run twice: warm + steady */
        solutions = 0;
        place(0);
        ok &= solutions == known[NQ];
        total += solutions;
    }
    rt_report("n", NQ);
    rt_report("solutions", solutions);
    rt_report("nodes", nodes);
    return rt_finish(ok && total == 2 * known[NQ]);
}
