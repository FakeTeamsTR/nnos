#ifndef PAGING_H
#define PAGING_H

#include "types.h"

#define PAGING_PAGE_SIZE 4096u
#define USER_VIRTUAL_BASE 0x40000000u
#define USER_MEMORY_SIZE 0x00100000u
#define USER_STACK_SIZE 0x00004000u
#define USER_STACK_GUARD_SIZE PAGING_PAGE_SIZE

int paging_initialize(void);
int paging_is_available(void);
uint8_t* paging_user_memory(void);
int paging_validate_user_buffer(uint32_t address, uint32_t size);
int paging_configure_user(
    uint32_t code_size,
    uint32_t data_offset,
    uint32_t memory_size);
void paging_enter_user(void);
void paging_leave_user(void);

#endif
