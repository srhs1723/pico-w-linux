/* SPDX-License-Identifier: MIT */
/* Original Linux EABI Thumb-v6M entry and raw syscalls. No board registers. */
.syntax unified
.cpu cortex-m0plus
.thumb
.section .text.start,"ax",%progbits
.global _start
.type _start,%function
.thumb_func
_start:
    /* Linux v4.4 ARM bFLT initial stack = argc, argv pointer, envp pointer. */
    mov r2, sp
    mov r0, r2
    movs r1, #7
    bics r0, r1
    mov sp, r0
    ldr r0,[r2]
    ldr r1,[r2,#4]
    bl shell_main
    movs r7, #1      /* exit: only non-PID1 shell reaches here */
    svc #0
1:  b 1b
.size _start, .-_start

.section .text.syscall,"ax",%progbits
.global sc3
.type sc3,%function
.thumb_func
sc3:
    push {r7,lr}
    mov r7,r0
    mov r0,r1
    mov r1,r2
    mov r2,r3
    svc #0
    pop {r7,pc}
.size sc3, .-sc3

.global sc5
.type sc5,%function
.thumb_func
sc5:
    push {r4,r5,r7,lr}
    mov r7,r0
    mov r0,r1
    mov r1,r2
    mov r2,r3
    ldr r3,[sp,#16]
    ldr r4,[sp,#20]
    svc #0
    pop {r4,r5,r7,pc}
.size sc5, .-sc5

/* vfork shares the parent's process memory. Child never stores stack data
 * or runs C before execve/exit. Parent's saved registers are never modified. */
.global spawn_exec
.type spawn_exec,%function
.thumb_func
spawn_exec:
    push {r4-r7,lr}
    mov r4,r0
    mov r5,r1
    mov r6,r2
    movs r7,#190     /* vfork */
    svc #0
    cmp r0,#0
    bne 2f
    mov r0,r4
    mov r1,r5
    mov r2,r6
    movs r7,#11      /* execve */
    svc #0
    movs r0,#127
    movs r7,#1
    svc #0
1:  b 1b
2:  pop {r4-r7,pc}
.size spawn_exec, .-spawn_exec

.section .note.GNU-stack,"",%progbits
