/* OpenCE HUD walker. See hud_layout.h and docs/archive/feature/HUD.md for the source trace of every function here. */
#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "hud_layout.h"
#include "dce_mem.h"

#define SZ_ASSERT(type, size) typedef char type##_size_assert[sizeof(type) == (size) ? 1 : -1]
SZ_ASSERT(hud_absolute_t, 0x24);
SZ_ASSERT(hud_placement_t, 0x24);
SZ_ASSERT(hud_color_t, 0x20);
SZ_ASSERT(hud_static_t, 0x68);
SZ_ASSERT(hud_meter_t, 0x68);
SZ_ASSERT(hud_number_t, 0x54);
SZ_ASSERT(hud_digits_t, 0x64);
SZ_ASSERT(hud_flash_cutoffs_t, 0x2c);
SZ_ASSERT(hud_icon_t, 0x10);
SZ_ASSERT(hud_wphi_t, 0x17c);
SZ_ASSERT(hud_wstatic_t, 0xb4);
SZ_ASSERT(hud_wmeter_t, 0xb4);
SZ_ASSERT(hud_wnumber_t, 0xa0);
SZ_ASSERT(hud_woverlays_t, 0x68);
SZ_ASSERT(hud_wcrosshairs_t, 0x68);
SZ_ASSERT(hud_xh_item_t, 0x6c);
SZ_ASSERT(hud_overlay_item_t, 0x88);
SZ_ASSERT(hud_grhi_t, 0x1f8);
SZ_ASSERT(hud_panel_t, 0xf0);
SZ_ASSERT(hud_motion_panel_t, 0xf0);
SZ_ASSERT(hud_aux_panel_t, 0x40);
SZ_ASSERT(hud_aux_meter_t, 0x144);
SZ_ASSERT(hud_unhi_t, 0x56c);
SZ_ASSERT(hud_messaging_t, 0x120);
SZ_ASSERT(hud_globals_t, 0x450);
SZ_ASSERT(hud_waypoint_arrow_t, 0x68);
SZ_ASSERT(hud_waypoint_t, 0x9c);
SZ_ASSERT(hud_spr_sheet_t, 12);
SZ_ASSERT(hud_spr_seq_t, 8);
SZ_ASSERT(hud_spr_sprite_t, 28);   /* the exporter's records: <HHffffff, <III, <ffffffHH */
SZ_ASSERT(hud_spr_meter_t, 12);
SZ_ASSERT(hud_pip_t, 28);

/* single player, not the main menu: map type bits 0 and 1 (crosshairs_draw :980, render_weapon_hud :1714) */
#define MAP_TYPE_FLAGS 3

const void *hud_block_at(const uint8_t *blob, const hud_block_t *b, unsigned element_size, int index) {
    if (!blob || index < 0 || index >= b->count || !b->offset)
        return NULL;
    return blob + b->offset + (uint32_t)index * element_size;
}

static int inset_x, inset_y;
#define HUD_SAFE_X 48   /* OpenCE's HUD window: the Xbox title-safe frame (rasterizer_xbox.c:586-589) */
#define HUD_SAFE_Y 36
float hud_size = 1.0f;   /* HUD SIZE (hud_layout.h) */
void hud_layout_set_inset(int x, int y) { inset_x = x < 0 ? 0 : x; inset_y = y < 0 ? 0 : y; }

void hud_calculate_point(int corner, int ox, int oy, int *x, int *y) {
    float px, py;
    if (corner < HUD_ANCHOR_CENTER) {   /* hud_draw.c:1041 */
        px = (float)ox * hud_size * ((corner & 1) ? -1.0f : 1.0f) + ((corner & 1) ? (float)(HUD_WIDTH - inset_x) : (float)inset_x);   /* HUD SIZE: the offset grows, the inset stays */
        py = (float)oy * hud_size * ((corner & 2) ? -1.0f : 1.0f) + ((corner & 2) ? (float)(HUD_HEIGHT - inset_y) : (float)inset_y);
    } else {
        px = HUD_WIDTH / 2 + (float)ox;
        py = HUD_HEIGHT / 2 + (float)oy;
    }
    *x = (int)px;   /* fast_ftol truncates */
    *y = (int)py;
}

void hud_bitmap_bounds(int corner, float w, float h, float b[4]) {   /* hud_draw.c:1770 */
    switch (corner) {
    case HUD_ANCHOR_TOP_LEFT: b[0] = 0; b[1] = 0; b[2] = w; b[3] = h; break;
    case HUD_ANCHOR_TOP_RIGHT: b[0] = -w; b[1] = 0; b[2] = 0; b[3] = h; break;
    case HUD_ANCHOR_BOTTOM_LEFT: b[0] = 0; b[1] = -h; b[2] = w; b[3] = 0; break;
    case HUD_ANCHOR_BOTTOM_RIGHT: b[0] = -w; b[1] = -h; b[2] = 0; b[3] = 0; break;
    default: b[0] = w * -0.5f; b[1] = h * -0.5f; b[2] = w * 0.5f; b[3] = h * 0.5f; break;
    }
}

/* ---- hud_sprites.pak ---- */
int hud_sprites_parse(const uint8_t *data, uint32_t size, hud_sprites_t *out) {
    dce_memset(out, 0, sizeof(*out));
    if (!data || size < 20 || memcmp(data, "DCHS", 4) || ((uintptr_t)data & 3)) return -1;
    uint32_t h[3];
    dce_memcpy(h, data + 4, sizeof(h));
    uint64_t o = 16 + (uint64_t)h[0] * sizeof(hud_spr_sheet_t) + (uint64_t)h[1] * sizeof(hud_spr_seq_t) + (uint64_t)h[2] * sizeof(hud_spr_sprite_t);
    if (o + 4 > size) return -1;
    uint32_t meters;
    dce_memcpy(&meters, data + o, 4);
    uint64_t pips_at = o + 4 + (uint64_t)meters * sizeof(hud_spr_meter_t);
    if (pips_at > size || (size - pips_at) % sizeof(hud_pip_t)) return -1;
    out->sheets = (const hud_spr_sheet_t *)(data + 16); out->sheet_count = h[0];
    out->seqs = (const hud_spr_seq_t *)(out->sheets + h[0]); out->seq_count = h[1];
    out->sprites = (const hud_spr_sprite_t *)(out->seqs + h[1]); out->sprite_count = h[2];
    out->meters = (const hud_spr_meter_t *)(data + o + 4); out->meter_count = meters;
    out->pips = (const hud_pip_t *)(data + pips_at); out->pip_count = (uint32_t)((size - pips_at) / sizeof(hud_pip_t));
    for (uint32_t i = 0; i < meters; i++)   /* every meter's pip run must lie inside the table */
        if ((uint64_t)out->meters[i].first + out->meters[i].count > out->pip_count) return -1;
    return 0;
}

uint32_t hud_pip_range(const hud_pip_t *pips, uint32_t count, int above, int up_to, uint32_t *first) {
    uint32_t lo = 0, hi = count;   /* first pip with alpha > above: the table ascends */
    while (lo < hi) {
        uint32_t mid = (lo + hi) / 2;
        if ((int)pips[mid].alpha <= above) lo = mid + 1; else hi = mid;
    }
    uint32_t end = lo;
    hi = count;
    while (end < hi) {   /* first pip with alpha > up_to */
        uint32_t mid = (end + hi) / 2;
        if ((int)pips[mid].alpha <= up_to) end = mid + 1; else hi = mid;
    }
    *first = lo;
    return end - lo;
}

int hud_meter_bands(const hud_draw_t *d, hud_meter_band_t out[3]) {
    /* stage 3 mux: intensity >= max_alpha is background, else the stage 2 colour; the background is a no-op when its rgb is black and
     * its alpha (255 - empty alpha) keeps the destination */
    int empty_on = (d->argb_empty & 0xffffff) != 0 || (d->argb_empty >> 24) != 255;
    int lit = d->alpha_lit < 0 ? 0 : d->alpha_lit, top = d->alpha_flash > lit ? d->alpha_flash : lit, n = 0;
    out[n++] = (hud_meter_band_t){ HUD_BAND_LIT, 0, lit };
    if (top > lit) out[n++] = (hud_meter_band_t){ HUD_BAND_FLASH, lit, top };
    if (empty_on) out[n++] = (hud_meter_band_t){ HUD_BAND_EMPTY, top, 256 };   /* each pip is drawn once: the PVR adds overlaps */
    return n;
}

/* ---- colours ---- */
static void unpack(uint32_t c, float v[4]) {
    v[0] = (float)(c >> 24) / 255.0f; v[1] = (float)((c >> 16) & 255) / 255.0f;
    v[2] = (float)((c >> 8) & 255) / 255.0f; v[3] = (float)(c & 255) / 255.0f;
}

static uint32_t pack(const float v[4]) {
    uint32_t out = 0;
    for (int i = 0; i < 4; i++) {
        float f = shz_saturatef(v[i]);
        out = (out << 8) | (uint32_t)(f * 255.0f + 0.5f);
    }
    return out;
}

static float clamp01(float v) { return shz_saturatef(v); }

void hud_meter_pip_prepare(const hud_draw_t *d, hud_pip_colors_t *pc) {
    unpack(d->argb_min, pc->lo); unpack(d->argb_max, pc->hi); unpack(d->argb_flash, pc->fl); unpack(d->argb_empty, pc->empty);
    pc->intensity = clamp01(d->meter_intensity);
    pc->lit = (float)d->alpha_lit * (1.0f / 255.0f);
    pc->fade = clamp01(d->meter_fade);
    pc->alpha_flash = d->alpha_flash;
}

uint32_t hud_meter_pip_argb_prepared(const hud_pip_colors_t *pc, int alpha, int coverage) {
    float scale = clamp01((float)coverage * (1.0f / 255.0f)) * pc->intensity, out[4];
    if (alpha > pc->alpha_flash) {   /* background: constant_0[3] rgb, alpha 255 - empty alpha */
        out[0] = pc->empty[0];
        out[1] = pc->empty[1] * scale; out[2] = pc->empty[2] * scale; out[3] = pc->empty[3] * scale;
        return pack(out);
    }
    float y = (float)(alpha - 1) * (1.0f / 255.0f);
    /* stage 1 alpha: 1 - 2 * clamp(4 * (min_alpha - I)); stage 2 adds the flash scaled by its unsigned clamp: full at and above the
     * lit threshold, fading out 32 levels below it */
    float glow = clamp01(1.0f - 2.0f * clamp01(4.0f * (pc->lit - y)));
    for (int i = 1; i < 4; i++) out[i] = clamp01(shz_lerpf(pc->lo[i], pc->hi[i], y) + pc->fl[i] * glow) * scale;
    out[0] = pc->fade;
    return pack(out);
}

uint32_t hud_meter_pip_argb(const hud_draw_t *d, int alpha, int coverage) {
    hud_pip_colors_t pc;
    hud_meter_pip_prepare(d, &pc);
    return hud_meter_pip_argb_prepared(&pc, alpha, coverage);
}

static float fmodf_pos(float a, float b) {   /* floored modulo, non-negative for b > 0: shz_wrapf into [0, b) */
    return b > 0 ? shz_wrapf(a, 0.0f, b) : 0;
}

int32_t hud_flash_duration(const hud_color_t *c) { return (int32_t)(c->flash_period * 30.0f); }

uint32_t hud_flash_color(const hud_color_t *c, int32_t reference, int32_t now) {   /* hud_draw.c:1122 */
    float base[4], flash[4], out[4];
    float phase = fmodf_pos((float)(now - reference) * (1.0f / HUD_TICKS), c->flash_period);
    int reverse = (c->flash_flags & 1) != 0;   /* _hud_flash_reverse_colors_bit */
    unpack(c->color, base);
    unpack(c->flash_color, flash);
    dce_memcpy(out, base, sizeof(out));
    if (phase < (float)c->number_of_flashes * (c->flash_delay + c->flash_length)) {
        phase = fmodf_pos(phase, c->flash_delay + c->flash_length);
        if (!reference) {
            dce_memcpy(out, reverse ? base : flash, sizeof(out));
        } else if (phase < c->flash_length) {
            float f = 1.0f - (shz_cosf(phase / c->flash_length * 6.283f) + 1.0f) * 0.5f;
            f = shz_saturatef(f);
            /* OpenCE hud_draw.c:get_flash_color reaches zero at each flash
             * boundary. The raw FSRRA square root computes 0 * infinity;
             * SH4ZAM's safe entry keeps the same approximation above zero. */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
            f = shz_sqrtf(f);
#else
            f = shz_sqrtf_fsrra(f);
#endif
            const float *a = reverse ? flash : base, *b = reverse ? base : flash;
            for (int i = 0; i < 4; i++) out[i] = shz_lerpf(a[i], b[i], f);
        } else {
            dce_memcpy(out, reverse ? flash : base, sizeof(out));
        }
    }
    return pack(out);
}

uint32_t hud_color_pick(const hud_color_t *c, int flags, int32_t reference, int32_t now) {
    if (flags & HUD_DRAW_DISABLED) return c->disabled_color;
    if (flags & HUD_DRAW_FLASHING) return hud_flash_color(c, reference, now);
    return c->color;
}

uint32_t hud_color_alpha(uint32_t argb) {
    return (argb >> 24) ? argb : (argb | 0xff000000u);
}

void hud_state_init(hud_state_t *s) {
    dce_memset(s, 0, sizeof(*s));
    for (int i = 0; i < HUD_CROSSHAIR_STATES; i++) s->crosshair[i] = -1;
    s->crosshair[XH_AIM] = 0;
    s->crosshair[XH_ZOOM] = 0;
    for (int i = 0; i < HUD_FLASH_REFERENCES; i++) s->weapon_flash[i] = -1;
    s->grenade_flash = -1;
    s->last_shield = s->last_body = -1.0f;
    s->shield_flash = s->health_flash = s->motion_flash = s->aux_flash = -1;
    s->fade_time = -1.0f;
    for (int i = 0; i < 4; i++) s->damage_start[i] = -1;
}

void hud_quad(const hud_draw_t *d, float w, float h, float x[4], float y[4]) {
    int px, py;
    float b[4];
    float sx = d->scale, sy = d->scale;
    if (d->has_point) {
        px = d->px; py = d->py;
    } else {
        hud_calculate_point(d->corner, d->placement->x, d->placement->y, &px, &py);
        sx *= d->placement->sx; sy *= d->placement->sy;
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
        if (d->placement->mp_flags & 4) { sx *= 0.5f; sy *= 0.5f; }   /* _hud_use_high_resolution_scale_bit (PC 2x meters/backgrounds) */
#endif
        if (d->corner < HUD_ANCHOR_CENTER) { sx *= hud_size; sy *= hud_size; }   /* HUD SIZE: a corner piece; a digit (has_point) has it in d->scale (draw_numbers) */
    }
    if (d->diameter > 0.0f) w = h = d->diameter;
    hud_bitmap_bounds(d->corner, w, h, b);
    float c = d->theta ? shz_cosf(d->theta) : 1.0f, sn = d->theta ? shz_sinf(d->theta) : 0.0f;
    for (int i = 0; i < 4; i++) {   /* top left, top right, bottom left, bottom right */
        float bx = (i & 1) ? b[2] : b[0], by = (i & 2) ? b[3] : b[1];
        x[i] = (float)px + (float)(int)((bx * c - by * sn) * sx);
        y[i] = (float)py + (float)(int)((shz_vec2_dot(shz_vec2_init(by, bx), shz_vec2_init(c, sn))) * sy);
    }
}

/* ---- drawing primitives ---- */
static void emit(const hud_sink_t *sink, uint32_t bitmap, int sequence, int frame, int corner, const hud_placement_t *pl, float scale,
                 uint32_t argb) {
    hud_draw_t d;
    dce_memset(&d, 0, sizeof(d));
    d.bitmap = bitmap; d.sequence = sequence; d.frame = frame; d.corner = corner; d.placement = pl; d.scale = scale; d.argb = argb;
    sink->draw(sink->user, &d);
}

static void draw_static(const hud_sink_t *sink, int corner, const hud_static_t *e, int flags, int32_t reference, int32_t now) {
    if (e->bitmap.index == HUD_NONE) return;
    uint32_t color = hud_color_pick(&e->colors, flags, reference, now);
    emit(sink, e->bitmap.index, e->sequence, 0, corner, &e->placement, 1.0f, color);
}

static void draw_meter(const hud_sink_t *sink, int corner, const hud_meter_t *m, int min_value, int max_value, int flags,
                       float reference_time, float reference_value, int32_t now) {   /* hud_draw.c:1876 */
    (void)now;
    if (m->bitmap.index == HUD_NONE) return;
    hud_draw_t d;
    dce_memset(&d, 0, sizeof(d));
    int a0 = m->alpha_multiplier * min_value + m->alpha_bias, a1 = m->alpha_multiplier * max_value + m->alpha_bias;
    a0 = a0 < 0 ? 0 : a0 > 255 ? 255 : a0;
    a1 = a1 < 0 ? 0 : a1 > 255 ? 255 : a1;
    int min_alpha = a0 > m->minimum_value ? a0 : m->minimum_value, max_alpha = a1 > m->minimum_value ? a1 : m->minimum_value;
    uint32_t gmin, gmax, gflash;
    if (flags & HUD_DRAW_DISABLED) {
        gmin = gmax = gflash = 0;
    } else if (!(m->flags & METER_SWITCH_COLOR_ON_STATE_CHANGE)) {
        float fade = reference_time < 0 ? 0 : 1.0f - reference_time;
        fade = shz_saturatef(fade);
        float f[4];
        unpack(m->flash_color, f);
        f[1] *= fade; f[2] *= fade; f[3] *= fade;
        gmin = (m->min_color & 0xffffff) | ((uint32_t)min_alpha << 24);
        gmax = m->max_color & 0xffffff;
        gflash = (pack(f) & 0xffffff) | ((uint32_t)max_alpha << 24);
    } else if (flags & HUD_DRAW_FLASHING) {
        if (m->flags & METER_INTERPOLATES_MIN_MAX) {
            float lo[4], hi[4], c[4];
            unpack(m->min_color, lo); unpack(m->max_color, hi);
            float t = (m->flags & METER_INVERT_INTERPOLATION) ? 1.0f - reference_value : reference_value;
            for (int i = 1; i < 4; i++) c[i] = shz_lerpf(lo[i], hi[i], t);
            c[0] = 0;
            uint32_t rgb = pack(c) & 0xffffff;
            gmin = rgb | ((uint32_t)min_alpha << 24); gmax = rgb; gflash = (uint32_t)min_alpha << 24;
        } else {
            gmin = (m->max_color & 0xffffff) | ((uint32_t)min_alpha << 24); gflash = (uint32_t)min_alpha << 24; gmax = m->max_color & 0xffffff;
        }
    } else {
        gmin = (uint32_t)min_alpha << 24 | (m->min_color & 0xffffff); gflash = (uint32_t)min_alpha << 24; gmax = m->min_color & 0xffffff;
    }
    d.bitmap = m->bitmap.index; d.sequence = m->sequence; d.frame = 0; d.corner = corner; d.placement = &m->placement; d.scale = 1.0f;
    d.argb = 0xffffffffu;
    d.meter = 1;
    d.alpha_lit = min_alpha; d.alpha_flash = max_alpha;
    d.argb_min = gmin; d.argb_max = gmax; d.argb_flash = gflash;
    d.argb_empty = ((255u - (m->empty_color >> 24)) << 24) | (m->empty_color & 0xffffff);
    d.meter_fade = m->fade; d.meter_intensity = 1.0f - m->opacity;   /* tint_color, clamped by hud_meter_pip_argb */
    sink->draw(sink->user, &d);
}

static void draw_digit(const hud_sink_t *sink, const hud_digits_t *digits, int frame, int corner, int x, int y, float scale, uint32_t color) {
    hud_draw_t d;
    dce_memset(&d, 0, sizeof(d));
    d.bitmap = digits->bitmap.index; d.sequence = 0; d.frame = frame; d.corner = corner; d.has_point = 1; d.px = x; d.py = y;
    d.scale = scale; d.argb = color;
    sink->draw(sink->user, &d);
}

/* hud_draw_numbers (hud_draw.c:2003). decimal_value < 0: none. safe: a top-left number at OpenCE's own corner, the title-safe frame (48, 36) at scale 1
 * (hud_draw.c:1050-1053, main.c:1428-1439), not moved by HUD MARGIN or HUD SIZE. */
static void draw_numbers(const hud_sink_t *sink, uint32_t digits_tag, int corner, const hud_number_t *n, int value, int decimal_value,
                         int flags, int32_t reference, int32_t now, float scale, int safe) {
    uint32_t size;
    const uint8_t *blob = digits_tag == HUD_NONE ? NULL : sink->tag(sink->user, digits_tag, &size);
    if (!blob) return;
    const hud_digits_t *digits = (const hud_digits_t *)blob;
    if (digits->bitmap.index == HUD_NONE) return;
    int negative = value < 0;
    int kilometers = value > 999;
    float digit_count = (float)(n->digits + (n->fractional_digits && decimal_value >= 0 ? (n->fractional_digits < 4 ? n->fractional_digits : 4) + 1 : 0));
    float decimal_width = (float)(n->fractional_digits ? digits->decimal_point_width : 0);
    /* scale: hud_draw.c:2083, the caller's override or hud_globals_get_scale (1 in single player); hud_weapon.c:653 / :1849 pass 0 */
    float sw = (float)digits->screen_width;
    int ox, oy, cx;
    if (safe) { ox = n->placement.x + HUD_SAFE_X; oy = n->placement.y + HUD_SAFE_Y; }
    else {
        if (corner < HUD_ANCHOR_CENTER) scale *= hud_size;   /* HUD SIZE: the digits and their advance */
        hud_calculate_point(corner, n->placement.x, n->placement.y, &ox, &oy);
    }
    switch (corner) {
    case HUD_ANCHOR_TOP_LEFT:
    case HUD_ANCHOR_BOTTOM_LEFT: cx = (int)(((digit_count - 2.0f) * sw + decimal_width) * scale + (float)ox); break;
    case HUD_ANCHOR_CENTER: cx = (int)(((digit_count - 1.0f) * sw + decimal_width) * scale * 0.5f + (float)ox); break;
    default: cx = ox; break;
    }
    uint32_t color = hud_color_pick(&n->colors, flags, reference, now);
    if (n->flags & NUM_SHOW_TRAILING_M) {
        digit_count += 1.0f;
        if (kilometers) { decimal_value = value * 10; value /= 1000; }
        draw_digit(sink, digits, kilometers ? 14 : 13, corner, cx, oy, scale, color);
        cx = (int)((float)cx - sw * scale);
    }
    if (value < 0) value = -value;
    if (n->fractional_digits && decimal_value >= 0) {
        int frac = n->fractional_digits < 4 ? n->fractional_digits : 4;
        for (int i = frac; i < 4; i++) decimal_value /= 10;
        for (int i = 0; i < frac; i++) {
            draw_digit(sink, digits, decimal_value % 10, corner, cx, oy, scale, color);
            cx = (int)((float)cx - sw * scale);
            decimal_value /= 10;
        }
        cx = (int)((float)cx + sw * scale);
        cx = (int)((float)cx - (float)digits->decimal_point_width * scale);
        draw_digit(sink, digits, 10, corner, cx, oy, scale, color);
        cx = (int)((float)cx - sw * scale);
    }
    for (int i = 0; i < n->digits; i++) {
        if (i && !value && !(n->flags & NUM_SHOW_ALL_LEADING_ZEROS)) break;
        draw_digit(sink, digits, value % 10, corner, cx, oy, scale, color);
        cx = (int)((float)cx - sw * scale);
        value /= 10;
    }
    if (negative) draw_digit(sink, digits, 12, corner, cx, oy, scale, color);
}

void hud_timer_render(const hud_sink_t *sink, uint32_t hudg, uint32_t digits_tag, int ticks, int flash, int time_up, int corner, int x, int y, int32_t reference, int32_t now) {
    uint32_t size;
    const uint8_t *gb = hudg == HUD_NONE ? NULL : sink->tag(sink->user, hudg, &size);
    const uint8_t *db = digits_tag == HUD_NONE ? NULL : sink->tag(sink->user, digits_tag, &size);
    if (!gb || !db) return;
    hud_number_t n;
    dce_memset(&n, 0, sizeof(n));
    n.digits = 2; n.fractional_digits = 4; n.flags = NUM_SHOW_ALL_LEADING_ZEROS;   /* :846-848 */
    n.placement.x = (int16_t)x; n.placement.y = (int16_t)y; n.placement.sx = n.placement.sy = 1.0f;
    dce_memcpy(&n.colors, ((const hud_globals_t *)gb)->timer + (time_up ? sizeof(hud_color_t) : 0), sizeof(n.colors));   /* hud_timer_definition: color, time_up_color */
    int advance = (int)((float)((const hud_digits_t *)db)->screen_width * 2.0f);   /* :856 */
    switch (corner) {   /* :861-878 */
    case HUD_ANCHOR_TOP_RIGHT: case HUD_ANCHOR_BOTTOM_RIGHT: n.placement.x = (int16_t)(n.placement.x + 5 * advance); advance = -advance; break;
    case HUD_ANCHOR_CENTER: n.placement.x = (int16_t)(n.placement.x - 3 * advance); break;
    default: break;
    }
    const int clamped = ticks > 0 ? ticks : 0, seconds = clamped / 30;
    const int values[3] = { seconds / 60, seconds % 60, 100 * (clamped % 30) / 30 };   /* :913-944 */
    for (int i = 0; i < 3; i++) {
        if (i) n.placement.x = (int16_t)(long)((double)n.placement.x + (double)advance * 2.5);
        draw_numbers(sink, digits_tag, corner, &n, values[i], -1, flash ? HUD_DRAW_FLASHING : 0, reference, now, 2.0f, 0);
    }
}

static void draw_overlays(const hud_sink_t *sink, const uint8_t *blob, int corner, const hud_bitmap_items_t *o, int type_flags,
                          int32_t reference, int flags, int32_t now) {   /* hud_draw_weapon_overlays :1227 */
    for (int i = 0; i < o->items.count; i++) {
        const hud_overlay_item_t *it = hud_block_at(blob, &o->items, sizeof(hud_overlay_item_t), i);
        if (!it || (it->flags & 0x2) /* runtime invalid */ || !(it->type & type_flags)) continue;
        int frames = o->bitmap.index == HUD_NONE ? 0 : sink->frame_count(sink->user, o->bitmap.index, it->sequence);
        int flashes = (it->flags & 1) != 0;   /* _hud_overlay_flashes_bit */
        uint32_t color = flashes && (flags & HUD_DRAW_FLASHING) ? hud_flash_color(&it->colors, reference, now) : it->colors.color;
        int frame = 0;
        if (flashes && (flags & HUD_DRAW_FLASHING) && it->frame_rate > 0 && frames > 0)
            frame = (int)((now - reference) / it->frame_rate / HUD_TICKS) % frames;
        if (frames > 0) emit(sink, o->bitmap.index, it->sequence, frame, corner, &it->placement, 1.0f, color);
    }
}

/* ---- weapon hud ---- */
typedef struct { const uint8_t *blob[HUD_MAX_DEPTH]; uint32_t index[HUD_MAX_DEPTH]; int n; } chain_t;

static int resolve_chain(const hud_sink_t *sink, uint32_t wphi, chain_t *c) {
    c->n = 0;
    uint32_t idx = wphi;
    while (idx != HUD_NONE && c->n < HUD_MAX_DEPTH) {
        uint32_t size;
        const uint8_t *b = sink->tag(sink->user, idx, &size);
        if (!b || size < sizeof(hud_wphi_t)) break;
        c->blob[c->n] = b; c->index[c->n] = idx; c->n++;
        idx = ((const hud_wphi_t *)b)->parent.index;
    }
    return c->n;
}

void hud_weapon_update(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now) {   /* :690 */
    chain_t c;
    if (!resolve_chain(sink, wphi, &c)) return;
    const hud_wphi_t *root = (const hud_wphi_t *)c.blob[0];
    uint32_t valid = 0;
    for (int i = 0; i < c.n; i++) valid |= ((const hud_wphi_t *)c.blob[i])->valid_crosshair_types;
    uint32_t render = 0;
    const hud_magazine_t *m0 = &ws->mag[0], *m1 = &ws->mag[1];
    const hud_flash_cutoffs_t *cut = &root->flash;
    for (int i = 0; i < HUD_CROSSHAIR_STATES; i++) {
        if (!(valid & (1u << i))) continue;
        int result = 0;
        int32_t *v = &s->crosshair[i];
        switch (i) {
        case XH_PRIMARY_TRIGGER_READY: result = m0->can_fire; break;
        case XH_SECONDARY_TRIGGER_READY: result = m1->can_fire; break;
        case XH_AIM: result = ws->has_weapon ? ws->autoaim_level == 1.0f : 0; break;
        case XH_ZOOM: result = ws->zoom_level >= 0 ? ws->zoom_level + 2 : 1; break;
        case XH_RELOAD: result = m0->reloading; break;
        case XH_FLASH_AMMO:
            result = (m0->rounds_remaining || m0->rounds_loaded) && m0->rounds_remaining && m0->rounds_loaded <= cut->loaded_ammo; break;
        case XH_FLASH_HEAT: result = ws->heat * 100.0f >= (float)cut->heat; break;
        case XH_FLASH_TOTAL_AMMO: result = m0->rounds_remaining <= cut->total_ammo && !m0->reloading; break;
        case XH_FLASH_TOTAL_BATTERY: result = ws->age < 1.0f && (1.0f - ws->age) * 100.0f <= (float)cut->age; break;
        case XH_CHARGE: result = 0; break;
        case XH_FLASH_FIRED_BATTERY_DEPLETED: result = (ws->age == 1.0f && ws->primary_trigger) || *v != -1; break;
        case XH_FIRED_NO_AMMO: result = (!m0->rounds_loaded && !m0->rounds_remaining && ws->primary_trigger) || *v != -1; break;
        case XH_THREW_NO_GRENADE: result = (ws->no_grenades && ws->throw_grenade) || *v != -1; break;
        case XH_FLASH_AMMO_NONE_FOR_RELOAD:
            result = (m0->rounds_remaining || m0->rounds_loaded) && !m0->rounds_remaining && m0->rounds_loaded <= cut->loaded_ammo; break;
        case XH_FLASH_SECONDARY_AMMO:
            result = (m1->rounds_remaining || m1->rounds_loaded) && m1->rounds_remaining && m1->rounds_loaded <= cut->loaded_ammo; break;
        case XH_FLASH_SECONDARY_TOTAL_AMMO:
            result = ws->magazine_count > 1 && m1->rounds_remaining <= cut->total_ammo && !m1->reloading; break;
        case XH_SECONDARY_RELOAD: result = m1->reloading; break;
        case XH_FIRED_SECONDARY_NO_AMMO:
            result = ws->magazine_count > 1 && ((!m1->rounds_loaded && !m1->rounds_remaining && ws->primary_trigger) || *v != -1); break;
        case XH_FLASH_SECONDARY_AMMO_NONE_FOR_RELOAD:
            result = (m1->rounds_remaining || m1->rounds_loaded) && !m1->rounds_remaining && m1->rounds_loaded <= cut->loaded_ammo; break;
        }
        if (result > 0 || i == XH_AIM) render |= 1u << i;
        if (i == XH_AIM) *v = result;
        else if (i == XH_ZOOM) *v = result - 1;
        else if (!result) *v = -1;
        else if (*v == -1) *v = now;
    }
    s->render_flags = render;
}

void hud_crosshairs_draw(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now) {
    chain_t c;
    if (!resolve_chain(sink, wphi, &c)) return;
    for (int d = 0; d < c.n; d++) {
        const uint8_t *blob = c.blob[d];
        const hud_wphi_t *def = (const hud_wphi_t *)blob;
        for (int ci = 0; ci < def->crosshairs.count; ci++) {
            const hud_wcrosshairs_t *el = hud_block_at(blob, &def->crosshairs, sizeof(hud_wcrosshairs_t), ci);
            int state = el->h.state_type;   /* crosshair_type */
            if (state < 0 || state >= HUD_CROSSHAIR_STATES || !(s->render_flags & (1u << state)) || !((MAP_TYPE_FLAGS >> el->h.use_on_map) & 1))
                continue;
            int32_t *v = &s->crosshair[state];
            for (int ii = 0; ii < el->crosshairs.items.count; ii++) {
                const hud_xh_item_t *it = hud_block_at(blob, &el->crosshairs.items, sizeof(hud_xh_item_t), ii);
                if (!it || (it->flags & XHF_RUNTIME_INVALID)) continue;
                if ((it->flags & XHF_NOT_ON_DEFAULT_ZOOM) && !(s->crosshair[XH_ZOOM] > 0)) continue;
                if ((it->flags & XHF_ONLY_ON_DEFAULT_ZOOM) && s->crosshair[XH_ZOOM] != 0) continue;
                int sprite = !(it->flags & XHF_NOT_A_SPRITE);
                int frames = sprite ? sink->frame_count(sink->user, el->crosshairs.bitmap.index, it->sequence) : 0;
                int frame = 0;
                uint32_t color;
                int flash_draw = 0;
                switch (state) {
                case XH_AIM:
                    if (it->flags & XHF_FLASHES) {
                        frame = 0;
                        if (*v > 0) { color = hud_flash_color(&it->colors, 0, now); flash_draw = 1; }
                    } else {
                        frame = *v;
                    }
                    if (!flash_draw) color = it->colors.color;
                    break;
                case XH_ZOOM:
                    if (it->flags & XHF_ONE_ZOOM_LEVEL) {
                        if (!*v) continue;
                        frame = 0;
                    } else {
                        frame = *v - ((it->flags & XHF_NOT_ON_DEFAULT_ZOOM) ? 1 : 0);
                    }
                    if ((it->flags & XHF_FLASHES) && s->crosshair[XH_AIM] > 0) { color = hud_flash_color(&it->colors, 0, now); flash_draw = 1; }
                    if (!flash_draw) color = it->colors.color;
                    break;
                default: {
                    if (state == XH_FIRED_NO_AMMO || state == XH_THREW_NO_GRENADE || state == XH_FIRED_SECONDARY_NO_AMMO ||
                        state == XH_FLASH_FIRED_BATTERY_DEPLETED) {
                        int active = 0;
                        if (state == XH_FLASH_FIRED_BATTERY_DEPLETED) active = ws->age == 0.0f && ws->primary_trigger;
                        else if (state == XH_FIRED_NO_AMMO) active = !ws->mag[0].rounds_loaded && !ws->mag[0].rounds_remaining && ws->primary_trigger;
                        else if (state == XH_THREW_NO_GRENADE) active = ws->no_grenades && ws->throw_grenade;
                        if (!active && now - *v >= hud_flash_duration(&it->colors)) *v = -1;
                        if (*v == -1) continue;
                    }
                    if (it->frame_rate > 0 && frames > 0 && *v != -1) frame = (int)((now - *v) / it->frame_rate / HUD_TICKS) % frames;
                    if ((it->flags & XHF_FLASHES) && *v != -1) { color = hud_flash_color(&it->colors, *v, now); flash_draw = 1; }
                    if (!flash_draw) color = it->colors.color;
                    break;
                }
                }
                if (frame < 0 || (sprite && frame >= frames)) continue;
                hud_draw_t dr;
                dce_memset(&dr, 0, sizeof(dr));
                dr.bitmap = el->crosshairs.bitmap.index;
                dr.sequence = sprite ? it->sequence : -1;
                dr.frame = sprite ? frame : it->sequence;
                dr.corner = HUD_ANCHOR_CENTER;
                dr.placement = &it->placement;
                dr.scale = 1.0f;
                dr.argb = color;
                dr.hide_outside = (it->flags & XHF_HIDE_OUTSIDE_AREA) != 0;
                dr.reticle = state != XH_ZOOM && !dr.hide_outside;
                sink->draw(sink->user, &dr);
            }
        }
    }
}

typedef struct {
    int state_flags[HUD_FLASH_REFERENCES], overlay_flags[HUD_FLASH_REFERENCES], numbers[HUD_FLASH_REFERENCES];
    float numbers_real[HUD_FLASH_REFERENCES];
    int valid;
} weapon_flags_t;

/* the overlay flags of one weapon state: flashing, reload, empty, else default; always */
static int overlay_flags(int flashing, int reload, int empty) {
    const int fl = (flashing ? OVL_FLASHING : 0) | (reload ? OVL_RELOAD : 0) | (empty ? OVL_EMPTY : 0);
    return (fl ? fl : OVL_DEFAULT) | OVL_ALWAYS;
}

static void weapon_flags(const hud_wphi_t *def, const hud_weapon_state_t *ws, weapon_flags_t *f) {   /* render_weapon_hud :1406 */
    const hud_flash_cutoffs_t *cut = &def->flash;
    dce_memset(f, 0, sizeof(*f));
    int *st = f->state_flags, *ov = f->overlay_flags;
    for (int k = 0; k < 2; k++) {   /* states 0, 1: the primary magazine; 4, 5: the secondary */
        const hud_magazine_t *m = &ws->mag[k];
        int *s = st + 4 * k, *o = ov + 4 * k, *num = f->numbers + 4 * k;
        if (m->rounds_remaining <= cut->total_ammo) s[0] |= HUD_DRAW_FLASHING;
        if (m->rounds_remaining == 0) s[0] |= HUD_DRAW_DISABLED;
        if (m->rounds_loaded <= cut->loaded_ammo && !m->reloading) s[1] |= HUD_DRAW_FLASHING;
        o[0] = overlay_flags(m->rounds_remaining <= cut->total_ammo && !m->reloading, m->reloading, m->rounds_remaining == 0);
        o[1] = overlay_flags(m->rounds_loaded <= cut->loaded_ammo, m->reloading, m->rounds_loaded == 0);
        num[0] = m->rounds_remaining;
        num[1] = m->rounds_loaded;
    }
    const int heat_flash = ws->heat * 100.0f >= (float)cut->heat, age_flash = (1.0f - ws->age) * 100.0f <= (float)cut->age;
    int age_pct = (int)(ws->age * 100.0f); age_pct = age_pct < 0 ? 0 : age_pct > 100 ? 100 : age_pct;
    if (heat_flash) st[2] |= HUD_DRAW_FLASHING;
    if (age_flash) st[3] |= HUD_DRAW_FLASHING;
    if (100 - age_pct == 0) st[3] |= HUD_DRAW_DISABLED;
    ov[2] = overlay_flags(heat_flash, ws->overheated, 100 - age_pct == 0);
    ov[3] = overlay_flags(age_flash, ws->overheated, 100 - age_pct == 0);
    if (ws->magazine_count < 2) ov[4] = ov[5] = 0;   /* port: a weapon without a second magazine draws none of its overlays */

    f->numbers[2] = (int)(ws->heat * 255.0f);
    f->numbers[3] = (int)((1.0f - ws->age) * 100.0f);
    if (ws->autoaim_level == 1.0f) {
        f->numbers_real[6] = ws->target_distance;
        f->numbers_real[7] = ws->target_height;
        f->valid = 1;
    }
}

static void weapon_render_one(hud_state_t *s, const hud_sink_t *sink, uint32_t index, const hud_weapon_state_t *ws, int32_t now,
                              uint32_t digits_tag, const weapon_flags_t *parent, int depth) {
    uint32_t size;
    const uint8_t *blob = sink->tag(sink->user, index, &size);
    if (!blob || depth >= HUD_MAX_DEPTH) return;
    const hud_wphi_t *def = (const hud_wphi_t *)blob;
    weapon_flags_t f;
    if ((def->flash.flags & 1) && parent) f = *parent;   /* _hud_use_parent_flash_parameters_bit */
    else {
        weapon_flags(def, ws, &f);
        for (int i = 0; i < HUD_FLASH_REFERENCES; i++) {
            if (f.state_flags[i] & HUD_DRAW_FLASHING) { if (s->weapon_flash[i] == -1) s->weapon_flash[i] = now; }
            else s->weapon_flash[i] = -1;
        }
    }
    if (def->parent.index != HUD_NONE)
        weapon_render_one(s, sink, def->parent.index, ws, now, digits_tag, &f, depth + 1);
    int corner = def->absolute.corner;

    for (int i = 0; i < def->statics.count; i++) {
        const hud_wstatic_t *e = hud_block_at(blob, &def->statics, sizeof(hud_wstatic_t), i);
        if ((e->h.runtime_flags & 1) || !((MAP_TYPE_FLAGS >> e->h.use_on_map) & 1) || e->h.state_type < 0 || e->h.state_type >= HUD_FLASH_REFERENCES) continue;
        int st = e->h.state_type;
        draw_static(sink, corner, &e->e, f.state_flags[st], s->weapon_flash[st], now);
    }
    for (int i = 0; i < def->meters.count; i++) {
        const hud_wmeter_t *e = hud_block_at(blob, &def->meters, sizeof(hud_wmeter_t), i);
        if ((e->h.runtime_flags & 1) || !((MAP_TYPE_FLAGS >> e->h.use_on_map) & 1) || e->h.state_type < 0 || e->h.state_type >= HUD_FLASH_REFERENCES) continue;
        int st = e->h.state_type;
        int value = f.numbers[st] & 255;
        draw_meter(sink, corner, &e->e, value, value, f.state_flags[st], (float)s->weapon_flash[st], 0.0f, now);
    }
    for (int i = 0; i < def->numbers.count; i++) {
        const hud_wnumber_t *e = hud_block_at(blob, &def->numbers, sizeof(hud_wnumber_t), i);
        if ((e->h.runtime_flags & 1) || !((MAP_TYPE_FLAGS >> e->h.use_on_map) & 1) || e->h.state_type < 0 || e->h.state_type >= HUD_FLASH_REFERENCES) continue;
        int st = e->h.state_type;
        if ((e->e.flags & NUM_SHOW_ONLY_WHEN_ZOOMED) && s->crosshair[XH_ZOOM] <= 0) continue;
        int magazine = (e->weapon_flags & 1) ? (ws->mag[0].rounds_loaded_max ? ws->mag[0].rounds_loaded_max : 1) : 1;
        int value, decimal = -1;
        if (e->e.fractional_digits) {
            if (!f.valid || st < 6) continue;
            float scale = 10000.0f, r = f.numbers_real[st];
            float a = shz_fabsf(r);
            decimal = (int)fmodf_pos(a * scale, scale);
            value = (int)(r / (float)magazine);
        } else {
            value = f.numbers[st] / magazine;
        }
        /* The sniper's target distance and elevation read beside the scope caption, a centre-anchored crosshair that HUD MARGIN and HUD SIZE never move:
         * zoomed numbers keep OpenCE's own placement (draw_numbers `safe`), so each stays on its label's row. */
        draw_numbers(sink, digits_tag, corner, &e->e, value, decimal, f.state_flags[st], s->weapon_flash[st], now, 1.0f, (e->e.flags & NUM_SHOW_ONLY_WHEN_ZOOMED) && corner == HUD_ANCHOR_TOP_LEFT);
    }
    for (int i = 0; i < def->overlays.count; i++) {
        const hud_woverlays_t *e = hud_block_at(blob, &def->overlays, sizeof(hud_woverlays_t), i);
        if ((e->h.runtime_flags & 1) || !((MAP_TYPE_FLAGS >> e->h.use_on_map) & 1) || e->h.state_type < 0 || e->h.state_type >= HUD_FLASH_REFERENCES) continue;
        int st = e->h.state_type;
        draw_overlays(sink, blob, corner, &e->overlays, f.overlay_flags[st], s->weapon_flash[st], f.state_flags[st], now);
    }
}

void hud_weapon_render(hud_state_t *s, const hud_sink_t *sink, uint32_t wphi, const hud_weapon_state_t *ws, int32_t now, uint32_t digits_tag) {
    if (wphi == HUD_NONE) return;
    weapon_render_one(s, sink, wphi, ws, now, digits_tag, NULL, 0);
}

void hud_grenade_render(hud_state_t *s, const hud_sink_t *sink, uint32_t grhi, int grenades, int32_t now, uint32_t digits_tag) {   /* :553 */
    uint32_t size;
    const uint8_t *blob = grhi == HUD_NONE ? NULL : sink->tag(sink->user, grhi, &size);
    if (!blob || size < sizeof(hud_grhi_t)) return;
    const hud_grhi_t *def = (const hud_grhi_t *)blob;
    int flags = grenades <= def->panel.flash_cutoff ? HUD_DRAW_FLASHING : 0;
    if (grenades == 0) flags |= HUD_DRAW_DISABLED;
    if (flags & HUD_DRAW_FLASHING) { if (s->grenade_flash == -1) s->grenade_flash = now; }
    else s->grenade_flash = -1;
    int corner = def->absolute.corner;
    draw_static(sink, corner, &def->background, flags, s->grenade_flash, now);
    draw_static(sink, corner, &def->panel.background, flags, s->grenade_flash, now);
    if (def->panel.numbers.digits)
        draw_numbers(sink, digits_tag, corner, &def->panel.numbers, grenades, -1, flags, s->grenade_flash, now, 1.0f, 0);
    if (def->overlays.bitmap.index != HUD_NONE) {
        int ov = grenades <= def->panel.flash_cutoff ? OVL_FLASHING : 0;   /* grenade_overlay_on_flags: flashing 1, empty 2, default 4, always 8 */
        if (grenades == 0) ov |= OVL_EMPTY;
        if (!ov) ov |= 4;
        ov |= 8;
        draw_overlays(sink, blob, corner, &def->overlays, ov, s->grenade_flash, flags, now);
    }
}

/* ---- unit hud ---- */
void hud_unit_update(hud_state_t *s, const hud_unit_state_t *u, int32_t now) {   /* hud_update_unit_local_player :508 */
    if (s->last_body == -1.0f) s->last_body = u->body;
    if (s->last_shield == -1.0f) s->last_shield = u->shield;
    if (s->last_shield > u->shield) {
        float drop = s->last_shield - u->shield;
        if (s->last_shield > 1.0f && drop <= 0.02f) {
            s->last_shield = u->shield;
            if (s->fade_time > 0.0f) s->fade_time += (float)(now - s->last_shield_hit) * (1.0f / HUD_TICKS);
            s->last_shield_hit = now;
        } else {
            if (s->fade_time < 0.0f || s->fade_time > 1.0f) s->last_shield_hit = now;
            if (now - s->last_shield_hit < 15) {
                s->fade_time = 0.0f;
            } else {
                s->last_shield = u->shield;
                s->fade_time += (float)(now - s->last_shield_hit) * (1.0f / HUD_TICKS);
                s->last_shield_hit = now;
            }
        }
    } else if (s->last_shield < u->shield) {
        s->last_shield = u->shield;
        s->fade_time = -1.0f;
        s->last_shield_hit = now;
    } else {
        s->last_shield = u->shield;
        if (s->fade_time > 0.0f) s->fade_time += (float)(now - s->last_shield_hit) * (1.0f / HUD_TICKS);
        s->last_shield_hit = now;
    }
}

/* fast_ftol_C (health: the Xbox build's C cast, assumed to truncate; its body is only a stub in the OpenCE listing) */
static int clamp255(float v) { int i = (int)v; return i < 0 ? 0 : i > 255 ? 255 : i; }
/* fast_ftol (shield, maximum shield, auxiliary meters): round to nearest, cseries.h:335 __builtin_rint */
static int clamp255r(float v) { int i = (int)rintf(v); return i < 0 ? 0 : i > 255 ? 255 : i; }

void hud_unit_render(hud_state_t *s, const hud_sink_t *sink, uint32_t unhi, const hud_unit_state_t *u, int32_t now, int motion_sensor) {   /* :785 */
    uint32_t size;
    const uint8_t *blob = unhi == HUD_NONE ? NULL : sink->tag(sink->user, unhi, &size);
    if (!blob || size < sizeof(hud_unhi_t)) return;
    const hud_unhi_t *def = (const hud_unhi_t *)blob;
    int corner = def->absolute.corner;
    if (def->background.bitmap.index != HUD_NONE)
        draw_static(sink, corner, &def->background, u->dead ? HUD_DRAW_DISABLED : 0, -1, now);

    /* shield (not drawn at all while a script hides it, background included) */
    if (!u->hide_shield) {
        int flags = (u->shield < 0.25f || u->blink_shield) ? HUD_DRAW_FLASHING : 0;
        if (u->dead) flags |= HUD_DRAW_DISABLED;
        if (flags & HUD_DRAW_FLASHING) { if (s->shield_flash == -1) s->shield_flash = now; }
        else s->shield_flash = -1;
        if (def->shield.meter.bitmap.index != HUD_NONE) {
            int value_scale = def->shield.meter.value_scale ? def->shield.meter.value_scale : 255;
            hud_meter_t overcharge = def->shield.meter;
            static const uint32_t colors[5] = { 0, 0x00FF0000, 0x0000FF00, 0x00FFFF00, 0x007F00FF };
            for (int oc = 0; oc <= 4; oc++) {
                float v = u->shield - (float)oc; v = shz_saturatef(v);
                float last = s->last_shield - (float)oc; last = shz_saturatef(last);
                int fading = last > v;
                float maxv = fading ? last : v;
                if (v <= 0.0f && maxv <= 0.0f) break;
                overcharge.min_color = overcharge.max_color = colors[oc];
                draw_meter(sink, corner, oc == 0 ? &def->shield.meter : &overcharge, clamp255r((float)value_scale * v),
                           clamp255r((float)value_scale * maxv), flags, fading ? s->fade_time : -1.0f, v, now);
            }
        }
        if (def->shield.background.bitmap.index != HUD_NONE)
            draw_static(sink, corner, &def->shield.background, flags, s->shield_flash, now);
    }
    /* health */
    if (!u->hide_health) {
        int flags = (u->shield_depleted || u->blink_health) ? HUD_DRAW_FLASHING : 0;
        if (u->dead) flags |= HUD_DRAW_DISABLED;
        if (flags & HUD_DRAW_FLASHING) { if (s->health_flash == -1) s->health_flash = now; }
        else s->health_flash = -1;
        if (def->health.meter.bitmap.index != HUD_NONE) {
            int value_scale = def->health.meter.value_scale ? def->health.meter.value_scale : 8;
            hud_meter_t m = def->health.meter;
            if (u->body >= def->health.x.health.max_cutoff) m.min_color = m.max_color;
            else if (u->body <= def->health.x.health.min_cutoff) m.max_color = m.min_color;
            else { m.max_color = def->health.x.health.mid_color; m.min_color = m.max_color; }
            int v = clamp255((float)value_scale * u->body);
            draw_meter(sink, corner, &m, v, v, flags, -1.0f, u->body, now);
        }
        if (def->health.background.bitmap.index != HUD_NONE)
            draw_static(sink, corner, &def->health.background, flags, s->health_flash, now);
        s->last_body = u->body;
    }
    /* motion sensor panel; blips come from hud.c (motion_sensor.c) */
    if (motion_sensor && !u->hide_motion) {
        int flags = u->blink_motion ? HUD_DRAW_FLASHING : 0;   /* hud_unit.c:1160: reference NONE for both panels */
        draw_static(sink, HUD_ANCHOR_BOTTOM_LEFT, &def->motion.background, flags, -1, now);
        draw_static(sink, HUD_ANCHOR_BOTTOM_LEFT, &def->motion.foreground, flags, -1, now);
    }
    /* auxiliary meters: the integrated flashlight (type 0) */
    for (int i = 0; i < def->aux_meters.count; i++) {
        const hud_aux_meter_t *m = hud_block_at(blob, &def->aux_meters, sizeof(hud_aux_meter_t), i);
        if (!m || m->type != 0) continue;
        if (u->light_on) {
            int flags = u->light_battery <= m->panel.x.aux.min_cutoff ? HUD_DRAW_FLASHING : 0;
            if (s->aux_flash < 0) s->aux_flash = 0;
            s->aux_flash = (s->aux_flash + 1) % (2 * hud_flash_duration(&m->panel.background.colors) + 1);
            draw_static(sink, corner, &m->panel.background, flags, now - s->aux_flash, now);
            if (m->panel.meter.bitmap.index != HUD_NONE) {
                int v = clamp255r((float)m->panel.meter.value_scale * u->light_battery);
                draw_meter(sink, corner, &m->panel.meter, v, v, flags, -1.0f, u->light_battery, now);
            }
        } else {
            s->aux_flash = -1;
        }
    }
}

/* ---- damage arrows ---- */
void hud_damage_hit(hud_state_t *s, int32_t now, const float eye[3], const float right[3], const float forward[3], const float up[3],
                    const float source[3]) {
    shz_vec3_t delta = shz_vec3_sub(shz_vec3_init(source[0], source[1], source[2]), shz_vec3_init(eye[0], eye[1], eye[2]));
    float rx = shz_vec3_dot(shz_vec3_init(right[0], right[1], right[2]), delta);
    float ry = shz_vec3_dot(delta, shz_vec3_init(forward[0], forward[1], forward[2]));
    float rz = shz_vec3_dot(delta, shz_vec3_init(up[0], up[1], up[2]));
    float m2 = shz_mag_sqr3f(rx, ry, rz);
    if (m2 <= 0.0f) return;
    float inv = shz_inv_sqrtf(m2);
    rx *= inv; ry *= inv; rz *= inv;
    if (shz_fabsf(rz) > 0.5f) s->damage_start[rz > 0.0f ? HUD_DAMAGE_TOP : HUD_DAMAGE_BOTTOM] = now;
    float angle = shz_atan2f(ry, rx);
    if (angle < 0.78539816f || angle > 2.35619449f)
        s->damage_start[shz_fabsf(angle) > 1.57079633f ? HUD_DAMAGE_LEFT : HUD_DAMAGE_RIGHT] = now;
}

void hud_damage_render(hud_state_t *s, const hud_sink_t *sink, uint32_t hudg, int32_t now) {
    uint32_t size;
    const uint8_t *blob = hudg == HUD_NONE ? NULL : sink->tag(sink->user, hudg, &size);
    if (!blob || size < sizeof(hud_globals_t)) return;
    const hud_globals_t *g = (const hud_globals_t *)blob;
    for (int d = 0; d < 4; d++) {
        if (s->damage_start[d] < 0) continue;
        int ticks = now - s->damage_start[d] + 1;   /* damage_indicator_ticks: 1 at the hit, counting up */
        if (ticks >= HUD_TICKS) { s->damage_start[d] = -1; continue; }
        if (ticks < 1) continue;
        static const float theta[4] = { 3.14159265f, 1.57079633f, 0.0f, 4.71238898f };
        int x = HUD_WIDTH / 2, y = HUD_HEIGHT / 2;
        if (d == HUD_DAMAGE_TOP) y = g->dmg_top + inset_y;
        else if (d == HUD_DAMAGE_LEFT) x = g->dmg_left + inset_x;
        else if (d == HUD_DAMAGE_BOTTOM) y = HUD_HEIGHT - g->dmg_bottom - inset_y;
        else x = HUD_WIDTH - g->dmg_right - inset_x;
        hud_draw_t dr;
        dce_memset(&dr, 0, sizeof(dr));
        dr.bitmap = g->dmg_bitmap.index; dr.sequence = g->dmg_sequence; dr.frame = 0;
        dr.corner = HUD_ANCHOR_CENTER; dr.has_point = 1; dr.px = x; dr.py = y; dr.scale = 1.0f; dr.theta = theta[d];
        dr.argb = g->dmg_color;
        sink->draw(sink->user, &dr);
    }
}

/* ---- nav points ---- */
/* custom_render_nav_point (hud_nav_points.c:678). OpenCE view space is x right, y up and the screen is y down, so an off-screen point
 * (or one behind the camera) uses (x, -y) as its screen direction. */
void hud_nav_place(const hud_nav_view_t *view, const hud_nav_point_t *p, float horizontal_radius, float vertical_radius, int dont_rotate,
                   hud_nav_place_t *out) {
    shz_vec3_t d = shz_vec3_sub(shz_vec3_init(p->pos[0], p->pos[1], p->pos[2]), shz_vec3_init(view->eye[0], view->eye[1], view->eye[2]));
    float distance = shz_sqrtf(shz_vec3_dot(d, d));
    /* shz_powf (Gouache 2026-11-08): the nav arrow scale is at most 0.83 px off on a 32 px arrow, invisible in motion; tests/test_hud_nav_powf.py pins <= 1 px */
    float scale = distance > 15.0f ? 0.5f : shz_powf(1.0f - distance * (1.0f / 15.0f), 0.7f) + 0.5f;
    float vx = shz_vec3_dot(d, shz_vec3_init(view->right[0], view->right[1], view->right[2]));
    float vy = shz_vec3_dot(d, shz_vec3_init(view->up[0], view->up[1], view->up[2]));
    float depth = shz_vec3_dot(d, shz_vec3_init(view->forward[0], view->forward[1], view->forward[2]));
    int type = p->occluded ? HUD_WAYPOINT_OCCLUDED : HUD_WAYPOINT_ON_SCREEN;
    float sx, sy, theta = 0.0f;
    if (depth > 1e-3f) {
        float inv = shz_invf(depth);
        sx = vx * inv * view->focal;
        sy = -vy * inv * view->focal;
    } else {
        sx = vx; sy = -vy;
        type = HUD_WAYPOINT_OFF_SCREEN;
    }
    float product = vertical_radius * horizontal_radius;
    float vc = vertical_radius * sx, hc = horizontal_radius * sy;
    float edge = shz_vec2_magnitude_sqr(shz_vec2_init(vc, hc));
    if (type == HUD_WAYPOINT_OFF_SCREEN || product * product <= edge) {
        if (edge > 1e-12f) {
            float k = shz_sqrtf(product * product * shz_invf(edge));
            sx *= k; sy *= k;
        } else {
            sx = 0.0f; sy = vertical_radius;   /* straight behind: the bottom of the ellipse */
        }
        type = HUD_WAYPOINT_OFF_SCREEN;
        if (!dont_rotate) theta = -shz_atan2f(sx, sy);
    }
    out->x = sx + (float)(HUD_WIDTH / 2); out->y = sy + (float)(HUD_HEIGHT / 2);
    out->theta = theta; out->scale = scale; out->distance = distance; out->type = type;
}

/* hud_render_nav_points :900 and the draw half of custom_render_nav_point :800-891. The hudg waypoint offsets shrink the clamp ellipse;
 * the port's HUD margin (docs/archive/feature/HUD.md) shrinks it further so a television's overscan cannot hide an off-screen arrow. */
void hud_nav_render(const hud_sink_t *sink, uint32_t hudg, uint32_t digits_tag, const hud_nav_view_t *view, const hud_nav_point_t *points,
                    int count) {
    uint32_t size;
    const uint8_t *blob = hudg == HUD_NONE ? NULL : sink->tag(sink->user, hudg, &size);
    if (!blob || size < sizeof(hud_globals_t)) return;
    const hud_globals_t *g = (const hud_globals_t *)blob;
    const hud_waypoint_t *w = &g->waypoint;
    if (w->arrow_bitmap.index == HUD_NONE) return;
    float hr = ((float)HUD_WIDTH - (w->right + w->left) - (float)(2 * inset_x)) * 0.5f;
    float vr = ((float)HUD_HEIGHT - (w->bottom + w->top) - (float)(2 * inset_y)) * 0.5f;
    for (int i = 0; i < count; i++) {
        const hud_nav_point_t *p = &points[i];
        const hud_waypoint_arrow_t *arrow = hud_block_at(blob, &w->arrows, sizeof(hud_waypoint_arrow_t), p->arrow);
        if (!arrow) continue;
        hud_nav_place_t at;
        hud_nav_place(view, p, hr, vr, (arrow->flags & HUD_WAYPOINT_DONT_ROTATE_OFFSCREEN) != 0, &at);
        float fade = 1.0f - arrow->fade;
        fade = shz_saturatef(fade);
        float opacity = arrow->opacity * 255.0f;
        uint32_t alpha = (uint32_t)shz_clampf(opacity, 0.0f, 255.0f);
        uint32_t rgb = 0;
        for (int shift = 16; shift >= 0; shift -= 8) rgb |= (uint32_t)((float)((arrow->color >> shift) & 255) * fade) << shift;
        uint32_t argb = (alpha << 24) | rgb;
        int px = (int)at.x, py = (int)at.y;
        hud_draw_t dr;
        dce_memset(&dr, 0, sizeof(dr));
        dr.bitmap = w->arrow_bitmap.index; dr.sequence = arrow->sequence[at.type]; dr.frame = 0;
        dr.corner = HUD_ANCHOR_CENTER; dr.has_point = 1; dr.px = px; dr.py = py; dr.scale = at.scale; dr.theta = at.theta;
        dr.argb = argb;
        sink->draw(sink->user, &dr);
        if (at.type == HUD_WAYPOINT_OFF_SCREEN) continue;
        /* distance in metres, 3 digits and 1 decimal with the trailing m, by the arrow's lower right (:839-890) */
        float sw = 32.0f, sh = 32.0f;
        if (sink->sprite_size) sink->sprite_size(sink->user, dr.bitmap, dr.sequence, 0, &sw, &sh);
        hud_number_t n;
        dce_memset(&n, 0, sizeof(n));
        n.colors.color = n.colors.flash_color = argb;
        n.digits = 3; n.fractional_digits = 1; n.flags = NUM_SHOW_ALL_LEADING_ZEROS | NUM_SHOW_TRAILING_M;
        n.placement.x = (int16_t)(int)(sw * 0.5f * at.scale * 0.33000001f + (float)px) - (int16_t)inset_x;   /* hud_calculate_point adds the inset */
        n.placement.y = (int16_t)(int)(sh * 0.5f * at.scale * 0.66000003f + (float)py) - (int16_t)inset_y;
        float metres = at.distance * 3.0480001f;
        float frac = shz_fmodf(shz_fabsf(10000.0f * metres), 10000.0f);
        draw_numbers(sink, digits_tag, HUD_ANCHOR_TOP_LEFT, &n, (int)metres, (int)frac, 0, 0, 0, 1.0f, 0);
    }
}

/* ---- hud message text ---- */
int hud_message_find(const uint8_t *b, uint32_t size, const char *name, hud_run_t *runs, int max_runs) {
    if (!b || size < 0x80) return 0;
    uint32_t text_size, text_off, element_count, element_off, message_count, message_off;
    dce_memcpy(&text_size, b, 4); dce_memcpy(&text_off, b + 12, 4);
    dce_memcpy(&element_count, b + 0x14, 4); dce_memcpy(&element_off, b + 0x18, 4);
    dce_memcpy(&message_count, b + 0x20, 4); dce_memcpy(&message_off, b + 0x24, 4);
    if ((uint64_t)text_off + text_size > size || (uint64_t)element_off + element_count * 2 > size || (uint64_t)message_off + message_count * 0x40 > size) return 0;
    for (uint32_t m = 0; m < message_count; m++) {
        const uint8_t *msg = b + message_off + m * 0x40;
        if (strncmp((const char *)msg, name, 32)) continue;
        uint16_t text_start, element_start;
        dce_memcpy(&text_start, msg + 0x20, 2); dce_memcpy(&element_start, msg + 0x22, 2);
        int count = msg[0x24], out = 0;
        uint32_t position = text_start;
        for (int k = 0; k < count && out < max_runs && element_start + (uint32_t)k < element_count; k++) {
            const uint8_t *el = b + element_off + (element_start + (uint32_t)k) * 2;
            if (el[0] == 0) {   /* text: data UTF-16 units, the last of them the terminating 0 */
                if ((position + el[1]) * 2u > text_size) return out;
                runs[out].icon = -1;
                runs[out].text = (const uint16_t *)(b + text_off + position * 2u);
                runs[out].length = el[1] > 0 && runs[out].text[el[1] - 1] == 0 ? el[1] - 1 : el[1];
                position += el[1];
            } else {
                runs[out].icon = el[1]; runs[out].text = NULL; runs[out].length = 0;
            }
            out++;
        }
        return out;
    }
    return 0;
}

int hud_message_name(const uint8_t *b, uint32_t size, int index, char name[33]) {
    if (!b || size < 0x80 || index < 0) return 0;
    uint32_t message_count, message_off;
    dce_memcpy(&message_count, b + 0x20, 4); dce_memcpy(&message_off, b + 0x24, 4);
    if ((uint32_t)index >= message_count || (uint64_t)message_off + (uint64_t)message_count * 0x40 > size) return 0;
    dce_memcpy(name, b + message_off + (uint32_t)index * 0x40, 32);
    name[32] = 0;
    return 1;
}

int hud_ascii_unit(unsigned u, char out[3]) {
    switch (u) {
    case 0x2018: case 0x2019: out[0] = '\''; return 1;
    case 0x201c: case 0x201d: out[0] = '"'; return 1;
    case 0x2013: case 0x2014: out[0] = '-'; return 1;
    case 0x00a0: out[0] = ' '; return 1;
    case 0x2026: out[0] = out[1] = out[2] = '.'; return 3;
    case 0x00ab: out[0] = '<'; return 1;
    case 0x00bb: out[0] = '>'; return 1;
    }
    out[0] = u >= 32 && u < 127 ? (char)u : '?';
    return 1;
}

int hud_string_get(const uint8_t *b, uint32_t size, int index, const uint16_t **text, int *length) {
    if (!b || size < 12) return 0;
    int32_t count; uint32_t offset;
    dce_memcpy(&count, b, 4); dce_memcpy(&offset, b + 4, 4);
    if (index < 0 || index >= count || (uint64_t)offset + (uint64_t)(index + 1) * 20 > size) return 0;
    uint32_t bytes, address;
    dce_memcpy(&bytes, b + offset + (uint32_t)index * 20, 4);
    dce_memcpy(&address, b + offset + (uint32_t)index * 20 + 12, 4);
    if ((uint64_t)address + bytes > size || bytes < 2) return 0;
    *text = (const uint16_t *)(b + address);
    int n = (int)(bytes / 2);
    *length = (*text)[n - 1] == 0 ? n - 1 : n;
    return 1;
}

int hud_item_name_skip(const uint16_t *text, int length) {
    static const char prefix[] = "Picked up ";
    const int n = (int)sizeof(prefix) - 1;
    if (!text || length <= n) return 0;
    for (int i = 0; i < n; i++) if (text[i] != (uint16_t)(unsigned char)prefix[i]) return 0;
    return n;
}
