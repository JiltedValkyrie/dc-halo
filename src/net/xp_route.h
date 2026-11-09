/* SPDX-License-Identifier: GPL-3.0-or-later */
/* The invite route's owner on the console (xp_route_kos.c). Only with MP_CHUPATHINGY=1. */
#ifndef DCE_XP_ROUTE_H
#define DCE_XP_ROUTE_H
#include "xp_tunnel.h"
#include "opence_transport.h"
int xp_route_start(const char *invite);  /* Link must be up. 0 = worker running. */
int xp_route_state(void);                /* enum xp_state, safe every frame */
unsigned xp_route_failure(void);
void xp_route_stop(void);
int xp_route_drained(void);
size_t xp_route_stream_diag(char *out, size_t cap); /* the DCESTREAM row (NET_MODEM_DIAG) */              /* 1 once all sockets and heap are gone */
const opence_transport_io_t *xp_route_io(void);
#endif
