/* Minimal freestanding runtime for the ECE 401 workloads.
 * No C library: system calls go straight to the kernel (gem5 SE mode), so
 * every simulated instruction belongs to the benchmark itself, similar to
 * the paper's traces, which excluded library code. */
#ifndef ECE401_RT_H
#define ECE401_RT_H

#include <stddef.h>
#include <stdint.h>

void rt_exit(int code) __attribute__((noreturn));
void rt_write(const char *s, size_t n);
void rt_puts(const char *s); /* no newline added */
void rt_put_u64(uint64_t v);
void rt_put_i64(int64_t v);
void rt_put_hex(uint64_t v);
void rt_newline(void);

/* Bump allocator over a static arena (never frees). */
void *rt_alloc(size_t n);

/* Deterministic xorshift64* pseudo-random numbers. */
static inline uint64_t
rt_rand(uint64_t *s)
{
    uint64_t x = *s;
    x ^= x >> 12;
    x ^= x << 25;
    x ^= x >> 27;
    *s = x;
    return x * 0x2545F4914F6CDD1DULL;
}

/* Report a result line "name: value" and a final PASS/FAIL verdict. */
void rt_report(const char *name, uint64_t value);
int rt_finish(int ok); /* prints PASS/FAIL, returns the exit code */

void *memcpy(void *dst, const void *src, size_t n);
void *memmove(void *dst, const void *src, size_t n);
void *memset(void *dst, int c, size_t n);
int memcmp(const void *a, const void *b, size_t n);
size_t strlen(const char *s);

#endif
