/* Targeted test (paper Sec. 5.2): branch B2 repeats random branch B1, but
 * 20 never-taken branches sit between them, so B1 is the 21st most recent
 * branch when B2 is predicted. Only a predictor with >= 21 bits of global
 * history can see it: the perceptron (h = 22-59 at 2-64 KB) learns B2,
 * gshare (h <= 15) and bi-mode (h <= 16) cannot.
 * Expected mispredictions per iteration: gshare/bi-mode ~1.0,
 * perceptron ~0.5 (only the random B1). */
#include "rt.h"

#define ITERS 20000

static volatile int vz; /* always 0 */
static volatile uint64_t sink, s1, s2;

#define F                                                                     \
    if (vz)                                                                   \
        sink++; /* one never-taken branch */
#define F5 F F F F F
#define F20 F5 F5 F5 F5

int
main(void)
{
    uint64_t seed = 0xABCDEF1ULL, n1 = 0;
    for (int i = 0; i < ITERS; i++) {
        int a = (rt_rand(&seed) >> 41) & 1;
        if (a) {
            s1++; /* B1: random */
        }
        F20              /* 20 filler branches */
            if (a) s2++; /* B2 = B1, 21 branches later */
        n1 += a;
    }
    rt_report("iterations", ITERS);
    rt_report("b1_taken", s1);
    return rt_finish(s1 == n1 && s2 == n1 && sink == 0);
}
