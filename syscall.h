#ifndef SYSCALL_H
#define SYSCALL_H

#include "types.h"

#define NNOS_SYSCALL_WRITE 1u
#define NNOS_SYSCALL_EXIT 2u
#define NNOS_SYSCALL_MAX_WRITE 4096u

typedef struct
{
    uint32_t edi;
    uint32_t esi;
    uint32_t ebp;
    uint32_t saved_esp;
    uint32_t ebx;
    uint32_t edx;
    uint32_t ecx;
    uint32_t eax;
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
    uint32_t user_esp;
    uint32_t user_ss;
} SyscallFrame;

int syscall_dispatch(SyscallFrame* frame);

#endif
