/* THEATRE slice 1 (F-THEATRE; DEPARTURE, addition: OpenCE has no theatre): every baked scene by its map and its cinematics.bin index, for DEBUG > TOOLS > PLAY SCENE (dev images only).
 * Scene numbers are the bake's order (campaign_maps CINEMATIC_SCENES; tests/test_theatre.py checks them against the reports). */
#ifndef THEATRE_H
#define THEATRE_H

#include <stdint.h>

typedef struct { uint8_t map, scene; const char *name; } theatre_scene_t;   /* map: map.c maps[] */

#define THEATRE_SCENES 29
extern const theatre_scene_t theatre_scenes[THEATRE_SCENES];   /* menu.c */
#define THEATRE_FIRST_PICK 27   /* D40 X70: her first use, the finale without playing to it */

/* RECORDINGS, slice 2 (F-THEATRE; same DEPARTURE): the player's list of the scenes seen. A row's index is its bit in the save (settings bytes 330-333, menu_t played): never reorder, new rows at the end only. */
typedef struct { uint8_t map, scene; const char *name; } recording_t;   /* map: map.c maps[], RECORDING_NO_MAP the credits roll */
#define RECORDINGS 29
#define RECORDING_NO_MAP 255
#define RECORDING_LEGENDARY 27   /* d40 scene 1: absent until seen */
#define RECORDING_CREDITS 28     /* seen with either X70 */
#define RECORDING_MASK ((1u << RECORDINGS) - 1u)
extern const recording_t recordings[RECORDINGS];   /* menu.c */
uint32_t recording_mark(uint32_t played, unsigned map, unsigned scene);   /* played with this scene's row(s) set; a scene with no row (a10's handover) leaves it */

#endif
