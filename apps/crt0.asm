bits 32

global _start
extern main

section .text.start
_start:
    call main
    mov ebx, eax
    mov eax, 2
    int 0x80

.halt:
    jmp .halt
