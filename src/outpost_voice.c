#include <stdio.h>
#include <string.h>
#include "outpost_voice.h"
#include "sfx.h"
#include "dce_mem.h"
#include "discio_route.h"   /* last: this file's fopen / fread read the disc through discio (docs/archive/campaign/DISC_LOAD_PLAN.md D1) */

/* sfx/outpost_voice.bin ('DCOV', tools/assets/h2snd.py): 'DCOV' | version 1 | voices | rate | pad, then voices x
 * { name char[16], gender u8, pad[3], forms[2] x { block char[16], bytes u32, tags[OV_EVENTS] u32 } } */
#define HEADER_BYTES 20u
#define FORM_BYTES (16u + 4u + 4u * OV_EVENTS)
#define VOICE_BYTES (16u + 4u + OV_FORMS * FORM_BYTES)

static ov_voice_t voices[OV_VOICES];
static unsigned voice_count;
static uint8_t cast[OV_CAST] = { OV_NONE, OV_NONE, OV_NONE, OV_NONE };

typedef struct { uint32_t busy_until; uint32_t last[OV_EVENTS]; uint8_t speaking; uint8_t said; } speaker_t;
static speaker_t speakers[OV_CAST];

/* priority: what may cut a character off (a death over a pain over the rest), cooldown: ticks before the same line again (30 Hz) */
static const uint8_t priority[OV_EVENTS] = { 6, 9, 5, 5, 4, 3, 2, 3, 3, 3, 4 };
static const uint16_t cooldown[OV_EVENTS] = { 45, 0, 90, 150, 90, 120, 300, 60, 60, 60, 120 };

static uint32_t rd32(const uint8_t *p) { uint32_t v; dce_memcpy(&v, p, 4); return v; }

static void copy_name(char *out, const uint8_t *src) {
    dce_memcpy(out, src, 16);
    out[16] = 0;
}

static void clear_table(void) {   /* the table, the resident flags and what the characters said; the cast is the run's, set before the load */
    dce_memset(voices, 0, sizeof(voices));
    voice_count = 0;
    dce_memset(speakers, 0, sizeof(speakers));
}

void ov_reset(void) {
    clear_table();
    dce_memset(cast, OV_NONE, sizeof(cast));
}

int ov_parse(const uint8_t *data, unsigned size) {
    clear_table();
    if (!data || size < HEADER_BYTES || memcmp(data, "DCOV", 4) || rd32(data + 4) != 1) return -1;
    const unsigned n = rd32(data + 8);
    if (!n || n > OV_VOICES || size != HEADER_BYTES + n * VOICE_BYTES) return -1;
    for (unsigned i = 0; i < n; i++) {
        const uint8_t *p = data + HEADER_BYTES + i * VOICE_BYTES;
        ov_voice_t *v = &voices[i];
        copy_name(v->name, p);
        v->gender = p[16] ? 1 : 0;
        p += 20;
        for (unsigned f = 0; f < OV_FORMS; f++, p += FORM_BYTES) {
            copy_name(v->form[f].block, p);
            v->form[f].bytes = rd32(p + 16);
            for (unsigned e = 0; e < OV_EVENTS; e++) v->form[f].tags[e] = rd32(p + 20 + 4 * e);
        }
    }
    voice_count = n;
    return 0;
}

int ov_load(const char *path) {
    clear_table();
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    uint8_t buf[HEADER_BYTES + OV_VOICES * VOICE_BYTES + 1];
    const size_t n = fread(buf, 1, sizeof(buf), f);
    fclose(f);
    return ov_parse(buf, (unsigned)n);
}

unsigned ov_voice_count(void) { return voice_count; }
const ov_voice_t *ov_voice(unsigned index) { return index < voice_count ? &voices[index] : NULL; }

unsigned ov_pick(unsigned female, uint32_t seed) {
    return female ? OV_FEMALE_FIRST + seed % OV_FEMALE_COUNT : OV_MALE_FIRST + seed % OV_MALE_COUNT;
}

void ov_set_cast(const uint8_t v[OV_CAST]) {
    for (unsigned i = 0; i < OV_CAST; i++) cast[i] = v[i] < OV_VOICES ? v[i] : OV_NONE;
}

static int fits(const ov_voice_t *v, unsigned form) {
    if (!v->form[form].block[0] || !v->form[form].bytes) return 0;
    const uint32_t budget = sfx_budget_bytes(), used = sfx_resident_bytes();
    return budget >= used && budget - used >= v->form[form].bytes + OV_GUARD_MARGIN;
}

static int load_form(ov_voice_t *v, unsigned form) {
    sfx_block_t b;
    if (!fits(v, form)) return 0;
    const int index = sfx_block_find(v->form[form].block, &b);
    return index >= 0 && sfx_preload_block(b.first, b.count) > 0;   /* no sfx_block_in_area: the blocks have no area (tools/assets/h2snd.py), a FIREFIGHT run preloads them by name */
}

int ov_prepare(void) {
    int resident = 0;
    unsigned wanted = 0;
    for (unsigned c = 0; c < OV_CAST; c++) {
        const unsigned vi = cast[c];
        if (vi >= voice_count) continue;
        ov_voice_t *v = &voices[vi];
        int dup = 0;
        for (unsigned k = 0; k < c; k++) dup |= cast[k] == vi;
        if (dup) continue;   /* shares the voice the earlier character loaded (or failed to) */
        wanted++;
        if (load_form(v, 0)) v->ready = 1;
        else if (load_form(v, 1)) v->ready = 2;
        resident += v->ready != 0;
    }
    const uint32_t budget = sfx_budget_bytes(), used = sfx_resident_bytes();
    if (wanted) printf("OUTPOST voices: %d of %u loaded, %lu KB free\n", resident, wanted, (unsigned long)((budget > used ? budget - used : 0) / 1024u));
    return resident;
}

unsigned ov_ready(unsigned character) {
    return character < OV_CAST && cast[character] < voice_count ? voices[cast[character]].ready : 0;
}

unsigned ov_priority(unsigned event) { return event < OV_EVENTS ? priority[event] : 0; }
unsigned ov_cooldown_ticks(unsigned event) { return event < OV_EVENTS ? cooldown[event] : 0; }

uint32_t ov_say(unsigned character, unsigned event, uint32_t tick) {
    if (character >= OV_CAST || event >= OV_EVENTS || cast[character] >= voice_count) return 0;
    const ov_voice_t *v = &voices[cast[character]];
    if (!v->ready) return 0;
    const uint32_t tag = v->form[v->ready - 1].tags[event];
    if (!tag) return 0;
    speaker_t *s = &speakers[character];
    if (s->said & (1u << event) && cooldown[event] && tick - s->last[event] < cooldown[event]) return 0;
    if (tick < s->busy_until && priority[event] <= priority[s->speaking]) return 0;
    const uint32_t ms = sfx_duration_ms(tag);
    s->busy_until = tick + (ms ? ms * OV_TICKS_PER_SECOND / 1000u : OV_TICKS_PER_SECOND / 2u) + 1u;
    s->speaking = (uint8_t)event;
    s->last[event] = tick;
    s->said |= (uint8_t)(1u << event);
    return tag;
}

unsigned ov_from_ally_event(unsigned kind, int slot, int alive_other, unsigned who[2], unsigned what[2]) {
    unsigned n = 0;
    const unsigned me = slot < 0 ? 0u : (unsigned)slot;
    if (me >= OV_CAST) return 0;
    switch (kind) {
    case OV_FFA_BOT_DOWN: case OV_FFA_PLAYER_DOWN:
        who[n] = me; what[n++] = OV_HURT;                                                 /* the one who goes down cries out */
        if (alive_other > 0 && (unsigned)alive_other < OV_CAST) { who[n] = (unsigned)alive_other; what[n++] = OV_ALLYDOWN; }   /* a mate calls it */
        return n;
    case OV_FFA_BOT_DEAD: case OV_FFA_PLAYER_DEAD:
        who[0] = me; what[0] = OV_DEATH;
        return 1;
    case OV_FFA_BOT_REVIVED: case OV_FFA_PLAYER_REVIVED:
        who[0] = me; what[0] = OV_THANKS;
        return 1;
    case OV_FFA_BOT_KILL:
        who[0] = me; what[0] = OV_KILL;
        return 1;
    default:
        return 0;
    }
}
