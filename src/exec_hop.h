#ifndef EXEC_HOP_H
#define EXEC_HOP_H
#include <stddef.h>
#include <stdint.h>

/* F15.exec (docs/archive/multiplayer/MP_PORT_PLAN.md sec 12, 12.1, 14.4; tracker F15.exec). OpenCE is one Xbox binary (main_menu -> network_game); the
 * Dreamcast keeps MULTIPLAYER in its own ELF (the campaign ELF stays without MP code: one ELF with both costs +18-25 KB resident, sec 11 B), so the MAIN row
 * hands over to the other binary with KOS arch_exec: DEPARTURE (Dreamcast RAM), the binary hop and a few seconds of black between the two menus.
 *   campaign ELF: the MULTIPLAYER row -> /cd/MP.BIN (disc 3); MP ELF: the CAMPAIGN / FIREFIGHT rows -> /cd/HALO.BIN (disc 1, R1). One direction per ELF.
 * The single image of both halves (GDemu / emulator) goes at once; a release disc asks INSERT DISC N (disc_prompt_file, B back); a single image without
 * the half says so. Call from the main thread with the menu shut down (no stream, no /cd handle open, the PVR running for the prompt).
 * Returns only when nothing was started: NULL (B on the prompt), or the reason for the menu's pop-up. */
const char *exec_hop(int main_id);
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
int exec_hop_gate(const char **path, unsigned *disc);   /* DISC GATE (GD-ROM images): the hop's file and disc; 1 when a release disc must be asked for it */
#endif

/* The hop record (her 11-04 words: two title screens back to back is too much): the binary the hop starts lands on the page of the row that was chosen, no PRESS START.
 * Two words at the tail of the IP.BIN area (0x8C00FFF0, written and read uncached): arch_exec copies the new image from 0x8C010000 up and touches nothing below, and a
 * cold boot leaves no record there, so the first start of a disc still shows the title. exec_hop stores it just before the jump (id = the MAIN row's main_id_t);
 * the new main() takes it (read and clear) and presses A on that row. Word 0: 'HOP' and the id, word 1: its complement. RAM 8 B outside the heap, VRAM / AICA 0. */
#define HOP_REC_ADDR 0xAC00FFF0u
#define HOP_REC_MAGIC 0x484F5000u   /* 'HOP', the id in the low byte */
static inline void hop_rec_store(volatile uint32_t *r, int id) { const uint32_t w = HOP_REC_MAGIC | ((uint32_t)id & 0xffu); r[1] = ~w; r[0] = w; }
/* the id, -1 for none (no record, or a broken one); the record is cleared */
static inline int hop_rec_take(volatile uint32_t *r) {
    const uint32_t w = r[0], c = r[1];
    r[0] = r[1] = 0;
    return (w & ~0xffu) == HOP_REC_MAGIC && c == ~w ? (int)(w & 0xffu) : -1;
}

#endif
