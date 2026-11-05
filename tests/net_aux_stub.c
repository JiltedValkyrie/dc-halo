/* The native lobby tests never open HEAD-TO-HEAD (IP) HOST: the public address step links and sends nothing. */
#include "net.h"
#include <stddef.h>

int net_aux_send(uint32_t ip, uint16_t port, const void *data, unsigned len) { (void)ip; (void)port; (void)data; (void)len; return -1; }
int net_aux_recv(void *data, unsigned cap, uint32_t *ip, uint16_t *port) { (void)data; (void)cap; (void)ip; (void)port; return 0; }
void net_aux_close(void) {}
uint32_t net_link_gateway(void) { return 0; }
