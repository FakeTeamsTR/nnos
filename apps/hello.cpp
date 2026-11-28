#include "nnos.h"

static volatile unsigned int application_data = 1;
static volatile unsigned int application_bss;

int main()
{
    const char message[] = "Hello from nnos!";
    application_data++;
    application_data += application_bss;
    nnos_write(message, sizeof(message) - 1);
    return 0;
}
