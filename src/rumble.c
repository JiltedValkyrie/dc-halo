#include <stdio.h>
#include "map.h"
#include <kos.h>
#include <dc/maple/purupuru.h>
#include <sh4zam/shz_sh4zam.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include "assets.h"
#include "gameplay.h"
#include "rumble.h"
#include "weapon.h"   /* WPN_ kinds: the gunfire kick classes */
#include "finite_f32.h"
#include "dce_mem.h"
#define RF_SQRTF(x) shz_sqrtf(x)
#define RF_COSF(a) (shz_sincosf((a) + 1.5707964f).sin)   /* cos a = sin(a + pi / 2) */
#include "rumble_fire.h"   /* the gunfire kicks (Halo: DCE DEPARTURE, campaign and FIREFIGHT; docs/archive/feature/RUMBLE.md) */

#define RUMBLE_IMPULSES 8
/* Gunfire kick profiles (docs/archive/feature/RUMBLE.md): a Halo CE gun or vehicle gun plays
 * OpenCE's own trigger vibrate (rf_ce, items/weapons.c :2790-2805), the same firing damage
 * effect its camera shake reads; a Halo 2 gun without its own rows plays Halo 2's short
 * envelope (rf_h2). */
#define RUMBLE_CACHE 32

enum { ACTOR_VARIANT_WEAPON = 100, ACTOR_VARIANT_UNIT = 20,
       WEAPON_TRIGGERS = 1276, TRIGGER_PROJECTILE = 148,
       PROJECTILE_ATTACHED_DAMAGE = 532, PROJECTILE_IMPACT_DAMAGE = 548,
       BIPED_MELEE_DAMAGE = 648,
       DAMAGE_LOW_SCALE = 92, DAMAGE_LOW_DURATION = 96, DAMAGE_LOW_TRANSITION = 100,
       DAMAGE_HIGH_SCALE = 112, DAMAGE_HIGH_DURATION = 116, DAMAGE_HIGH_TRANSITION = 120,
       DAMAGE_SCALE_FLOOR = 132 };

/* The camera_impulse (152) and camera_shake (204) blocks of a jpt! tag
   (OpenCE objects/damage_effect_definitions.h). */
enum {
    IMPULSE_SECONDS = 152,
    IMPULSE_TRANSITION = 156,
    IMPULSE_ROTATION = 160,
    IMPULSE_TRANSLATION = 164,
    IMPULSE_JITTER_LOWER = 168,
    IMPULSE_JITTER_UPPER = 172,
    IMPULSE_ZERO_SCALE = 176,
    PERMANENT_ANGLE = 184,
    PERMANENT_ZERO_SCALE = 188,
    SHAKE_SECONDS = 204,
    SHAKE_FALLOFF = 208,
    SHAKE_TRANSLATION = 212,
    SHAKE_ROTATION = 216,
    SHAKE_PERIODIC = 232,
    SHAKE_PERIOD = 236,
    SHAKE_WEIGHT = 240,
    SHAKE_ZERO_SCALE = 244,
    CAMERA_END = 248
};
#define DAMAGE_CACHE 24   /* damage effects a load keeps; a further one plays no rumble or camera */

/* h2 0: OpenCE's impulse (scale * transition(1 - t / duration)); 1: a Halo 2 gunfire kick (rumble_fire.h: scale * rf_motor_value of {start, end, duration, curve = transition}) */
typedef struct { float scale, duration; short transition; float start, end; uint8_t h2; } motor_t;
typedef struct { motor_t motor[2]; float time; } impulse_t;
typedef struct {   /* one motor of a damage effect's rumble */
    float scale;
    float duration;
} damage_motor_t;
typedef struct {
    uint32_t tag;
    damage_motor_t motor[2];
    float scale_floor;
    rumble_camera_t camera;
    uint8_t transition[2];   /* each motor's fade, kept here to pack the entry */
} damage_cache_t;
typedef struct { uint32_t variant, damage; int valid; } variant_cache_t;

static impulse_t impulses[RUMBLE_IMPULSES];
static damage_cache_t damage_cache[DAMAGE_CACHE];
static variant_cache_t variant_cache[RUMBLE_CACHE];
static unsigned damage_used, variant_cursor;
static uint8_t damage_full_said;   /* the table-full row was printed this load */
static maple_device_t *pack;
static uint32_t last_effect;
static int pack_was_valid;
static asset_pak tags;
static int tags_open;
static uint32_t frag_explosion_tag = GP_INVALID_ID;
#if DCE_MULTIPLAYER
/* #211 B: each weapon kind's trigger-0 projectile tag and its damage tag (rumble_mp_weapons, read at a match load, never in play). */
static uint32_t mp_proj[WPN_TYPES], mp_damage[WPN_TYPES];
#endif
static float scripted_motors[2], scripted_max, scripted_timer, scripted_total, scripted_scale;
static int scripted_active, scripted_stopping;
/* HEARTBEAT: a lub-dub pulse on the one motor while the shield is down, slower and softer as it recharges. State only, no allocation; nothing runs with the option off, no pack or no shield alarm. */
#define HB_PERIOD_EMPTY 0.40f   /* 150 beats a minute at shield 0 */
#define HB_PERIOD_FULL 1.00f    /* 60 a minute as the shield fills */
#define HB_STALE 0.30f          /* the game has not said anything for this long: the beat ends (no HUD frame: a cutscene, a menu) */
static float hb_shield = -1.0f, hb_age, hb_phase;
static int hb_enabled = 1;
static int paused;   /* rumble_pause: the pack is silent and rumble_update sends nothing; the scripted effect and its timers wait where they were */

static float clamp01(float x) { return shz_saturatef(x); }

/* OpenCE periodic_functions.c builds these curves from the equations below,
 * then samples a 256-entry byte table. SH4ZAM supplies the sqrt/sine operations. */
static float transition_value(short type, float x) {
    x = clamp01(x);
    switch (type) {
    case 1: return shz_sqrtf(x);                     /* early */
    case 2: return shz_sqrtf(shz_sqrtf(x));          /* very early */
    case 3: return x * x;                            /* late */
    case 4: { float q = x * x; return q * q; }       /* very late */
    case 5: return (shz_sincosf(x * 3.1415927f - 1.5707964f).sin + 1.0f) * 0.5f;
    default: return x;                               /* linear / unknown */
    }
}

static int strength_percent = 100;   /* SETTINGS > RUMBLE STRENGTH (Halo: DCE DEPARTURE, user-approved 2026-10-25): OFF, 25 .. 150 %, 100 is the tuned level */

void rumble_set_heartbeat(int on) { hb_enabled = on != 0; if (!hb_enabled) hb_phase = 0.0f; }

void rumble_heartbeat(float shield) {
    hb_shield = shield;
    hb_age = 0.0f;
}

/* The heartbeat's level at this moment: the lub (a strong short kick) then the dub (softer) once per period; the period and the strength follow the shield (empty: fast and firm, filling: slow and gentle). */
static float heartbeat_level(float dt) {
    if (!hb_enabled || !finite_f32(hb_shield) || hb_shield < 0.0f) { hb_phase = 0.0f; return 0.0f; }   /* not !(x >= 0): under -ffast-math a NaN passes it (finite_f32.h) */
    hb_age += dt;
    if (hb_age > HB_STALE) { hb_shield = -1.0f; hb_phase = 0.0f; return 0.0f; }
    const float s = clamp01(hb_shield);
    const float period = shz_lerpf(HB_PERIOD_EMPTY, HB_PERIOD_FULL, s);
    hb_phase += dt;
    if (hb_phase >= period) hb_phase -= period;
    if (hb_phase >= period) hb_phase = 0.0f;
    const float gain = shz_lerpf(1.0f, 0.6f, s);
    if (hb_phase < 0.09f) return gain * 0.55f * shz_lerpf(1.0f, 0.0f, hb_phase * (1.0f / 0.09f));
    if (hb_phase >= 0.16f && hb_phase < 0.24f) return gain * 0.35f * shz_lerpf(1.0f, 0.0f, (hb_phase - 0.16f) * (1.0f / 0.08f));
    return 0.0f;
}

void rumble_set_strength(int percent) { strength_percent = percent < 0 ? 0 : percent > 150 ? 150 : percent; }

#if WPN_H2_KINDS
/* #572 RUMBLE FIRE row: the first shot of each weapon kind in a match, printed from the pack update that follows it (24 rows a boot): the kick class (-1: none), the power step sent,
 * the strength, whether a pack was found and whether the level went out (1 sent, 2 already running at it, 0 refused, -1 no pack). */
static uint32_t fire_row_said;
static int8_t fire_row_kind = -1, fire_row_class, fire_row_sent;
static unsigned fire_row_power, fire_rows;
static int16_t fire_row_row = -1;   /* Halo 2 rumble row of the shot (-1 stand-in, 255 none) */
#define H2_ROW_WORDS 8u             /* one bit for each of up to 255 rumble rows */
#define H2_ROW_LINES 24u            /* H2 RUMBLE hit and blast rows a boot */
static uint32_t h2_fire_turn;       /* per Halo 2 kind: the next shot takes the first effect */
static uint32_t h2_row_said[H2_ROW_WORDS];   /* the hit and blast rows said this match */
static unsigned h2_row_lines;
void rumble_fire_rows_reset(void) {
    fire_row_said = 0;
    fire_row_kind = -1;
    h2_fire_turn = 0;
    for (unsigned i = 0; i < H2_ROW_WORDS; i++) h2_row_said[i] = 0;
}
#endif

static void send_level(float level) {
    if (!pack || !pack->valid) return;
    purupuru_effect_t effect = { .motor = 1 };
    level = clamp01(level);
    unsigned power = rf_power_step_scaled(level, strength_percent);
    if (power) {
        /* One Jump Pack motor collapses OpenCE's low/high channels to summed amplitude. */
        effect.cont = true;
        effect.fpow = power;
        effect.freq = 26;
        effect.inc = 1;
    }
    uint32_t raw = effect.raw;
#if WPN_H2_KINDS
    fire_row_power = power; fire_row_sent = raw == last_effect ? 2 : 0;   /* #572 RUMBLE FIRE row: 2 = the pack already runs at this level */
    if (raw != last_effect && purupuru_rumble(pack, &effect) == MAPLE_EOK) { last_effect = raw; fire_row_sent = 1; }
#else
    if (raw != last_effect && purupuru_rumble(pack, &effect) == MAPLE_EOK)
        last_effect = raw;
#endif
}

static const uint8_t *load_tag(uint32_t index, void **allocation, uint32_t *size) {
    if (!tags_open || index == GP_INVALID_ID) return NULL;
    const asset_entry *entry = asset_pak_find(&tags, index);
    if (!entry) return NULL;
    *allocation = asset_pak_load(&tags, entry);
    if (!*allocation) return NULL;
    *size = entry->size;
    return (const uint8_t *)*allocation;
}

static uint32_t read_u32(const uint8_t *blob, uint32_t size, uint32_t offset) {
    uint32_t value = GP_INVALID_ID;
    if (blob && offset <= size && size - offset >= 4) dce_memcpy(&value, blob + offset, 4);
    return value;
}

static uint32_t dependency_index(const uint8_t *blob, uint32_t size, uint32_t offset) {
    if (!blob || offset > size || size - offset < 16) return GP_INVALID_ID;
    return read_u32(blob, size, offset + 12);
}

static uint32_t named_damage_tag(const char *name) {
    for (uint32_t i = 0; i < asset_tag_count(); ++i) {
        const char *cls = asset_tag_class(i), *path = asset_tag_name(i);
        if (cls && path && !memcmp(cls, "!tpj", 4) && !strcmp(path, name)) return i;
    }
    return GP_INVALID_ID;
}

/* Follow OpenCE's a10 actor variant -> weapon -> projectile -> impact damage.
 * Actors without a weapon use their biped's authored melee damage tag. */
static uint32_t damage_tag_for_variant(uint32_t variant) {
    for (unsigned i = 0; i < RUMBLE_CACHE; ++i)
        if (variant_cache[i].valid && variant_cache[i].variant == variant) return variant_cache[i].damage;

    /* #211 B (b3 log: 'ai 326 io 316' at the first bot hit of every MP match): an MP bot's damage source id is 0 = the scenario tag, 426,436 B on bloodgulch, read twice
     * (its weapon dependency reads 0 as well) = 2 x 158 ms. A tag that is not an actor variant has no weapon to walk: no read, the same invalid result the walk ended in. */
    const char *cls = asset_tag_class(variant);
    if (cls && memcmp(cls, "vtca", 4)) {
        variant_cache[variant_cursor++ % RUMBLE_CACHE] = (variant_cache_t){ variant, GP_INVALID_ID, 1 };
        return GP_INVALID_ID;
    }
    uint32_t result = GP_INVALID_ID, size = 0;
    void *memory = NULL;
    const uint8_t *blob = load_tag(variant, &memory, &size);
    uint32_t weapon = dependency_index(blob, size, ACTOR_VARIANT_WEAPON);
    uint32_t unit = dependency_index(blob, size, ACTOR_VARIANT_UNIT);
    free(memory);

    if (weapon != GP_INVALID_ID) {
        blob = load_tag(weapon, &memory, &size);
        uint32_t count = read_u32(blob, size, WEAPON_TRIGGERS);
        uint32_t offset = read_u32(blob, size, WEAPON_TRIGGERS + 4);
        int valid_triggers = count <= 2 && offset <= size && size - offset >= count * 276;
        free(memory); memory = NULL;
        for (uint32_t i = 0; valid_triggers && i < count && result == GP_INVALID_ID; ++i) {
            uint32_t trigger = offset + i * 276;
            blob = load_tag(weapon, &memory, &size);
            uint32_t projectile = dependency_index(blob, size, trigger + TRIGGER_PROJECTILE);
            free(memory); memory = NULL;
            if (projectile == GP_INVALID_ID) continue;
            blob = load_tag(projectile, &memory, &size);
            result = dependency_index(blob, size, PROJECTILE_IMPACT_DAMAGE);
            if (result == GP_INVALID_ID) result = dependency_index(blob, size, PROJECTILE_ATTACHED_DAMAGE);
            free(memory); memory = NULL;
        }
    }

    if (result == GP_INVALID_ID && unit != GP_INVALID_ID) {
        blob = load_tag(unit, &memory, &size);
        result = dependency_index(blob, size, BIPED_MELEE_DAMAGE);
        free(memory);
    }
    variant_cache[variant_cursor++ % RUMBLE_CACHE] = (variant_cache_t){ variant, result, 1 };
    return result;
}

/* The part of a jpt! tag the rumble and the camera read (bytes DAMAGE_LOW_SCALE to CAMERA_END),
   copied once into whole words: every field there starts on a multiple of 4. */
#define DAMAGE_BLOCK_WORDS ((CAMERA_END - DAMAGE_LOW_SCALE) / 4)
typedef struct { uint32_t w[DAMAGE_BLOCK_WORDS]; } damage_block_t;

static float block_f32(const damage_block_t *b, uint32_t offset) {
    union { uint32_t u; float f; } v = { .u = b->w[(offset - DAMAGE_LOW_SCALE) / 4] };
    return v.f;
}

static int16_t block_s16(const damage_block_t *b, uint32_t offset) {
    return (int16_t)(b->w[(offset - DAMAGE_LOW_SCALE) / 4] & 0xffffu);   /* little endian */
}

static void damage_motor_read(damage_motor_t *m, const damage_block_t *b, uint32_t scale,
                              uint32_t duration) {
    m->scale = block_f32(b, scale);
    m->duration = block_f32(b, duration);
}

/* Where each of the camera's float fields lies in the tag. */
typedef struct {
    uint16_t tag_offset;
    uint16_t field;   /* offsetof in rumble_camera_t */
} camera_field_t;

static const camera_field_t camera_fields[] = {
    { IMPULSE_SECONDS, offsetof(rumble_camera_t, impulse_seconds) },
    { IMPULSE_ROTATION, offsetof(rumble_camera_t, impulse_rotation) },
    { IMPULSE_TRANSLATION, offsetof(rumble_camera_t, impulse_translation) },
    { IMPULSE_JITTER_LOWER, offsetof(rumble_camera_t, jitter_lower) },
    { IMPULSE_JITTER_UPPER, offsetof(rumble_camera_t, jitter_upper) },
    { IMPULSE_ZERO_SCALE, offsetof(rumble_camera_t, impulse_zero_scale) },
    { PERMANENT_ANGLE, offsetof(rumble_camera_t, permanent_angle) },
    { PERMANENT_ZERO_SCALE, offsetof(rumble_camera_t, permanent_zero_scale) },
    { SHAKE_SECONDS, offsetof(rumble_camera_t, shake.seconds) },
    { SHAKE_TRANSLATION, offsetof(rumble_camera_t, shake.translation) },
    { SHAKE_ROTATION, offsetof(rumble_camera_t, shake.rotation) },
    { SHAKE_PERIOD, offsetof(rumble_camera_t, shake.period) },
    { SHAKE_WEIGHT, offsetof(rumble_camera_t, shake.weight) },
    { SHAKE_ZERO_SCALE, offsetof(rumble_camera_t, shake.zero_scale) },
};
#define CAMERA_FIELDS (sizeof(camera_fields) / sizeof(camera_fields[0]))

/* The camera impulse and shake fields. */
static void damage_camera_read(rumble_camera_t *c, const damage_block_t *b) {
    for (unsigned k = 0; k < CAMERA_FIELDS; k++) {
        float *field = (float *)((uint8_t *)c + camera_fields[k].field);   /* a float field */
        *field = block_f32(b, camera_fields[k].tag_offset);
    }
    c->impulse_transition = (uint8_t)block_s16(b, IMPULSE_TRANSITION);
    c->shake.falloff = (uint8_t)block_s16(b, SHAKE_FALLOFF);
    c->shake.periodic = (uint8_t)block_s16(b, SHAKE_PERIODIC);
}

/* The table is full: this tag plays nothing until the next load; one row a load says so. */
static void damage_cache_full(uint32_t index) {
    if (damage_full_said)
        return;
    damage_full_said = 1;
    printf("RUMBLE: damage effect table full (%u), tag %lu plays no rumble or camera until the "
           "next load\n", (unsigned)DAMAGE_CACHE, (unsigned long)index);
}

static damage_cache_t *damage_definition(uint32_t index) {
    for (unsigned i = 0; i < damage_used; ++i)
        if (damage_cache[i].tag == index) return &damage_cache[i];
    if (index == GP_INVALID_ID)
        return NULL;
    if (damage_used >= DAMAGE_CACHE) {
        damage_cache_full(index);
        return NULL;
    }

    void *memory = NULL;
    uint32_t size = 0;
    const uint8_t *blob = load_tag(index, &memory, &size);
    if (!blob || size < CAMERA_END) { free(memory); return NULL; }
    damage_block_t block;
    shz_memcpy4(&block, blob + DAMAGE_LOW_SCALE, sizeof(block));   /* blob is 32 B aligned */
    free(memory);
    damage_cache_t *out = &damage_cache[damage_used++];
    out->tag = index;
    damage_motor_read(&out->motor[0], &block, DAMAGE_LOW_SCALE, DAMAGE_LOW_DURATION);
    damage_motor_read(&out->motor[1], &block, DAMAGE_HIGH_SCALE, DAMAGE_HIGH_DURATION);
    out->transition[0] = (uint8_t)block_s16(&block, DAMAGE_LOW_TRANSITION);
    out->transition[1] = (uint8_t)block_s16(&block, DAMAGE_HIGH_TRANSITION);
    out->scale_floor = block_f32(&block, DAMAGE_SCALE_FLOOR);
    damage_camera_read(&out->camera, &block);
    out->camera.said = 0;
    return out;
}

void rumble_init(void) {
    dce_memset(impulses, 0, sizeof(impulses));
    dce_memset(scripted_motors, 0, sizeof(scripted_motors));
    scripted_max = scripted_timer = scripted_total = scripted_scale = 0.0f;
    scripted_active = scripted_stopping = 0;
    hb_shield = -1.0f; hb_age = hb_phase = 0.0f;   /* a death, a level exit: the beat ends (the option stays) */
    paused = 0;
    dce_memset(damage_cache, 0, sizeof(damage_cache));
    dce_memset(variant_cache, 0, sizeof(variant_cache));
    damage_used = variant_cursor = 0;
    damage_full_said = 0;
#if DCE_MULTIPLAYER
    dce_memset(mp_proj, 0xFF, sizeof(mp_proj));   /* GP_INVALID_ID: an empty table until rumble_mp_weapons (never 0: tag 0 is the scenario) */
    dce_memset(mp_damage, 0xFF, sizeof(mp_damage));
#endif
    char path[64];
    snprintf(path, sizeof(path), "%s/tagindex.bin", map_root());
    if (!asset_tag_count()) asset_tagindex_open(path);
    if (tags_open) { asset_pak_close(&tags); tags_open = 0; }   /* level_view's resident retry falls back to a full start without rumble_shutdown: the first tags.pak handle is not leaked */
    snprintf(path, sizeof(path), "%s/tags.pak", map_root());
    if (asset_pak_open(&tags, path) == 0) tags_open = 1;
    frag_explosion_tag = named_damage_tag("weapons\\frag grenade\\explosion");
    pack = maple_enum_type(0, MAPLE_FUNC_PURUPURU);
    pack_was_valid = pack && pack->valid;
    last_effect = UINT32_MAX;
    send_level(0.0f);
}

void rumble_impulse(float low_scale, float low_duration, short low_transition,
                    float high_scale, float high_duration, short high_transition) {
    unsigned slot = 0;
    for (unsigned i = 1; i < RUMBLE_IMPULSES; ++i)
        if (impulses[i].time > impulses[slot].time) slot = i;
    impulses[slot].time = 0.0f;
    /* OpenCE applies scale here, then clamps the mixed motor output. */
    impulses[slot].motor[0] = (motor_t){ low_scale, low_duration, low_transition, 0.0f, 0.0f, 0 };
    impulses[slot].motor[1] = (motor_t){ high_scale, high_duration, high_transition, 0.0f, 0.0f, 0 };
}

/* One motor of a kick. RF_CE: OpenCE's impulse, start x curve(1 - t / d) at RF_CE_SCALE.
 * RF_H2: Halo 2's lerp(start, end, curve(t / d)) at RF_SCALE. Both at least the pack's floor. */
static motor_t fire_motor(const rf_motor_t *m, int profile) {
    const float seconds = rf_duration(m->duration);
    if (profile == RF_CE)
        return (motor_t){ m->start * RF_CE_SCALE, seconds, m->curve, 0.0f, 0.0f, 0 };
    return (motor_t){ RF_SCALE, seconds, m->curve, m->start, m->end, 1 };
}

/* A gunfire kick of a class (rumble_fire.h) from one profile's table, both motors. */
static void fire_kick(int cls, int profile) {
    if (cls < 0 || cls >= RF_CLASSES)
        return;
    const rf_kick_t *k = profile == RF_CE ? &rf_ce[cls] : &rf_h2[cls];
    unsigned slot = 0;
    for (unsigned i = 1; i < RUMBLE_IMPULSES; ++i)
        if (impulses[i].time > impulses[slot].time) slot = i;
    impulses[slot].time = 0.0f;
    impulses[slot].motor[0] = fire_motor(&k->low, profile);
    impulses[slot].motor[1] = fire_motor(&k->high, profile);
}

#if WPN_H2_KINDS
#define H2_BYTE_UNIT (1.0f / 255.0f)   /* a row's 0..255 motor values to 0..1 */
#define H2_MS_UNIT 0.001f              /* a row's milliseconds to seconds */
/* The impulse slot a new effect takes: the one that has run longest (fire_kick's rule). */
static impulse_t *h2_oldest_impulse(void) {
    unsigned slot = 0;
    for (unsigned i = 1; i < RUMBLE_IMPULSES; ++i)
        if (impulses[i].time > impulses[slot].time) slot = i;
    impulses[slot].time = 0.0f;
    return &impulses[slot];
}
/* One motor of a rumble row. Halo 2: scale x lerp(start, end, curve(t / d)), evaluated by
 * rf_motor_value. OpenCE: start x scale x factor x curve(1 - t / d) (player_effects.c). */
static motor_t h2_motor(const wpn_h2_rumble_t *r, unsigned m, float scale, float factor,
                        int gunfire) {
    const float start = (float)(m ? r->start1 : r->start0) * H2_BYTE_UNIT;
    const float end = (float)(m ? r->end1 : r->end0) * H2_BYTE_UNIT;
    const short curve = m ? r->curve1 : r->curve0;
    float seconds = (float)(m ? r->ms1 : r->ms0) * H2_MS_UNIT;
    if (gunfire) seconds = rf_duration(seconds);
    if (r->model == WPN_RUMBLE_OPENCE)
        return (motor_t){ start * scale * factor, seconds, curve, 0.0f, 0.0f, 0 };
    return (motor_t){ scale, seconds, curve, start, end, 1 };
}
/* Both motors of a row into the oldest impulse slot. Every Halo 2 model motor gets the
 * pack's RF_MIN_SECONDS floor (rf_motor_value); gunfire floors an OpenCE row too. */
static void rumble_h2_play(const wpn_h2_rumble_t *r, float scale, float effect_scale,
                           int gunfire) {
    const float floor_scale = (float)r->scale_floor * H2_BYTE_UNIT;
    const float factor = (1.0f - floor_scale) * effect_scale + floor_scale;
    impulse_t *impulse = h2_oldest_impulse();
    for (unsigned m = 0; m < 2; ++m)
        impulse->motor[m] = h2_motor(r, m, scale, factor, gunfire);
}
/* The H2 RUMBLE serial row: the first time a hit or blast row plays this match. */
static void h2_row_say(const char *what, unsigned row, const wpn_h2_rumble_t *r) {
    const uint32_t bit = 1u << (row & 31u);
    uint32_t *word = &h2_row_said[(row >> 5) & (H2_ROW_WORDS - 1u)];
    if ((*word & bit) || h2_row_lines >= H2_ROW_LINES) return;
    *word |= bit;
    h2_row_lines++;
    printf("H2 RUMBLE: %s row %u model %u motors %u-%u %u ms, %u-%u %u ms\n", what, row,
           (unsigned)r->model, (unsigned)r->start0, (unsigned)r->end0, (unsigned)r->ms0,
           (unsigned)r->start1, (unsigned)r->end1, (unsigned)r->ms1);
}
void rumble_h2_hit(unsigned row, float effect_scale) {
    const wpn_h2_rumble_t *r = weapon_h2_rumble_row(row);
    if (!r) return;
    rumble_h2_play(r, 1.0f, shz_saturatef(effect_scale), 0);
    h2_row_say("hit", row, r);
}
void rumble_h2_blast(unsigned row, float effect_scale) {
    const wpn_h2_rumble_t *r = weapon_h2_rumble_row(row);
    if (!r) return;
    rumble_h2_play(r, 1.0f, shz_saturatef(effect_scale), 0);
    h2_row_say("blast", row, r);
}
/* The rumble row of a Halo 2 kind's shot. A trigger with two different firing-effect rows
 * takes them in turn, the second first (weapons.cpp:3117-3143, as the camera's turn). */
static unsigned h2_fire_row(unsigned kind, int secondary) {
    const unsigned trigger = secondary ? 1u : 0u;
    const unsigned first = weapon_h2_rumble_fire(kind, trigger, 0);
    const unsigned second = weapon_h2_rumble_fire(kind, trigger, 1);
    if (second == WPN_H2_RUMBLE_NONE || second == first) return first;
    const uint32_t bit = 1u << ((kind - WPN_CE_TYPES) & 31u);
    const unsigned row = (h2_fire_turn & bit) ? first : second;
    h2_fire_turn ^= bit;
    return row;
}
#endif

/* The player's weapon (a WPN_ kind, level.c weapon.kind) fired; secondary: the plasma pistol's charged shot. */
void rumble_fire_weapon(unsigned wpn_kind, int secondary) {
    static const int8_t cls[WPN_CE_TYPES] = { [WPN_PISTOL] = RF_PISTOL, [WPN_RIFLE] = RF_RIFLE, [WPN_PLASMA_PISTOL] = RF_PLASMA_PISTOL, [WPN_PLASMA_RIFLE] = RF_PLASMA_RIFLE,
                                           [WPN_SNIPER] = RF_SNIPER, [WPN_SHOTGUN] = RF_SHOTGUN, [WPN_ROCKET] = RF_ROCKET, [WPN_NEEDLER] = RF_NEEDLER };
#if WPN_H2_KINDS
    const unsigned k = weapon_h2_standin(wpn_kind);   /* #572: a Halo 2 kind kicks as its stand-in Halo CE gun (weapon.h); the sword has none */
    const int h2 = wpn_kind >= WPN_CE_TYPES && wpn_kind < WPN_TYPES && weapon_h2_rumble_loaded();
    const unsigned row = h2 ? h2_fire_row(wpn_kind, secondary) : WPN_H2_RUMBLE_NONE;
    if (wpn_kind < WPN_TYPES && !(fire_row_said >> wpn_kind & 1u)) { fire_row_said |= 1u << wpn_kind; fire_row_kind = (int8_t)wpn_kind; fire_row_class = k < WPN_CE_TYPES ? cls[k] : -1; }
    if (fire_row_kind == (int8_t)wpn_kind && h2)
        fire_row_row = (int16_t)row;   /* WPN_H2_RUMBLE_NONE (255): a silent trigger */
    else if (fire_row_kind == (int8_t)wpn_kind)
        fire_row_row = -1;
    if (h2) {   /* the gun's own Halo 2 firing effect; a trigger without one is silent */
        const wpn_h2_rumble_t *r = weapon_h2_rumble_row(row);
        if (r) rumble_h2_play(r, RF_SCALE, 1.0f, 1);
        return;
    }
    if (k >= WPN_CE_TYPES) return;
    const int profile = wpn_kind < WPN_CE_TYPES ? RF_CE : RF_H2;   /* a Halo 2 stand-in: Halo 2's */
    fire_kick(k == WPN_PLASMA_PISTOL && secondary ? RF_PLASMA_PISTOL_CHARGED : cls[k], profile);
#else
    if (wpn_kind >= WPN_TYPES) return;
    if (wpn_kind >= WPN_CE_TYPES) {   /* a Halo 2 kind kicks as Halo 2's rifle */
        fire_kick(RF_RIFLE, RF_H2);
        return;
    }
    const int charged = wpn_kind == WPN_PLASMA_PISTOL && secondary;
    fire_kick(charged ? RF_PLASMA_PISTOL_CHARGED : cls[wpn_kind], RF_CE);
#endif
}

/* A vehicle gun the player works fired (units/vehicles.h vehicle_type; trigger 1: the banshee's fuel rod). */
void rumble_fire_vehicle(int vehicle_type, int trigger) {
    fire_kick(rf_vehicle_class(vehicle_type, trigger), RF_CE);
}

#if DCE_MULTIPLAYER
/* #211 B: OpenCE rumbles the hit player from the damage effect of the damage that hit, whoever fired it (objects/damage.c :1655-1690 -> effects/player_effects.c :1235-1280).
 * An MP bot has no actor variant to walk; its shot carries the projectile (gameplay.c cause_damage gives a match hit the projectile's tag as the source), so each weapon
 * kind's trigger-0 projectile -> impact (else attached) damage tag, the campaign walk's last two steps, is read here once a match load: one small tag read a kind present. */
void rumble_mp_weapons(void) {
    for (unsigned k = 0; k < WPN_TYPES; ++k) {
        const wpn_trigger_def_t *t = weapon_trigger(k, 0);
        const wpn_projectile_def_t *p = t ? weapon_projectile(t->projectile_def) : NULL;
        mp_proj[k] = p ? p->tag : GP_INVALID_ID;
        mp_damage[k] = GP_INVALID_ID;
        if (!p) continue;
        void *memory = NULL;
        uint32_t size = 0;
        const uint8_t *blob = load_tag(p->tag, &memory, &size);
        mp_damage[k] = dependency_index(blob, size, PROJECTILE_IMPACT_DAMAGE);
        if (mp_damage[k] == GP_INVALID_ID) mp_damage[k] = dependency_index(blob, size, PROJECTILE_ATTACHED_DAMAGE);
        free(memory);
    }
}
#endif

#if DCE_MULTIPLAYER
uint32_t rumble_mp_hit_tag = GP_INVALID_ID;   /* #211 B probe: the last hit's damage tag, and whether its rumble went to the pack (level.c MP_RUMBLE row) */
uint8_t rumble_mp_hit_sent;
#endif

/* The damage tag a hit from `source` plays: the frag grenade's explosion, a match weapon's
   projectile damage, else the actor variant's walk. */
static uint32_t damage_tag_of(uint32_t source) {
#if DCE_MULTIPLAYER
    uint32_t damage_tag = source == GP_DAMAGE_SOURCE_FRAG_GRENADE ? frag_explosion_tag : GP_INVALID_ID;
    for (unsigned k = 0; k < WPN_TYPES && damage_tag == GP_INVALID_ID; ++k)
        if (source == mp_proj[k]) damage_tag = mp_damage[k];   /* a match shot: its projectile's damage (rumble_mp_weapons) */
    if (damage_tag == GP_INVALID_ID) damage_tag = damage_tag_for_variant(source);
    return damage_tag;
#else
    if (source == GP_DAMAGE_SOURCE_FRAG_GRENADE)
        return frag_explosion_tag;
    return damage_tag_for_variant(source);
#endif
}

rumble_camera_t *rumble_tag_camera(uint32_t tag) {
    damage_cache_t *d = damage_definition(tag);
    return d ? &d->camera : NULL;
}

rumble_camera_t *rumble_damage_camera(uint32_t source) {
    damage_cache_t *d = damage_definition(damage_tag_of(source));
    return d ? &d->camera : NULL;
}

/* The two motors of a damage effect at this effect scale (player_effects.c :1270-1288). */
static void damage_rumble(const damage_cache_t *d, float effect_scale) {
    const float factor = (1.0f - d->scale_floor) * effect_scale + d->scale_floor;
    rumble_impulse(d->motor[0].scale * factor, d->motor[0].duration, d->transition[0],
                   d->motor[1].scale * factor, d->motor[1].duration, d->transition[1]);
}

void rumble_player_damage(uint32_t source, float effect_scale) {
    const uint32_t damage_tag = damage_tag_of(source);
#if DCE_MULTIPLAYER
    rumble_mp_hit_tag = damage_tag; rumble_mp_hit_sent = 0;
#endif
    const damage_cache_t *d = damage_definition(damage_tag);
    if (!d) return;
#if DCE_MULTIPLAYER
    rumble_mp_hit_sent = 1;
#endif
    damage_rumble(d, effect_scale);
}

void rumble_tag_damage(uint32_t tag, float effect_scale) {
    const damage_cache_t *d = damage_definition(tag);
    if (d)
        damage_rumble(d, effect_scale);
}

static float continuous_motors[2];   /* rumble_continuous: added to every update */

void rumble_continuous(float low_motor, float high_motor) {
    continuous_motors[0] = clamp01(low_motor);
    continuous_motors[1] = clamp01(high_motor);
}

void rumble_scripted_values(float low_motor, float high_motor) {
    scripted_motors[0] = low_motor;
    scripted_motors[1] = high_motor;
}

static float script_ticks_seconds(float seconds) {
    if (!(seconds > 0.0f)) return 0.0f;
    int ticks = (int)(seconds * 30.0f + 0.5f); /* OpenCE fast_ftol( seconds * TICKS_PER_SECOND ). */
    return (float)ticks * (1.0f / 30.0f);
}

void rumble_scripted_start(float maximum_intensity, float attack_time) {
    scripted_max = maximum_intensity;
    scripted_timer = scripted_total = script_ticks_seconds(attack_time);
    scripted_stopping = 0;
    scripted_active = 1;
}

void rumble_scripted_stop(float duration) {
    scripted_timer = scripted_total = script_ticks_seconds(duration);
    scripted_stopping = 1;
}

float rumble_scripted_scale(void) {
    return scripted_scale;
}

void rumble_update(float dt) {
    if (paused) return;
    maple_device_t *current = maple_enum_type(0, MAPLE_FUNC_PURUPURU);
    int current_valid = current && current->valid;
    if (current != pack || current_valid != pack_was_valid) last_effect = UINT32_MAX;
    pack = current;
    pack_was_valid = current_valid;
    float levels[2] = { 0.0f, 0.0f };
    if (scripted_active) {
        float intensity = scripted_max;
        if (scripted_timer > 0.0f) {
            intensity *= scripted_stopping ? scripted_timer / scripted_total :
                         1.0f - scripted_timer / scripted_total;
            scripted_timer -= dt;
            if (scripted_timer < 0.0f) scripted_timer = 0.0f;
        } else if (scripted_stopping) {
            scripted_active = 0;
            intensity = 0.0f;
        }
        scripted_scale = scripted_active ? clamp01(intensity) : 0.0f;
    }
    levels[0] = scripted_scale * scripted_motors[0] + (pack_was_valid ? heartbeat_level(dt) : 0.0f);
    levels[1] = scripted_scale * scripted_motors[1];
    levels[0] += continuous_motors[0];
    levels[1] += continuous_motors[1];
    for (unsigned i = 0; i < RUMBLE_IMPULSES; ++i) {
        impulse_t *impulse = &impulses[i];
        for (unsigned m = 0; m < 2; ++m) {
            motor_t *motor = &impulse->motor[m];
            if (motor->h2) {   /* a gunfire kick */
                levels[m] += motor->scale * rf_motor_value(RF_H2, &(rf_motor_t){ motor->start, motor->end, motor->duration, (uint8_t)motor->transition }, impulse->time);
            } else if (motor->duration > impulse->time) {
                float t = clamp01(1.0f - impulse->time / motor->duration);
                levels[m] += motor->scale * transition_value(motor->transition, t);
            }
        }
        impulse->time += dt;
    }
#if WPN_H2_KINDS
    fire_row_power = 0; fire_row_sent = -1;
#endif
    send_level(clamp01(clamp01(levels[0]) + clamp01(levels[1])));
#if WPN_H2_KINDS
    if (fire_row_kind >= 0) {
        if (fire_rows < 24) {
            fire_rows++;
            printf("RUMBLE FIRE: kind %d class %d row %d power %u strength %d pack %d sent %d\n",
                   fire_row_kind, fire_row_class, (int)fire_row_row, fire_row_power,
                   strength_percent, pack && pack->valid ? 1 : 0, fire_row_sent);
        }
        fire_row_kind = -1;
    }
#endif
}

/* The game pauses (the pause menu, the help screen): the pack goes silent now and stays so until the resume. Gun kicks in flight end; a running scripted shake / rumble (campaign
 * script, cinematic) is kept as it was and carries on after the resume, as OpenCE's global scripted effect does while the game is paused (rumble_clear would drop it). */
void rumble_pause(int on) {
    paused = on != 0;
    if (paused) {
        dce_memset(impulses, 0, sizeof(impulses));
        send_level(0.0f);
    }
}

void rumble_clear(void) {
    continuous_motors[0] = 0.0f;
    continuous_motors[1] = 0.0f;
    dce_memset(impulses, 0, sizeof(impulses));
    dce_memset(scripted_motors, 0, sizeof(scripted_motors));
    scripted_max = scripted_timer = scripted_total = scripted_scale = 0.0f;
    scripted_active = scripted_stopping = 0;
    hb_shield = -1.0f; hb_age = hb_phase = 0.0f;   /* a death, a level exit: the beat ends (the option stays) */
    paused = 0;
    send_level(0.0f);
}

void rumble_shutdown(void) {
    rumble_clear();
    if (tags_open) asset_pak_close(&tags);
    tags_open = 0;
    pack = NULL;
}
