/* Program entry for freestanding RISC-V Linux binaries (gem5 SE mode).
 * The kernel (or gem5) leaves argc at 0(sp) and argv at 8(sp). */
    .section .text._start, "ax"
    .globl _start
_start:
    ld   a0, 0(sp)
    addi a1, sp, 8
    andi sp, sp, -16
    call main
    li   a7, 93          /* exit(main's return value) */
    ecall
1:  j 1b
