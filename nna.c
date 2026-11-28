#include "types.h"
#include "cpu.h"
#include "paging.h"
#include "vfs.h"
#include "nna.h"

extern void print(const char* text);

#define NNA_FILE_BUFFER_SIZE (USER_MEMORY_SIZE + NNA_HEADER_SIZE)
#define NNA_STACK_TOP (USER_VIRTUAL_BASE + USER_MEMORY_SIZE)

static uint8_t nna_file_buffer[NNA_FILE_BUFFER_SIZE];

static uint32_t align_up(uint32_t value)
{
    return (value + PAGING_PAGE_SIZE - 1) & ~(PAGING_PAGE_SIZE - 1);
}

static int has_magic(const NnaHeader* header)
{
    return header->magic[0] == 'N' &&
           header->magic[1] == 'N' &&
           header->magic[2] == 'A' &&
           header->magic[3] == '0';
}

static int validate_header(const NnaHeader* header, uint32_t file_size)
{
    if (file_size < NNA_HEADER_SIZE ||
        !has_magic(header) ||
        header->version != NNA_VERSION ||
        header->architecture != NNA_ARCH_I386 ||
        header->header_size != NNA_HEADER_SIZE ||
        header->code_memory_offset != 0 ||
        header->code_size == 0 ||
        header->code_file_offset != NNA_HEADER_SIZE ||
        header->code_file_offset > file_size ||
        header->code_size > file_size - header->code_file_offset ||
        header->data_file_offset !=
            header->code_file_offset + header->code_size ||
        header->data_memory_offset % PAGING_PAGE_SIZE != 0 ||
        header->data_memory_offset < align_up(header->code_size) ||
        header->data_memory_offset > USER_MEMORY_SIZE ||
        header->data_size > USER_MEMORY_SIZE - header->data_memory_offset ||
        header->bss_memory_offset !=
            header->data_memory_offset + header->data_size ||
        header->bss_size >
            USER_MEMORY_SIZE - header->bss_memory_offset ||
        header->required_memory_size !=
            header->bss_memory_offset + header->bss_size)
        return 0;

    if (header->entry_point < USER_VIRTUAL_BASE ||
        header->entry_point - USER_VIRTUAL_BASE >= header->code_size)
        return 0;

    if (header->code_file_offset > file_size ||
        header->code_size > file_size - header->code_file_offset ||
        header->data_file_offset > file_size ||
        header->data_size > file_size - header->data_file_offset)
        return 0;

    if (header->data_file_offset > file_size ||
        header->data_size > file_size - header->data_file_offset ||
        header->data_file_offset + header->data_size != file_size)
        return 0;

    if (header->required_memory_size >
            USER_MEMORY_SIZE - USER_STACK_SIZE -
                USER_STACK_GUARD_SIZE)
        return 0;

    return 1;
}

int nna_run_file(const char* path)
{
    uint32_t file_size = 0;
    uint8_t* memory;
    const NnaHeader* header;

    if (!paging_is_available())
    {
        print("\nPaging is unavailable; applications cannot run.");
        return 0;
    }

    if (!vfs_read_file(
            path,
            nna_file_buffer,
            sizeof(nna_file_buffer),
            &file_size))
    {
        print("\nApplication file could not be read or exceeds the loader limit.");
        return 0;
    }

    if (file_size < NNA_HEADER_SIZE)
    {
        print("\nInvalid NNA file: header is truncated.");
        return 0;
    }

    header = (const NnaHeader*)nna_file_buffer;
    if (!has_magic(header))
    {
        print("\nInvalid NNA file: signature mismatch.");
        return 0;
    }

    if (header->version != NNA_VERSION)
    {
        print("\nUnsupported NNA version.");
        return 0;
    }

    if (!validate_header(header, file_size))
    {
        print("\nInvalid NNA file: header, sections, entry point, or memory size.");
        return 0;
    }

    if (!paging_configure_user(
            header->code_size,
            header->data_memory_offset,
            header->required_memory_size))
    {
        print("\nApplication memory layout is not supported.");
        return 0;
    }

    memory = paging_user_memory();
    {
        uint32_t i;

        for (i = 0; i < header->code_size; i++)
            memory[i] = nna_file_buffer[header->code_file_offset + i];
        for (i = 0; i < header->data_size; i++)
            memory[header->data_memory_offset + i] =
                nna_file_buffer[header->data_file_offset + i];
    }

    cpu_prepare_user();
    paging_enter_user();
    user_enter(
        header->entry_point,
        NNA_STACK_TOP);
    print("\nApplication exited.");
    return 1;
}
