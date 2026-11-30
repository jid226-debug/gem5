/* Targeted test (paper Sec. 3.4 / 5.6): branch B3 is the XOR of the two
 * random branches just before it. XOR is not linearly separable, so a
 * perceptron cannot learn B3 (~50% wrong) while gshare can (~0% wrong).
 * Expected mispredictions per iteration: gshare ~1.0, perceptron ~1.5. */
#include "rt.h"

#define ITERS 20000

static volatile uint64_t s1, s2, s3; /* volatile: each if stays a branch */

int
main(void)
{
    uint64_t seed = 0x1234567ULL, n1 = 0, n2 = 0, n3 = 0;
    for (int i = 0; i < ITERS; i++) {
        uint64_t r = rt_rand(&seed);
        int a = (r >> 33) & 1, b = (r >> 47) & 1;
        if (a) {
            s1++; /* B1: random */
        }
        if (b) {
            s2++; /* B2: random */
        }
        if (a ^ b) {
            s3++; /* B3 = B1 xor B2 */
        }
        n1 += a;
        n2 += b;
        n3 += a ^ b;
    }
    rt_report("iterations", ITERS);
    rt_report("b3_taken", s3);
    return rt_finish(s1 == n1 && s2 == n2 && s3 == n3);
}
