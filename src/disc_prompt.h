#ifndef DISC_PROMPT_H
#define DISC_PROMPT_H
/* The map's folder is on the inserted disc -> 1 at once. Else the full-screen INSERT DISC N prompt (src/disc_swap.h) until it is, 1; B -> 0 (nothing was loaded
 * or changed). Call with the PVR running (loading_show) and no /cd file open. DISC_SWAP_PROMPT 0: always 1 (the old failure on a wrong disc). */
int disc_prompt_ensure(unsigned map);
#endif
