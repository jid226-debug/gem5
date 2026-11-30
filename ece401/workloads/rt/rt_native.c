/* Host (x86/ARM) version of the runtime, for checking a workload's logic
 * natively before simulating it: make native */
#include <stdlib.h>
#include <unistd.h>
#include "rt.h"

void
rt_exit(int code)
{
    _exit(code);
}
void
rt_write(const char *s, size_t n)
{
    if (write(1, s, n) < 0) {
        _exit(3);
    }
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
        v = -v;
    }
    rt_put_u64((uint64_t)v);
}
void
rt_put_hex(uint64_t v)
{
    (void)v;
    rt_puts("0x?");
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
void *
rt_alloc(size_t n)
{
    void *p = calloc(1, n);
    if (!p) {
        _exit(2);
    }
    return p;
}
