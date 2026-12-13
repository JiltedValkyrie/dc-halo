/* Free-fly viewer for converted a10 BSP sections (DCBS) with PVR textures from bitmaps.pak. */
#ifndef HALO_LEVEL_H
#define HALO_LEVEL_H

#include "firefight_record.h"
#include "firefight.h"   /* ff_bsp_arena_t: level_firefight_contract_arena */
#include <kos.h>
#include "menu.h"

/* Loaded gameplay remains resident while the bound frontend pause menu is open.
 * Standalone viewers without a menu binding retain legacy START exit (return 1).
 * Negative return indicates missing assets; campaign transitions use internal statuses. */
int level_view(const char *name, const controls_t *controls, const video_t *video, int resume);
/* Frees every main RAM buffer the menu and the credits own only while their screen is up (src/menu_buffers.h: the audio fill buffer unless a live stream reads it, the credits
 * music buffer and picture chunk) and prints "HEAP menu buffers: free before N KB, after M KB". One place, idempotent. Every load path calls it first (the entry points below,
 * main.c's launch); tests/test_menu_buffers.py pins the list. Returns the bytes freed. */
size_t release_menu_buffers(void);
/* action: 1 new campaign, 2 resume, 3 restart checkpoint, 4 abandon, 5 continue the VMU save (the map and difficulty are the save's).
 * Quitting to the title, abandoning and winning write the last checkpoint to the VMU (docs/archive/feature/SAVEGAME.md).
 * Returns 1 paused, 0 complete/quit, -1 required asset/runtime failure. */
int level_campaign(int action, unsigned difficulty, const controls_t *controls, const video_t *video, int music_volume);
/* DREAMCAST MAGIC (src/gallery.h): the extras model viewer, from the main menu only (never with a campaign in progress). Leaves the menu's PVR
 * set-up, every texture and model freed and the settings untouched; the current map may be another one (level_set_map). Returns 0. */
void ff_tp_swap_shoulder(void);   /* FIREFIGHT third person: the camera to the other shoulder (no button of its own yet: the chat wheel holds the free D-pad direction) */
int level_firefight(const controls_t *controls, const video_t *video, int music_volume, int side, int arena, ffr_table_t *record);   /* FIREFIGHT (firefight.h, firefight_waves.h): side = FF_SIDE_FLOOD / FF_SIDE_COVENANT; 0 the run ended, -1 it did not start */
const ff_bsp_arena_t *level_firefight_contract_arena(int contract);   /* OUTPOST M2: a contract's arena piece (a resident free-play row, else read from <map>/arenas.bin into a heap block), NULL none; level_firefight frees the block at its exit */
void level_firefight_contract_free(void);
int level_firefight_contract(const controls_t *controls, const video_t *video, int music_volume, unsigned contract, unsigned level, ffr_table_t *record);   /* OUTPOST M3: play chain contract 1..27 at MISSION DIFFICULTY level (FF_DIFF_*); docs/archive/outpost/OUTPOST_CHAIN_API.md */
unsigned level_firefight_sides(void);
int level_firefight_side_map(int side);   /* F-FF-DISC-PROMPT: the map whose disc START asks for when this disc cannot host the side (the disc level_firefight_sides numbers), -1 none */
unsigned level_firefight_arenas(int side);   /* the ARENA row's picks a side's host offers, one bit each (firefight.h FF_PICKS) */   /* the sides this disc can host, one bit each (FF_SIDE_*): the FIREFIGHT page's FIGHT row */
extern int level_gallery_dev;   /* 1 only in the gallery-only image (make gallery, main.c): ONI DATABASE then keeps its tuning tabs and readouts; 0 in the game */
int level_gallery(const controls_t *controls, const video_t *video, int *unlocks);   /* unlocks: menu_t.unlocks (MENU_UNLOCK_*), the viewer may set bits */
/* The viewer's gallery.pak handle after a disc swap (disc_swap calls it; the viewer itself closes the file when it exits, so it is only ever stale if a swap happens inside it). */
void gallery_reopen(void);
/* The credits roll (src/credits.h) from the main menu's CREDITS, never with a campaign in progress: sets up its own PVR, leaves the menu's again. */
void level_credits(const video_t *video, int music_volume);
void level_outpost_base(const uint8_t levels[6], unsigned armoury_pick);   /* OUTPOST O9: the base's six levels (HALOPOST base[]) and the ARMOURY pick for the next FIREFIGHT run (src/outpost_base.h) */
int level_outpost_range(const controls_t *controls, const video_t *video, int music_volume, int side, ffr_table_t *record);   /* OUTPOST O9: the SHOOTING RANGE practice run (no waves, no score, no record); -1 when it is not bought */
int level_outpost_intro(const video_t *video, int music_volume, const char tag[5], int female);   /* the OUTPOST opening (src/outpost_intro.h); the title music's stream must be alive (main.c keeps it for this) */
struct oi_doc;
void level_outpost_reader_tr(const struct oi_doc *doc);   /* #344: the same document translated (main.c, lang_story_load), NULL none: level_outpost_reader_doc shows it when the HUD atlas draws its letters */
int level_outpost_reader_doc(const video_t *video, const struct oi_doc *doc, const char tag[5], int female, int music_volume);   /* the same page for a document loaded from outpost_story.bin (src/outpost_story.h ost_load_doc): 1 when read to the end; the document stays valid until the call returns */
int level_outpost_reader(const video_t *video, unsigned doc, const char tag[5], int female, int music_volume);   /* a diary or mission report (outpost_reader.h): 1 when read to the end */
int level_outpost_mark_vi_available(void);   /* OUTPOST: 1 when gallery.pak carries the alternate player body (the Mark VI of a male player); the shown tier falls back to MARK V without it (outpost_armour.h oa_shown_tier) */
void level_set_outpost_player(int active, unsigned shown_tier, int female, const char tag[4], int swatch);   /* OUTPOST earned armour (outpost_armour.h): the player's body and armour swatch in the next FIREFIGHT load; active 0 = the campaign's rules */
void level_set_alt_arms(int unlocks);    /* an offline match: SETTINGS > MASTER CHIEF = HALO 2 sets the Halo 2 first-person arms only (level.c arms_rule), never the Chief's body */
void level_set_alt_chief(int unlocks);   /* SETTINGS > MASTER CHIEF: menu.unlocks; MENU_UNLOCK_H2_CHIEF and MENU_FLAG_ALT_CHIEF both set: the alternate model in place of the campaign Chief's (gallery.pak row ROW_ALT), from the next load */
void level_set_debug_info(int enabled);
/* CAMPAIGN_SECTIONS index (campaign.h) a new campaign begins at; 0 is the very beginning. Call before level_campaign(1, ...). */
void level_set_start_section(int section);
/* DEBUG > TOOLS > PLAY SCENE (F-THEATRE): the selected map's baked scene alone, no level, no campaign step, no save; back to the menu with no game in memory. */
int level_theatre(unsigned scene, unsigned difficulty, const controls_t *controls, const video_t *video, int music_volume);
/* Level select (map.h): the map the next new campaign loads. A different map drops the current game and every per-map table. */
void level_set_map(unsigned map);
/* Shared menu state and resident overlay renderer; callback runs in translucent list. */
void level_set_pause_menu(menu_t *menu, void (*draw)(const menu_t *, int, uint64_t));
void level_menu_rect(float x, float y, float w, float h, uint32_t color);
void level_menu_grad(float x, float y, float w, float h, uint32_t left, uint32_t right);   /* menu_widgets.h grad: a ramp left to right */
int level_campaign_active(void);
/* bitmaps.pak texture for the HUD (uploaded on first use), NULL when the bitmap is not resident. Original pixel size out. */
int level_dev_image_probe(void);   /* 1: /cd/devmode.bin starts with 'DEVM' (a dev image; main.c at boot) */
const pvr_poly_hdr_t *level_hud_flat(void);   /* untextured additive: the HUD meter pips */
const pvr_poly_hdr_t *level_hud_texture(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height);
int level_hud_size(uint32_t tag, unsigned data_index, unsigned *width, unsigned *height);   /* the bitmap entry's pixel size, no upload; 0 if absent */
const char *level_campaign_error(void);
/* The campaign save on the VMU: 1 and the map, difficulty and whether it is a won map when a loadable one exists, else 0. */
int level_save_peek(unsigned *map, unsigned *difficulty, int *won);
/* What the last write said ("" when none was made): shown on the title and campaign pages. */
const char *level_save_message(void);
/* Saves the game now (the checkpoint, as QUIT TO TITLE does) and says whether it reached the VMU: 1, and the quit that follows does not write again. 0: nothing
 * was written (no VMU, VMU full, write failed, nothing to save); level_save_message() says which. Used by XTREME in a running game (menu.h launch_level 8). */
int level_save_for_quit(void);

/* A disc prompt resets the filesystem: the in-play readers stop first (1: the texture reader
 * ran), and on B the texture reader starts again. */
int level_disc_readers_stop(void);
void level_disc_readers_resume(void);
#endif
