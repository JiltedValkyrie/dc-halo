#ifndef DCE_DIRECTORY_PUBLISH_H
#define DCE_DIRECTORY_PUBLISH_H
#include <stdint.h>
typedef struct {
    uint32_t build,map_crc;
    uint16_t port;
    uint8_t map,mode,score,players,capacity,flags;
    uint8_t held,match;   /* held: no new PUT for now (the row ages out, the thread and the relay hello stay); match: the worker gets no lobby priority */
    char name[33];
} directory_publish_info_t;
/* Game-thread only; worker owns HTTPS/signing. Stop and drain before closing
 * the link. No UDP socket or game frame callback is used by the worker. */
void directory_publish_poll(const directory_publish_info_t *);
void directory_publish_stop(void);
int directory_publish_drained(void);
/* No HTTPS under way: drained, or held between PUTs. */
int directory_publish_idle(void);
/* Worker ended early (no directory config, no identity): direct address is all that is left. */
int directory_publish_failed(void);
/* Called by game socket receive. One bounded mailbox, no crypto on frame. */
int directory_publish_intercept(const void *,unsigned,uint32_t,uint16_t);
/* Truthful host listing state for UI (menu lane renders; game-thread, no I/O).
 * listed_s: seconds the row should still live after the last ACK this host
 * SENT; local estimate, the master never confirms an ACK. Zero = assume absent.
 * EXPIRED: VMU seed window closed, renewal is an offline step; match stays
 * joinable by address, and any row ages out within listed_s.
 * RETRYING: last attempt failed, next try pending; row may still live.
 * FAILED: no config or identity, no retry. error is the DB_ERR_* cause. */
enum { DPUB_OFF, DPUB_STARTING, DPUB_LISTED, DPUB_RETRYING, DPUB_EXPIRED, DPUB_FAILED };
typedef struct { uint8_t state,error,failures,listed_s; } directory_publish_status_t;
void directory_publish_status(directory_publish_status_t *);
#endif
