#include "types.h"
#include "cpu.h"
#include "paging.h"
#include "syscall.h"

extern void print_char(char value);

int syscall_dispatch(SyscallFrame* frame)
{
    if (!cpu_user_active || (frame->cs & 3) != 3)
    {
        frame->eax = 0xFFFFFFFFu;
        return 0;
    }

    if (frame->eax == NNOS_SYSCALL_WRITE)
    {
        uint32_t i;
        uint32_t address = frame->ebx;
        uint32_t length = frame->ecx;

        if (length == 0 || length > NNOS_SYSCALL_MAX_WRITE ||
            !paging_validate_user_buffer(address, length))
        {
            frame->eax = 0xFFFFFFFFu;
            return 0;
        }

        for (i = 0; i < length; i++)
            print_char(*(const char*)(address + i));

        frame->eax = 0;
        return 0;
    }

    if (frame->eax == NNOS_SYSCALL_EXIT)
    {
        cpu_user_active = 0;
        return 1;
    }

    frame->eax = 0xFFFFFFFFu;
    return 0;
}
