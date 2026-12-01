section .multiboot
align 4

multiboot_header:
    dd 0x1BADB002
    dd 0x00000000
    dd -(0x1BADB002 + 0x00000000)

section .text
bits 32

global start
extern init_c

start:
    cli
    cld
    mov esp, stack_top
    mov ebp, esp
    mov edi, 0xB8000
    push ebx
    push eax
    call init_c
    add esp, 8

hang:
    cli
    hlt
    jmp hang

section .bss
align 16
stack_bottom:
    resb 16384
stack_top:
