#include <kos.h>
#include <dc/sound/sfxmgr.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"

typedef struct {
    uint32_t tag, offset, size, samples;
    uint16_t rate;
    uint8_t channels, group;
    uint16_t perm, flags;
} sfx_entry;
typedef struct { uint32_t tag, first, count; } tag_row;
typedef struct { char name[16]; uint32_t first, count; } area_row;
typedef struct { sfxhnd_t handle; uint32_t used; uint8_t pinned; } slot_t;

static uint8_t *blob;
static uint32_t group_count, entry_count, area_count, tag_count, preload_count;
static const char (*group_names)[24];
static const sfx_entry *entries;
static const tag_row *tags;
static const area_row *areas;
static const uint32_t *preload;
static slot_t *slots;
static FILE *group_file[16];
static uint32_t resident, tick, rng = 12345;

static uint32_t next_random(void) {
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
}

int sfx_init(void) {
    FILE *f = fopen("/cd/a10/sfx/sfx_index.bin", "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    blob = malloc((size_t)n);
    uint32_t h[7];
    if (!blob || n < 28 || fread(blob, 1, (size_t)n, f) != (size_t)n) {
        fclose(f);
        return -1;
    }
    fclose(f);
    memcpy(h, blob, sizeof(h));
    if (memcmp(blob, "DCSX", 4) || h[1] != 1 || h[2] > 16)
        return -1;
    group_count = h[2]; entry_count = h[3]; area_count = h[4]; tag_count = h[5]; preload_count = h[6];
    size_t off = 28;
    group_names = (const char (*)[24])(blob + off);   off += group_count * 24;
    entries = (const sfx_entry *)(blob + off);        off += entry_count * sizeof(sfx_entry);
    tags = (const tag_row *)(blob + off);             off += tag_count * sizeof(tag_row);
    areas = (const area_row *)(blob + off);           off += area_count * sizeof(area_row);
    preload = (const uint32_t *)(blob + off);         off += preload_count * 4;
    if (off != (size_t)n)
        return -1;
    slots = calloc(entry_count ? entry_count : 1, sizeof(slot_t));
    return slots ? 0 : -1;
}

static void evict(uint32_t id) {
    snd_sfx_unload(slots[id].handle);
    resident -= entries[id].size;
    memset(&slots[id], 0, sizeof(slots[id]));
}

static FILE *group_stream(unsigned group) {
    if (group >= 16)
        return NULL;
    if (!group_file[group]) {
        char path[64];
        snprintf(path, sizeof(path), "/cd/a10/sfx/sfx_%s.bin", group_names[group]);
        group_file[group] = fopen(path, "rb");
    }
    return group_file[group];
}

/* Loaded handle for an entry, reading it from the CD and evicting the least recently used unpinned sounds if needed. */
static sfxhnd_t ensure_loaded(uint32_t id) {
    const sfx_entry *e = &entries[id];
    if (e->flags & 1)
        return SFXHND_INVALID;
    slot_t *s = &slots[id];
    s->used = ++tick;
    if (s->handle)
        return s->handle;
    while (resident + e->size > SFX_BUDGET_BYTES) {
        uint32_t victim = entry_count, oldest = ~0u;
        for (uint32_t i = 0; i < entry_count; i++)
            if (slots[i].handle && !slots[i].pinned && slots[i].used < oldest) {
                oldest = slots[i].used;
                victim = i;
            }
        if (victim == entry_count)
            return SFXHND_INVALID;   /* everything resident is pinned */
        evict(victim);
    }
    FILE *f = group_stream(e->group);
    size_t padded = (e->size + 31) & ~31u;
    void *buf = f ? memalign(32, padded) : NULL;
    if (!buf)
        return SFXHND_INVALID;
    memset(buf, 0, padded);
    sfxhnd_t h = SFXHND_INVALID;
    if (fseek(f, (long)e->offset, SEEK_SET) == 0 && fread(buf, 1, e->size, f) == e->size)
        h = snd_sfx_load_raw_buf(buf, padded, e->rate, 4, 1);
    free(buf);
    if (h == SFXHND_INVALID)
        return SFXHND_INVALID;
    s->handle = h;
    resident += e->size;
    return h;
}

int sfx_enter_area(const char *bsp_name) {
    for (uint32_t i = 0; i < entry_count; i++)
        slots[i].pinned = 0;
    for (uint32_t a = 0; a < area_count; a++) {
        if (strncmp(areas[a].name, bsp_name, sizeof(areas[a].name)))
            continue;
        int loaded = 0;
        for (uint32_t k = 0; k < areas[a].count; k++) {
            uint32_t id = preload[areas[a].first + k];
            if (id < entry_count && ensure_loaded(id) != SFXHND_INVALID) {
                slots[id].pinned = 1;
                loaded++;
            }
        }
        return loaded;
    }
    return -1;
}

static const tag_row *find_tag(uint32_t tag) {
    uint32_t lo = 0, hi = tag_count;
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if (tags[mid].tag < tag) lo = mid + 1; else hi = mid;
    }
    return (lo < tag_count && tags[lo].tag == tag) ? &tags[lo] : NULL;
}

int sfx_play_entry(uint32_t id, int volume, int pan) {
    if (id >= entry_count)
        return -1;
    sfxhnd_t h = ensure_loaded(id);
    return h == SFXHND_INVALID ? -1 : snd_sfx_play(h, volume, pan);
}

int sfx_play(uint32_t tag_index, int volume, int pan) {
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count)
        return -1;
    return sfx_play_entry(t->first + next_random() % t->count, volume, pan);
}

uint32_t sfx_entry_count(void) { return entry_count; }
uint32_t sfx_resident_bytes(void) { return resident; }

void sfx_shutdown(void) {
    for (uint32_t i = 0; i < entry_count; i++)
        if (slots && slots[i].handle)
            evict(i);
    for (unsigned g = 0; g < 16; g++)
        if (group_file[g]) {
            fclose(group_file[g]);
            group_file[g] = NULL;
        }
    free(blob); free(slots);
    blob = NULL; slots = NULL;
    resident = 0;
}
