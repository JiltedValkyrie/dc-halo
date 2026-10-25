/* OUTPOST's data files on the disc (Halo: DCE DEPARTURE, not OpenCE: OpenCE has no OUTPOST layer). outpost_roster.bin, outpost_lines.bin and outpost_story.bin are repo data the build
 * stages beside every FIREFIGHT host (tools/assets/build_map.py FIREFIGHT_HOST_FILES: the ffc40 / ffmaw folders and the c40, d40, b30 maps' own); the OUTPOST menus run outside a level, so
 * no map is current and the file is looked for in the host folders in turn. */
#ifndef DCE_OUTPOST_FILES_H
#define DCE_OUTPOST_FILES_H

#include <stddef.h>

/* The whole file `name` (such as OST_FILE, "outpost_lines.bin") from the first host folder on the disc that has it, in a malloc'ed buffer the caller frees; NULL when the disc has none.
 * *size gets the byte count (may be NULL). The lines are about 70 KB, the story about 31 KB: load them when an OUTPOST page opens and free them when it closes (a run keeps the lines). */
void *outpost_file_load(const char *name, size_t *size);

#endif
