/* SPDX-License-Identifier: MIT */
/* Bare-metal entry for qemu-system-arm -kernel (ELF entry, SVC mode, MMU and caches off). */
    .syntax unified
    .arm
    .section .text.start, "ax"
    .global _start
_start:
    cpsid   if
    ldr     r0, =vectors
    mcr     p15, 0, r0, c12, c0, 0          @ VBAR
    ldr     sp, =__stack_top
    ldr     r0, =__bss_start
    ldr     r1, =__bss_end
    mov     r2, #0
1:  cmp     r0, r1
    strlo   r2, [r0], #4
    blo     1b
    bl      emu_target_main                  @ Thumb: ld.lld turns this into BLX
2:  b       2b

    .balign 32
vectors:
    b       exc_reset
    b       exc_undef
    b       exc_svc
    b       exc_pabt
    b       exc_dabt
    b       exc_reset
    b       exc_irq
    b       exc_fiq

    .macro  report name
exc_\name:
    mov     r2, lr
    ldr     r1, =msg_\name
    mov     r0, #4                           @ SYS_WRITE0
    svc     0x123456                         @ ARM-state semihosting
    ldr     r1, =0x20023                     @ ADP_Stopped_RunTimeErrorUnknown
    mov     r0, #0x18                        @ SYS_EXIT
    svc     0x123456
3:  b       3b
    .endm
    report reset
    report undef
    report svc
    report pabt
    report dabt
    report irq
    report fiq

    .section .rodata.msgs, "a"
msg_reset: .asciz "EXCEPTION reset\n"
msg_undef: .asciz "EXCEPTION undefined instruction\n"
msg_svc:   .asciz "EXCEPTION svc\n"
msg_pabt:  .asciz "EXCEPTION prefetch abort\n"
msg_dabt:  .asciz "EXCEPTION data abort\n"
msg_irq:   .asciz "EXCEPTION irq\n"
msg_fiq:   .asciz "EXCEPTION fiq\n"
