/* Sun corona. See sun_glow.h. The table is the sky tag's first lens-flare light, or the small disc light when
 * the sky has no flare (dumped from the retail skies, scenario order, map.c map order). */
#include "sun_glow.h"

#include <sh4zam/shz_sh4zam.h>
#include "dce_mem.h"

typedef struct {
    unsigned char map, sky;
    float yaw, pitch, r, g, b, power;
    unsigned char flare;   /* OpenCE gives this sky light a lens flare: 0 none, else sun_lens + 1 */
} sun_glow_light_t;

/* yaw, pitch in radians. Colour and power are the sky light's, not the lens reflection tint. */
static const sun_glow_light_t suns[] = {
    { 0, 0,  1.7453f, -0.5236f, 0.984f, 0.984f, 0.976f, 1.2f, 1 }, /* a10 sky\space\space */
    { 0, 1,  0.1745f, -0.5236f, 0.984f, 0.984f, 0.976f, 1.2f, 1 }, /* a10 sky\sky_x10\space_x10 */
    { 1, 0, -2.4086f,  0.4538f, 0.870f, 0.860f, 0.820f, 1.1f, 2 }, /* a30 skydusk0 */
    { 1, 1, -2.4086f,  0.6109f, 0.870f, 0.860f, 0.820f, 1.1f, 2 }, /* a30 skydusk1 */
    { 2, 0, -2.4435f,  0.2618f, 0.510f, 0.510f, 0.510f, 0.4f, 0 }, /* a50 skynight0, no flare */
    { 2, 1, -2.4435f,  0.2618f, 0.500f, 0.500f, 0.500f, 0.4f, 0 }, /* a50 skynight1, no flare */
    { 3, 0,  0.8727f,  0.6109f, 0.906f, 0.894f, 0.796f, 1.7f, 3 }, /* b30 clear afternoon */
    { 4, 0,  0.7854f,  1.2043f, 1.000f, 1.000f, 1.000f, 1.4f, 0 }, /* b40 snowy, no flare */
    { 7, 0,  2.0944f,  1.2043f, 0.094f, 0.400f, 0.514f, 0.85f, 0 }, /* c40 snowy, no flare */
    { 8, 0, -2.4435f,  0.2618f, 0.510f, 0.510f, 0.510f, 0.4f, 0 }, /* d20 sky_start, no flare */
    { 9, 0, -1.5708f,  1.0472f, 0.875f, 0.867f, 0.824f, 1.5f, 2 }, /* d40 skyofdoom */
    { 9, 1,  1.3963f,  0.1745f, 0.906f, 0.871f, 0.796f, 1.4f, 0 }, /* d40 skyofdoom_d40a, no flare */
    { 9, 2,  0.0000f,  0.1745f, 0.906f, 0.871f, 0.796f, 1.4f, 0 }, /* d40 skyofdoom_d40b, no flare */
    { 9, 3, -1.8326f,  0.4363f, 0.906f, 0.871f, 0.796f, 1.4f, 2 }, /* d40 cinematic */
    { 9, 4,  0.1745f, -0.5236f, 0.984f, 0.984f, 0.976f, 1.2f, 1 }, /* d40 space_x10 */
};

static const sun_glow_light_t *sun_find(unsigned map, int sky) {
    if (sky < 0)
        return 0;
    for (unsigned i = 0; i < sizeof(suns) / sizeof(suns[0]); i++)
        if (suns[i].map == map && suns[i].sky == (unsigned)sky)
            return SUN_GLOW_UNFLARED_ROWS || suns[i].flare ? &suns[i] : 0;
    return 0;
}

int sun_glow_has(unsigned map, int sky) { return sun_find(map, sky) != 0; }

unsigned sun_flare_tag(unsigned map) {
    switch (map) {
    case 0: return SUN_FLARE_TAG_A10;
    case 1: return SUN_FLARE_TAG_A30;
    case 3: return SUN_FLARE_TAG_B30;
    case 9: return SUN_FLARE_TAG_D40;
    default: return 0;
    }
}

int sun_glow_direction(unsigned map, int sky, float out[3]) {
    const sun_glow_light_t *L = sun_find(map, sky);
    if (!L)
        return 0;
    shz_sincos_t y = shz_sincosf(L->yaw), p = shz_sincosf(L->pitch);
    out[0] = y.cos * p.cos;
    out[1] = y.sin * p.cos;
    out[2] = p.sin;
    return 1;
}

float sun_glow_strength(float facing, float power) {
    float cut = shz_cosf(SUN_GLOW_CUTOFF);
    if (!(facing > cut))
        return 0.0f;
    float fade = (facing - cut) * shz_invf(1.0f - cut);
    return shz_saturatef(fade) * shz_saturatef(power);
}

int sun_glow_eval(unsigned map, int sky, const float right[3], const float up[3], const float fwd[3],
                  float corner[4][5], float rgb[3], float *alpha) {
    float dir[3];
    if (!sun_glow_direction(map, sky, dir))
        return 0;
    shz_vec3_t d = shz_vec3_init(dir[0], dir[1], dir[2]);
    float vx = shz_vec3_dot(d, shz_vec3_init(right[0], right[1], right[2]));
    float vy = shz_vec3_dot(d, shz_vec3_init(up[0], up[1], up[2]));
    float vz = shz_vec3_dot(d, shz_vec3_init(fwd[0], fwd[1], fwd[2]));
    const sun_glow_light_t *L = sun_find(map, sky);
    float a = sun_glow_strength(vz, L->flare ? 1.0f : L->power);   /* OpenCE's glow takes no light power (rasterizer_xbox_lights.c:157) */
    if (!(a > 0.0f) || !(vz > 0.001f))
        return 0;
    static const float s[4][2] = { { -1, -1 }, { 1, -1 }, { -1, 1 }, { 1, 1 } };
    static const float uv[4][2] = { { 0, 0 }, { 1, 0 }, { 0, 1 }, { 1, 1 } };
    for (int i = 0; i < 4; i++) {
        corner[i][0] = vx + s[i][0] * SUN_GLOW_HALF;
        corner[i][1] = vy + s[i][1] * SUN_GLOW_HALF;
        corner[i][2] = vz;
        corner[i][3] = uv[i][0];
        corner[i][4] = uv[i][1];
    }
    rgb[0] = L->flare ? 0xb0 / 255.0f : L->r;   /* OpenCE's glow tint 0xB0B080, no light colour */
    rgb[1] = L->flare ? 0xb0 / 255.0f : L->g;
    rgb[2] = L->flare ? 0x80 / 255.0f : L->b;
    *alpha = a;
    return 1;
}

/* From the tags: bitmap, position, radius, brightness, tint r, g, b x 255; all 0 is no tint (white). All 2 flag: radius not scaled by distance. */
/* The sun lens tags: sky\\space\\sun in space; sky\\sky_a30\\skydusk0\\sun (also sky\\dusk, skyofdoom); sky\\clear afternoon\\sun. */
#define SUN_LENSES 3
static const unsigned char sun_lens_rows[SUN_LENSES] = { 13, 14, 14 };
static const struct {
    unsigned char bitmap, r, g, b;
    float position, radius, brightness;
} sun_flare_rows[SUN_LENSES][SUN_FLARE_ROWS] = {
    {
        { 0, 62, 43, 153, 0.0f, 0.25f, 0.8f },
        { 1, 255, 128, 0, 0.15f, 0.025f, 0.2f },
        { 2, 46, 199, 0, 0.18f, 0.02f, 0.2f },
        { 2, 46, 199, 0, 0.2f, 0.07f, 0.2f },
        { 1, 255, 128, 0, 0.26f, 0.06f, 0.2f },
        { 4, 255, 128, 0, 0.35f, 0.09f, 0.2f },
        { 1, 255, 128, 0, 0.37f, 0.04f, 0.3f },
        { 1, 77, 204, 64, 0.43f, 0.03f, 0.3f },
        { 2, 0, 71, 255, 0.45f, 0.02f, 0.3f },
        { 5, 255, 255, 255, 0.52f, 0.05f, 0.2f },
        { 6, 0, 0, 0, 0.61f, 0.18f, 0.12f },
        { 4, 255, 128, 0, -0.08f, 0.05f, 0.1f },
        { 3, 224, 110, 0, 0.0f, 0.1f, 0.1f },
    },
    {
        { 0, 0, 0, 0, 0.0f, 0.25f, 0.5f },
        { 1, 255, 128, 0, 0.15f, 0.025f, 0.8f },
        { 2, 46, 199, 0, 0.18f, 0.02f, 0.8f },
        { 2, 46, 199, 0, 0.2f, 0.07f, 0.8f },
        { 1, 255, 128, 0, 0.26f, 0.06f, 0.8f },
        { 4, 255, 128, 0, 0.35f, 0.09f, 0.8f },
        { 1, 255, 128, 0, 0.37f, 0.04f, 1.0f },
        { 1, 77, 204, 64, 0.43f, 0.03f, 1.0f },
        { 2, 0, 71, 255, 0.45f, 0.02f, 1.0f },
        { 5, 255, 255, 255, 0.52f, 0.05f, 0.8f },
        { 6, 0, 0, 0, 0.61f, 0.18f, 0.12f },
        { 4, 255, 128, 0, -0.08f, 0.05f, 0.5f },
        { 3, 224, 110, 0, -0.11f, 0.1f, 0.5f },
        { 2, 0, 0, 0, 0.0f, 1.5f, 1.0f },
    },
    {
        { 0, 0, 0, 0, 0.0f, 0.25f, 0.5f },
        { 1, 255, 128, 0, 0.15f, 0.025f, 0.8f },
        { 2, 46, 199, 0, 0.18f, 0.02f, 0.8f },
        { 2, 46, 199, 0, 0.2f, 0.07f, 0.8f },
        { 1, 255, 128, 0, 0.26f, 0.06f, 0.8f },
        { 4, 255, 128, 0, 0.35f, 0.09f, 0.8f },
        { 1, 255, 128, 0, 0.37f, 0.04f, 1.0f },
        { 1, 77, 204, 64, 0.43f, 0.03f, 1.0f },
        { 2, 0, 71, 255, 0.45f, 0.02f, 1.0f },
        { 5, 255, 255, 255, 0.52f, 0.05f, 0.8f },
        { 6, 0, 0, 0, 0.61f, 0.18f, 0.12f },
        { 4, 255, 128, 0, -0.08f, 0.05f, 0.5f },
        { 3, 224, 110, 0, 0.0f, 0.1f, 0.5f },
        { 2, 0, 0, 0, 0.0f, 1.5f, 1.0f },
    },
};

int sun_flare_hot(unsigned map, int sky, float x, float y, float fraction, sun_flare_row_t *out) {
    const sun_glow_light_t *L = sun_find(map, sky);
    if (!L || L->flare != 1 || !(fraction > 0.005f))
        return 0;
    const float k = 1.0f / 255.0f;
    out->bitmap = sun_flare_rows[0][0].bitmap;
    out->x = x;
    out->y = y;
    out->half = sun_flare_rows[0][0].radius * 0.3f;   /* rms R/G/B vs exact T^6 on bitmap 0: .3 = .017/.014/.008; .25 = .022/.014/.008; .4 = .020/.020/.010 and about 2x the core light (Cortana) */
    out->r = 1.0f - (float)sun_flare_rows[0][0].r * k;
    out->g = 1.0f - (float)sun_flare_rows[0][0].g * k;
    out->b = 1.0f - (float)sun_flare_rows[0][0].b * k;
    out->alpha = sun_flare_rows[0][0].brightness * fraction;
    return 1;
}

int sun_flare_row(unsigned map, int sky, int i, float x, float y, float facing, float fraction, sun_flare_row_t *out) {
    const sun_glow_light_t *L = sun_find(map, sky);
    if (!L || !L->flare)
        return 0;
    const int lens = L->flare - 1;
    if (i >= sun_lens_rows[lens])
        return 0;
    float a = sun_flare_rows[lens][i].brightness * fraction;
    if (i > 0)
        a *= sun_flare_rows[lens][0].brightness;
    if (i == SUN_FLARE_ROWS - 1)
        a *= sun_glow_strength(facing, 1.0f);   /* "distance from center": rasterizer_lights.c camera direction, the 20 degree cutoff */
    if (!(a > 0.004f))
        return 0;
    const float m = 1.0f - 2.0f * sun_flare_rows[lens][i].position, k = 1.0f / 255.0f;
    const int none = !sun_flare_rows[lens][i].r && !sun_flare_rows[lens][i].g && !sun_flare_rows[lens][i].b;
    out->bitmap = sun_flare_rows[lens][i].bitmap;
    out->x = x * m;
    out->y = y * m;
    out->half = sun_flare_rows[lens][i].radius;
    out->r = none ? 1.0f : (float)sun_flare_rows[lens][i].r * k;
    out->g = none ? 1.0f : (float)sun_flare_rows[lens][i].g * k;
    out->b = none ? 1.0f : (float)sun_flare_rows[lens][i].b * k;
    out->alpha = a;
    return 1;
}

void sun_occl_reset(sun_occl_t *s) {
    s->clear = 0;
    s->next = 0;
    s->visibility = 0;
    s->dark = s->still = 0;
    s->lens = s->centre = 0;   /* #457: off screen the chain is out at once, as the corona */
}

float sun_box_share(float x, float y, float frustum_x, float frustum_y) {
    const float k = 0.5f / SUN_OCC_SPREAD;
    return shz_saturatef((frustum_x - shz_fabsf(x)) * k + 0.5f) * shz_saturatef((frustum_y - shz_fabsf(y)) * k + 0.5f);
}

void sun_occl_offset(int i, float *x, float *y) {
    static const float p[SUN_OCC_POINTS][2] = {
        { 0.0f, 0.0f },
        { 0.5f, 0.0f }, { 0.1545f, 0.4755f }, { -0.4045f, 0.2939f }, { -0.4045f, -0.2939f }, { 0.1545f, -0.4755f },
        { 0.866f, 0.5f }, { 0.0f, 1.0f }, { -0.866f, 0.5f }, { -0.866f, -0.5f }, { 0.0f, -1.0f }, { 0.866f, -0.5f },
    };
    *x = p[i][0];
    *y = p[i][1];
}

void sun_occl_ray(sun_occl_t *s, int i, int clear) {
    if (clear)
        s->clear |= (unsigned short)(1u << i);
    else
        s->clear &= (unsigned short)~(1u << i);
}

int sun_ray_hit_is_sky(unsigned material, const float n[3]) {
    return material == 255u && (shz_fabsf(n[0]) > 0.999f || shz_fabsf(n[1]) > 0.999f || shz_fabsf(n[2]) > 0.999f);
}

int sun_core_still(sun_occl_t *s, float x, float y) {
    if (shz_fabsf(x - s->anchor_x) >= SUN_PROBE_STILL_PX || shz_fabsf(y - s->anchor_y) >= SUN_PROBE_STILL_PX) {
        s->anchor_x = x;
        s->anchor_y = y;
        s->still = 0;
        return 0;
    }
    if (s->still < SUN_PROBE_STILL_FRAMES)
        s->still++;
    return s->still >= SUN_PROBE_STILL_FRAMES;
}

int sun_probe_lit(unsigned short c) {
    return (c >> 11) >= 26u && ((c >> 5) & 63u) >= 54u && (c & 31u) >= 26u;   /* 85% of each channel */
}

int sun_occl_latest(sun_occl_t *s, int lit, int samples) {
    int n = 0;
    for (int i = 0; i < SUN_OCC_POINTS; i++)
        n += (s->clear >> i) & 1;
    int v = (255 * n + SUN_OCC_POINTS / 2) / SUN_OCC_POINTS;
    if (lit > 0) {
        s->proven = 1;
        s->dark = 0;
    } else if (samples > 0 && s->dark < SUN_PROBE_DARK_READS) {
        s->dark++;
    }
    if (s->proven && samples > 0 && (lit > 0 || s->dark >= SUN_PROBE_DARK_READS)) {
        int f = (255 * lit + samples / 2) / samples;
        if (f < v)
            v = f;
    }
    return v;
}

unsigned char sun_occl_smooth(unsigned char previous, int latest, float frame_ticks) {
    if (latest <= 0)
        return 0;
    if (latest > previous) {
        int d = latest - previous;
        if (d < 4)
            return previous;
        int step = (int)((float)d * (frame_ticks * shz_invf(frame_ticks + 3.0f)) + 0.5f);
        return (unsigned char)(previous + (step < 1 ? 1 : step > d ? d : step));
    }
    if (latest < previous) {
        int d = previous - latest;
        int step = (int)((float)d * (frame_ticks * shz_invf(frame_ticks + 1.0f)) + 0.5f);
        return (unsigned char)(previous - (step < 1 ? 1 : step > d ? d : step));
    }
    return previous;
}

int sun_lens_latest(const sun_occl_t *s) {
    if (!s->centre)
        return 0;   /* the pin point is covered: the chain goes out whatever the ring says */
    int n = 0;
    for (int i = 1; i < SUN_OCC_POINTS; i++)
        n += (s->clear >> i) & 1;
    return (255 * n + (SUN_OCC_POINTS - 1) / 2) / (SUN_OCC_POINTS - 1);
}

unsigned char sun_lens_smooth(unsigned char previous, int latest, float frame_ticks) {
    if (latest > previous)
        return sun_occl_smooth(previous, latest, frame_ticks);
    if (latest < previous) {
        const int d = previous - latest;
        int step = (int)(frame_ticks * SUN_LENS_FALL + 0.5f);
        step = step < 1 ? 1 : step > d ? d : step;
        return (unsigned char)(previous - step);
    }
    return previous;
}

float sun_core_alpha(float strength) { return shz_saturatef(strength * 4.0f); }

void sun_frame_xy(float vx, float vy, float mid, float focal, float xsq, float rscale_x, float rscale, float fsaa_x, float *x, float *y) {
    *x = (mid + vx * focal * xsq * rscale_x) * shz_invf(fsaa_x);
    *y = (240.0f - vy * focal) * rscale;
}

int sun_probe_xy(float cx, float cy, float rx, float ry, int i, int w, int h, int *x, int *y) {
    float ox, oy;
    sun_occl_offset(i, &ox, &oy);
    float px = cx + ox * rx, py = cy - oy * ry;
    if (!(px >= 0.0f) || !(py >= 0.0f) || px >= (float)w || py >= (float)h)
        return 0;
    *x = (int)px;
    *y = (int)py;
    return 1;
}

void sun_glow_texture(unsigned char *out, unsigned side) {
    float half = 0.5f * (float)side, inv = shz_invf(half);
    for (unsigned y = 0; y < side; y++)
        for (unsigned x = 0; x < side; x++) {
            float dx = ((float)x + 0.5f - half) * inv, dy = ((float)y + 0.5f - half) * inv;
            float r = shz_sqrtf(shz_vec2_magnitude_sqr(shz_vec2_init(dx, dy)));
            float v = 1.0f - shz_smoothstepf_safe(r, 0.05f, 1.0f);
            unsigned at = 0;
            for (unsigned b = 0; (1u << b) < side; b++)   /* PVR twiddle: x on the odd bits, y on the even */
                at |= (((x >> b) & 1u) << (2 * b + 1)) | (((y >> b) & 1u) << (2 * b));
            out[at] = (unsigned char)(shz_saturatef(v) * 255.0f + 0.5f);
        }
}
