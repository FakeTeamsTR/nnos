#ifndef E1000_H
#define E1000_H

#include "types.h"

int e1000_initialize(void);
int e1000_available(void);
void e1000_get_mac(uint8_t mac[6]);
int e1000_send(const uint8_t* data, uint16_t length);
int e1000_receive(uint8_t* data, uint16_t capacity, uint16_t* length);
void e1000_poll(void);

#endif
