#include "savegame.h"
#include <math.h>
#include "finite_f32.h"
#include <stdlib.h>
#include <string.h>
#include "dce_mem.h"

/* File layout (little endian). Header, 28 bytes: "HSAV", u8 version, u8 map, u8 difficulty, u8 flags (bit 0 won, bit 1 the cave half of a30_a, F-BSP-CHUNKS), u16 bsp, u16 track_count,
 * u32 package_id, u16 spawn_count, u16 allegiance (the pairs of factions a script allied, SAVE_ALLEGIANCE_PAIRS bits), u32 body size, u32 crc32 of the body. Then the body, in the order of save_pack. Arrays of
 * floats, shorts and bytes are sparse: a u16 count, then (u16 index, value) pairs for every entry that is not the array's default. */
#define HEADER_BYTES 28

typedef struct { uint8_t *p; size_t size, cap; int overflow; } writer_t;
typedef struct { const uint8_t *p; size_t size, at; int bad; } reader_t;

static void put8(writer_t *w, unsigned v) { if (w->size + 1 > w->cap) w->overflow = 1; else w->p[w->size] = (uint8_t)v; w->size++; }
static void put16(writer_t *w, unsigned v) { put8(w, v & 255u); put8(w, (v >> 8) & 255u); }
static void put32(writer_t *w, uint32_t v) { put16(w, v & 0xffffu); put16(w, v >> 16); }
static void putf(writer_t *w, float v) { uint32_t u; dce_memcpy(&u, &v, 4); put32(w, u); }

static unsigned get8(reader_t *r) { if (r->at + 1 > r->size) { r->bad = 1; return 0; } return r->p[r->at++]; }
static unsigned get16(reader_t *r) { unsigned lo = get8(r); return lo | get8(r) << 8; }
static uint32_t get32(reader_t *r) { uint32_t lo = get16(r); return lo | (uint32_t)get16(r) << 16; }
static float getf(reader_t *r) {
    uint32_t u = get32(r);
    float v;
    dce_memcpy(&v, &u, 4);
    if (!finite_f32(v)) { r->bad = 1; return 0.0f; }
    return v;
}

/* sparse arrays */
static void put_sparse_f(writer_t *w, const float *a, unsigned n, float fallback) {
    unsigned count = 0, i;
    for (i = 0; i < n; ++i) count += a[i] != fallback;
    put16(w, count);
    for (i = 0; i < n; ++i) if (a[i] != fallback) { put16(w, i); putf(w, a[i]); }
}
static void get_sparse_f(reader_t *r, float *a, unsigned n, float fallback) {
    unsigned count = get16(r), i;
    for (i = 0; i < n; ++i) a[i] = fallback;
    if (count > n) { r->bad = 1; return; }
    while (count-- && !r->bad) { unsigned index = get16(r); float v = getf(r); if (index >= n) r->bad = 1; else a[index] = v; }
}
static void put_bits(writer_t *w, const uint32_t *a, unsigned words) { for (unsigned i = 0; i < words; ++i) put32(w, a[i]); }
static void get_bits(reader_t *r, uint32_t *a, unsigned words) { for (unsigned i = 0; i < words; ++i) a[i] = get32(r); }

uint32_t save_crc32(const uint8_t *data, size_t size) {
    uint32_t crc = 0xffffffffu;
    for (size_t i = 0; i < size; ++i) {
        crc ^= data[i];
        for (int k = 0; k < 8; ++k) crc = (crc >> 1) ^ (0xedb88320u & (0u - (crc & 1u)));
    }
    return ~crc;
}

/* The per spawn arrays that are non-zero for nearly every spawn once a map is under way (work item H review: a50 has 689 spawns, and the sparse (index, value) pairs of the generation count and
 * the vitality cost 10 bytes each). A bitmap says which spawns carry anything, then one control byte each: bits 0-1 the generation count (0, 1, a byte, a short), bit 2 a vitality that is not
 * the default (1.0 for a placed living unit, else 0.0: a float follows), bit 3 the object flags (a byte follows). Lossless for every value; only the common case is small. */
/* The spawn rows a file holds: CAMPAIGN_DISC1_SPAWNS for a map before c10, so those files are the SAVE_VERSION 6 layout of v0.3.0 (the map index is in the header, read before
 * the body; convert_campaign.py keeps a disc 1 package within those rows); every row of the snapshot for c10 onward. */
static unsigned save_spawn_rows(unsigned map) { return map < CAMPAIGN_DISC2_MAP ? CAMPAIGN_DISC1_SPAWNS : CAMPAIGN_MAX_SPAWNS; }
static int spawn_alive_bits(const campaign_snapshot_t *c, unsigned i) { return (int)(c->spawn_active[i >> 5] >> (i & 31) & 1u) && !(c->spawn_dead[i >> 5] >> (i & 31) & 1u); }
static void put_spawns(writer_t *w, const campaign_snapshot_t *c, unsigned rows) {
    unsigned i;
    for (i = 0; i < rows / 8; ++i) {
        unsigned bits = 0;
        for (unsigned k = 0; k < 8; ++k) {
            const unsigned n = i * 8 + k;
            if (c->spawn_original_count[n] || c->spawn_flags[n] || c->spawn_body_vitality[n] != (spawn_alive_bits(c, n) ? 1.0f : 0.0f)) bits |= 1u << k;
        }
        put8(w, bits);
    }
    for (i = 0; i < rows; ++i) {
        const unsigned count = c->spawn_original_count[i], flags = c->spawn_flags[i];
        const int odd_vitality = c->spawn_body_vitality[i] != (spawn_alive_bits(c, i) ? 1.0f : 0.0f);
        if (!count && !flags && !odd_vitality) continue;
        const unsigned kind = count == 0 ? 0u : count == 1 ? 1u : count < 256 ? 2u : 3u;
        put8(w, kind | (odd_vitality ? 4u : 0u) | (flags ? 8u : 0u));
        if (kind == 2) put8(w, count);
        if (kind == 3) put16(w, count);
        if (odd_vitality) putf(w, c->spawn_body_vitality[i]);
        if (flags) put8(w, flags);
    }
}
static void get_spawns(reader_t *r, campaign_snapshot_t *c, unsigned rows) {
    uint8_t present[CAMPAIGN_MAX_SPAWNS / 8] = { 0 };   /* the rows a file does not hold carry nothing */
    unsigned i;
    for (i = 0; i < rows / 8; ++i) present[i] = (uint8_t)get8(r);
    for (i = 0; i < CAMPAIGN_MAX_SPAWNS; ++i) {
        c->spawn_body_vitality[i] = spawn_alive_bits(c, i) ? 1.0f : 0.0f;
        c->spawn_original_count[i] = 0; c->spawn_flags[i] = 0;
    }
    for (i = 0; i < CAMPAIGN_MAX_SPAWNS && !r->bad; ++i) {
        if (!(present[i >> 3] >> (i & 7) & 1u)) continue;
        const unsigned ctrl = get8(r), kind = ctrl & 3u;
        if (ctrl > 15u) { r->bad = 1; break; }
        c->spawn_original_count[i] = (uint16_t)(kind == 1 ? 1u : kind == 2 ? get8(r) : kind == 3 ? get16(r) : 0u);
        if (ctrl & 4u) c->spawn_body_vitality[i] = getf(r);
        if (ctrl & 8u) c->spawn_flags[i] = (uint8_t)get8(r);
    }
}

/* The blind / deaf words a file holds: CAMPAIGN_DISC1_ENCOUNTERS wide for a map before c10, so those files are the SAVE_VERSION 6 layout of v0.3.0 (the map index is in the header,
 * read before the body); CAMPAIGN_MAX_ENCOUNTERS wide for c10 onward. */
static unsigned save_encounter_words(unsigned map) { return (map < CAMPAIGN_DISC2_MAP ? CAMPAIGN_DISC1_ENCOUNTERS : CAMPAIGN_MAX_ENCOUNTERS) / 32; }

static void put_body(writer_t *w, const save_t *s, unsigned actors) {
    const campaign_snapshot_t *c = &s->script;
    unsigned i;
    for (i = 0; i < s->track_count; ++i) put32(w, c->pc[i]);
    put_sparse_f(w, c->wait, s->track_count, 0.0f);
    put_sparse_f(w, c->delay_target, s->track_count, -1.0f);
    put_sparse_f(w, c->globals, CAMPAIGN_MAX_GLOBALS, 0.0f);
    put32(w, c->bsp); put32(w, c->stage); put32(w, c->difficulty); put32(w, c->status); put32(w, c->objective);
    put32(w, c->generation); put32(w, c->transition_latch); put32(w, c->random_seed);   /* the seed rides along; campaign_restore keeps the live one (#359, random_math.c) */
    for (i = 0; i < CAMPAIGN_MAX_NAV; ++i) { put32(w, c->nav[i].used); put32(w, c->nav[i].flag); put32(w, c->nav[i].arrow); putf(w, c->nav[i].z); }
    put32(w, c->help_show); put32(w, c->help_flash); put32(w, c->action_flags); put32(w, (uint32_t)c->help_message);
    const unsigned rows = save_spawn_rows(s->map);
    put_bits(w, c->spawn_active, rows / 32); put_bits(w, c->spawn_dead, rows / 32);
    put_bits(w, c->object_touched, CAMPAIGN_MAX_OBJECTS / 32); put_bits(w, c->object_alive, CAMPAIGN_MAX_OBJECTS / 32);
    for (i = 0; i < CAMPAIGN_MAX_CONVERSATIONS; ++i) put8(w, c->conv_status[i]);
    put_bits(w, c->dormant, CAMPAIGN_MAX_TRACKS / 32);
    put_sparse_f(w, c->door_position, CAMPAIGN_MAX_OBJECTS, 0.0f);
    put_sparse_f(w, c->door_power, CAMPAIGN_MAX_OBJECTS, 0.0f);
    put_spawns(w, c, rows);
    put_sparse_f(w, c->spawn_health, rows, 0.0f);
    for (i = 0; i < 3; ++i) putf(w, s->eye[i]);
    putf(w, s->yaw); putf(w, s->pitch); putf(w, s->head);
    put8(w, s->armed); put8(w, s->hud_hide); put8(w, s->hud_blink); put8(w, s->input_off); put8(w, s->cinematic_on); put8(w, (unsigned)(uint8_t)s->look_invert);
    putf(w, s->max_body); putf(w, s->max_shield);
    put32(w, s->music); put32(w, s->music_alt); put8(w, s->music_volume);
    putf(w, s->health); putf(w, s->shield);
    put8(w, s->grenades); put8(w, s->plasma_grenades); put8(w, s->grenade_type); put8(w, s->shield_off); put8(w, s->weapon_kind);
    for (i = 0; i < SAVE_WEAPON_KINDS; ++i) {
        put8(w, s->slots[i].owned); put8(w, s->slots[i].overheated); put16(w, s->slots[i].mag); put16(w, s->slots[i].reserve);
        putf(w, s->slots[i].heat); putf(w, s->slots[i].age);
    }
    put16(w, actors);
    for (i = 0; i < actors; ++i) {
        const save_actor_t *a = &s->actors[i];
        put32(w, a->id); putf(w, a->pos[0]); putf(w, a->pos[1]); putf(w, a->pos[2]); putf(w, a->yaw); putf(w, a->health); putf(w, a->shield);
        put8(w, a->dead); put8(w, a->waypoint);
    }
    put16(w, s->device_count);
    for (i = 0; i < s->device_count; ++i) { put16(w, s->devices[i].name); putf(w, s->devices[i].position); putf(w, s->devices[i].power); put8(w, s->devices[i].mflags); }
    put16(w, s->group_count);
    for (i = 0; i < s->group_count; ++i) { put16(w, s->groups[i].index); putf(w, s->groups[i].value); put8(w, s->groups[i].flags); }
    put16(w, s->collected_count);
    for (i = 0; i < s->collected_count; ++i) put32(w, s->collected[i]);
    put8(w, s->vehicle_count);
    for (i = 0; i < s->vehicle_count; ++i) {
        const save_vehicle_t *v = &s->vehicles[i];
        unsigned k;
        put8(w, v->slot); put16(w, v->placement); put16(w, v->type);
        for (k = 0; k < 3; ++k) putf(w, v->com[k]);
        for (k = 0; k < 3; ++k) putf(w, v->forward[k]);
        for (k = 0; k < 3; ++k) putf(w, v->up[k]);
        for (k = 0; k < 3; ++k) putf(w, v->vel[k]);
        put32(w, v->flags); put32(w, v->serial);
        put8(w, v->enterable); put8(w, v->parent); put8(w, v->parent_seat); put8(w, v->door_state); put16(w, v->door_tick);
        put8(w, v->driver_seat); put8(w, v->gunner_seat); put8(w, v->pilot); put8(w, v->pilot_seat);
        put8(w, v->path_state);
        if (v->path_state) {
            put8(w, v->path_mode); put16(w, v->path_index); put16(w, v->path_tick); put16(w, v->path_key);
            for (k = 0; k < 3; ++k) putf(w, v->path_kpos[k]);
            for (k = 0; k < 3; ++k) putf(w, v->path_off[k]);
        }
        if (v->flags & SAVE_VEH_DAMAGED) putf(w, v->body);                                                        /* CE fidelity F: conditional, no SAVE_VERSION step */
        if (v->flags & SAVE_VEH_FLY_LIST) { put16(w, (uint16_t)v->fly_list); put8(w, v->fly_atom); putf(w, v->fly_radius); }
        put8(w, v->rider_count);
        for (k = 0; k < v->rider_count; ++k) { put8(w, v->riders[k].seat); put8(w, v->riders[k].kind); put16(w, v->riders[k].ref); }
    }
    put8(w, s->board_count);
    for (i = 0; i < s->board_count; ++i) { put16(w, s->board[i].spawn); put8(w, s->board[i].vehicle); put8(w, s->board[i].seat); }
    put_bits(w, s->blind, save_encounter_words(s->map)); put_bits(w, s->deaf, save_encounter_words(s->map));   /* SAVE_VERSION 6: ai_set_blind / ai_set_deaf */
    if (s->map >= CAMPAIGN_DISC2_MAP) {   /* the scripted HUD timer (campaign.h; hud_messaging.c :338): a disc 2 file only, so a10 .. b40 files keep the v0.3.0 layout */
        const campaign_snapshot_t *t = &s->script;
        put32(w, (uint32_t)t->timer_reference); put16(w, (uint16_t)t->timer_ticks); put16(w, (uint16_t)t->timer_flash_cutoff);
        put16(w, (uint16_t)t->timer_x); put16(w, (uint16_t)t->timer_y); put16(w, (uint16_t)t->timer_corner); put8(w, t->timer_paused); put8(w, t->timer_enabled);
    }
    for (i = 0; i < 2; ++i) put8(w, s->allegiance_rec[i]);   /* SAVE_VERSION 8: the player's allegiance records */
    for (i = 0; i < 2; ++i) { put16(w, (uint16_t)s->allegiance_incidents[i]); put16(w, (uint16_t)s->allegiance_decay[i]); }
    unsigned sites = 0;   /* SAVE_VERSION 9: the begin_random sites part way through their children (#359), a count then site, mask each */
    for (i = 0; i < CAMPAIGN_RANDOM_SITES; ++i) sites += s->script.random_mask[i] != 0;
    put8(w, (uint8_t)sites);
    for (i = 0; i < CAMPAIGN_RANDOM_SITES; ++i) if (s->script.random_mask[i]) { put8(w, (uint8_t)i); put16(w, s->script.random_mask[i]); }
    const campaign_resume_t *rs = &s->resume;   /* SAVE_VERSION 10 (#391 R2): the resume rows, the live tracks' offset and hash only */
    put8(w, rs->valid ? 1u : 0u);
    if (!rs->valid) return;
    put32(w, rs->table_key); put_bits(w, rs->live, CAMPAIGN_MAX_TRACKS / 32); put_bits(w, rs->at_end, CAMPAIGN_MAX_TRACKS / 32);
    for (i = 0; i < s->track_count; ++i) if (rs->live[i >> 5] >> (i & 31) & 1u) { put16(w, rs->rel[i]); put32(w, rs->hash[i]); }
}

/* Removes the last vehicle row that may go: ridden 0 = nobody rides it and nothing rides on it as cargo, 1 = any row the player does not ride. The
 * board rows of a removed vehicle go with it; a cargo row whose carrier went keeps its own pose (save_world_apply_vehicles frees a stale parent). */
static int save_drop_vehicle(save_t *s, int ridden) {
    for (int i = (int)s->vehicle_count - 1; i >= 0; --i) {
        const save_vehicle_t *v = &s->vehicles[i];
        int player = 0;
        for (unsigned r = 0; r < v->rider_count; ++r) player |= v->riders[r].kind == 1;
        if (player || (!ridden && v->rider_count)) continue;
        const uint8_t slot = v->slot;
        dce_memmove(&s->vehicles[i], &s->vehicles[i + 1], (s->vehicle_count - (unsigned)i - 1u) * sizeof(s->vehicles[0]));
        s->vehicle_count--;
        for (unsigned b = 0; b < s->board_count;) {
            if (s->board[b].vehicle == slot) { s->board[b] = s->board[--s->board_count]; continue; }
            ++b;
        }
        return 1;
    }
    return 0;
}

size_t save_pack(save_t *s, uint8_t *out, size_t capacity) {
    unsigned actors = s->actor_count;
    if (!out || capacity < HEADER_BYTES || s->track_count > CAMPAIGN_MAX_TRACKS || s->spawn_count > save_spawn_rows(s->map) ||
        actors > SAVE_MAX_ACTORS || s->allegiance >> SAVE_ALLEGIANCE_PAIRS || s->device_count > SAVE_MAX_DEVICES || s->group_count > SAVE_MAX_GROUPS ||
        s->collected_count > SAVE_MAX_COLLECTED || s->vehicle_count > SAVE_MAX_VEHICLES || s->board_count > SAVE_MAX_BOARD) return 0;
    for (unsigned i = 0; i < s->vehicle_count; ++i) if (s->vehicles[i].rider_count > SAVE_MAX_RIDERS) return 0;
    for (;;) {
        writer_t body = { out + HEADER_BYTES, 0, capacity - HEADER_BYTES, 0 };
        put_body(&body, s, actors);
        if (!body.overflow && HEADER_BYTES + body.size <= SAVE_MAX_BYTES) {
            writer_t head = { out, 0, HEADER_BYTES, 0 };
            dce_memcpy(out, "HSAV", 4); head.size = 4;
            put8(&head, SAVE_VERSION); put8(&head, s->map); put8(&head, s->difficulty); put8(&head, (s->won ? 1u : 0u) | (s->chunk ? 2u : 0u));
            put16(&head, s->bsp); put16(&head, s->track_count); put32(&head, s->package_id); put16(&head, s->spawn_count); put16(&head, s->allegiance);
            put32(&head, (uint32_t)body.size); put32(&head, save_crc32(out + HEADER_BYTES, body.size));
            return HEADER_BYTES + body.size;
        }
        /* CE fidelity G0 (VEHICLE_MAX 36): a vehicle row nobody rides goes before any unit (it comes back at its placement on Continue, as a vehicle of
         * another BSP does); then the farthest units; then, last first, the rows the player does not ride. Dreamcast adaptation of the 30 block VMU file. */
        if (save_drop_vehicle(s, 0)) continue;
        if (actors) { actors = actors > 8 ? actors - actors / 8 : actors - 1; continue; }   /* the farthest units go first */
        if (!save_drop_vehicle(s, 1)) return 0;
    }
}

static int check_header(const uint8_t *data, size_t size, save_info_t *info, uint16_t *tracks, uint16_t *spawns, uint16_t *allegiance) {
    reader_t r = { data, size, 0, 0 };
    if (!data || size < HEADER_BYTES || memcmp(data, "HSAV", 4)) return SAVE_BAD_FORMAT;
    r.at = 4;
    unsigned version = get8(&r), map = get8(&r), difficulty = get8(&r), flags = get8(&r), bsp = get16(&r), track_count = get16(&r);
    uint32_t package = get32(&r);
    unsigned spawn_count = get16(&r);
    unsigned pairs = get16(&r);
    uint32_t body = get32(&r), crc = get32(&r);
    if (version < SAVE_MIN_VERSION || version > SAVE_VERSION || body != size - HEADER_BYTES || size > SAVE_MAX_BYTES) return SAVE_BAD_FORMAT;
    if (save_crc32(data + HEADER_BYTES, body) != crc) return SAVE_BAD_CRC;
    if (version < 7) {   /* a version 6 file: the player shared the marines' team, so the player's pairs are the marines' (and the two are friends, the old single faction) */
        if (pairs >> 10) return SAVE_CORRUPT;
        pairs |= 1u << 10 | (pairs & 15u) << 11;
    }
    if (difficulty > 3 || bsp >= CAMPAIGN_MAX_BSPS || track_count > CAMPAIGN_MAX_TRACKS || spawn_count > save_spawn_rows(map) || pairs >> SAVE_ALLEGIANCE_PAIRS) return SAVE_CORRUPT;
    if (info) { info->map = (uint8_t)map; info->difficulty = (uint8_t)difficulty; info->won = flags & 1u; info->chunk = (uint8_t)(flags >> 1 & 1u); info->bsp = (uint16_t)bsp; info->package_id = package; }
    if (tracks) *tracks = (uint16_t)track_count;
    if (spawns) *spawns = (uint16_t)spawn_count;
    if (allegiance) *allegiance = (uint16_t)pairs;
    return SAVE_OK;
}

int save_peek(save_info_t *info, const uint8_t *data, size_t size) { return check_header(data, size, info, NULL, NULL, NULL); }

int save_unpack(save_t *s, const uint8_t *data, size_t size) {
    save_info_t info;
    uint16_t tracks, spawns, allegiance;
    int result = check_header(data, size, &info, &tracks, &spawns, &allegiance);
    if (result != SAVE_OK) return result;
    dce_memset(s, 0, sizeof(*s));
    s->map = info.map; s->difficulty = info.difficulty; s->won = info.won; s->chunk = info.chunk; s->bsp = info.bsp; s->package_id = info.package_id;
    s->track_count = tracks; s->spawn_count = spawns; s->allegiance = allegiance;
    reader_t r = { data, size, HEADER_BYTES, 0 };
    campaign_snapshot_t *c = &s->script;
    unsigned i;
    for (i = 0; i < tracks; ++i) c->pc[i] = get32(&r);
    get_sparse_f(&r, c->wait, tracks, 0.0f);
    get_sparse_f(&r, c->delay_target, tracks, -1.0f);
    get_sparse_f(&r, c->globals, CAMPAIGN_MAX_GLOBALS, 0.0f);
    c->bsp = get32(&r); c->stage = get32(&r); c->difficulty = get32(&r); c->status = get32(&r); c->objective = get32(&r);
    c->generation = get32(&r); c->transition_latch = get32(&r); c->random_seed = get32(&r);
    for (i = 0; i < CAMPAIGN_MAX_NAV; ++i) { c->nav[i].used = get32(&r); c->nav[i].flag = get32(&r); c->nav[i].arrow = get32(&r); c->nav[i].z = getf(&r); }
    c->help_show = get32(&r); c->help_flash = get32(&r); c->action_flags = get32(&r); c->help_message = (int32_t)get32(&r);
    const unsigned rows = save_spawn_rows(s->map);
    get_bits(&r, c->spawn_active, rows / 32); get_bits(&r, c->spawn_dead, rows / 32);   /* the words a file does not hold stay 0 (memset above) */
    get_bits(&r, c->object_touched, CAMPAIGN_MAX_OBJECTS / 32); get_bits(&r, c->object_alive, CAMPAIGN_MAX_OBJECTS / 32);
    for (i = 0; i < CAMPAIGN_MAX_CONVERSATIONS; ++i) c->conv_status[i] = (uint8_t)get8(&r);
    get_bits(&r, c->dormant, CAMPAIGN_MAX_TRACKS / 32);
    get_sparse_f(&r, c->door_position, CAMPAIGN_MAX_OBJECTS, 0.0f);
    get_sparse_f(&r, c->door_power, CAMPAIGN_MAX_OBJECTS, 0.0f);
    get_spawns(&r, c, rows);
    get_sparse_f(&r, c->spawn_health, rows, 0.0f);
    for (i = 0; i < 32; ++i) c->sound_tags[i] = CAMPAIGN_NONE;   /* no sound is in flight after a load */
    for (i = 0; i < 3; ++i) s->eye[i] = getf(&r);
    s->yaw = getf(&r); s->pitch = getf(&r); s->head = getf(&r);
    s->armed = (uint8_t)get8(&r); s->hud_hide = (uint8_t)get8(&r); s->hud_blink = (uint8_t)get8(&r); s->input_off = (uint8_t)get8(&r);
    s->cinematic_on = (uint8_t)get8(&r); s->look_invert = (int8_t)get8(&r);
    s->max_body = getf(&r); s->max_shield = getf(&r);
    s->music = get32(&r); s->music_alt = get32(&r); s->music_volume = (uint8_t)get8(&r);
    s->health = getf(&r); s->shield = getf(&r);
    s->grenades = (uint8_t)get8(&r); s->plasma_grenades = (uint8_t)get8(&r); s->grenade_type = (uint8_t)get8(&r); s->shield_off = (uint8_t)get8(&r);
    s->weapon_kind = (uint8_t)get8(&r);
    for (i = 0; i < SAVE_WEAPON_KINDS; ++i) {
        s->slots[i].owned = (uint8_t)get8(&r); s->slots[i].overheated = (uint8_t)get8(&r);
        s->slots[i].mag = (uint16_t)get16(&r); s->slots[i].reserve = (uint16_t)get16(&r);
        s->slots[i].heat = getf(&r); s->slots[i].age = getf(&r);
    }
    unsigned count = get16(&r);
    if (count > SAVE_MAX_ACTORS) return SAVE_CORRUPT;
    s->actor_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) {
        save_actor_t *a = &s->actors[i];
        a->id = get32(&r); a->pos[0] = getf(&r); a->pos[1] = getf(&r); a->pos[2] = getf(&r); a->yaw = getf(&r); a->health = getf(&r); a->shield = getf(&r);
        a->dead = (uint8_t)get8(&r); a->waypoint = (uint8_t)get8(&r);
    }
    count = get16(&r);
    if (count > SAVE_MAX_DEVICES) return SAVE_CORRUPT;
    s->device_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) {
        s->devices[i].name = (uint16_t)get16(&r); s->devices[i].position = getf(&r); s->devices[i].power = getf(&r); s->devices[i].mflags = (uint8_t)get8(&r);
        if (s->devices[i].name >= SAVE_MAX_DEVICES) r.bad = 1;
    }
    count = get16(&r);
    if (count > SAVE_MAX_GROUPS) return SAVE_CORRUPT;
    s->group_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) {
        s->groups[i].index = (uint16_t)get16(&r); s->groups[i].value = getf(&r); s->groups[i].flags = (uint8_t)get8(&r);
        if (s->groups[i].index >= SAVE_MAX_GROUPS) r.bad = 1;
    }
    count = get16(&r);
    if (count > SAVE_MAX_COLLECTED) return SAVE_CORRUPT;
    s->collected_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) s->collected[i] = get32(&r);
    count = get8(&r);
    if (count > SAVE_MAX_VEHICLES) return SAVE_CORRUPT;
    s->vehicle_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) {
        save_vehicle_t *v = &s->vehicles[i];
        unsigned k;
        v->slot = (uint8_t)get8(&r); v->placement = (uint16_t)get16(&r); v->type = (uint16_t)get16(&r);
        for (k = 0; k < 3; ++k) v->com[k] = getf(&r);
        for (k = 0; k < 3; ++k) v->forward[k] = getf(&r);
        for (k = 0; k < 3; ++k) v->up[k] = getf(&r);
        for (k = 0; k < 3; ++k) v->vel[k] = getf(&r);
        v->flags = get32(&r); v->serial = get32(&r);
        v->enterable = (uint8_t)get8(&r); v->parent = (uint8_t)get8(&r); v->parent_seat = (uint8_t)get8(&r); v->door_state = (uint8_t)get8(&r); v->door_tick = (uint16_t)get16(&r);
        v->driver_seat = (uint8_t)get8(&r); v->gunner_seat = (uint8_t)get8(&r); v->pilot = (uint8_t)get8(&r); v->pilot_seat = (uint8_t)get8(&r);
        v->path_state = (uint8_t)get8(&r);
        if (v->path_state) {
            v->path_mode = (uint8_t)get8(&r); v->path_index = (uint16_t)get16(&r); v->path_tick = (uint16_t)get16(&r); v->path_key = (uint16_t)get16(&r);
            for (k = 0; k < 3; ++k) v->path_kpos[k] = getf(&r);
            for (k = 0; k < 3; ++k) v->path_off[k] = getf(&r);
        }
        v->body = 1.0f; v->fly_list = -1; v->fly_atom = 0; v->fly_radius = 0.0f;
        if (v->flags & SAVE_VEH_DAMAGED) v->body = getf(&r);                                                     /* CE fidelity F (a version 6 file never sets these bits) */
        if (v->flags & SAVE_VEH_FLY_LIST) { v->fly_list = (int16_t)get16(&r); v->fly_atom = (uint8_t)get8(&r); v->fly_radius = getf(&r); }
        v->rider_count = (uint8_t)get8(&r);
        if (v->slot >= SAVE_MAX_VEHICLES || v->rider_count > SAVE_MAX_RIDERS) { r.bad = 1; break; }
        for (k = 0; k < v->rider_count; ++k) {
            v->riders[k].seat = (uint8_t)get8(&r); v->riders[k].kind = (uint8_t)get8(&r); v->riders[k].ref = (uint16_t)get16(&r);
            if (v->riders[k].seat >= SAVE_MAX_RIDERS || (v->riders[k].kind < 1 || v->riders[k].kind > 3)) r.bad = 1;
        }
        for (unsigned j = 0; j < i; ++j) if (s->vehicles[j].slot == v->slot) r.bad = 1;   /* one row per table slot */
    }
    count = get8(&r);
    if (count > SAVE_MAX_BOARD) return SAVE_CORRUPT;
    s->board_count = (uint16_t)count;
    for (i = 0; i < count && !r.bad; ++i) {
        save_board_t *b = &s->board[i];
        b->spawn = (uint16_t)get16(&r); b->vehicle = (uint8_t)get8(&r); b->seat = (uint8_t)get8(&r);
        if (!b->spawn || b->vehicle >= SAVE_MAX_VEHICLES || b->seat >= SAVE_MAX_RIDERS) r.bad = 1;
    }
    get_bits(&r, s->blind, save_encounter_words(s->map)); get_bits(&r, s->deaf, save_encounter_words(s->map));   /* the words a file does not hold stay 0 (memset above) */
    if (s->map >= CAMPAIGN_DISC2_MAP) {
        campaign_snapshot_t *t = &s->script;
        t->timer_reference = (int32_t)get32(&r); t->timer_ticks = (int16_t)get16(&r); t->timer_flash_cutoff = (int16_t)get16(&r);
        t->timer_x = (int16_t)get16(&r); t->timer_y = (int16_t)get16(&r); t->timer_corner = (int16_t)get16(&r);
        t->timer_paused = (uint8_t)get8(&r); t->timer_enabled = (uint8_t)get8(&r);
        if (t->timer_corner < 0 || t->timer_corner > 4 || t->timer_paused > 1 || t->timer_enabled > 1) r.bad = 1;
    }
    if (data[4] >= 8) {   /* SAVE_VERSION 8: the player's allegiance records */
        for (i = 0; i < 2; ++i) { s->allegiance_rec[i] = (uint8_t)get8(&r); if (s->allegiance_rec[i] > 3) r.bad = 1; }
        for (i = 0; i < 2; ++i) {
            s->allegiance_incidents[i] = (int16_t)get16(&r); s->allegiance_decay[i] = (int16_t)get16(&r);
            if (s->allegiance_incidents[i] < 0 || s->allegiance_incidents[i] > 64 || s->allegiance_decay[i] < 0 || s->allegiance_decay[i] > 2700) r.bad = 1;
        }
    }
    if (data[4] >= 9) {   /* SAVE_VERSION 9: the begin_random run masks (an older file has none: every site starts clear) */
        const unsigned sites = get8(&r);
        if (sites > CAMPAIGN_RANDOM_SITES) r.bad = 1;
        for (i = 0; i < sites && !r.bad; ++i) {
            const unsigned site = get8(&r);
            if (site >= CAMPAIGN_RANDOM_SITES) { r.bad = 1; break; }
            s->script.random_mask[site] = (uint16_t)get16(&r);
        }
    }
    if (data[4] >= 10) {   /* SAVE_VERSION 10: the resume rows (an older file has none: it loads into its own package only) */
        campaign_resume_t *rs = &s->resume;
        const unsigned valid = get8(&r);
        if (valid > 1) r.bad = 1;
        if (valid == 1 && !r.bad) {
            rs->table_key = get32(&r); get_bits(&r, rs->live, CAMPAIGN_MAX_TRACKS / 32); get_bits(&r, rs->at_end, CAMPAIGN_MAX_TRACKS / 32);
            for (i = tracks; i < CAMPAIGN_MAX_TRACKS; ++i) if ((rs->live[i >> 5] | rs->at_end[i >> 5]) >> (i & 31) & 1u) r.bad = 1;   /* no bit past the file's tracks */
            for (i = 0; i < tracks && !r.bad; ++i) if (rs->live[i >> 5] >> (i & 31) & 1u) { rs->rel[i] = (uint16_t)get16(&r); rs->hash[i] = get32(&r); }
            rs->valid = (uint8_t)!r.bad;
        }
    }
    if (r.bad || r.at != size || s->weapon_kind >= SAVE_WEAPON_KINDS) return SAVE_CORRUPT;
    return SAVE_OK;
}

#ifdef _arch_dreamcast
#include <kos.h>
#include <dc/vmu_pkg.h>
#include <dc/vmufs.h>
#include "vmu_icon.h"
#include "io_prof.h"   /* the IO tab: VMU reads and writes are timed */

/* 32x32, 4 bits per pixel, two colours: the LCD icon (48x32, 1 bit) squeezed to 32 columns. */
static void file_icon(uint8_t icon[512], uint16_t palette[16]) {
    dce_memset(icon, 0, 512);
    dce_memset(palette, 0, 32);
    palette[0] = 0xf000;   /* ARGB4444: opaque black */
    palette[1] = 0xfcff;   /* a pale Halo green-white */
    for (int y = 0; y < 32; ++y)
        for (int x = 0; x < 32; ++x) {
            int sx = x * 48 / 32;
            int dark = (vmu_icon_halo[y * 6 + (sx >> 3)] >> (7 - (sx & 7))) & 1;
            if (!dark) continue;
            icon[y * 16 + (x >> 1)] |= (uint8_t)((x & 1) ? 0x01 : 0x10);   /* high nibble is the left pixel */
        }
}

static maple_device_t *card(void) { return maple_enum_type(0, MAPLE_FUNC_MEMCARD); }

int save_vmu_write(const uint8_t *data, size_t size) {
    maple_device_t *dev = card();
    if (!dev) return SAVE_VMU_NONE;
    static uint8_t icon[512];
    static uint16_t palette[16];
    file_icon(icon, palette);
    vmu_pkg_t pkg;
    dce_memset(&pkg, 0, sizeof(pkg));
    strcpy(pkg.desc_short, "Halo DCE save");
    strcpy(pkg.desc_long, "Halo campaign checkpoint");
    strcpy(pkg.app_id, "HaloDCE");
    pkg.icon_cnt = 1;
    pkg.icon_anim_speed = 0;
    pkg.icon_data = icon;
    dce_memcpy(pkg.icon_pal, palette, sizeof(palette));
    pkg.eyecatch_type = VMUPKG_EC_NONE;
    pkg.data_len = (int)size;
    pkg.data = data;
    uint8_t *out = NULL;
    int out_size = 0;
    if (vmu_pkg_build(&pkg, &out, &out_size) < 0) return SAVE_VMU_ERROR;
    int blocks = (out_size + 511) / 512, free_blocks = vmufs_free_blocks(dev);
    vmu_dir_t existing;
    void *old = NULL;
    int old_size = 0;
    const uint64_t io_t0 = IO_T0();
    const int old_rc = vmufs_read(dev, SAVE_FILE_NAME, &old, &old_size);
    io_read_done(IOS_SAVE, io_t0, old_rc == 0 ? (uint32_t)old_size : 0u);
    if (old_rc == 0) { free(old); free_blocks += (old_size + 511) / 512; }   /* overwriting frees its own blocks */
    (void)existing;
    int result;
    if (free_blocks < blocks) result = SAVE_VMU_FULL;
    else {
        const uint64_t io_t1 = IO_T0();
        const int wrc = vmufs_write(dev, SAVE_FILE_NAME, out, out_size, VMUFS_OVERWRITE);
        io_read_done(IOS_SAVE, io_t1, wrc < 0 ? 0u : (uint32_t)out_size);
        result = wrc < 0 ? SAVE_VMU_ERROR : SAVE_VMU_OK;
    }
    free(out);
    return result;
}

uint8_t *save_vmu_read(size_t *size) {
    maple_device_t *dev = card();
    void *buf = NULL;
    int length = 0;
    if (!dev) return NULL;
    const uint64_t io_t = IO_T0();
    const int rc = vmufs_read(dev, SAVE_FILE_NAME, &buf, &length);
    io_read_done(IOS_SAVE, io_t, rc < 0 ? 0u : (uint32_t)length);
    if (rc < 0) return NULL;
    vmu_pkg_t pkg;
    if (vmu_pkg_parse(buf, (size_t)length, &pkg) != 0 || pkg.data_len <= 0 || (size_t)pkg.data_len > SAVE_MAX_BYTES) { free(buf); return NULL; }
    uint8_t *copy = malloc((size_t)pkg.data_len);
    if (copy) { dce_memcpy(copy, pkg.data, (size_t)pkg.data_len); *size = (size_t)pkg.data_len; }
    free(buf);
    return copy;
}
#endif
