; boot.asm - Bootloader Multiboot & Low-level CPU routines untuk SOS (x86 32-bit)
bits 32

MBALIGN  equ  1 << 0
MEMINFO  equ  1 << 1
FLAGS    equ  MBALIGN | MEMINFO
MAGIC    equ  0x1BADB002
CHECKSUM equ -(MAGIC + FLAGS)

section .multiboot
align 4
    dd MAGIC
    dd FLAGS
    dd CHECKSUM

section .bss
align 16
stack_bottom:
    resb 16384 ; 16 KiB kernel stack
stack_top:

section .text
global _start
extern kernel_main

_start:
    mov esp, stack_top
    call kernel_main
    cli
.hang:
    hlt
    jmp .hang

; Load IDT
global idt_load
idt_load:
    mov eax, [esp + 4]
    lidt [eax]
    ret

; Timer IRQ0 Handler (Preemptive Context Switch)
extern timer_handler_c
extern yield_handler_c
global irq0_stub
irq0_stub:
    pusha                   ; Simpan register umum (EAX, ECX, EDX, EBX, ESP, EBP, ESI, EDI)
    push esp                ; Argumen untuk timer_handler_c(uint32_t esp)
    call timer_handler_c
    mov esp, eax            ; Ganti stack pointer ke thread berikutnya!
    popa                    ; Pulihkan register thread baru
    iret                    ; Kembali ke thread baru (otomatis re-enable interrupts jika EFLAGS IF=1)

; Cooperative / Manual Yield Trigger via Software Interrupt (int 0x80)
global isr80_stub
isr80_stub:
    pusha
    push esp
    call yield_handler_c
    mov esp, eax
    popa
    iret
