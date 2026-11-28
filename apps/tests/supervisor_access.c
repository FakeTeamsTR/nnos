#include "nnos.h"

int main(void)
{
    volatile unsigned int value =
        *(volatile unsigned int*)0x00001000u;

    return (int)value;
}
