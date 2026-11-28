#include "nnos.h"

int main(void)
{
    nnos_u32 result;
    static const char message[] = "Unknown syscall rejected.\n";

    __asm__ volatile (
        "int $0x80"
        : "=a"(result)
        : "0"(0xFFFFFFFFu)
        : "memory", "cc"
    );

    if (result == 0xFFFFFFFFu)
        nnos_write(message, sizeof(message) - 1);

    return 0;
}
