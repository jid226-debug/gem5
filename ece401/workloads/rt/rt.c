#include "rt.h"

#define SYS_write 64
#define SYS_exit 93

static long
syscall3(long n, long a0, long a1, long a2)
{
    register long r_a0 __asm__("a0") = a0;
    register long r_a1 __asm__("a1") = a1;
    register long r_a2 __asm__("a2") = a2;
    register long r_a7 __asm__("a7") = n;
    __asm__ volatile("ecall"
                     : "+r"(r_a0)
                     : "r"(r_a1), "r"(r_a2), "r"(r_a7)
                     : "memory");
    return r_a0;
}

void
rt_exit(int code)
{
    syscall3(SYS_exit, code, 0, 0);
    for (;;) {}
}

void
rt_write(const char *s, size_t n)
{
    syscall3(SYS_write, 1, (long)s, n);
}

void
rt_puts(const char *s)
{
    rt_write(s, strlen(s));
}

void
rt_newline(void)
{
    rt_write("\n", 1);
}

void
rt_put_u64(uint64_t v)
{
    char buf[24];
    int i = sizeof(buf);
    do {
        buf[--i] = (char)('0' + v % 10);
        v /= 10;
    } while (v);
    rt_write(buf + i, sizeof(buf) - i);
}

void
rt_put_i64(int64_t v)
{
    if (v < 0) {
        rt_write("-", 1);
        rt_put_u64((uint64_t)(-(v + 1)) + 1);
    } else {
        rt_put_u64((uint64_t)v);
    }
}

void
rt_put_hex(uint64_t v)
{
    char buf[18];
    buf[0] = '0';
    buf[1] = 'x';
    for (int i = 0; i < 16; i++) {
        unsigned d = (v >> (60 - 4 * i)) & 0xF;
        buf[2 + i] = (char)(d < 10 ? '0' + d : 'a' + d - 10);
    }
    rt_write(buf, sizeof(buf));
}

void
rt_report(const char *name, uint64_t value)
{
    rt_puts(name);
    rt_puts(": ");
    rt_put_u64(value);
    rt_newline();
}

int
rt_finish(int ok)
{
    rt_puts(ok ? "RESULT: PASS\n" : "RESULT: FAIL\n");
    return ok ? 0 : 1;
}

#define ARENA_BYTES (48u << 20)
static unsigned char arena[ARENA_BYTES] __attribute__((aligned(16)));
static size_t arena_used;

void *
rt_alloc(size_t n)
{
    n = (n + 15) & ~(size_t)15;
    if (arena_used + n > ARENA_BYTES) {
        rt_puts("rt_alloc: out of memory\n");
        rt_exit(2);
    }
    void *p = arena + arena_used;
    arena_used += n;
    return p;
}

/* The compiler may emit calls to these; keep them out of its own
 * pattern matching so they cannot call themselves. */
#if defined(__clang__)
#define NO_BUILTIN __attribute__((no_builtin))
#else
#define NO_BUILTIN                                                            \
    __attribute__((optimize("no-tree-loop-distribute-patterns")))
#endif

NO_BUILTIN void *
memcpy(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    while (n--) {
        *d++ = *s++;
    }
    return dst;
}

NO_BUILTIN void *
memmove(void *dst, const void *src, size_t n)
{
    unsigned char *d = dst;
    const unsigned char *s = src;
    if (d < s) {
        while (n--) {
            *d++ = *s++;
        }
    } else {
        d += n;
        s += n;
        while (n--) {
            *--d = *--s;
        }
    }
    return dst;
}

NO_BUILTIN void *
memset(void *dst, int c, size_t n)
{
    unsigned char *d = dst;
    while (n--) {
        *d++ = (unsigned char)c;
    }
    return dst;
}

NO_BUILTIN int
memcmp(const void *a, const void *b, size_t n)
{
    const unsigned char *x = a, *y = b;
    for (; n; n--, x++, y++) {
        if (*x != *y) {
            return *x - *y;
        }
    }
    return 0;
}

NO_BUILTIN size_t
strlen(const char *s)
{
    size_t n = 0;
    while (s[n]) {
        n++;
    }
    return n;
}
