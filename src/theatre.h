/* THEATRE slice 1 (F-THEATRE; DEPARTURE, addition: OpenCE has no theatre): every baked scene by its map and its cinematics.bin index, for DEBUG > TOOLS > PLAY SCENE (dev images only).
 * Scene numbers are the bake's order (campaign_maps CINEMATIC_SCENES; tests/test_theatre.py checks them against the reports). */
#ifndef THEATRE_H
#define THEATRE_H

#include <stdint.h>

typedef struct { uint8_t map, scene; const char *name; } theatre_scene_t;   /* map: map.c maps[] */

#define THEATRE_SCENES 29
extern const theatre_scene_t theatre_scenes[THEATRE_SCENES];   /* menu.c */
#define THEATRE_FIRST_PICK 27   /* D40 X70: her first use, the finale without playing to it */

#endif
