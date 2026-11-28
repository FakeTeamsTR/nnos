#ifndef NNOS_APP_H
#define NNOS_APP_H

typedef unsigned int nnos_u32;

#define NNOS_SYS_WRITE 1u
#define NNOS_SYS_EXIT 2u

static inline nnos_u32 nnos_write(const char* data, nnos_u32 length)
{
    nnos_u32 result;

    __asm__ volatile (
        "int $0x80"
        : "=a"(result)
        : "0"(NNOS_SYS_WRITE), "b"(data), "c"(length)
        : "memory", "cc"
    );
    return result;
}

static inline void nnos_exit(nnos_u32 code)
{
    __asm__ volatile (
        "int $0x80"
        :
        : "a"(NNOS_SYS_EXIT), "b"(code)
        : "memory", "cc"
    );

    for (;;)
        __asm__ volatile ("");
}

#endif
