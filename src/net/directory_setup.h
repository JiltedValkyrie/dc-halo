/* First-use online readiness. No bootstrap entropy or private transfer is
 * fabricated here: imported VMU records are validated, never created/reset. */
#ifndef DCE_DIRECTORY_SETUP_H
#define DCE_DIRECTORY_SETUP_H
#include <stdint.h>
enum {
    DSET_IDLE, DSET_CHECKING, DSET_READY, DSET_NO_CARD, DSET_NEEDS_TRANSFER,
    DSET_CORRUPT, DSET_CLOCK, DSET_IO, DSET_FULL, DSET_CHANGED, DSET_CANCELLED,
    DSET_RENEW
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    ,DSET_SYNC,DSET_GATHER,DSET_CONNECTING,DSET_SAVING,DSET_SETUP_FAILED
#endif
};
typedef struct {
    uint8_t state,port,unit,needed;
    uint32_t until; /* UTC the setup on the card is valid until (console setup builds; 0 unknown) */
    uintptr_t device; /* process-local identity only; never shown/logged */
} directory_setup_result_t;
typedef struct directory_setup_view {
    uint32_t revision,generation;
    uint8_t state,port,unit,needed;
    uint32_t until; /* as directory_setup_result_t */
} directory_setup_view_t;
/* Game thread: beginning a new action always rechecks current VMU. */
uint32_t directory_setup_begin(int hosting);
void directory_setup_poll(void);
void directory_setup_cancel(void);
int directory_setup_drained(void);
int directory_setup_device_changed(void);
const directory_setup_view_t *directory_setup_view(void);
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
void directory_setup_present(uint8_t state,uint8_t needed);
#endif
/* Worker platform seam, same device and lock as actual TLS seed consumption. */
void directory_platform_check(int hosting,directory_setup_result_t *);
uintptr_t directory_platform_device(void);
#endif
