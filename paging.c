#include "types.h"
#include "paging.h"

#define PAGE_PRESENT 0x001u
#define PAGE_WRITABLE 0x002u
#define PAGE_USER 0x004u
#define PAGE_TABLE_ENTRIES 1024u
#define PAGE_DIRECTORY_ENTRIES 1024u
#define PAGE_TABLE_SPAN 0x00400000u
#define MAX_KERNEL_PAGE_TABLES 64u
#define USER_DIRECTORY_INDEX (USER_VIRTUAL_BASE >> 22)
#define USER_PAGE_COUNT (USER_MEMORY_SIZE / PAGING_PAGE_SIZE)
#define USER_STACK_BOTTOM (USER_MEMORY_SIZE - USER_STACK_SIZE)

extern uint8_t kernel_end;

static uint32_t page_directory[PAGE_DIRECTORY_ENTRIES]
    __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint32_t kernel_page_tables[MAX_KERNEL_PAGE_TABLES]
    [PAGE_TABLE_ENTRIES] __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint32_t user_page_table[PAGE_TABLE_ENTRIES]
    __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint8_t user_memory_pool[USER_MEMORY_SIZE]
    __attribute__((aligned(PAGING_PAGE_SIZE)));
static uint32_t saved_cr0;
static int paging_ready;
static int paging_active;

static void zero_bytes(uint8_t* buffer, uint32_t size)
{
    uint32_t i;

    for (i = 0; i < size; i++)
        buffer[i] = 0;
}

static uint32_t align_up(uint32_t value)
{
    return (value + PAGING_PAGE_SIZE - 1) & ~(PAGING_PAGE_SIZE - 1);
}

int paging_initialize(void)
{
    uint32_t end = (uint32_t)&kernel_end;
    uint32_t table_count;
    uint32_t directory_index;
    uint32_t i;

    paging_ready = 0;
    paging_active = 0;

    if (end == 0 ||
        end > MAX_KERNEL_PAGE_TABLES * PAGE_TABLE_SPAN ||
        USER_DIRECTORY_INDEX < (end + PAGE_TABLE_SPAN - 1) /
            PAGE_TABLE_SPAN)
        return 0;

    for (i = 0; i < PAGE_DIRECTORY_ENTRIES; i++)
        page_directory[i] = 0;

    for (i = 0; i < MAX_KERNEL_PAGE_TABLES * PAGE_TABLE_ENTRIES; i++)
        ((uint32_t*)kernel_page_tables)[i] = 0;

    for (i = 0; i < PAGE_TABLE_ENTRIES; i++)
        user_page_table[i] = 0;

    table_count = (end + PAGE_TABLE_SPAN - 1) / PAGE_TABLE_SPAN;
    if (table_count == 0)
        table_count = 1;

    for (directory_index = 0;
         directory_index < table_count;
         directory_index++)
    {
        uint32_t page_index;
        uint32_t physical_base = directory_index * PAGE_TABLE_SPAN;

        page_directory[directory_index] =
            (uint32_t)&kernel_page_tables[directory_index][0] |
            PAGE_PRESENT | PAGE_WRITABLE;

        for (page_index = 0; page_index < PAGE_TABLE_ENTRIES; page_index++)
        {
            uint32_t physical = physical_base +
                page_index * PAGING_PAGE_SIZE;

            if (physical < end)
                kernel_page_tables[directory_index][page_index] =
                    physical | PAGE_PRESENT | PAGE_WRITABLE;
        }
    }

    kernel_page_tables[0][0xB8] =
        0x000B8000u | PAGE_PRESENT | PAGE_WRITABLE;
    page_directory[USER_DIRECTORY_INDEX] =
        (uint32_t)user_page_table |
        PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;

    paging_ready = 1;
    return 1;
}

int paging_is_available(void)
{
    return paging_ready;
}

uint8_t* paging_user_memory(void)
{
    return user_memory_pool;
}

int paging_validate_user_buffer(uint32_t address, uint32_t size)
{
    uint32_t first_page;
    uint32_t last_page;
    uint32_t page;

    if (!paging_active || size == 0 ||
        address < USER_VIRTUAL_BASE ||
        address >= USER_VIRTUAL_BASE + USER_MEMORY_SIZE ||
        size > USER_VIRTUAL_BASE + USER_MEMORY_SIZE - address)
        return 0;

    first_page = (address - USER_VIRTUAL_BASE) / PAGING_PAGE_SIZE;
    last_page =
        (address + size - 1 - USER_VIRTUAL_BASE) / PAGING_PAGE_SIZE;

    for (page = first_page; page <= last_page; page++)
    {
        if ((user_page_table[page] & (PAGE_PRESENT | PAGE_USER)) !=
            (PAGE_PRESENT | PAGE_USER))
            return 0;
    }

    return 1;
}

int paging_configure_user(
    uint32_t code_size,
    uint32_t data_offset,
    uint32_t memory_size)
{
    uint32_t code_page_end;
    uint32_t data_page_end;
    uint32_t stack_page;
    uint32_t i;

    if (!paging_ready || paging_active ||
        code_size == 0 || data_offset % PAGING_PAGE_SIZE != 0 ||
        data_offset < align_up(code_size) ||
        memory_size < data_offset ||
        memory_size > USER_STACK_BOTTOM - USER_STACK_GUARD_SIZE)
        return 0;

    zero_bytes(user_memory_pool, USER_MEMORY_SIZE);
    for (i = 0; i < USER_PAGE_COUNT; i++)
        user_page_table[i] = 0;

    code_page_end = align_up(code_size) / PAGING_PAGE_SIZE;
    data_page_end = align_up(memory_size) / PAGING_PAGE_SIZE;

    for (i = 0; i < code_page_end; i++)
    {
        uint32_t physical =
            (uint32_t)&user_memory_pool[i * PAGING_PAGE_SIZE];
        user_page_table[i] = physical | PAGE_PRESENT | PAGE_USER;
    }

    for (i = data_offset / PAGING_PAGE_SIZE;
         i < data_page_end;
         i++)
    {
        uint32_t physical =
            (uint32_t)&user_memory_pool[i * PAGING_PAGE_SIZE];
        user_page_table[i] =
            physical | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    }

    stack_page = USER_STACK_BOTTOM / PAGING_PAGE_SIZE;
    for (i = stack_page; i < USER_PAGE_COUNT; i++)
    {
        uint32_t physical =
            (uint32_t)&user_memory_pool[i * PAGING_PAGE_SIZE];
        user_page_table[i] =
            physical | PAGE_PRESENT | PAGE_WRITABLE | PAGE_USER;
    }

    return 1;
}

void paging_enter_user(void)
{
    uint32_t cr0;
    uint32_t page_directory_address;

    if (!paging_ready || paging_active)
        return;

    __asm__ volatile ("mov %%cr0, %0" : "=r"(saved_cr0));
    page_directory_address = (uint32_t)page_directory;
    __asm__ volatile ("mov %0, %%cr3" : : "r"(page_directory_address) : "memory");

    cr0 = saved_cr0 | 0x80010000u;
    __asm__ volatile (
        "mov %0, %%cr0\n"
        "jmp 1f\n"
        "1:"
        :
        : "r"(cr0)
        : "memory"
    );
    paging_active = 1;
}

void paging_leave_user(void)
{
    if (!paging_active)
        return;

    __asm__ volatile (
        "mov %0, %%cr0\n"
        "jmp 1f\n"
        "1:"
        :
        : "r"(saved_cr0)
        : "memory"
    );
    paging_active = 0;
}
