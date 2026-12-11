/* #153 the Flood's death pop: see flood_pop.h. Pure logic; the draw is level.c draw_flood_pop. */
#include "dce_mem.h"
#if !DCE_MULTIPLAYER   /* #153: the MP image carries no flood pops (level.c stubs flood_pop_at) */
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "flood_pop.h"
#include "dce_exp.h"

/* Velocity table: 32 directions (a golden-angle spiral, upper hemisphere biased), magnitudes 0.6..1.0 wu/s, scrambled. Constant, rodata, 384 B. */
const float flp_vel[FP_VEL_N][3] = {
    { 0.0975f, 0.0000f, 0.5920f }, { -0.1423f, 0.1303f, 0.6628f }, { 0.0245f, -0.2787f, 0.7288f }, { 0.2231f, 0.2910f, 0.7900f },
    { -0.4488f, -0.0794f, 0.8464f }, { 0.2805f, -0.1784f, 0.5454f }, { -0.1063f, 0.3955f, 0.6032f }, { -0.2262f, -0.4355f, 0.6561f },
    { 0.5408f, 0.1975f, 0.7043f }, { -0.6138f, 0.2534f, 0.7477f }, { 0.1989f, -0.4251f, 0.4885f }, { 0.1653f, 0.5270f, 0.5332f },
    { -0.5525f, -0.3202f, 0.5732f }, { 0.7106f, -0.1562f, 0.6083f }, { -0.2839f, 0.4037f, 0.3848f }, { -0.0744f, -0.5743f, 0.4213f },
    { 0.5102f, 0.4300f, 0.4530f }, { -0.7569f, 0.0313f, 0.4799f }, { 0.6024f, -0.5995f, 0.5020f }, { -0.0269f, 0.5816f, 0.3203f },
    { -0.4306f, -0.5159f, 0.3438f }, { 0.7567f, 0.1018f, 0.3625f }, { -0.7030f, 0.4891f, 0.3764f }, { 0.1247f, -0.5541f, 0.2303f },
    { 0.3276f, 0.5717f, 0.2456f }, { -0.7156f, -0.2283f, 0.2560f }, { 0.7664f, -0.3541f, 0.2617f }, { -0.3622f, 0.8654f, 0.2626f },
    { -0.2139f, -0.5948f, 0.1583f }, { 0.6412f, 0.3370f, 0.1606f }, { -0.7901f, 0.2083f, 0.1580f }, { 0.4923f, -0.7656f, 0.1506f },
};

static fp_slot_t slots[FP_SLOTS];
static const float speed_scale[4] = { 1.0f, 1.4f, 0.8f, 1.0f };   /* infection, carrier (blood 3-5 m/s), gun, combat */
static const float olive_brown[3] = { 0.36f, 0.31f, 0.15f };     /* the carrier's skin sheets */
static const float blood[3] = { 0.18f, 0.25f, 0.12f };           /* the Flood blood (level.c flood_blood) */
static const float dark_olive[3] = { 0.22f, 0.20f, 0.10f };      /* a gun kill's big pieces */
static const float white[3] = { 1.0f, 1.0f, 1.0f };

#define FP_TWO_PI 6.2831853f
#define FP_INV_DRAG (1.0f / FP_DRAG)

uint32_t flp_hash(uint32_t seed, uint32_t idx) {   /* integer mix: the picks, rolls and spins of one pop */
    uint32_t h = seed ^ (idx * 0x9E3779B1u);
    h ^= h >> 15; h *= 0x85EBCA6Bu; h ^= h >> 13; h *= 0xC2B2AE35u; h ^= h >> 16;
    return h;
}

void flp_reset(void) { dce_memset(slots, 0, sizeof(slots)); }

unsigned flp_live(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < FP_SLOTS; i++) n += slots[i].live != 0;
    return n;
}

unsigned flp_carriers_live(void) {
    unsigned n = 0;
    for (unsigned i = 0; i < FP_SLOTS; i++) n += (slots[i].live && slots[i].kind == FP_KIND_CARRIER) != 0;
    return n;
}

const fp_slot_t *flp_slot(unsigned i) { return (i < FP_SLOTS && slots[i].live) ? &slots[i] : NULL; }

static unsigned oldest(int carrier_only) {
    unsigned best = FP_SLOTS;
    for (unsigned i = 0; i < FP_SLOTS; i++) {
        if (!slots[i].live || (carrier_only && slots[i].kind != FP_KIND_CARRIER)) continue;
        if (best == FP_SLOTS || slots[i].age > slots[best].age) best = i;
    }
    return best;
}

int flp_start(unsigned kind, unsigned tier, const float origin[3], uint32_t seed, float body_r) {
    unsigned at = FP_SLOTS;
    if (kind == FP_KIND_CARRIER && flp_carriers_live() >= FP_CARRIER_LIVE) at = oldest(1);   /* the new pop replaces the oldest carrier: it never fails */
    if (at == FP_SLOTS) for (unsigned i = 0; i < FP_SLOTS && at == FP_SLOTS; i++) if (!slots[i].live) at = i;
    if (at == FP_SLOTS) at = oldest(0);   /* the 9th pop replaces the oldest slot */
    fp_slot_t *s = &slots[at];
    s->o[0] = origin[0]; s->o[1] = origin[1]; s->o[2] = origin[2];
    s->age = 0.0f;
    s->body_r = body_r;
    s->seed = seed;
    s->kind = (uint8_t)(kind > FP_KIND_COMBAT ? FP_KIND_COMBAT : kind);
    s->tier = (uint8_t)(tier > 3 ? 3 : tier);
    s->live = 1;
    s->pad = 0;
    return (int)at;
}

void flp_update(float dt) {
    for (unsigned i = 0; i < FP_SLOTS; i++) {
        fp_slot_t *s = &slots[i];
        if (!s->live) continue;
        s->age += dt;
        if (s->age >= flp_life(s->kind)) s->live = 0;
    }
}

unsigned flp_bit_count(unsigned kind, unsigned tier) {
    if (tier > 3) tier = 3;
    if (kind == FP_KIND_CARRIER) return tier == 0 ? FP_CARRIER_BITS / 2 : FP_CARRIER_BITS;
    if (kind == FP_KIND_GUN) return FP_GUN_BITS;
    static const unsigned infection[4] = { FP_BITS_TIER0, FP_BITS_TIER1, FP_BITS_TIER2, FP_BITS_TIER3 };
    return infection[tier];
}

static unsigned skin_count(unsigned tier) { return tier == 0 ? FP_CARRIER_SKINS_TIER0 : FP_CARRIER_SKINS; }

unsigned flp_item_count(unsigned kind, unsigned tier) {
    if (tier > 3) tier = 3;
    if (kind == FP_KIND_CARRIER) return FP_CARRIER_CLOUDS + 1 + flp_bit_count(kind, tier) + skin_count(tier);   /* cloud, flare, bits, skins */
    if (kind == FP_KIND_GUN) return 1 + FP_GUN_BITS + FP_GUN_BIGS;   /* cloud, bits, big pieces */
    return 1 + flp_bit_count(kind, tier);   /* cloud, bits */
}

float flp_cloud_hold(unsigned kind) {
    if (kind == FP_KIND_CARRIER) return FP_CARRIER_HOLD;
    if (kind == FP_KIND_GUN || kind == FP_KIND_COMBAT) return FP_COMBAT_HOLD;
    return FP_INF_HOLD;
}

static float cloud_fade(unsigned kind) {
    if (kind == FP_KIND_CARRIER) return FP_CARRIER_FADE;
    if (kind == FP_KIND_GUN || kind == FP_KIND_COMBAT) return FP_COMBAT_FADE;
    return FP_INF_FADE;
}

static float cloud_size(unsigned kind) {
    if (kind == FP_KIND_CARRIER) return FP_SIZE_CARRIER;
    if (kind == FP_KIND_GUN || kind == FP_KIND_COMBAT) return FP_SIZE_COMBAT;
    return FP_SIZE_INFECTION;
}

static float cloud_peak(unsigned kind) {
    if (kind == FP_KIND_CARRIER) return FP_ALPHA_CARRIER;
    if (kind == FP_KIND_GUN || kind == FP_KIND_COMBAT) return FP_ALPHA_COMBAT;
    return FP_ALPHA_INFECTION;
}

float flp_life(unsigned kind) {   /* the last item of the pop: its cloud or its longest piece */
    const float cloud = flp_cloud_hold(kind) + cloud_fade(kind);
    if (kind == FP_KIND_CARRIER) return cloud > FP_CARRIER_BIT_LIFE ? cloud : FP_CARRIER_BIT_LIFE;
    if (kind == FP_KIND_GUN) return cloud > FP_GUN_PIECE_LIFE ? cloud : FP_GUN_PIECE_LIFE;
    return cloud > FP_BIT_LIFE ? cloud : FP_BIT_LIFE;
}

float flp_decay(const fp_slot_t *s) { return dce_expf(-FP_DRAG * s->age); }   /* #273: shz_expf's 0.971 at age 0 put each piece (1 - e) / k = 0.029 / k off its origin */

/* The closed form of constant drag: v(t) = v0 e + (g / k) (1 - e), x(t) = o + v0 (1 - e) / k + (g / k) (t - (1 - e) / k), e = exp(-k t). */
static void motion(const fp_slot_t *s, float e, const float v[3], float out[3]) {
    const float q = (1.0f - e) * FP_INV_DRAG;
    const float gq = (s->age - q) * FP_INV_DRAG * FP_GRAVITY;
    out[0] = s->o[0] + v[0] * q;
    out[1] = s->o[1] + v[1] * q;
    out[2] = s->o[2] + v[2] * q - gq;
}

static void velocity(const fp_slot_t *s, uint32_t h, float v[3]) {
    const unsigned vi = h & (FP_VEL_N - 1);
    const float sp = speed_scale[s->kind];
    v[0] = flp_vel[vi][0] * sp; v[1] = flp_vel[vi][1] * sp; v[2] = flp_vel[vi][2] * sp;
}

static void roll(uint32_t h, float t, float *rot) {   /* a random roll from the hash, a slow spin of +-1 rad/s from the same bits */
    const float r0 = (float)(h & 0xffffu) * (FP_TWO_PI / 65536.0f);
    const float spin = ((float)((h >> 16) & 0xffu) * (1.0f / 255.0f) - 0.5f) * 2.0f;
    *rot = r0 + spin * t;
}

static void cloud_tint(unsigned kind, float rgb[3]) {   /* the baked tag tint of the form's cloud */
    if (kind == FP_KIND_CARRIER) { rgb[0] = FP_TINT_CARRIER_R; rgb[1] = FP_TINT_CARRIER_G; rgb[2] = FP_TINT_CARRIER_B; return; }
    if (kind == FP_KIND_GUN || kind == FP_KIND_COMBAT) { rgb[0] = FP_TINT_COMBAT_R; rgb[1] = FP_TINT_COMBAT_G; rgb[2] = FP_TINT_COMBAT_B; return; }
    rgb[0] = FP_TINT_INFECTION_R; rgb[1] = FP_TINT_INFECTION_G; rgb[2] = FP_TINT_INFECTION_B;
}

float flp_cloud_radius(unsigned kind, float body_r, float age) {
    const float full = body_r * cloud_size(kind);
    const float grow = shz_clampf(age / FP_CLOUD_GROW, 0.0f, 1.0f);
    return full * shz_lerpf(FP_CLOUD_START, 1.0f, grow);
}

float flp_cloud_alpha(unsigned kind, float age) {   /* peak alpha (per form), held, then faded linearly */
    const float hold = flp_cloud_hold(kind);
    float f = 1.0f;
    if (age > hold) f = shz_clampf(1.0f - (age - hold) / cloud_fade(kind), 0.0f, 1.0f);
    return cloud_peak(kind) * f;
}

/* the near cap: a cloud's half side never exceeds FP_CLOUD_MAX_HALF_PX on screen (px_per_wu: the focal length times the screen scale at 1 wu) */
float flp_near_cap(float r, float depth, float px_per_wu) {
    if (depth <= 0.0f || px_per_wu <= 0.0f) return r;
    const float max_r = FP_CLOUD_MAX_HALF_PX * depth / px_per_wu;
    return r < max_r ? r : max_r;
}

/* Items: cloud first (index 0) for every kind. carrier: 1 flare, bits, skins. gun: bits, big pieces. infection / combat: bits. */
int flp_item(const fp_slot_t *s, float e, unsigned idx, fp_item_t *out) {
    const unsigned kind = s->kind, tier = s->tier;
    const float t = s->age;
    const uint32_t h = flp_hash(s->seed, idx);
    float v[3];
    dce_memset(out, 0, sizeof(*out));
    out->sheet = FX_SHEET_SMOKE;
    if (idx == 0) {   /* the one cloud: a smoke cell (one cell of the sheet, never the whole sheet) */
        if (t >= flp_cloud_hold(kind) + cloud_fade(kind)) return 0;
        dce_memcpy(out->pos, s->o, sizeof(out->pos));
        out->pos[2] += FP_CLOUD_RISE * t;
        out->r = flp_cloud_radius(kind, s->body_r, t);
        out->alpha = flp_cloud_alpha(kind, t);
        out->cloud = 1;
        cloud_tint(kind, out->rgb);
        roll(h, t, &out->rot);
        return 1;
    }
    if (kind == FP_KIND_CARRIER) {
        if (idx == 1) {   /* the flare: clamped to 0.9 wu, additive, 0.25 s */
            if (t >= FP_FLARE_LIFE) return 0;
            dce_memcpy(out->pos, s->o, sizeof(out->pos));
            out->r = FP_FLARE_R;
            out->alpha = 1.0f - t / FP_FLARE_LIFE;
            out->sheet = FX_SHEET_FLASH;
            out->add = 1;
            dce_memcpy(out->rgb, white, sizeof(out->rgb));
            return 1;
        }
        const unsigned bits = flp_bit_count(kind, tier);
        const unsigned bit0 = 2;
        if (idx < bit0 + bits) {   /* blood bits: translucent, tag alpha 0.33, one dot cell (the vent sheet, FX_SHEET_VENT; its black key colour is alpha 0 since the bake, #196, 2026-11-14) */
            if (t >= FP_CARRIER_BIT_LIFE) return 0;
            velocity(s, h, v);
            motion(s, e, v, out->pos);
            out->r = FP_CARRIER_BIT_R;
            out->alpha = FP_CARRIER_BIT_ALPHA * (1.0f - t / FP_CARRIER_BIT_LIFE);
            out->sheet = FX_SHEET_VENT;
            dce_memcpy(out->rgb, blood, sizeof(out->rgb));
            roll(h, t, &out->rot);
            return 1;
        }
        const unsigned skin = skin_count(tier);   /* skin sheets: half size, olive-brown, gone by 0.4 s */
        const unsigned j = idx - (bit0 + bits);
        if (j >= skin || t >= FP_SKIN_LIFE) return 0;
        velocity(s, h, v);
        motion(s, e, v, out->pos);
        out->r = (j < skin / 2) ? FP_SKIN_R_BIG : FP_SKIN_R_SMALL;
        out->alpha = FP_CARRIER_BIT_ALPHA * (1.0f - t / FP_SKIN_LIFE);
        dce_memcpy(out->rgb, olive_brown, sizeof(out->rgb));
        roll(h, t, &out->rot);
        return 1;
    }
    if (kind == FP_KIND_GUN) {
        if (idx <= FP_GUN_BITS) {   /* 8 bits, 0.03 wu */
            if (t >= FP_GUN_PIECE_LIFE) return 0;
            velocity(s, h, v);
            motion(s, e, v, out->pos);
            out->r = FP_GUN_BIT_R;
            out->alpha = 1.0f - t / FP_GUN_PIECE_LIFE;
            out->sheet = FX_SHEET_VENT;
            dce_memcpy(out->rgb, blood, sizeof(out->rgb));
            roll(h, t, &out->rot);
            return 1;
        }
        if (idx < 1 + FP_GUN_BITS + FP_GUN_BIGS) {   /* 2 big pieces, the debris stand-in */
            if (t >= FP_GUN_PIECE_LIFE) return 0;
            velocity(s, h, v);
            motion(s, e, v, out->pos);
            out->r = FP_GUN_BIG_R;
            out->alpha = 1.0f - t / FP_GUN_PIECE_LIFE;
            dce_memcpy(out->rgb, dark_olive, sizeof(out->rgb));
            roll(h, t, &out->rot);
            return 1;
        }
        return 0;
    }
    /* infection and combat-type pops: the bits (no flash, option C) */
    if (idx > flp_bit_count(kind, tier) || t >= FP_BIT_LIFE) return 0;
    velocity(s, h, v);
    motion(s, e, v, out->pos);
    out->r = FP_BIT_R;
    out->alpha = 1.0f - t / FP_BIT_LIFE;
    out->sheet = FX_SHEET_VENT;
    dce_memcpy(out->rgb, blood, sizeof(out->rgb));
    roll(h, t, &out->rot);
    return 1;
}

float flp_fill_scale(float base_px, float cloud_px, float cap_px) {
    if (cloud_px <= 0.0f || base_px + cloud_px <= cap_px) return 1.0f;
    const float room = cap_px - base_px;
    if (room <= 0.0f) return 0.0f;
    return shz_sqrtf(shz_clampf(room / cloud_px, 0.0f, 1.0f));
}

unsigned flp_cloud_allot(float base_px, const float *full_px, unsigned n, float cap_px, float *scale) {
    unsigned m = n;
    float s;
    for (;;) {
        float cloud = 0.0f;
        for (unsigned i = 0; i < m; i++) cloud += full_px[i];
        s = flp_fill_scale(base_px, cloud, cap_px);
        if (m == 0 || s >= FP_FILL_MIN_SCALE) break;
        m--;   /* the last cloud waits: its pop's bits and skins still draw */
    }
    for (unsigned i = 0; i < n; i++) scale[i] = i < m ? s : 0.0f;
    return n - m;
}
#endif   /* !DCE_MULTIPLAYER */
