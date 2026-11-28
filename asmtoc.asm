global ASMTOC
extern init_c

section .text
ASMTOC:
    call init_c
    ret

section .bss
align 4
global user_saved_esp
user_saved_esp:
    resd 1
