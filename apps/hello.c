#include "nnos.h"

static volatile unsigned int application_data = 1;
static volatile unsigned int application_bss;
static const char message[] = "Hello from nnos!";

int main(void)
{
    application_data++;
    application_data += application_bss;
    nnos_write(message, sizeof(message) - 1);
    return 0;
}
