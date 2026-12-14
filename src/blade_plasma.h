/* The Halo 2 energy sword's moving blade (multiplayer). The first person sword model carries a
 * plasma record (tools/assets/h2_weapon_model.py plasma_record); each frame a blade is drawn,
 * the SH-4 makes the blade texture from it (blade_plasma_kernel.h) and PVR DMA sends it to
 * one of two video memory copies, while the PVR draws the other. Every blade, first person,
 * held or lying, draws with the newest finished copy. With no record, no video memory to
 * spare or a failed copy, the blade keeps its still base map. */
#ifndef BLADE_PLASMA_H
#define BLADE_PLASMA_H

#include <stdint.h>
#include <dc/pvr.h>

/* The Halo 2 sword (blade texture and glow): on in both programs. 0 leaves the sword still. */
#ifndef DCE_H2_SWORD
#define DCE_H2_SWORD 1
#endif

/* The record at byte `at` of a model row (blob, bytes long, 32 B aligned): 1 when it is
 * whole and kept, 0 when it is refused (the blade stays still). */
int blade_plasma_load(const uint8_t *blob, uint32_t bytes, uint32_t at);

/* A model row being freed: its record goes, with the copies made from it. */
void blade_plasma_drop(const void *blob);

/* The PVR restarted and its video memory went: the copies are made again on the next draw. */
void blade_plasma_forget(void);

/* The header for a blade part at fx time t (s): `still`, the part's own additive header,
 * pointed at the newest finished copy. 0 when there is none yet (draw with `still`). */
int blade_plasma_header(pvr_poly_hdr_t *out, const pvr_poly_hdr_t *still, float t);

#endif
