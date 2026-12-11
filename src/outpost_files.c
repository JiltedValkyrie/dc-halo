/* OUTPOST's data files on the disc: see outpost_files.h. */
#include <stdio.h>
#include <stdlib.h>
#include "outpost_files.h"
#include "dce_mem.h"
#include "discio_route.h"   /* a disc loader: its reads take the same route as every other loader (tests/test_discio.py) */

/* the host folders of tools/assets/build_map.py (FIREFIGHT_FLOOD_FOLDER, FIREFIGHT_HOST_FOLDER, then the maps that host a side); tests/test_outpost_story.py pins the list */
static const char *const outpost_hosts[] = { "ffc40", "ffmaw", "c40", "d40", "b30" };

void *outpost_file_load(const char *name, size_t *size) {
    for (unsigned i = 0; i < sizeof(outpost_hosts) / sizeof(outpost_hosts[0]); i++) {
        char path[96];
        snprintf(path, sizeof(path), "/cd/%s/%s", outpost_hosts[i], name);
        FILE *f = fopen(path, "rb");
        if (!f) continue;
        void *data = NULL;
        long n = -1;
        if (fseek(f, 0, SEEK_END) == 0) n = ftell(f);
        if (n > 0 && fseek(f, 0, SEEK_SET) == 0) {
            data = malloc((size_t)n);
            if (data && fread(data, 1, (size_t)n, f) != (size_t)n) { free(data); data = NULL; }
        }
        fclose(f);
        if (data) {
            if (size) *size = (size_t)n;
            return data;
        }
    }
    if (size) *size = 0;
    return NULL;
}
