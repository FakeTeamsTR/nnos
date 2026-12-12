#ifndef CPU_H
#define CPU_H

#include "types.h"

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
    uint32_t vector;
    uint32_t error_code;
    uint32_t eip;
    uint32_t cs;
    uint32_t eflags;
    uint32_t user_esp;
    uint32_t user_ss;
} CpuInterruptFrame;

extern volatile uint32_t cpu_user_active;

void cpu_initialize(void);
void cpu_prepare_user(void);
void cpu_enable_irq(uint8_t line);
int cpu_exception_handler(CpuInterruptFrame* frame);
void user_enter(uint32_t entry_point, uint32_t user_stack);

#endif
