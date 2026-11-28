#ifndef NNA_H
#define NNA_H

#include "types.h"

#define NNA_VERSION 1u
#define NNA_ARCH_I386 1u
#define NNA_HEADER_SIZE 52u

typedef struct __attribute__((packed))
{
    uint8_t magic[4];
    uint16_t version;
    uint16_t architecture;
    uint32_t header_size;
    uint32_t entry_point;
    uint32_t code_file_offset;
    uint32_t code_memory_offset;
    uint32_t code_size;
    uint32_t data_file_offset;
    uint32_t data_memory_offset;
    uint32_t data_size;
    uint32_t bss_memory_offset;
    uint32_t bss_size;
    uint32_t required_memory_size;
} NnaHeader;

typedef char nna_header_size_must_be_52[
    sizeof(NnaHeader) == NNA_HEADER_SIZE ? 1 : -1
];

int nna_run_file(const char* path);

#endif
