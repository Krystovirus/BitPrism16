@ Original silent synthetic stationary title picture, no commercial ROM material.
@ Three colored bands supply >=3 stable colors for the actual fork title extractor.
.syntax unified
.arm
.section .text
.global _start
_start:
    b boot
    .org 0xa0
    .ascii "BP16TITLE   "
    .ascii "BP3T00"
    .byte 0x96
    .org 0xc0
boot:
    mov r0, #0x04000000
    ldr r1, =0x403
    strh r1, [r0]
    ldr r3, =0x06000000
    mov r4, #0x1f
    mov r5, #80
    bl band
    mov r4, #0x3e0
    mov r5, #40
    bl band
    mov r4, #0x7c00
    mov r5, #40
    bl band
idle:
    b idle
band:
    mov r6, #240
row:
    strh r4, [r3], #2
    subs r6, r6, #1
    bne row
    subs r5, r5, #1
    bne band
    bx lr
