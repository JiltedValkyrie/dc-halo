/* A bounded wait for a close. Start 0 means "not started"; the arithmetic is unsigned so a wrapped millisecond clock still counts forward. */
#ifndef DCE_NET_WAIT_H
#define DCE_NET_WAIT_H
#include <stdint.h>
/* DISCONNECT: the link closes within about this long, whatever a route, list or setup worker is still doing (owner 11-09: it never hung up). */
#define NET_CLOSE_WAIT_MS 8000u
static inline uint32_t net_wait_start(uint32_t now) { return now ? now : 1u; }
static inline int net_wait_expired(uint32_t start, uint32_t now, uint32_t limit_ms) { return start && (uint32_t)(now - start) >= limit_ms; }
#endif
