#ifndef DCE_DIRECTORY_CONSOLE_KOS_H
#define DCE_DIRECTORY_CONSOLE_KOS_H
#include <stdint.h>
/* Game thread. gather=1 is first setup (player input), gather=0 the power-on sync or a due enrollment. */
int directory_console_begin(int gather,int hosting);
int directory_console_poll(void); /* 1 when a job just finished cleanly: caller rechecks the VMU */
void directory_console_cancel(void); /* worker drains, poll frees; stays active until then */
int directory_console_active(void);
int directory_console_disc_configured(void); /* 1 when the disc carries DIRDCE.CFG: a disc without it has no DCE directory to enroll with (#423) */
void directory_console_kos_set_clock(uint32_t utc);
#endif
