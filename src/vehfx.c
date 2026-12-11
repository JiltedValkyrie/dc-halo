/* Vehicle death data reader (src/vehfx.h). */
#include "vehfx.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

#define HEADER_BYTES 16u
#define VEHICLE_BYTES 16u
#define EFFECT_BYTES 48u

static uint8_t *buf;
static uint32_t size;
static unsigned vehicles, effects;

static uint32_t u32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static uint16_t u16(const uint8_t *p) { return (uint16_t)(p[0] | p[1] << 8); }
static float f32(const uint8_t *p) { uint32_t v = u32(p); float f; dce_memcpy(&f, &v,
    4); return f; }

void vehfx_free(void) {
    free(buf);
    buf = NULL;
    size = 0;
    vehicles = effects = 0;
}

int vehfx_load_memory(const uint8_t *data, uint32_t n) {
    vehfx_free();
    if (n < HEADER_BYTES || memcmp(data, "DCVD", 4) || u16(data + 4) != 1) return -1;
    const unsigned nv = u16(data + 6), ne = u16(data + 8);
    if ((uint64_t)n != HEADER_BYTES + (uint64_t)nv * VEHICLE_BYTES + (uint64_t)ne * EFFECT_BYTES) return -1;
    for (unsigned i = 0; i < nv; i++) {   /* an effect index past the table is a bad file */
        const uint8_t *r = data + HEADER_BYTES + i * VEHICLE_BYTES;
        const unsigned dep = u16(r + 4), des = u16(r + 6);
        if ((dep != VEHFX_NONE && dep >= ne) || (des != VEHFX_NONE && des >= ne)) return -1;
    }
    buf = malloc(n ? n : 1);
    if (!buf) return -1;
    dce_memcpy(buf, data, n);
    size = n;
    vehicles = nv;
    effects = ne;
    return 0;
}

int vehfx_load(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n < (long)HEADER_BYTES || n > 65536) { fclose(f); return -1; }
    uint8_t *tmp = malloc((size_t)n);
    if (!tmp || fread(tmp, 1, (size_t)n, f) != (size_t)n) { free(tmp); fclose(f); return -1; }
    fclose(f);
    int rc = vehfx_load_memory(tmp, (uint32_t)n);
    free(tmp);
    return rc;
}

int vehfx_loaded(void) { return buf != NULL; }
unsigned vehfx_vehicle_count(void) { return vehicles; }

static vehfx_vehicle_t decode_vehicle(unsigned i) {
    const uint8_t *r = buf + HEADER_BYTES + i * VEHICLE_BYTES;
    vehfx_vehicle_t v = { u32(r), u16(r + 4), u16(r + 6), f32(r + 8), r[12] };
    return v;
}

const vehfx_vehicle_t *vehfx_vehicle(uint32_t vehi_tag) {
    static vehfx_vehicle_t v;   /* one reader at a time (the level is single threaded) */
    for (unsigned i = 0; buf && i < vehicles; i++)
        if (u32(buf + HEADER_BYTES + i * VEHICLE_BYTES) == vehi_tag) { v = decode_vehicle(i); return &v; }
    return NULL;
}

int vehfx_effect(unsigned index, vehfx_effect_t *out) {
    if (!buf || index >= effects) return 0;
    const uint8_t *r = buf + HEADER_BYTES + vehicles * VEHICLE_BYTES + index * EFFECT_BYTES;
    dce_memset(out, 0, sizeof(*out));
    out->tag = u32(r);
    out->blast.falloff = f32(r + 4);
    out->blast.cutoff = f32(r + 8);
    out->blast.lower = f32(r + 12);
    out->blast.lo = f32(r + 16);
    out->blast.hi = f32(r + 20);
    out->blast.flags = u32(r + 24);
    out->blast.accel = f32(r + 28);
    out->has_blast = r[32];
    out->sound = u32(r + 36);
    out->visual = f32(r + 40);
    out->shock = f32(r + 44);
    return 1;
}
