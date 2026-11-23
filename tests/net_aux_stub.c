/* The native lobby tests never open HEAD-TO-HEAD (IP) HOST: the public address step links and sends nothing. */
#include "net.h"
#include <stddef.h>

int net_aux_send(uint32_t ip, uint16_t port, const void *data, unsigned len) { (void)ip; (void)port; (void)data; (void)len; return -1; }
int net_aux_recv(void *data, unsigned cap, uint32_t *ip, uint16_t *port) { (void)data; (void)cap; (void)ip; (void)port; return 0; }
void net_aux_close(void) {}
int net_lan_open(uint16_t listen_port) { (void)listen_port; return -1; }
int net_lan_send(uint16_t port, const void *buf, unsigned len) { (void)port; (void)buf; (void)len; return -1; }
int net_lan_recv(void *buf, unsigned cap, uint32_t *ip, uint16_t *port) { (void)buf; (void)cap; (void)ip; (void)port; return 0; }
void net_lan_close(void) {}
uint32_t net_link_gateway(void) { return 0; }
