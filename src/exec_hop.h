#ifndef EXEC_HOP_H
#define EXEC_HOP_H
#include <stddef.h>

/* F15.exec (docs/archive/multiplayer/MP_PORT_PLAN.md sec 12, 12.1, 14.4; tracker F15.exec). OpenCE is one Xbox binary (main_menu -> network_game); the
 * Dreamcast keeps MULTIPLAYER in its own ELF (the campaign ELF stays without MP code: one ELF with both costs +18-25 KB resident, sec 11 B), so the MAIN row
 * hands over to the other binary with KOS arch_exec: DEPARTURE (Dreamcast RAM), the binary hop and a few seconds of black between the two menus.
 *   campaign ELF: the MULTIPLAYER row -> /cd/MP.BIN (disc 3); MP ELF: the CAMPAIGN / FIREFIGHT rows -> /cd/HALO.BIN (disc 1, R1). One direction per ELF.
 * The single image of both halves (GDemu / emulator) goes at once; a release disc asks INSERT DISC N (disc_prompt_file, B back); a single image without
 * the half says so. Call from the main thread with the menu shut down (no stream, no /cd handle open, the PVR running for the prompt).
 * Returns only when nothing was started: NULL (B on the prompt), or the reason for the menu's pop-up. */
const char *exec_hop(void);

#endif
