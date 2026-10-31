/* DREAMCAST MAGIC: the VMU bios, one per catalog label (docs/archive/feature/DREAMCAST_MAGIC_BIOS.txt through tools/assets/gen_gallery_bios.py into gallery_bios.inc). */
#ifndef DCE_GALLERY_BIOS_H
#define DCE_GALLERY_BIOS_H

#include <string.h>

#include "gallery_bios.inc"

/* The bio of a catalog label (exact match), NULL when there is none. */
static inline const char *gallery_bio_of(const char *label) {
    for (size_t i = 0; i < sizeof(gallery_bios) / sizeof(gallery_bios[0]); i++)
        if (!strcmp(gallery_bios[i].label, label)) return gallery_bios[i].bio;
    return NULL;
}

#endif
