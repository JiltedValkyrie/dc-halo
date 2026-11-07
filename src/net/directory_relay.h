/* Guest's signed relay join. Worker owns HTTPS and signing; game thread starts, polls and sends. */
#ifndef DCE_DIRECTORY_RELAY_H
#define DCE_DIRECTORY_RELAY_H
#include "directory_dce.h"
int directory_relay_begin(const char id[17]);    /* 0 started, -1 no memory or busy */
int directory_relay_poll(directory_dce_join_t *);/* 0 running, 1 token, -1 no relay here: try the listed address, -2 no token: the join failed; still needs release */
int directory_relay_was_cancelled(void);
void directory_relay_release(void);
void directory_relay_cancel(void);
int directory_relay_drained(void);
#endif
