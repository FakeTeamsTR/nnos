#ifndef MEMORY_H
#define MEMORY_H

#include "types.h"

typedef struct
{
    uint32_t heap_size;
    uint32_t free_bytes;
    uint32_t allocated_bytes;
    uint32_t allocation_count;
} MemoryStats;

void memory_initialize(void);
uint32_t memory_available_kb(uint32_t multiboot_magic, uint32_t multiboot_info);
void* kmalloc(uint32_t size);
void* kcalloc(uint32_t count, uint32_t size);
void* krealloc(void* pointer, uint32_t size);
void kfree(void* pointer);
MemoryStats memory_stats(void);

void* malloc(uint32_t size);
void* calloc(uint32_t count, uint32_t size);
void* realloc(void* pointer, uint32_t size);
void free(void* pointer);

#endif
