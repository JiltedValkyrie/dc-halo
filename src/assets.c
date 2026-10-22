#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "assets.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/plans/DISC_LOAD_PLAN.md D1) */

static uint8_t *tag_index;
static uint32_t tag_index_size, tag_total;
static void (*read_tick)(void);

/* The tick of a long read (loading.c loading_set_tick passes its own): asset_tagindex_open reads in 64 KB chunks and calls it after each, so the music
 * stream (audio.c) is fed during the ~200 KB tagindex read (0.3 s with the seek, as long as the 64 KB per channel the title music rides out). */
void asset_set_read_tick(void (*tick)(void)) { read_tick = tick; }

static int read_at(FILE *f, uint32_t offset, void *dst, size_t size) {
    return fseek(f, (long)offset, SEEK_SET) == 0 && fread(dst, 1, size, f) == size;
}

int asset_pak_open(asset_pak *pak, const char *path) {
    memset(pak, 0, sizeof(*pak));
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    uint32_t head[2];
    if (!read_at(f, 0, head, sizeof(head)))
        goto fail;
    memcpy(pak->magic, &head[0], 4);
    pak->count = head[1];
    int tagged = memcmp(pak->magic, "DCTG", 4) == 0;      /* 16 byte entries with class */
    if (!tagged && memcmp(pak->magic, "DCMP", 4) != 0)
        goto fail;
    size_t raw = tagged ? 16 : 12;
    if (pak->count > 65535)
        goto fail;
    uint8_t *table = malloc(pak->count * raw);
    pak->entries = calloc(pak->count ? pak->count : 1, sizeof(asset_entry));
    if (!table || !pak->entries || !read_at(f, 8, table, pak->count * raw)) {
        free(table);
        goto fail;
    }
    for (uint32_t i = 0; i < pak->count; i++) {
        const uint8_t *e = table + i * raw;
        asset_entry *d = &pak->entries[i];
        memcpy(&d->tag_index, e, 4);
        if (tagged) {
            memcpy(d->cls, e + 4, 4);
            memcpy(&d->offset, e + 8, 4);
            memcpy(&d->size, e + 12, 4);
        } else {
            memcpy(&d->offset, e + 4, 4);
            memcpy(&d->size, e + 8, 4);
        }
    }
    free(table);
    pak->file = f;
    return 0;
fail:
    free(pak->entries);
    pak->entries = NULL;
    fclose(f);
    return -1;
}

void asset_pak_close(asset_pak *pak) {
    if (pak->file)
        fclose(pak->file);
    free(pak->entries);
    memset(pak, 0, sizeof(*pak));
}

const asset_entry *asset_pak_find(const asset_pak *pak, uint32_t tag_index) {
    for (uint32_t i = 0; i < pak->count; i++)   /* tags.pak and models.pak are in tag index order */
        if (pak->entries[i].tag_index == tag_index)
            return &pak->entries[i];
    return NULL;
}

void *asset_pak_load(const asset_pak *pak, const asset_entry *entry) {
    void *mem = aligned_alloc(32, (entry->size + 31) & ~31u);
    if (mem && !read_at(pak->file, entry->offset, mem, entry->size)) {
        free(mem);
        return NULL;
    }
    return mem;
}

void asset_tagindex_close(void) {
    free(tag_index);
    tag_index = NULL;
    tag_index_size = 0;
    tag_total = 0;
}

int asset_tagindex_open(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    free(tag_index);
    tag_index = malloc((size_t)n);
    size_t done = 0;
    while (tag_index && n >= 8 && done < (size_t)n) {   /* the same bytes as one fread: 64 KB chunks (a whole number of sectors, each starts on one), a tick after each */
        size_t chunk = 64 * 1024;
        if (chunk > (size_t)n - done) chunk = (size_t)n - done;
        const size_t got = fread(tag_index + done, 1, chunk, f);
        done += got;
        if (read_tick) read_tick();
        if (got != chunk) break;
    }
    if (!tag_index || n < 8 || done != (size_t)n || memcmp(tag_index, "DCTI", 4)) {
        free(tag_index);
        tag_index = NULL;
        fclose(f);
        return -1;
    }
    fclose(f);
    tag_index_size = (uint32_t)n;
    memcpy(&tag_total, tag_index + 4, 4);
    return 0;
}

uint32_t asset_tag_count(void) {
    return tag_index ? tag_total : 0;
}

const char *asset_tag_name(uint32_t i) {
    if (!tag_index || i >= tag_total)
        return NULL;
    uint32_t off;
    memcpy(&off, tag_index + 8 + i * 12 + 4, 4);
    return off < tag_index_size ? (const char *)tag_index + off : NULL;
}

const char *asset_tag_class(uint32_t i) {
    return (tag_index && i < tag_total) ? (const char *)tag_index + 8 + i * 12 : NULL;
}
