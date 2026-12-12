/* Network log: the console log sent as UDP broadcasts from the Broadband Adapter, for a
 * console with no serial cable. Built only into a PARITYTEST image (NET_LOG 1). */
#ifndef BBALOG_H
#define BBALOG_H

#if defined(NET_LOG) && NET_LOG

#include <kos/net.h>

/* What the DEBUG row shows. */
enum {
    BBALOG_OFF = 0,
    BBALOG_ON,
    BBALOG_NO_ADAPTER,
    BBALOG_DCLOAD,
    BBALOG_BUSY,
    BBALOG_STATES
};

/* Turns the log on or off (game thread). On starts the adapter, which takes about 115 KB
 * of heap until the log is turned off. */
void bbalog_set(int on);
int bbalog_state(void);

#if DCE_MULTIPLAYER
/* The adapter shared with the online link (src/net/net_kos.c). */
int bba_log_adapter_start(void);   /* BBALOG_ON, BBALOG_NO_ADAPTER or BBALOG_BUSY */
void bba_log_adapter_stop(void);
netif_t *bba_log_adapter(void);
#endif

#endif
#endif
