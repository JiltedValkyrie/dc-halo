/* The level banners of the title menu (menu_banner.h, F-MENU-BANNERS): /cd/menu_banners_<sp|mp>.pak read into one video memory texture per banner, the whole set
 * at once when its page asks for it, freed when the page leaves (menu_sink_frame.c) or the scene shuts down (scene.c, before a level). */
#include "menu_banner.h"
#include "menu_banner_pack.h"
#include "menu_widgets.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <malloc.h>
#include "dce_mem.h"
#include "vram_copy.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

static const char *const pak_name[2] = { "/cd/menu_banners_sp.pak", "/cd/menu_banners_mp.pak" };   /* MW_IMAGE_SP, MW_IMAGE_MP */

/* One banner: its video memory and its texture header (32 B, compiled once). The table is main RAM held only while a set is resident (the title screen), not .bss. */
typedef struct { pvr_ptr_t memory; pvr_poly_hdr_t header; } banner_t;
static banner_t *bank;
static int resident = -1;        /* the set in video memory, or -1 */
static int resident_count;

static void free_all(void) {
    if (bank) {
        for (int i = 0; i < resident_count; i++) if (bank[i].memory) pvr_mem_free(bank[i].memory);
        free(bank);
        bank = NULL;
    }
    resident = -1;
    resident_count = 0;
}

void menu_banner_free(void) { free_all(); }

/* A 256 x 128 RGB565 twiddled texture, drawn over the frame with no depth test (scene.c draws it as a quad): the credits pictures' header, without VQ */
static void compile_header(pvr_poly_hdr_t *h, pvr_ptr_t mem) {
    pvr_poly_cxt_t c;
    pvr_poly_cxt_txr(&c, PVR_LIST_TR_POLY, PVR_TXRFMT_RGB565 | PVR_TXRFMT_TWIDDLED, MENU_BANNER_W, MENU_BANNER_H, mem, PVR_FILTER_BILINEAR);
    c.gen.culling = PVR_CULLING_NONE;
    c.depth.comparison = PVR_DEPTHCMP_ALWAYS;
    c.depth.write = PVR_DEPTHWRITE_DISABLE;
    pvr_poly_compile(h, &c);
}

int menu_banner_load(int set) {
    if (set < 0 || set > 1) return 0;
    if (set == resident) return 1;
    free_all();
    FILE *f = fopen(pak_name[set], "rb");
    if (!f) {
        printf("MENU BANNER: %s not found, no level banners\n", pak_name[set]);
        return 0;
    }
    uint8_t head[MENU_BANNER_HEAD_MAX] __attribute__((aligned(32)));   /* 528 B: the one read of the header and the table */
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    fseek(f, 0, SEEK_SET);
    const size_t got = size > 0 ? fread(head, 1, sizeof(head) < (size_t)size ? sizeof(head) : (size_t)size, f) : 0;
    menu_banner_pack_t pack;
    if (size <= 0 || !menu_banner_pack_parse(head, got, (size_t)size, &pack)) {
        printf("MENU BANNER: %s is not a banner pack\n", pak_name[set]);
        fclose(f);
        return 0;
    }
    const uint32_t need = pack.count * (uint32_t)MENU_BANNER_BYTES;
    if (pvr_mem_available() < need + MENU_BANNER_VRAM_RESERVE) {   /* a set that would leave the reserve short is refused: the page keeps its text */
        printf("MENU BANNER: %lu KB VRAM free, %lu KB asked + %lu KB reserve: no banners\n", (unsigned long)(pvr_mem_available() / 1024),
               (unsigned long)(need / 1024), (unsigned long)(MENU_BANNER_VRAM_RESERVE / 1024));
        fclose(f);
        return 0;
    }
    uint8_t *stage = memalign(32, MENU_BANNER_BYTES);   /* the one read buffer: transient, freed before this returns */
    bank = calloc(pack.count, sizeof(*bank));
    if (!stage || !bank) {
        printf("MENU BANNER: no main RAM for the %u KB read buffer\n", (unsigned)(MENU_BANNER_BYTES / 1024));
        free(stage);
        free(bank);
        bank = NULL;
        fclose(f);
        return 0;
    }
    resident_count = (int)pack.count;   /* from here free_all frees what is set */
    for (uint32_t i = 0; i < pack.count; i++) {
        bank[i].memory = pvr_mem_malloc(MENU_BANNER_BYTES);
        if (!bank[i].memory || fseek(f, (long)pack.row[i].offset, SEEK_SET) || fread(stage, 1, MENU_BANNER_BYTES, f) != MENU_BANNER_BYTES) {
            printf("MENU BANNER: %s banner %lu not loaded\n", pak_name[set], (unsigned long)i);
            free(stage);
            fclose(f);
            free_all();
            return 0;
        }
        const int copied = vram_copy(bank[i].memory, stage, MENU_BANNER_BYTES);
        if (copied != VRAM_COPY_DONE) {
            printf("MENU BANNER: %s banner %lu not copied to video memory (%d)\n",
                   pak_name[set], (unsigned long)i, copied);
            vram_free(stage);
            fclose(f);
            free_all();
            return 0;
        }
        compile_header(&bank[i].header, bank[i].memory);
    }
    free(stage);
    fclose(f);
    resident = set;
    printf("MENU BANNER: set %d, %d banners, %lu KB VRAM, %lu KB VRAM free\n", set, resident_count, (unsigned long)(need / 1024), (unsigned long)(pvr_mem_available() / 1024));
    return 1;
}

pvr_poly_hdr_t *menu_banner_header(int set, int id) {
    if (set != resident || id < 0 || id >= resident_count || !bank[id].memory) return NULL;
    return &bank[id].header;
}
