#include "types.h"
#include "memory.h"

#define MEMORY_ALIGNMENT 16u
#define MEMORY_HEAP_SIZE (256u * 1024u)
#define MEMORY_BLOCK_MAGIC 0x4E4E4D42u
#define MEMORY_MIN_SPLIT 32u

typedef struct MemoryBlock
{
    uint32_t magic;
    uint32_t size;
    uint32_t flags;
    struct MemoryBlock* next;
} MemoryBlock;

static uint8_t kernel_heap[MEMORY_HEAP_SIZE]
    __attribute__((aligned(MEMORY_ALIGNMENT)));
static MemoryBlock* first_block;
static uint32_t heap_initialized;
static uint32_t allocated_bytes;
static uint32_t allocation_count;

uint32_t memory_available_kb(
    uint32_t multiboot_magic,
    uint32_t multiboot_info)
{
    const uint32_t* info = (const uint32_t*)multiboot_info;

    if (multiboot_magic != 0x2BADB002u ||
        multiboot_info == 0 ||
        (info[0] & 0x01u) == 0)
        return 0;

    return info[1] + info[2];
}

static uint32_t align_up(uint32_t value)
{
    return (value + MEMORY_ALIGNMENT - 1u) &
        ~(MEMORY_ALIGNMENT - 1u);
}

static uint32_t block_size(MemoryBlock* block)
{
    return block->size;
}

void memory_initialize(void)
{
    uint32_t i;

    for (i = 0; i < MEMORY_HEAP_SIZE; i++)
        kernel_heap[i] = 0;

    first_block = (MemoryBlock*)kernel_heap;
    first_block->magic = MEMORY_BLOCK_MAGIC;
    first_block->size = MEMORY_HEAP_SIZE - sizeof(MemoryBlock);
    first_block->flags = 0;
    first_block->next = 0;
    allocated_bytes = 0;
    allocation_count = 0;
    heap_initialized = 1;
}

void* kmalloc(uint32_t size)
{
    MemoryBlock* block;
    MemoryBlock* remainder;
    uint32_t aligned_size;

    if (!heap_initialized || size == 0)
        return 0;

    aligned_size = align_up(size);
    if (aligned_size < size)
        return 0;

    block = first_block;
    while (block)
    {
        if (block->magic == MEMORY_BLOCK_MAGIC &&
            (block->flags & 1u) == 0 &&
            block_size(block) >= aligned_size)
        {
            if (block_size(block) >= aligned_size +
                sizeof(MemoryBlock) + MEMORY_MIN_SPLIT)
            {
                remainder = (MemoryBlock*)
                    ((uint8_t*)(block + 1) + aligned_size);
                remainder->magic = MEMORY_BLOCK_MAGIC;
                remainder->size =
                    block_size(block) - aligned_size - sizeof(MemoryBlock);
                remainder->flags = 0;
                remainder->next = block->next;

                block->size = aligned_size;
                block->next = remainder;
            }

            block->flags = 1;
            allocated_bytes += block->size;
            allocation_count++;
            return (void*)(block + 1);
        }
        block = block->next;
    }

    return 0;
}

void* kcalloc(uint32_t count, uint32_t size)
{
    uint8_t* result;
    uint32_t total;
    uint32_t i;

    if (count == 0 || size == 0 || count > 0xFFFFFFFFu / size)
        return 0;

    total = count * size;
    result = (uint8_t*)kmalloc(total);
    if (!result)
        return 0;

    for (i = 0; i < total; i++)
        result[i] = 0;

    return result;
}

void kfree(void* pointer)
{
    MemoryBlock* block;
    MemoryBlock* current;

    if (!pointer)
        return;

    block = (MemoryBlock*)pointer - 1;
    if ((uint8_t*)block < kernel_heap ||
        (uint8_t*)block >= kernel_heap + MEMORY_HEAP_SIZE ||
        block->magic != MEMORY_BLOCK_MAGIC ||
        (block->flags & 1u) == 0)
        return;

    block->flags = 0;
    allocated_bytes -= block->size;
    if (allocation_count > 0)
        allocation_count--;

    current = first_block;
    while (current)
    {
        if ((current->flags & 1u) == 0 &&
            (uint8_t*)current + sizeof(MemoryBlock) +
                block_size(current) == (uint8_t*)current->next)
        {
            current->size += sizeof(MemoryBlock) + block_size(current->next);
            current->next = current->next->next;
        }
        else
        {
            current = current->next;
        }
    }
}

void* krealloc(void* pointer, uint32_t size)
{
    MemoryBlock* block;
    uint8_t* new_pointer;
    uint32_t copy_size;
    uint32_t i;

    if (!pointer)
        return kmalloc(size);
    if (size == 0)
    {
        kfree(pointer);
        return 0;
    }

    block = (MemoryBlock*)pointer - 1;
    if ((uint8_t*)block < kernel_heap ||
        (uint8_t*)block >= kernel_heap + MEMORY_HEAP_SIZE ||
        block->magic != MEMORY_BLOCK_MAGIC ||
        (block->flags & 1u) == 0)
        return 0;

    if (block->size >= size)
        return pointer;

    new_pointer = (uint8_t*)kmalloc(size);
    if (!new_pointer)
        return 0;

    copy_size = block->size < size ? block->size : size;
    for (i = 0; i < copy_size; i++)
        new_pointer[i] = ((uint8_t*)pointer)[i];
    kfree(pointer);
    return new_pointer;
}

MemoryStats memory_stats(void)
{
    MemoryStats stats;
    uint32_t free_bytes = 0;
    MemoryBlock* block = first_block;

    while (block)
    {
        if ((block->flags & 1u) == 0)
            free_bytes += block->size;
        block = block->next;
    }

    stats.heap_size = MEMORY_HEAP_SIZE;
    stats.free_bytes = free_bytes;
    stats.allocated_bytes = allocated_bytes;
    stats.allocation_count = allocation_count;
    return stats;
}

void* malloc(uint32_t size)
{
    return kmalloc(size);
}

void* calloc(uint32_t count, uint32_t size)
{
    return kcalloc(count, size);
}

void* realloc(void* pointer, uint32_t size)
{
    return krealloc(pointer, size);
}

void free(void* pointer)
{
    kfree(pointer);
}