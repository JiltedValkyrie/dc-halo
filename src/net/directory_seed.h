#ifndef DCE_DIRECTORY_SEED_H
#define DCE_DIRECTORY_SEED_H
#include <stddef.h>
#include <stdint.h>
#define DIRECTORY_SEED_BYTES 96u
/* Private per-device state. Output unavailable unless next state persists and
 * exact readback succeeds. Never restore/clone a used VMU or provisioning VMS:
 * rollback repeats cryptographic state. This is not rollback-resistant storage. */
typedef int (*directory_seed_read_fn)(void *, uint8_t[DIRECTORY_SEED_BYTES]);
typedef int (*directory_seed_write_fn)(void *, const uint8_t[DIRECTORY_SEED_BYTES]);
enum { DIRECTORY_SEED_OK, DIRECTORY_SEED_MISSING, DIRECTORY_SEED_BAD,
       DIRECTORY_SEED_WRITE, DIRECTORY_SEED_CLOCK };
int directory_seed_consume(void *, directory_seed_read_fn, directory_seed_write_fn,
                           uint32_t utc, uint8_t entropy[64]);
/* One VMU write per power-on per device. First take ratchets the VMU, so the state is on the card before any
 * output exists; later takes step a forward-secure key held only in RAM. Nothing is written back, reused or restored.
 * A changed device or an out-of-window clock drops the key and goes back to the VMU rule. */
typedef struct { uint8_t key[32]; void *device; uint32_t floor,expiry; uint8_t armed; } directory_seed_session_t;
int directory_seed_take(directory_seed_session_t *,void *,directory_seed_read_fn,directory_seed_write_fn,
                        uint32_t utc,uint8_t entropy[64]);
/* Read-only integrity/clock-policy check. Never derives/consumes RNG output. */
int directory_seed_validate(const uint8_t record[DIRECTORY_SEED_BYTES],uint32_t utc);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* Console records carry flag 2: clock comes from signed time each power-on, never from the RTC. */
int directory_seed_intact(const uint8_t record[DIRECTORY_SEED_BYTES]);
int directory_seed_build(uint8_t record[DIRECTORY_SEED_BYTES],const uint8_t seed[32],uint32_t counter,uint32_t flag,uint32_t provisioned,uint32_t last,uint32_t expiry);
void directory_seed_arm(directory_seed_session_t *,void *device,const uint8_t material[64],uint32_t utc,uint32_t expiry);
#endif
#endif
