#include <math.h>
#include <stdio.h>
#include <string.h>
#include "collision.h"
#include "weapon.h"

_Static_assert(sizeof(wpn_def_t) == 160, "weapons.bin weapon record");
_Static_assert(sizeof(wpn_trigger_def_t) == 192, "weapons.bin trigger record");
_Static_assert(sizeof(wpn_effect_t) == 32, "weapons.bin firing effect");
_Static_assert(sizeof(wpn_grenade_def_t) == 64, "weapons.bin grenade record");
_Static_assert(sizeof(wpn_variant_t) == 144, "weapons.bin variant record");
_Static_assert(sizeof(wpn_item_t) == 16, "weapons.bin item record");

#define TICK (1.0f / 30.0f)
#define MAX_TRIGGERS 16
#define MAX_GRENADES 4
#define MAX_VARIANTS 64
#define MAX_ITEMS 64

typedef struct {
    char magic[4];
    uint16_t version, weapon_count, trigger_count, grenade_count, variant_count, item_count;
    uint32_t weapon_off, trigger_off, grenade_off, variant_off, item_off, pad;
} header_t;
_Static_assert(sizeof(header_t) == 40, "weapons.bin header");

/* The loaded table (copied: the file buffer is not kept). */
static struct {
    wpn_def_t weapons[WPN_TYPES];
    wpn_trigger_def_t triggers[MAX_TRIGGERS];
    wpn_grenade_def_t grenades[MAX_GRENADES];
    wpn_variant_t variants[MAX_VARIANTS];
    wpn_item_t items[MAX_ITEMS];
    unsigned trigger_count, grenade_count, variant_count, item_count;
    int loaded;
} table;

/* a10 pistol and assault rifle as weapons.bin has them (weapons\pistol\pistol, weapons\assault rifle\assault rifle). */
static wpn_def_t builtin[2];
static wpn_trigger_def_t builtin_triggers[2];
static wpn_def_t empty_def;

static void builtin_init(void) {
    static int done;
    if (done) return;
    done = 1;
    for (int k = 0; k < 2; k++) {
        wpn_def_t *d = &builtin[k];
        wpn_trigger_def_t *t = &builtin_triggers[k];
        memset(d, 0, sizeof(*d)); memset(t, 0, sizeof(*t));
        d->trigger_count = 1; d->first_trigger = (uint8_t)k; d->magazine_count = 1;
        d->pickup_sound = d->ready_effect = d->overheated_effect = d->melee_damage = WPN_NONE;
        for (int s = 0; s < WFP_COUNT; s++) d->fp_sound[s] = WPN_NONE;
        t->magazine = 0; t->rounds_per_shot = 1; t->projectiles_per_shot = 1; t->effect_count = 1; t->hitscan = 1;
        t->gravity_scale = 1.0f; t->maximum_range = 40.0f;
        for (int e = 0; e < 2; e++) {
            wpn_effect_t *x = &t->effects[e];
            x->fire_effect = x->misfire_effect = x->empty_effect = WPN_NONE;
            x->fire_sound = x->misfire_sound = x->empty_sound = x->firing_damage = WPN_NONE;
        }
    }
    wpn_def_t *p = &builtin[WPN_PISTOL];
    p->tag = 2136; memcpy(p->label, "hp", 2); p->model_tag = 29;
    p->rounds_total_initial = 60; p->rounds_total_maximum = 120; p->rounds_loaded_maximum = 12; p->rounds_reloaded = 12;
    p->recoil_ticks = 5; p->ready_time = 0.0f;
    p->fp_model = 2144; p->fp_anims = 2147; p->hud_interface = 2152; p->ammo_equipment = 2127; p->ammo_rounds = 120;
    p->pickup_message = 20;
    p->fp_ticks[WFP_RELOAD_EMPTY] = 67; p->fp_ticks[WFP_RELOAD_FULL] = 65; p->fp_ticks[WFP_READY] = 35;
    p->fp_sound[WFP_RELOAD_EMPTY] = p->fp_sound[WFP_RELOAD_FULL] = 2151; p->fp_sound[WFP_READY] = 2150;
    wpn_trigger_def_t *pt = &builtin_triggers[WPN_PISTOL];
    pt->rof_initial = pt->rof_final = 3.5f; pt->rof_accel = pt->rof_decel = 1.0f;
    pt->error_lo = pt->error_inner = 0.0034907f; pt->error_hi = 0.0069813f;
    pt->projectile = 2159; pt->damage = 2160; pt->velocity_initial = pt->velocity_final = 10.0f;
    pt->damage_min = pt->damage_lo = pt->damage_hi = 25.0f;
    pt->effects[0].fire_effect = 2189; pt->effects[0].fire_sound = 2190; pt->effects[0].empty_effect = 2198; pt->effects[0].empty_sound = 2199;
    wpn_def_t *r = &builtin[WPN_RIFLE];
    r->tag = 1164; memcpy(r->label, "ar", 2); r->model_tag = 1165;
    r->rounds_total_initial = 240; r->rounds_total_maximum = 600; r->rounds_loaded_maximum = 60; r->rounds_reloaded = 60;
    r->ready_time = 1.3f;
    r->fp_model = 1206; r->fp_anims = 1208; r->hud_interface = 1212; r->ammo_equipment = 1223; r->ammo_rounds = 240;
    r->pickup_message = 4;
    r->fp_ticks[WFP_RELOAD_EMPTY] = r->fp_ticks[WFP_RELOAD_FULL] = 87; r->fp_ticks[WFP_READY] = 29;
    r->fp_sound[WFP_RELOAD_EMPTY] = r->fp_sound[WFP_RELOAD_FULL] = 1209; r->fp_sound[WFP_READY] = 1211;
    wpn_trigger_def_t *rt = &builtin_triggers[WPN_RIFLE];
    rt->rof_initial = rt->rof_final = 15.0f; rt->rof_accel = 0.0333333f; rt->rof_decel = 0.3333333f;
    rt->error_lo = 0.0349066f; rt->error_hi = 0.1134464f;
    rt->projectile = 1231; rt->damage = 1235; rt->velocity_initial = rt->velocity_final = 10.8f;
    rt->damage_min = rt->damage_lo = rt->damage_hi = 10.0f;
    rt->effects[0].fire_effect = 1363; rt->effects[0].fire_sound = 1366; rt->effects[0].empty_effect = 1381; rt->effects[0].empty_sound = 1382;
    memset(&empty_def, 0, sizeof(empty_def));
    empty_def.tag = empty_def.fp_model = empty_def.fp_anims = empty_def.hud_interface = empty_def.model_tag = WPN_NONE;
    empty_def.ammo_equipment = WPN_NONE;
    for (int s = 0; s < WFP_COUNT; s++) empty_def.fp_sound[s] = WPN_NONE;
}

int weapon_defs_load(const void *data, uint32_t size) {
    header_t h;
    if (!data || size < sizeof(h)) return -1;
    memcpy(&h, data, sizeof(h));
    if (memcmp(h.magic, "DCWP", 4) || h.version != 2 || h.weapon_count != WPN_TYPES || h.trigger_count > MAX_TRIGGERS ||
        h.grenade_count > MAX_GRENADES || h.variant_count > MAX_VARIANTS || h.item_count > MAX_ITEMS) return -1;
    const struct { uint32_t off, count, size; } blocks[5] = {
        { h.weapon_off, h.weapon_count, sizeof(wpn_def_t) }, { h.trigger_off, h.trigger_count, sizeof(wpn_trigger_def_t) },
        { h.grenade_off, h.grenade_count, sizeof(wpn_grenade_def_t) }, { h.variant_off, h.variant_count, sizeof(wpn_variant_t) },
        { h.item_off, h.item_count, sizeof(wpn_item_t) } };
    uint32_t expected = sizeof(h);
    for (int b = 0; b < 5; b++) {   /* the blocks follow each other exactly */
        if (blocks[b].off != expected) return -1;
        expected += blocks[b].count * blocks[b].size;
    }
    if (expected != size) return -1;
    const uint8_t *p = data;
    const wpn_def_t *weapons = (const void *)(p + h.weapon_off);
    for (unsigned k = 0; k < WPN_TYPES; k++) {   /* every trigger index stays inside the trigger table */
        wpn_def_t d;
        memcpy(&d, &weapons[k], sizeof(d));
        if ((unsigned)d.first_trigger + d.trigger_count > h.trigger_count) return -1;
    }
    for (unsigned i = 0; i < h.variant_count; i++) {   /* sorted for the binary search, strings terminated */
        wpn_variant_t v;
        memcpy(&v, p + h.variant_off + i * sizeof(v), sizeof(v));
        if (!memchr(v.weapon_label, 0, sizeof(v.weapon_label)) || !memchr(v.hand_marker, 0, sizeof(v.hand_marker)) || v.dialogue_count > 6)
            return -1;
        if (i) {
            uint32_t prev;
            memcpy(&prev, p + h.variant_off + (i - 1) * sizeof(v), 4);
            if (prev >= v.variant_tag) return -1;
        }
    }
    for (unsigned i = 1; i < h.item_count; i++) {
        uint32_t prev, cur;
        memcpy(&prev, p + h.item_off + (i - 1) * sizeof(wpn_item_t), 4);
        memcpy(&cur, p + h.item_off + i * sizeof(wpn_item_t), 4);
        if (prev >= cur) return -1;
    }
    memcpy(table.weapons, p + h.weapon_off, sizeof(wpn_def_t) * WPN_TYPES);
    memcpy(table.triggers, p + h.trigger_off, sizeof(wpn_trigger_def_t) * h.trigger_count);
    memcpy(table.grenades, p + h.grenade_off, sizeof(wpn_grenade_def_t) * h.grenade_count);
    memcpy(table.variants, p + h.variant_off, sizeof(wpn_variant_t) * h.variant_count);
    memcpy(table.items, p + h.item_off, sizeof(wpn_item_t) * h.item_count);
    table.trigger_count = h.trigger_count; table.grenade_count = h.grenade_count;
    table.variant_count = h.variant_count; table.item_count = h.item_count;
    table.loaded = 1;
    return 0;
}

int weapon_defs_load_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) return -1;
    static uint8_t buffer[sizeof(header_t) + sizeof(table.weapons) + sizeof(table.triggers) + sizeof(table.grenades) +
                          sizeof(table.variants) + sizeof(table.items)];
    size_t n = fread(buffer, 1, sizeof(buffer), f);
    int more = fgetc(f) != EOF;
    fclose(f);
    return more ? -1 : weapon_defs_load(buffer, (uint32_t)n);
}

int weapon_defs_loaded(void) { return table.loaded; }
void weapon_defs_reset(void) { table.loaded = 0; }

const wpn_def_t *weapon_def(unsigned kind) {
    builtin_init();
    if (kind >= WPN_TYPES) return &empty_def;
    if (table.loaded) return &table.weapons[kind];
    return kind < 2 ? &builtin[kind] : &empty_def;
}

const wpn_trigger_def_t *weapon_trigger(unsigned kind, unsigned trigger) {
    const wpn_def_t *d = weapon_def(kind);
    if (trigger >= d->trigger_count) return NULL;
    return table.loaded ? &table.triggers[d->first_trigger + trigger] : &builtin_triggers[d->first_trigger + trigger];
}

const wpn_grenade_def_t *weapon_grenade(unsigned type) {
    return table.loaded && type < table.grenade_count ? &table.grenades[type] : NULL;
}

const wpn_variant_t *weapon_variant(uint32_t tag) {
    unsigned lo = 0, hi = table.loaded ? table.variant_count : 0;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (table.variants[mid].variant_tag < tag) lo = mid + 1;
        else hi = mid;
    }
    return lo < (table.loaded ? table.variant_count : 0) && table.variants[lo].variant_tag == tag ? &table.variants[lo] : NULL;
}

const wpn_item_t *weapon_item(uint32_t model_tag) {
    unsigned lo = 0, hi = table.loaded ? table.item_count : 0;
    while (lo < hi) {
        unsigned mid = (lo + hi) / 2;
        if (table.items[mid].model_tag < model_tag) lo = mid + 1;
        else hi = mid;
    }
    return lo < (table.loaded ? table.item_count : 0) && table.items[lo].model_tag == model_tag ? &table.items[lo] : NULL;
}

int weapon_kind_for_tag(uint32_t tag) {
    for (unsigned k = 0; k < WPN_TYPES; k++) if (weapon_def(k)->tag == tag && tag != WPN_NONE) return (int)k;
    return -1;
}

/* ---- inventory ---- */
static int has_magazine(unsigned kind) { return weapon_def(kind)->rounds_loaded_maximum > 0; }

int weapon_mag_capacity(const weapon_t *w) { return weapon_def(w->kind)->rounds_loaded_maximum; }

float weapon_damage(const weapon_t *w) {   /* objects/damage.c:1470 rolls lo..hi; the port takes the middle (a10 bullets: lo == hi) */
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t ? (t->damage_lo + t->damage_hi) * 0.5f : 0.0f;
}

float weapon_range(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t && t->maximum_range > 0.0f ? t->maximum_range : WPN_NO_RANGE;
}

int weapon_hitscan(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t && t->hitscan;
}

uint32_t weapon_fire_sound(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, w->last_trigger);
    return t ? t->effects[w->last_effect < 2 ? w->last_effect : 0].fire_sound : WPN_NONE;
}

uint32_t weapon_empty_sound(const weapon_t *w) {
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, 0);
    return t ? t->effects[0].empty_sound : WPN_NONE;
}

uint32_t weapon_reload_sound(const weapon_t *w) {
    const wpn_def_t *d = weapon_def(w->kind);
    return d->fp_sound[w->mag == 0 ? WFP_RELOAD_EMPTY : WFP_RELOAD_FULL];
}

float weapon_heat(const weapon_t *w) { return w->heat; }
float weapon_battery(const weapon_t *w) { return 1.0f - w->age; }

static void store_slot(weapon_t *w) {
    weapon_slot_t *s = &w->slots[w->kind];
    s->mag = w->mag; s->reserve = w->reserve; s->heat = w->heat; s->age = w->age; s->overheated = w->overheated;
}

int weapon_select(weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES || kind == w->kind || !w->slots[kind].owned) return 0;
    store_slot(w);
    w->kind = kind;
    const weapon_slot_t *s = &w->slots[kind];
    w->mag = s->mag; w->reserve = s->reserve; w->heat = s->heat; w->age = s->age;
    w->reload_t = 0.0f; w->kick = w->flash = 0.0f; w->charge_t = 0.0f;
    w->rate_of_fire = w->error = 0.0f;
    w->overheated = (uint8_t)s->overheated;   /* put away overheated: still overheated (heat only falls while held, as today) */
    w->trigger_state = WPN_TRIGGER_IDLE; w->last_trigger = 0; w->last_effect = 0;
    if (w->cooldown < 0.25f) w->cooldown = 0.25f;
    return 1;
}

int weapon_switch(weapon_t *w) {
    for (unsigned step = 1; step < WPN_TYPES; step++)   /* the next owned weapon */
        if (weapon_select(w, (w->kind + step) % WPN_TYPES)) return 1;
    return 0;
}

unsigned weapon_ammo_room(const weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES || !w->slots[kind].owned || !has_magazine(kind)) return 0;
    int reserve = kind == w->kind ? w->reserve : w->slots[kind].reserve, cap = weapon_def(kind)->rounds_total_maximum;
    return reserve < cap ? (unsigned)(cap - reserve) : 0;
}

unsigned weapon_pickup_room(const weapon_t *w, unsigned kind) {
    if (kind >= WPN_TYPES) return 0;
    if (w->slots[kind].owned) return weapon_ammo_room(w, kind);
    if (!has_magazine(kind)) return 1;   /* a battery weapon: the weapon itself */
    const wpn_def_t *d = weapon_def(kind);
    return (unsigned)(d->rounds_loaded_maximum + d->rounds_total_maximum);
}

unsigned weapon_add_ammo(weapon_t *w, unsigned kind, unsigned rounds) {
    unsigned room = weapon_ammo_room(w, kind);
    if (rounds > room) rounds = room;
    if (!rounds) return 0;
    if (kind == w->kind) w->reserve += (int)rounds;
    else w->slots[kind].reserve += (int)rounds;
    return rounds;
}

unsigned weapon_give(weapon_t *w, unsigned kind, unsigned rounds) {
    if (kind >= WPN_TYPES) return 0;
    if (w->slots[kind].owned) return weapon_add_ammo(w, kind, rounds);
    weapon_slot_t *s = &w->slots[kind];
    s->owned = 1; s->heat = 0.0f; s->age = 0.0f; s->mag = s->reserve = s->overheated = 0;
    if (!has_magazine(kind)) {   /* weapons.c:845 weapon_new: a fresh battery */
        if (kind == w->kind) { w->mag = w->reserve = 0; w->heat = w->age = 0.0f; }
        return 1;
    }
    unsigned cap = (unsigned)weapon_def(kind)->rounds_loaded_maximum;
    unsigned magazine = rounds < cap ? rounds : cap;
    s->mag = (int)magazine;
    if (kind == w->kind) { w->mag = (int)magazine; w->reserve = 0; }
    return magazine + weapon_add_ammo(w, kind, rounds - magazine);
}

void weapon_init(weapon_t *w) {
    memset(w, 0, sizeof(*w));
    w->mag = WPN_MAG;
    w->reserve = WPN_RESERVE;
    w->slots[WPN_PISTOL].owned = 1;
    w->seed = 0x9e3779b9u;
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age = 1e9f;
}

/* ---- triggers ---- */
static float random_unit(weapon_t *w) {   /* xorshift32 */
    uint32_t x = w->seed ? w->seed : 1u;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    w->seed = x;
    return (float)(x >> 8) * (1.0f / 16777216.0f);
}

static void ramp(float *value, float per_tick, float dt) {
    *value += per_tick * 30.0f * dt;
    if (*value < 0.0f) *value = 0.0f;
    if (*value > 1.0f) *value = 1.0f;
}

static int start_reload(weapon_t *w) {
    const wpn_def_t *d = weapon_def(w->kind);
    int ticks = d->fp_ticks[w->mag == 0 ? WFP_RELOAD_EMPTY : WFP_RELOAD_FULL];
    if (ticks <= 1) ticks = 67;   /* no first person reload animation: the pistol's */
    /* weapons.c:1351: the timer is the reload animation's length; finish_reload runs when state_timer - 1 reaches 0 */
    w->reload_total = w->reload_t = (float)(ticks - 1) * TICK;
    w->trigger_state = WPN_TRIGGER_IDLE;
    return WPN_EV_RELOAD;
}

static void finish_reload(weapon_t *w) {   /* weapons.c:1524: rounds reloaded per reload, out of the reserve */
    const wpn_def_t *d = weapon_def(w->kind);
    int take = d->rounds_loaded_maximum - w->mag, per = d->rounds_reloaded > 0 ? d->rounds_reloaded : d->rounds_loaded_maximum;
    if (take > per) take = per;
    if (take > w->reserve) take = w->reserve;
    w->mag += take;
    w->reserve -= take;
}

static void impact(weapon_t *w, const float eye[3], const float dir[3], float range, int *ev) {
    float end[3] = { eye[0] + dir[0] * range, eye[1] + dir[1] * range, eye[2] + dir[2] * range };
    coll_trace_t t;
    if (!coll_trace(eye, end, 0.0f, &t)) return;
    wpn_impact *im = &w->impacts[w->next_impact];
    w->next_impact = (w->next_impact + 1) % WPN_IMPACTS;
    for (int k = 0; k < 3; k++) {
        im->pos[k] = eye[k] + dir[k] * range * t.fraction + t.normal[k] * 0.01f;
        im->normal[k] = t.normal[k];
    }
    im->age = 0;
    *ev |= WPN_EV_HIT;
}

/* weapons.c:2591 weapon_trigger_fire for one trigger. */
static int fire(weapon_t *w, unsigned trigger, const float eye[3], const float dir[3]) {
    const wpn_def_t *d = weapon_def(w->kind);
    const wpn_trigger_def_t *t = weapon_trigger(w->kind, trigger);
    if (!t) return 0;
    int ev = 0, magazine = t->magazine >= 0 && d->rounds_loaded_maximum > 0;
    if ((d->flags & WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE) && w->age >= 1.0f) return 0;
    if (magazine && w->mag < (t->rounds_per_shot > 0 ? t->rounds_per_shot : 1) && !(t->flags & WPN_TRIGGER_PARTIAL_AMMUNITION)) {
        w->trigger_state = WPN_TRIGGER_LOCKED;   /* :2727 the empty effect, :2843 locked until the trigger is let go */
        return WPN_EV_DRY;
    }
    if (magazine) { w->mag -= t->rounds_per_shot > 0 ? t->rounds_per_shot : 1; if (w->mag < 0) w->mag = 0; }
    w->heat += t->heat_per_round; if (w->heat > 1.0f) w->heat = 1.0f;
    w->age += t->age_per_round; if (w->age > 1.0f) w->age = 1.0f;
    unsigned effects = t->effect_count ? (t->effect_count < 2 ? t->effect_count : 2) : 1;
    w->last_effect = (t->flags & WPN_TRIGGER_RANDOM_EFFECTS) ? (uint8_t)((unsigned)(random_unit(w) * (float)effects) % effects)
                                                            : (uint8_t)(w->effect_index % effects);
    w->effect_index = (uint8_t)((w->effect_index + 1) % effects);
    w->last_trigger = (uint8_t)trigger;
    /* :2700 misfire chance past the age where misfires start */
    int misfired = 0;
    if (d->age_misfire_chance > 0.0f && w->age > d->age_misfire_start && d->age_misfire_start < 1.0f)
        misfired = random_unit(w) < (w->age - d->age_misfire_start) * d->age_misfire_chance / (1.0f - d->age_misfire_start);
    /* weapon_trigger_can_fire_again: the next shot after 30 / rate of fire ticks, longer with age */
    float rof = t->rof_initial + (t->rof_final - t->rof_initial) * w->rate_of_fire, ticks = rof > 0.0001f ? 30.0f / rof : 0.0f;
    if (d->age_rof_penalty > 0.0f) ticks *= 1.0f + w->age * d->age_rof_penalty;
    w->cooldown = ticks > 0.0f ? ceilf(ticks - 0.0001f) * TICK : 0.0f;
    w->recoil_t = (float)d->recoil_ticks * TICK;
    if (d->heat_overheated > 0.0f && w->heat >= d->heat_overheated) {   /* weapon_update :3077: overheated until the heat recovers */
        w->overheated = 1;
        ev |= WPN_EV_OVERHEAT;
    }
    if (misfired) return ev | WPN_EV_MISFIRE;
    w->kick = 1.0f; w->flash = 1.0f;
    ev |= trigger ? WPN_EV_FIRE2 : WPN_EV_FIRE;
    if (t->hitscan) impact(w, eye, dir, weapon_range(w), &ev);
    return ev;
}

int weapon_update(weapon_t *w, float dt, int fire_held, int reload_pressed, const float eye[3], const float dir[3]) {
    const wpn_def_t *d = weapon_def(w->kind);
    const wpn_trigger_def_t *t0 = weapon_trigger(w->kind, 0);
    int ev = 0;
    for (int i = 0; i < WPN_IMPACTS; i++)
        w->impacts[i].age += dt;
    w->kick -= 8.0f * dt;
    if (w->kick < 0) w->kick = 0;
    w->flash -= 14.0f * dt;
    if (w->flash < 0) w->flash = 0;
    if (w->cooldown > 0) {
        w->cooldown -= dt;
        /* Frame time is floating-point; source tick boundaries must not drift
         * one rendered frame late from a few ulps of subtraction error. */
        if (w->cooldown < 0.000001f) w->cooldown = 0;
    }
    if (w->recoil_t > 0) { w->recoil_t -= dt; if (w->recoil_t < 0.000001f) w->recoil_t = 0; }
    /* weapons.c:3085: heat falls every tick, except while a charged shot is held (overcharged != 0) */
    if (w->heat > 0.0f && d->heat_loss_per_second > 0.0f && !(w->trigger_state == WPN_TRIGGER_CHARGED && fire_held)) {
        w->heat -= d->heat_loss_per_second * (1.0f - w->age * d->age_heat_recovery_penalty) * dt;
        if (w->heat < 0.0f) w->heat = 0.0f;
    }
    if (w->overheated && w->heat < d->heat_recovery) w->overheated = 0;
    if (t0) {   /* weapons.c:3425 the trigger's rate of fire and error ramp while it is held */
        ramp(&w->rate_of_fire, fire_held ? t0->rof_accel : -t0->rof_decel, dt);
        ramp(&w->error, fire_held ? t0->error_accel : -t0->error_decel, dt);
    }

    if (w->reload_t > 0) {
        w->reload_t -= dt;
        if (w->reload_t <= 0.000001f) {
            w->reload_t = 0;
            finish_reload(w);
        }
        return ev;
    }
    if (has_magazine(w->kind) && w->reserve > 0) {
        if (reload_pressed && w->mag < d->rounds_loaded_maximum) return ev | start_reload(w);
        /* weapons.c:3277 an empty magazine reloads on its own once the weapon is idle (after the recoil) */
        if (w->mag == 0 && w->recoil_t <= 0) return ev | start_reload(w);
    }
    if (!t0) return ev;
    switch (w->trigger_state) {
        case WPN_TRIGGER_LOCKED:
            if (!fire_held) w->trigger_state = WPN_TRIGGER_IDLE;
            return ev;
        case WPN_TRIGGER_CHARGING:   /* weapons.c:3325 let go early: trigger 0 fires; held through: charged */
            if (!fire_held) { w->trigger_state = WPN_TRIGGER_IDLE; return ev | fire(w, 0, eye, dir); }
            w->charge_t -= dt;
            if (w->charge_t <= 0.000001f) {
                w->trigger_state = WPN_TRIGGER_CHARGED;
                w->charge_t = (float)t0->charged_ticks * TICK;
                ev |= WPN_EV_CHARGED;
            }
            return ev;
        case WPN_TRIGGER_CHARGED:    /* :3350 release fires the second trigger (weapon_trigger_release_charge) */
            if (fire_held) {
                if (w->charge_t > 0) w->charge_t -= dt;
                if (w->charge_t > 0 || t0->overcharged_action != 2) return ev;   /* overcharged: only `fire` releases (:2995) */
            }
            w->trigger_state = WPN_TRIGGER_IDLE;
            w->rate_of_fire = 0.0f;
            return ev | fire(w, d->trigger_count > 1 ? 1 : 0, eye, dir);
        default: break;
    }
    if (!fire_held || w->cooldown > 0 || w->overheated) return ev;
    if ((t0->flags & WPN_TRIGGER_LATCHED) && w->trigger_state == WPN_TRIGGER_LOCKED) return ev;
    /* weapons.c:2904 weapon_trigger_begin_firing: a charging trigger of a two-trigger weapon charges first and fires nothing */
    if (t0->charging_ticks > 0 && d->trigger_count > 1 &&
        !((d->flags & WPN_FLAG_CANNOT_FIRE_AT_MAXIMUM_AGE) && w->age >= 1.0f)) {
        w->trigger_state = WPN_TRIGGER_CHARGING;
        w->charge_t = (float)t0->charging_ticks * TICK;
        return ev;
    }
    ev |= fire(w, 0, eye, dir);
    if ((t0->flags & WPN_TRIGGER_LATCHED) && (ev & WPN_EV_FIRE)) w->trigger_state = WPN_TRIGGER_LOCKED;
    return ev;
}

float weapon_lowered(const weapon_t *w) {
    if (w->reload_t <= 0 || w->reload_total <= 0)
        return 0;
    float p = 1.0f - w->reload_t / w->reload_total;   /* 0..1 through the reload */
    return p < 0.25f ? p / 0.25f : p > 0.75f ? (1.0f - p) / 0.25f : 1.0f;
}
