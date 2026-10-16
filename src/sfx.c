#include "map.h"
#include <kos.h>
#include <dc/sound/sfxmgr.h>
#include <malloc.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "sfx.h"
#include "loading.h"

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
static slot_t *slots;
static FILE *group_file[16];
static uint32_t resident, tick, rng = 12345;

static uint32_t next_random(void) {
    rng = rng * 1664525u + 1013904223u;
    return rng >> 8;
}

int sfx_init(void) {
    sfx_shutdown();
    char index_path[64];
    snprintf(index_path, sizeof(index_path), "%s/sfx/sfx_index.bin", map_root());
    FILE *f = fopen(index_path, "rb");
    if (!f)
        return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < 28 || n > 1024 * 1024) {
        fclose(f);
        return -1;
    }
    blob = malloc((size_t)n);
    uint32_t h[7];
    if (!blob || !loading_read(f, 0, blob, (size_t)n)) {
        fclose(f);
        sfx_shutdown();
        return -1;
    }
    fclose(f);
    memcpy(h, blob, sizeof(h));
    if (memcmp(blob, "DCSX", 4) || h[1] != 1 || h[2] > 16) {
        sfx_shutdown();
        return -1;
    }
    group_count = h[2]; entry_count = h[3]; area_count = h[4]; tag_count = h[5]; preload_count = h[6];
    size_t off = 28;
    group_names = (const char (*)[24])(blob + off);   off += group_count * 24;
    entries = (const sfx_entry *)(blob + off);        off += entry_count * sizeof(sfx_entry);
    tags = (const tag_row *)(blob + off);             off += tag_count * sizeof(tag_row);
    areas = (const area_row *)(blob + off);           off += area_count * sizeof(area_row);
    off += preload_count * 4;
    if (off != (size_t)n) {
        sfx_shutdown();
        return -1;
    }
    slots = calloc(entry_count ? entry_count : 1, sizeof(slot_t));
    if (!slots) { sfx_shutdown(); return -1; }
    return 0;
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
        snprintf(path, sizeof(path), "%s/sfx/sfx_%s.bin", map_root(), group_names[group]);
        group_file[group] = fopen(path, "rb");
    }
    return group_file[group];
}

/* Load only at an explicit area boundary, never from the gameplay play path. */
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
    if (loading_read(f, (long)e->offset, buf, e->size))
        h = snd_sfx_load_raw_buf(buf, padded, e->rate, 4, 1);
    free(buf);
    if (h == SFXHND_INVALID)
        return SFXHND_INVALID;
    s->handle = h;
    resident += e->size;
    return h;
}

int sfx_enter_area(const char *bsp_name) {
    if (!slots || !bsp_name)
        return -1;
    for (uint32_t i = 0; i < entry_count; i++)
        slots[i].pinned = 0;
    for (uint32_t a = 0; a < area_count; a++) {
        if (strncmp(areas[a].name, bsp_name, sizeof(areas[a].name)))
            continue;
        /* Only explicitly selected clips load at this area boundary. */
        return 0;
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

int sfx_preload(uint32_t tag_index) {
    if (!slots) return -1;
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count) return -1;
    int loaded = 0;
    for (uint32_t i = 0; i < t->count; i++) {
        uint32_t id = t->first + i;
        if (id >= entry_count || entries[id].tag != tag_index) continue;
        if (ensure_loaded(id) != SFXHND_INVALID) {
            slots[id].pinned = 1;
            loaded++;
        }
    }
    return loaded ? loaded : -1;
}

int sfx_play_entry(uint32_t id, int volume, int pan) {
    if (!slots || id >= entry_count || !slots[id].handle)
        return -1;
    slots[id].used = ++tick;
    return snd_sfx_play(slots[id].handle, volume, pan);
}

int sfx_play(uint32_t tag_index, int volume, int pan) {
    if (!slots) return -1;
    const tag_row *t = find_tag(tag_index);
    if (!t || !t->count)
        return -1;
    uint32_t start = next_random() % t->count;
    for (uint32_t i = 0; i < t->count; i++) {
        uint32_t id = t->first + (start + i) % t->count;
        if (id < entry_count && entries[id].tag == tag_index && slots[id].handle)
            return sfx_play_entry(id, volume, pan);
    }
    return -1;
}

void sfx_stop(int chan) {
    if (chan >= 0)
        snd_sfx_stop(chan);
}

uint32_t sfx_duration_ms(uint32_t tag_index) {
    const tag_row *t = slots ? find_tag(tag_index) : NULL;
    if (!t || !t->count || t->first >= entry_count || !entries[t->first].rate)
        return 0;
    return (uint32_t)((uint64_t)entries[t->first].samples * 1000u / entries[t->first].rate);
}

uint32_t sfx_entry_count(void) { return entry_count; }
uint32_t sfx_resident_bytes(void) { return resident; }

void sfx_shutdown(void) {
    if (slots)
        snd_sfx_stop_all();   /* nothing may keep playing out of sample RAM that evict() is about to unload */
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
    group_names = NULL; entries = NULL; tags = NULL; areas = NULL;
    group_count = entry_count = area_count = tag_count = preload_count = 0;
    resident = tick = 0;
}
