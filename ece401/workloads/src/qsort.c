/* Workload: quicksort of pseudo-random integers (data-dependent compares,
 * like the sorting inner loops of many SPEC int programs). */
#include "rt.h"

#ifndef N
#define N 40000
#endif

static void
swap(uint32_t *x, uint32_t *y)
{
    uint32_t t = *x;
    *x = *y;
    *y = t;
}

static void
quicksort(uint32_t *v, long lo, long hi)
{
    while (hi - lo > 16) {
        long mid = lo + (hi - lo) / 2;
        if (v[mid] < v[lo]) {
            swap(&v[mid], &v[lo]);
        }
        if (v[hi] < v[lo]) {
            swap(&v[hi], &v[lo]);
        }
        if (v[hi] < v[mid]) {
            swap(&v[hi], &v[mid]);
        }
        uint32_t p = v[mid];
        long i = lo, j = hi;
        while (i <= j) {
            while (v[i] < p) {
                i++;
            }
            while (v[j] > p) {
                j--;
            }
            if (i <= j) {
                swap(&v[i], &v[j]);
                i++;
                j--;
            }
        }
        if (j - lo < hi - i) { /* recurse into the smaller part */
            quicksort(v, lo, j);
            lo = i;
        } else {
            quicksort(v, i, hi);
            hi = j;
        }
    }
    for (long k = lo + 1; k <= hi; k++) { /* insertion sort */
        uint32_t x = v[k];
        long m = k - 1;
        while (m >= lo && v[m] > x) {
            v[m + 1] = v[m];
            m--;
        }
        v[m + 1] = x;
    }
}

int
main(void)
{
    uint64_t seed = 42, sum = 0, sum2 = 0, chk = 0;
    uint32_t *a = rt_alloc(N * sizeof(uint32_t));
    for (long i = 0; i < N; i++) {
        a[i] = (uint32_t)(rt_rand(&seed) >> 32);
        sum += a[i];
    }
    quicksort(a, 0, N - 1);
    int ok = 1;
    for (long i = 0; i < N; i++) {
        if (i && a[i - 1] > a[i]) {
            ok = 0;
        }
        sum2 += a[i];
        chk = chk * 31 + a[i];
    }
    rt_report("elements", N);
    rt_report("checksum", chk);
    return rt_finish(ok && sum == sum2);
}
