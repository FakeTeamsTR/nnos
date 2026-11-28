bits 32

global _start

section .text
_start:
    mov eax, 1
    mov ebx, message
    mov ecx, message_end - message
    int 0x80
    mov eax, 2
    xor ebx, ebx
    int 0x80

.halt:
    jmp .halt

section .rodata
message:
    db "Hello from nnos!"
message_end:
