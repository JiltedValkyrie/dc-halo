/* Console-created online setup (docs/archive/multiplayer/CONSOLE_IDENTITY.md). Portable logic, seams for VMU and network. */
#ifndef DCE_DIRECTORY_CONSOLE_H
#define DCE_DIRECTORY_CONSOLE_H
#include <stddef.h>
#include <stdint.h>
#include "mbedtls/sha256.h"
#define DCON_EVENTS_NEEDED 256u /* credited 1/2 bit each: 128 bits */
#define DCON_SPREAD_NEEDED 64u
#define DCON_WINDOW_SECONDS (30u*86400u)
enum { DCON_OK, DCON_NET, DCON_VERIFY, DCON_FULL, DCON_IO, DCON_KEY_BAD, DCON_SEED_BAD, DCON_STALE, DCON_ENROLL, DCON_ENTROPY };
typedef struct {
    mbedtls_sha256_context sha;
    uint32_t events,buttons;
    int last_dx,last_dy;
    uint8_t x,y,left,right,min_x,max_x,min_y,max_y,started;
} directory_pool_t;
void directory_pool_init(directory_pool_t *);
void directory_pool_mix(directory_pool_t *,const void *,size_t); /* uncredited */
void directory_pool_input(directory_pool_t *,uint32_t buttons,uint8_t left,uint8_t right,uint8_t x,uint8_t y,uint64_t ns);
unsigned directory_pool_percent(const directory_pool_t *); /* 100 only when credited and both axes moved */
int directory_pool_finish(directory_pool_t *,uint8_t root[32]); /* DCON_ENTROPY under credit; pool always wiped */
typedef struct {
    void *context;
    /* 1 read, 0 missing, -1 I/O, -2 unusable package. */
    int (*read)(void *,const char *name,uint8_t *body,size_t size);
    int (*write)(void *,const char *name,const uint8_t *body,size_t size,int replace);
    int (*free_blocks)(void *);
    int (*signed_time)(void *,const uint8_t random[64],uint32_t *utc,uint8_t salt[32]);
    int (*post)(void *,const char *route,const char *body,size_t size,char *reply,size_t capacity,size_t *length);
    void (*set_clock)(void *,uint32_t utc);
    void (*arm)(void *,const uint8_t material[64],uint32_t utc,uint32_t expiry);
    const uint8_t *master_key;
} directory_console_ops_t;
/* First setup. HALONETK only created, never replaced. HALONETR created, or replaced only if it fails integrity. */
int directory_console_setup(const directory_console_ops_t *,const uint8_t root[32],int hosting);
/* Power-on renewal: ratchet, persist and read back before any output, then signed time. */
int directory_console_sync(const directory_console_ops_t *,const uint8_t *extra,size_t extra_size);
/* Public key and proof only. Idempotent on the server. */
int directory_console_enroll(const directory_console_ops_t *);
/* KOS: VMU seams, serialized with the seed lock, refuse a changed card. */
void directory_console_kos_vmu_ops(directory_console_ops_t *,void *device);
#endif
