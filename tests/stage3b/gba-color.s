@ Original, silent test cartridge. 4x4 pixel square: red idle, green on A.
@ Contains no Nintendo BIOS, boot logo, game code or assets.
.syntax unified
.arm
.section .text
.global _start
_start:
    b boot
    .org 0xa0
    .ascii "BP16QA      "
    .ascii "BP3B00"
    .byte 0x96
    .org 0xc0
boot:
    mov r0, #0x04000000
    ldr r1, =0x403
    strh r1, [r0]
    ldr r2, =0x04000130
    ldr r3, =0x06000000
loop:
    ldrh r1, [r2]
    tst r1, #1
    movne r4, #0x1f
    moveq r4, #0x3e0
    mov r5, r3
    mov r6, #4
rows:
    strh r4, [r5, #0]
    strh r4, [r5, #2]
    strh r4, [r5, #4]
    strh r4, [r5, #6]
    add r5, r5, #480
    subs r6, r6, #1
    bne rows
    b loop
