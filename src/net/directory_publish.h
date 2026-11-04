#ifndef DCE_DIRECTORY_PUBLISH_H
#define DCE_DIRECTORY_PUBLISH_H
#include <stdint.h>
typedef struct {
    uint32_t build,map_crc;
    uint16_t port;
    uint8_t map,mode,score,players;
    char name[33];
} directory_publish_info_t;
/* Game-thread only; worker owns HTTPS/signing. Stop and drain before closing
 * the link. No UDP socket or game frame callback is used by the worker. */
void directory_publish_poll(const directory_publish_info_t *);
void directory_publish_stop(void);
int directory_publish_drained(void);
/* Truthful host listing state for menus; game thread. reachable: 1 only after the
 * directory's own challenge reached this game socket and a proof left it. 0 means
 * NOT PROVEN, never "unreachable": the catalog row stays the master's own report. */
enum { DPUB_OFF, DPUB_REGISTERING, DPUB_FAILED, DPUB_WAITING_PROBE, DPUB_PROOF_SENT };
typedef struct { uint8_t state, reachable; int16_t error; } directory_publish_status_t;
directory_publish_status_t directory_publish_status(void);
/* Called by game socket receive. One bounded mailbox, no crypto on frame. */
int directory_publish_intercept(const void *,unsigned,uint32_t,uint16_t);
#endif
