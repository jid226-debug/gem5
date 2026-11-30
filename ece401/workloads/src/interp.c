/* Workload: a stack-based bytecode interpreter running two small programs
 * (prime counting and Collatz step counting). The dispatch loop and the
 * data-dependent jumps resemble interpreters such as 253.perlbmk. */
#include "rt.h"

#ifndef PRIME_LIMIT
#define PRIME_LIMIT 2500
#endif
#ifndef COLLATZ_LIMIT
#define COLLATZ_LIMIT 600
#endif

enum
{
    PUSH,
    LOAD,
    STORE,
    ADD,
    SUB,
    MUL,
    MOD,
    DIV,
    LT,
    EQ,
    JZ,
    JMP,
    HALT
};

static long prog[256];
static int plen;
static int labels[16];
static int fix_at[32], fix_label[32], nfix;

static void
emit(long op)
{
    prog[plen++] = op;
}
static void
emit2(long op, long arg)
{
    prog[plen++] = op;
    prog[plen++] = arg;
}
static void
label(int l)
{
    labels[l] = plen;
}
static void
jump(long op, int l)
{
    prog[plen++] = op;
    fix_at[nfix] = plen;
    fix_label[nfix++] = l;
    prog[plen++] = 0;
}
static void
resolve(void)
{
    for (int i = 0; i < nfix; i++) {
        prog[fix_at[i]] = labels[fix_label[i]];
    }
    nfix = 0;
}

static long
run(long *vars)
{
    long stack[64];
    int sp = 0, pc = 0;
    long steps = 0;
    for (;;) {
        long op = prog[pc++];
        steps++;
        switch (op) {
            case PUSH:
                stack[sp++] = prog[pc++];
                break;
            case LOAD:
                stack[sp++] = vars[prog[pc++]];
                break;
            case STORE:
                vars[prog[pc++]] = stack[--sp];
                break;
            case ADD:
                sp--;
                stack[sp - 1] += stack[sp];
                break;
            case SUB:
                sp--;
                stack[sp - 1] -= stack[sp];
                break;
            case MUL:
                sp--;
                stack[sp - 1] *= stack[sp];
                break;
            case MOD:
                sp--;
                stack[sp - 1] %= stack[sp];
                break;
            case DIV:
                sp--;
                stack[sp - 1] /= stack[sp];
                break;
            case LT:
                sp--;
                stack[sp - 1] = stack[sp - 1] < stack[sp];
                break;
            case EQ:
                sp--;
                stack[sp - 1] = stack[sp - 1] == stack[sp];
                break;
            case JZ:
                pc = stack[--sp] ? pc + 1 : prog[pc];
                break;
            case JMP:
                pc = prog[pc];
                break;
            case HALT:
                return steps;
            default:
                return -1;
        }
    }
}

/* vars: 0 = n, 1 = d, 2 = isprime, 3 = count, 4 = x, 5 = steps */
static void
build_primes(void)
{
    plen = 0;
    emit2(PUSH, 2);
    emit2(STORE, 0); /* n = 2 */
    emit2(PUSH, 0);
    emit2(STORE, 3); /* count = 0 */
    label(0);        /* outer: */
    emit2(LOAD, 0);
    emit2(PUSH, PRIME_LIMIT);
    emit(LT);
    jump(JZ, 1); /* while n < LIMIT */
    emit2(PUSH, 2);
    emit2(STORE, 1); /* d = 2 */
    emit2(PUSH, 1);
    emit2(STORE, 2); /* isprime = 1 */
    label(2);        /* inner: */
    emit2(LOAD, 1);
    emit2(LOAD, 1);
    emit(MUL);
    emit2(LOAD, 0);
    emit2(PUSH, 1);
    emit(ADD);
    emit(LT);
    jump(JZ, 3); /* while d*d < n+1 */
    emit2(LOAD, 0);
    emit2(LOAD, 1);
    emit(MOD);
    emit2(PUSH, 0);
    emit(EQ);
    jump(JZ, 4); /* if n % d == 0 */
    emit2(PUSH, 0);
    emit2(STORE, 2);
    jump(JMP, 3); /*   isprime = 0; break */
    label(4);
    emit2(LOAD, 1);
    emit2(PUSH, 1);
    emit(ADD);
    emit2(STORE, 1); /* d++ */
    jump(JMP, 2);
    label(3); /* done: */
    emit2(LOAD, 3);
    emit2(LOAD, 2);
    emit(ADD);
    emit2(STORE, 3);
    emit2(LOAD, 0);
    emit2(PUSH, 1);
    emit(ADD);
    emit2(STORE, 0); /* n++ */
    jump(JMP, 0);
    label(1);
    emit(HALT);
    resolve();
}

static void
build_collatz(void)
{
    plen = 0;
    emit2(PUSH, 1);
    emit2(STORE, 0); /* n = 1 */
    emit2(PUSH, 0);
    emit2(STORE, 5); /* steps = 0 */
    label(0);
    emit2(LOAD, 0);
    emit2(PUSH, COLLATZ_LIMIT);
    emit(LT);
    jump(JZ, 1); /* while n < LIMIT */
    emit2(LOAD, 0);
    emit2(STORE, 4); /* x = n */
    label(2);
    emit2(LOAD, 4);
    emit2(PUSH, 1);
    emit(EQ);
    emit2(PUSH, 0);
    emit(EQ);
    jump(JZ, 3); /* while x != 1 */
    emit2(LOAD, 4);
    emit2(PUSH, 2);
    emit(MOD);
    jump(JZ, 4); /* if x odd */
    emit2(LOAD, 4);
    emit2(PUSH, 3);
    emit(MUL);
    emit2(PUSH, 1);
    emit(ADD);
    emit2(STORE, 4);
    jump(JMP, 5); /*   x = 3x + 1 */
    label(4);
    emit2(LOAD, 4);
    emit2(PUSH, 2);
    emit(DIV);
    emit2(STORE, 4); /* x /= 2 */
    label(5);
    emit2(LOAD, 5);
    emit2(PUSH, 1);
    emit(ADD);
    emit2(STORE, 5); /* steps++ */
    jump(JMP, 2);
    label(3);
    emit2(LOAD, 0);
    emit2(PUSH, 1);
    emit(ADD);
    emit2(STORE, 0); /* n++ */
    jump(JMP, 0);
    label(1);
    emit(HALT);
    resolve();
}

int
main(void)
{
    long vars[8] = {0};
    build_primes();
    long steps1 = run(vars);
    long primes = vars[3];

    long vars2[8] = {0};
    build_collatz();
    long steps2 = run(vars2);
    long collatz = vars2[5];

    /* Reference results computed directly in C. */
    long ref_primes = 0;
    for (long n = 2; n < PRIME_LIMIT; n++) {
        int isp = 1;
        for (long d = 2; d * d <= n; d++) {
            if (n % d == 0) {
                isp = 0;
                break;
            }
        }
        ref_primes += isp;
    }
    long ref_collatz = 0;
    for (long n = 1; n < COLLATZ_LIMIT; n++) {
        for (long x = n; x != 1; ref_collatz++) {
            x = (x & 1) ? 3 * x + 1 : x / 2;
        }
    }
    rt_report("primes", primes);
    rt_report("collatz_steps", collatz);
    rt_report("bytecodes_executed", steps1 + steps2);
    return rt_finish(steps1 > 0 && steps2 > 0 && primes == ref_primes &&
                     collatz == ref_collatz);
}
