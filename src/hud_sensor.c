#include <math.h>
#include <string.h>
#include <sh4zam/shz_sh4zam.h>
#include "hud_sensor.h"
#include "dce_mem.h"

static const float blip_colors[3][3] = { { 1.0f, 0.5f, 0.0f }, { 1.0f, 1.0f, 0.0f }, { 1.0f, 0.0f, 0.0f } };
static const float size_scale[3] = { 0.0f, -0.75f, 1.0f };   /* scale[size + 1], motion_sensor.c:253 */

void hud_sensor_reset(hud_sensor_t *s) {
    dce_memset(s, 0, sizeof(*s));
    s->last_update = -1;
    for (int h = 0; h < SENSOR_HISTORY; h++)
        for (int i = 0; i < SENSOR_MAX_BLIPS; i++) { s->slot[h].blip[i].type = BLIP_NONE; s->slot[h].blip[i].unit = -1; }
}

static float dist2d_sqr(const float a[3], const float b[3]) { return (a[0] - b[0]) * (a[0] - b[0]) + (a[1] - b[1]) * (a[1] - b[1]); }

/* Index of the blip with the largest squared distance. */
static int farthest_blip(const float *dist, int count) {
    int far = 0;
    for (int i = 1; i < count; i++)
        if (dist[i] > dist[far])
            far = i;
    return far;
}

static void scan(hud_sensor_slot_t *slot, const hud_sensor_in_t *in) {   /* motion_sensor_update :374-471 */
    int count = 0;
    float dist[SENSOR_MAX_BLIPS];
    for (int i = 0; i < SENSOR_MAX_BLIPS; i++) { slot->blip[i].type = BLIP_NONE; slot->blip[i].unit = -1; }
    for (int u = 0; u < in->unit_count; u++) {
        const hud_sensor_unit_t *unit = &in->units[u];
        if (!unit->valid || !unit->moving) continue;   /* should_track_object, should_draw_object */
        float d[3] = { unit->pos[0] - in->eye[0], unit->pos[1] - in->eye[1], unit->pos[2] - in->eye[2] };
        const float d2 = shz_mag_sqr3f(d[0], d[1], d[2]);
        if (d2 > in->range * in->range) continue;
        int at = count;
        if (count == SENSOR_MAX_BLIPS)
            at = farthest_blip(dist, count);   /* full: the nearest units keep a blip */
        if (count == SENSOR_MAX_BLIPS && d2 >= dist[at]) continue;
        dist[at] = d2;
        int8_t type = BLIP_FRIEND;
        if (unit->self)
            type = BLIP_SELF;
        else if (unit->enemy)
            type = BLIP_ENEMY;
        slot->blip[at].type = type;
        slot->blip[at].size = (int8_t)unit->size;
        slot->blip[at].unit = (int16_t)u;
        if (count < SENSOR_MAX_BLIPS)
            count++;
    }
}

static void refresh(hud_sensor_slot_t *slot, const hud_sensor_in_t *in) {   /* update_motion_sensor :538-585 */
    for (int i = 0; i < SENSOR_MAX_BLIPS; i++) {
        hud_sensor_blip_t *b = &slot->blip[i];
        if (b->unit < 0) continue;
        const hud_sensor_unit_t *unit = b->unit < in->unit_count ? &in->units[b->unit] : NULL;
        if (!unit || !unit->valid || !unit->moving || dist2d_sqr(unit->pos, in->eye) > in->range * in->range) {
            b->type = BLIP_NONE; b->unit = -1;
            continue;
        }
        b->rel[0] = unit->pos[0] - in->eye[0];
        b->rel[1] = unit->pos[1] - in->eye[1];
        /* motion_sensor.c's distance compression: depends on the blip's range alone (rotation keeps it), so the powf runs here once per
         * refresh instead of once per blip per history slot per frame. */
        float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(b->rel[0], b->rel[1]));
        float d = d2 > 0.015625f * 0.015625f ? d2 * shz_inv_sqrtf(d2) : 0.015625f;
        b->map = in->range * powf(d / in->range, 0.7f) * (in->scale / in->range) / d;
    }
    slot->yaw = in->yaw + 1.5707964f;
}

void hud_sensor_tick(hud_sensor_t *s, int32_t now, const hud_sensor_in_t *in) {
    if (s->last_update != now) {   /* motion_sensor_tick :807, once a game tick */
        int prev = s->active;
        s->active = (s->active + 1) % SENSOR_HISTORY;
        s->last_update = now;
        if ((now % SENSOR_UPDATE_PERIOD) && now) s->slot[s->active] = s->slot[prev];
        else scan(&s->slot[s->active], in);
    }
    refresh(&s->slot[s->active], in);
}

/* The blip routine. OpenCE's rasterizer_hud_motion_sensor_blip_begin/draw/end (halo-64 source/rasterizer/xbox/rasterizer_xbox_motion_sensor.c)
 * draws every blip into an offscreen texture as a unit-space quad, masks that with the sweeper, and lays it over the panel at
 * +-42 pixels (:601). halo-64's N64 port (port/n64/game/n64_hud_game.c:197) draws each blip straight on the screen as a scaled
 * copy of the blip bitmap and skips the sweep: no render target, no mask pass. Same here, with the Xbox's own constants:
 *   unit position  = blip position (pixels, <= motion_sensor_scale) * -1/32 on x, +1/32 on y (:295 with the Y flip of the screen)
 *   radius         = size * 0.0625 units; one unit is the panel radius, 42 pixels
 *   colour         = blip colour * intensity, added (ONE, ONE) (:302, :205) */
#define SENSOR_PANEL_RADIUS 42.0f   /* local_player_count() > 1 ? 32 : 42, the panel texture's half size (:601) */

void hud_sensor_draw(const hud_sensor_t *s, const hud_sensor_in_t *in, const hud_sink_t *sink, uint32_t bitmap, int cx, int cy, int32_t now) {
    static float radius_tab[SENSOR_HISTORY];   /* the per history slot radius: constants, computed on first use */
    static int radius_ready;
    if (!radius_ready) {
        for (int h = 0; h < SENSOR_HISTORY; h++) radius_tab[h] = powf(1.0f - (float)(SENSOR_HISTORY - h) * 0.1f, 3.5f) * 7.0f + 1.0f;
        radius_ready = 1;
    }
    for (int h = 0; h < SENSOR_HISTORY; h++) {   /* newest first, render_motion_sensor :666 */
        const hud_sensor_slot_t *slot = &s->slot[(s->active - h + SENSOR_HISTORY) % SENSOR_HISTORY];
        float weight = (float)(SENSOR_HISTORY - h) * 0.1f, fade = weight * weight;
        float radius = radius_tab[h];
        float sn = shz_sinf(-slot->yaw), cs = shz_cosf(-slot->yaw);
        for (int i = 0; i < SENSOR_MAX_BLIPS; i++) {
            const hud_sensor_blip_t *b = &slot->blip[i];
            if (b->type == BLIP_NONE) continue;
            float x = b->rel[0] * cs - b->rel[1] * sn, y = shz_vec2_dot(shz_vec2_init(b->rel[0], b->rel[1]), shz_vec2_init(sn, cs));   /* rotate_vector2d */
            float d2 = shz_vec2_magnitude_sqr(shz_vec2_init(x, y));
            if (d2 >= in->range * in->range) continue;
            x *= b->map; y *= b->map;   /* pixels from the centre, rotated so the view's forward is -y */
            float size = size_scale[b->size < 0 || b->size > 2 ? 0 : b->size] + radius;
            float half = size * 0.0625f * SENSOR_PANEL_RADIUS;
            if (half < 2.0f) half = 2.0f;   /* halo-64: no blip smaller than 2 pixels */
            const float *c = blip_colors[b->type];
            hud_draw_t dr;
            dce_memset(&dr, 0, sizeof(dr));
            dr.bitmap = bitmap; dr.sequence = -1; dr.frame = 0;
            dr.corner = HUD_ANCHOR_CENTER; dr.has_point = 1;
            dr.px = cx + (int)(x * -0.03125f * SENSOR_PANEL_RADIUS * hud_size);   /* HUD SIZE: the tracker grows about its centre */
            dr.py = cy + (int)(y * 0.03125f * SENSOR_PANEL_RADIUS * hud_size);
            dr.scale = 1.0f;
            dr.diameter = half * 2.0f * hud_size;
            uint32_t r = (uint32_t)(c[0] * fade * 255.0f), g = (uint32_t)(c[1] * fade * 255.0f), bl = (uint32_t)(c[2] * fade * 255.0f);
            dr.argb = 0xff000000u | (r << 16) | (g << 8) | bl;
            sink->draw(sink->user, &dr);
        }
    }
    (void)now;
}
