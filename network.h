#ifndef NETWORK_H
#define NETWORK_H

#include "types.h"

void network_initialize(void);
void network_poll(void);
int network_available(void);
void network_get_mac(uint8_t mac[6]);
void network_get_ip(uint8_t ip[4]);
void network_get_subnet_mask(uint8_t mask[4]);
void network_get_gateway(uint8_t gateway[4]);
void network_get_dns(uint8_t dns[4]);
const char* network_dhcp_status(void);
int network_ping(const uint8_t ip[4]);
int network_dhcp_configure(void);

#endif
