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
/* Worker ended early (no directory config, no identity): direct address is all that is left. */
int directory_publish_failed(void);
/* Called by game socket receive. One bounded mailbox, no crypto on frame. */
int directory_publish_intercept(const void *,unsigned,uint32_t,uint16_t);
#endif
