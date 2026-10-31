/* OpenCE motion sensor (radar) blips, portable. interface/motion_sensor.c:
 *   motion_sensor_update :292 (history ring, a full scan every 15 ticks), update_motion_sensor :507 (positions), render_motion_sensor :637,
 *   render_blip :1050, should_draw_object :1011, blip_colors :242. The blip routine itself is OpenCE's rasterizer_hud_motion_sensor_blip_*
 *   (halo-64 source/rasterizer/xbox/rasterizer_xbox_motion_sensor.c), drawn the way halo-64's N64 port does (port/n64/game/n64_hud_game.c:197):
 *   straight quads, no offscreen target, no sweep mask. Units are gameplay actors. docs/archive/feature/HUD.md. */
#ifndef HALO_HUD_SENSOR_H
#define HALO_HUD_SENSOR_H

#include <stdint.h>
#include "hud_layout.h"

#define SENSOR_MAX_BLIPS 16
#define SENSOR_HISTORY 10
#define SENSOR_UPDATE_PERIOD 15

enum { BLIP_SELF, BLIP_FRIEND, BLIP_ENEMY, BLIP_NONE };

typedef struct {
    int valid;
    float pos[3];       /* bounding sphere centre */
    int moving;         /* velocity above motion_sensor_velocity_sensitivity, or firing */
    int enemy;
    int size;           /* unit definition blip type: 0 medium, 1 small, 2 large */
    int self;           /* the local player's own unit: BLIP_SELF (orange) */
} hud_sensor_unit_t;

typedef struct {
    float eye[3];
    float yaw;          /* player facing, radians */
    float range, scale, velocity_sensitivity;   /* hudg defaults.motion_sensor_* */
    const hud_sensor_unit_t *units;
    int unit_count;
} hud_sensor_in_t;

typedef struct { int8_t type, size; int16_t unit; float rel[2]; float map; } hud_sensor_blip_t;   /* map: the blip's distance compression factor, set where rel is (refresh) */
typedef struct { hud_sensor_blip_t blip[SENSOR_MAX_BLIPS]; float yaw; } hud_sensor_slot_t;
typedef struct { hud_sensor_slot_t slot[SENSOR_HISTORY]; int active; int32_t last_update; } hud_sensor_t;

void hud_sensor_reset(hud_sensor_t *s);
/* once per frame: moves the history on at most once per game tick and refreshes the newest slot's positions */
void hud_sensor_tick(hud_sensor_t *s, int32_t now, const hud_sensor_in_t *in);
/* cx, cy: screen point of the tracker centre (unit hud blip placement); bitmap: hud_sensor_blip bitmap tag */
void hud_sensor_draw(const hud_sensor_t *s, const hud_sensor_in_t *in, const hud_sink_t *sink, uint32_t bitmap, int cx, int cy, int32_t now);

#endif
