#ifndef DCE_MENU_H
#include "pvr_fx.h"   /* #303: PVR_FX_LIVE, the build switch (plain header) */
#if PVR_FX_LIVE
#define PVR_FX_ROW_ENUM , VROW_FX_BLOOM, VROW_FX_RAYS, VROW_FX_CURVE, VROW_FX_SHAFTS, VROW_FX_BOX, VROW_FX_EDGE, VROW_FX_COPIES, VROW_FX_HALO, VROW_FX_READ, VROW_FX_FOG_COLOUR, VROW_FX_FOG_DIST, VROW_FX_VIG_MESH, VROW_FX_MIP, VROW_NM_RANGE, VROW_NM_AREA, VROW_NM_FADE, VROW_NM_LOAD, VROW_NM_MULTI
#else
#define PVR_FX_ROW_ENUM
#endif
#define MENU_FOG_COLOUR_STEPS 6   /* #312 DEBUG > LENS FOG COLOUR / FOG DISTANCE (level.c dbg_fog_grey, dbg_fog_reach) */
#define MENU_FOG_DIST_STEPS 6
#if PVR_FX_LIVE
#define PVR_FX_TAB_ENUM VIDEO_TAB_SH4DER, VIDEO_TAB_LENS, VIDEO_TAB_NORMAL,
#else
#define PVR_FX_TAB_ENUM
#endif
#define DCE_MENU_H
#ifndef DCE_OPENCE
#define DCE_OPENCE 0 /* explicit MP_OPENCE image option; runtime choice also OFF */
#endif
#ifndef DCE_OPENCE_WORLD_PROBE
#define DCE_OPENCE_WORLD_PROBE 0 /* private PARITYTEST loader/presentation scope */
#endif
#ifndef SHADERS_TEST
#define SHADERS_TEST 0   /* make SHADERS_TEST=1: the test image's GRASS and SNOW rows and pass; release builds none of it until she rules on the look (EXECUTIVEACTIONS.md) */
#endif
#include "discog_player.h"
#include "firefight_record.h"
#include "firefight_bots.h"
#include "outpost.h"        /* OUTPOST_RELEASE */
#include "outpost_save.h"   /* the hub shows the save (HALOPOST) */
#include "outpost_train.h"  /* the FIELD OPS (VMU) report of the auto-check (ot_report_t) */
#include "outpost_share.h"  /* the FRIEND ID row and the IMPORT page (docs/archive/outpost/OUTPOST_SHARE_CODE.md; Halo: DCE DEPARTURE) */
#include "outpost_story.h"  /* ost_img_t: the briefing texts */
#include <stdint.h>

#include "controls.h"
#include "flashlight_tune.h"   /* F-FLASH-TUNE: the DEBUG > RENDER flashlight rows' tables */
#include "dce_mem.h"
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
#include "net_play.h"   /* MULTIPLAYER HOST / JOIN: what the net pages draw (menu_net_view_t) */
/* The net pages' view of the link and the session (src/net/menu_net.c menu_net_tick copies it from net_play once a frame), kept in menu_t so the page cache
 * (menu_cache.c, a memcmp of menu_t) redraws when it changes: the ping moves once a second at most. */
typedef struct {
    net_ind_t ind;                          /* the dot: NET_IND_*, NET_Q_*, ping ms */
    uint8_t status, trying, link, error;    /* NET_PLAY_*; the link being tried while connecting and the one up (NET_LINK_*); the NET_E_* that ended the last link (0 none) */
    uint8_t reason, lost, players, busy;    /* REJECT / BYE reason; CONNECTION LOST, kept until the next HOST / JOIN; plates present; a link to close (LEAVE asks) */
    uint8_t checking, data_error, verified, can_start; /* last byte reuses padding; start requires both verified READY */
    uint16_t port;                          /* this console's port, once up */
    uint8_t pub_state, starts_in;           /* PA_* (src/net/pubaddr.h): the typed-direct HOST page's ADDRESS row; C7: native lobby "Game starts in n" (0 none); in the port's padding */
    uint32_t ip;                            /* this console's address, once up: a LOCAL (LAN) host only, 0 for a listed or typed-direct host */
    uint32_t pub_ip;                        /* F-MP-PUBADDR: the PUBLIC address (a << 24 | ...), HEAD-TO-HEAD (IP) host only, 0 = none; never a private range (pubaddr_shown) */
    net_match_t match;                      /* JOIN: the host's setup from WELCOME */
    net_play_slot_t slots[NET_MAX_HUMANS];
    uint8_t capacity, vehicles;       /* humans this lobby takes (net_limits.h); this match has vehicles */
    uint8_t ether;                    /* 0 BBA, 1 LAN adapter, 2 W5500 (net_link_ether): the link word on the connection line */
    uint8_t w5500;                    /* the Ethernet found is a W5500 (net_link_w5500): the PLAYERS row stops at 8 */
    uint8_t round_room;               /* host: this room came back from a match with its guests (CHANGE GAME row) */
    uint8_t held;                     /* F-NET-CONNECT-FIRST: the MULTIPLAYER menus hold an UP (or dialling) link with no session on it: B on the hub disconnects at once, CROSSPLAY stays free */
} menu_net_view_t;
/* A PC host's roster past two players (crossplay broadband, up to MENU_XP_ROSTER_MAX = OPENCE_XP_PLAYERS, 16): names, Team Slayer teams (0 red / 1 blue), yours. Kept by
 * menu_net.c beside the view (whose size is fixed); src/menu_xp_lobby.h places it. players 0: the two plates as ever. capacity: the slots of the game being joined as the
 * list gave them (0: not joined from the list): past the tested 8 the JOIN page says the match is experimental. */
#if defined(MP_LARGE_MATCH) && MP_LARGE_MATCH
#define MENU_XP_ROSTER_MAX 32
typedef uint32_t menu_xp_mask_t;
#else
#define MENU_XP_ROSTER_MAX 16
typedef uint16_t menu_xp_mask_t;
#endif
typedef struct menu_xp_roster {
    uint8_t players, teams, you, revision;
    uint8_t capacity;
    uint8_t time_limit;   /* C5: the host's time limit in minutes (variant_options.time_limit, 0 none, 1..120); in the padding before dreamcast */
    /* bit i: roster player i is a Dreamcast console (src/xp_name.h): "DC" after the name */
    menu_xp_mask_t dreamcast;
    uint8_t team[MENU_XP_ROSTER_MAX];
    uint8_t colour[MENU_XP_ROSTER_MAX];   /* each player's armour colour as the host's record says it (network_player primary_color_index, record byte 24): 0..17 a CUSTOMISE row, XP_COLOUR_NONE past it; the lobby draws the FFA card's 3 px edge in it (F-LOBBY16) */
    char name[MENU_XP_ROSTER_MAX][NET_NAME_LEN + 1];
} menu_xp_roster_t;
#define XP_COLOUR_NONE 255u
#define MENU_MP_JOIN_ADDR 12     /* JOIN: 4 octets x 3 digits ("192.168.001.020") */
#define MENU_MP_JOIN_PORT 5      /* the port: 5 fixed digits ("05150") */
#define MENU_MP_JOIN_DIGITS (MENU_MP_JOIN_ADDR + MENU_MP_JOIN_PORT)
#endif
typedef enum { PAGE_TITLE, PAGE_MAIN, PAGE_CAMPAIGN, PAGE_CAMPAIGN_START, PAGE_SETTINGS,
               PAGE_CONTROLS, PAGE_GUIDE, PAGE_VIDEO, PAGE_PAUSE, PAGE_REMAP,
               PAGE_HELP, PAGE_DEFAULTS_CONFIRM, PAGE_VMU, PAGE_WIDE_TEST,
               PAGE_THEME_ASK, PAGE_EXPERIENCE, PAGE_SCHEME_ASK, PAGE_SCHEME_WARN, PAGE_FIREFIGHT, PAGE_FF_SCORES, PAGE_DISCOG, PAGE_RECORDINGS, PAGE_FF_CODEX, PAGE_OUTPOST, PAGE_OP_PROFILE, PAGE_OP_INTERESTS, PAGE_OP_ROSTER, PAGE_OP_ARMOUR_UP, PAGE_OP_BASE, PAGE_OP_CODEX, PAGE_OP_TALK, PAGE_OP_REWARD, PAGE_OP_STORY, PAGE_OP_CONTRACTS, PAGE_OP_BRIEFING, PAGE_OP_IMPORT, PAGE_OP_FIELDOPS, PAGE_OP_ROSTER_NOTE, PAGE_OP_SQUAD_ASK, PAGE_AUDIO, PAGE_CONSOLE, PAGE_DEBUG } menu_page_t;   /* PAGE_OP_FIELDOPS (docs/archive/feature/VMU_MINIGAME.md): the FIELD OPS (VMU) report of the auto-check; B and A go back to the hub */   /* PAGE_OUTPOST (OUTPOST_RELEASE): the hub opened by the main OUTPOST row: STORY, ROSTER, BASE, FIREFIGHT, CODEX, PROFILE */   /* the two last: the first start's control scheme question and the DUAL STICK adapter warning */   /* PAGE_HELP: the scripted player help screen (display_scenario_help) */
enum { INPUT_UP=1, INPUT_DOWN=2, INPUT_LEFT=4, INPUT_RIGHT=8,
       INPUT_ACCEPT=16, INPUT_BACK=32,
       INPUT_TAB_PREV=64, INPUT_TAB_NEXT=128,   /* the L and R triggers (PAGE_VIDEO's tabs) */
       INPUT_DEFAULT=256 };   /* Y (keyboard D): REMAP puts the highlighted slot back (#516) */
typedef enum { MENU_SILENT=-1, MENU_MOVE, MENU_ACCEPT, MENU_BACK } menu_sound_t;
/* Gameplay input options (CONTROLS page), read by the level viewer. */
#define MENU_MP_NAME_LEN 8   /* UI-09 CUSTOMISE NAME (mp_name); in both ELFs: the campaign's settings save keeps it */
#define MENU_XPLAY_FIND 0x10u   /* UI-13 menu_t mp_crossplay: the HALOCFG byte 327 bits, both ELFs */
#define MENU_XPLAY_LAN 0x20u       /* LOCAL (LAN) CROSSPLAY PC */
#define MENU_XPLAY_LAN_XBOX 0x40u  /* bit 6: stored by upstream's XBOX value (its probe is left out here); kept in the save, read as NONE */
#define MENU_XPLAY_SAVED (MENU_XPLAY_FIND | MENU_XPLAY_LAN | MENU_XPLAY_LAN_XBOX)
enum { MENU_POP_LOAD, MENU_POP_HOP, MENU_POP_JOIN, MENU_POP_NET, MENU_POP_HOST, MENU_POP_LOST, MENU_POP_CONNECTING, MENU_POP_DISC };   /* CONNECTING (F-NET-STARTING-REFUSAL): the held link is dialling; its title is the existing CONNECTING word, the kind stays a MULTIPLAYER pop-up (>= MENU_POP_JOIN) */   /* menu_t load_error_back: COULD NOT LOAD LEVEL, the hop (no title), CANNOT JOIN, NO NETWORK, CANNOT HOST, CONNECTION LOST */
typedef struct {
    int scheme;       /* SCHEME_* (controls.h): classic (stick moves), southpaw (stick looks), dual stick, keyboard + mouse */
    int invert_y;     /* push up to look down */
    int look_sens;    /* 1..10, 5 = default turn rates */
    int second_stick; /* #442 STICK2_AUTO / ON / OFF (controls.h): whether the pad has a second stick; saved in byte 366 bits 2-3 (settings.h) */
    controls_map_t maps[CONTROLS_SCHEMES];   /* the bindings of every scheme, remapped on the REMAP page */
    int rod_on;           /* FISHING ROD (EXP): 0 OFF (default: #351, the rod plays its thumb stick and buttons), 1 ON (controls_rod_apply) */
    int rod_level;        /* LEVEL ROD was pressed: rod_rest holds the level, else the automatic one (controls_rod_step) */
    int8_t rod_rest[3];   /* the rod's low-passed vector held level, counts (X, Y, Z) */
} controls_t;
enum { CROW_SCHEME, CROW_SECOND_STICK, CROW_LOOK_SPEED, CROW_INVERT, CROW_RUMBLE, CROW_HEARTBEAT, CROW_REMAP, CROW_GUIDE, CROW_DEFAULTS, CROW_ROD, CONTROLS_ROWS };   /* SETTINGS > CONTROLS; WEAPON SHAKE (#173) moved to VIDEO > EFFECTS (#197) */
#define REMAP_ROWS (ACT_COUNT + 1)   /* the action rows (KEYBOARD + MOUSE, DUAL STICK) or the button rows (CLASSIC, SOUTHPAW, #516: menu_remap_buttons), then "restore this scheme" */
#define REMAP_BUTTONS 18             /* #516: the pad inputs a button row can be: the ten buttons, then the two sticks' directions */
/* The pad schemes' REMAP page (CLASSIC, SOUTHPAW, DUAL STICK) is one row per pad input with a
   TAP and a HOLD slot; the keyboard and mouse schemes keep one row per action. */
static inline int menu_remap_by_button(int scheme) {
    return scheme == SCHEME_CLASSIC || scheme == SCHEME_FACE_MOVE || scheme == SCHEME_DUAL_STICK;
}
/* The pad input (IN_PAD + ...) of button row r (0 .. REMAP_BUTTONS - 1): the D-pad, the triggers, the face buttons, the stick. */
unsigned menu_remap_button_input(int row);
/* The actions a slot can take, in the order LEFT / RIGHT steps through them: 0 is none, then each action the slot allows (a HOLD has no fire, zoom, move or look). Returns the count; out holds -1 / ACT_*. */
int menu_remap_choices(int hold, int *out);

/* Video options (VIDEO page), read by the menu scene, intro and level viewer. */
typedef struct {
    int widescreen;   /* SCREEN SHAPE (VIDEO_SHAPE_*): the TV's shape; the frame is squeezed to it by video_xsq() and the user stretches the picture on the TV (HALOCFG v32; before it 0 off, 1 on = 16:9) */
    int res_index;    /* index into video_res_width[]: the video mode in levels and cutscenes (VIDEO_RES_WIDE: 768x480, main menu only, see video_wide_fix) */
    int hud_margin;   /* 0..3: how far the HUD keeps from the screen edges (a TV overscans, the HUD is anchored to the corners) */
    int hud_size;     /* HUD SIZE 0..2: 100 / 125 / 150 % (hud_layout.h hud_size_of); the player's, never a preset's */
    int crt_filter;   /* FILTER (#155): VIDEO_CRT_OFF / VIDEO_CRT_FLAT / VIDEO_CRT_TV / VIDEO_CRT_GRAMPA (#199). Not a QUALITY knob (no preset sets it). HALOCFG byte 343 (optional; a save without it: OFF) */
    /* Dreamcast performance options (VIDEO and VIDEO MORE pages), not in OpenCE; every default is the behaviour before them.
     * level.c video_apply_options reads them at level start and on every resume. */
    int draw_distance;    /* index into video_draw_scale[]: gameplay far clip and object ranges */
    int object_detail;    /* the OBJECT DETAIL menu index (HALOCFG v39): 0 DYNAMIC, 1 performance, 2 balanced, 3 fidelity, 4 xtreme. The engine tier (impostor.c
                           * impostor_detail_levels, model_tier.h, 0..3) is video_object_tier(); DYNAMIC = the balanced tier + level.c FRAME FAR */
    int particles;        /* index into video_particle_cap[]: fx.c particle pool and scorch quality */
    int flash_objects;    /* the flashlight lights actors and scenery too (off: the world only) */
    int detail_distance;  /* index into video_detail_distance[]: detail map range, 0 = off */
    int bump_distance;    /* F-BUMP-REMOVE: the HALOCFG byte (VIDEO_MORE_AT + 5), index into video_bump_distance[]. No menu row and not part of a preset match (a saved value never reads CUSTOM); QUALITY writes it. ONLY the a10 monitors screen (F82, frozen) reads it: the only live bump left (level.c bump_far) */
    int object_distance;  /* index into video_object_distance[]: how far props, vehicles and allied / neutral bipeds draw (level.c object_reach), last entry = the far clip */
    int far_props;        /* FAR PROPS (2026-10-29, Halo: DCE DEPARTURE): 0 OFF, 1 ON. The XFAR far-far trees (2-card crosses) and rocks past OBJECT DISTANCE (level.c xfar_on); OFF loads no xfar paks and
                           * trees and rocks fade out at the object distance. Campaign only: OUTPOST / FIREFIGHT always run XFAR. HALOCFG v40: byte 319 bit 1 (a v39 or older save: ON). Every preset ON (video_presets) */
    /* reflections per target, VIDEO_REFL_* each: environment = walls, floors, pipes (BASIC / MEDIUM the chrome matcap pass, FULL the real reflection
     * pass); vehicles (BASIC the one you ride, MEDIUM those within the reflection distance, FULL all); armour = CHARACTER SHINE (BASIC the Chief's visor and 343 Guilty Spark, MEDIUM a finer
     * visor and the enemies' chrome, FULL the finest visor; the Chief's armour glint is always on, F85). The name 'armour' is the stored setting's, level.c video_apply_options. */
    int reflection_environment, reflection_vehicles, reflection_armour;
    int object_lighting;  /* VIDEO_LIGHTING_*: models lit from the lightmap under them (OpenCE) or by the old fixed sun */
    int object_shadows;   /* index into video_shadow_cap[]: how many objects cast a shadow, 0 = off */
    int reflection_distance;   /* index into video_reflection_distance[]: how far the world (environment) reflection pass draws */
    int anti_aliasing;    /* VIDEO_AA_*: OpenCE port display.anti_aliasing; kept in the layout only: ANTI-ALIASING 2X removed (2026-12-05),
                           * every preset, sanitize and HALOCFG byte 15 give OFF, video_aa_on is 0 */
    int campaign_fov;     /* Horizontal degrees, 40..90. Campaign gameplay only; HALOCFG byte 324. */
    int frame_rate;       /* FRAME RATE (VIDEO_FPS_*): 0 = 30 CAP (the default, OpenCE's rate), 1 = UNCAPPED. Not a QUALITY knob (no preset sets it). HALOCFG v34: byte 319 bit 7. level.c video_apply_options -> frame_pace.h */
#if SHADERS_TEST
    int shader_force_detail, shader_detail_fade;   /* FORCE DETAIL, DETAIL FADE (F-DYNAMIC-RECOVERY): this session only, no save byte */
#endif
    int texture_filter;   /* TEXTURE FILTER (VIDEO_TF_*, 2026-11-27; the old MIP BIAS field): OFF point samples the world and the models (mip bias 1.00); BILINEAR is the filter and the 0.75 mip D-adjust
                           * every image has had since 2026-11-02 (release 0.5.5); FAKE AF (the default) keeps 0.75 on the models and gives each world chunk a bias by its slope to the eye (sh4der_fakeaf.h
                           * faf_bias_code, level.c tf_chunk_code): never under 0.75 facing, sharper at a grazing angle. FAKE AF in all four presets. HALOCFG byte 370 (bit 7 = written), live (level.c video_apply_options,
                           * the pause menu's resume); an older save reads byte 327 bit 3 (1.00) as BILINEAR, else FAKE AF. VIDEO_TF_PLAIN: the gallery's own value, no row, never saved */
    int age;              /* AGE 0..99 (0 = OFF; 2026-10-22, "the DOA2 age slider"): a GENERAL intensity setting, stored in its own byte (HALOCFG v38); today it drives
                           * CHEST MOTION (secondary_motion.h age_to_chest, level.c jig_prepare). Default 30. Not a QUALITY knob: no preset sets it and changing it never reads CUSTOM */
    int vehicle_particles;   /* VEHICLE PARTICLES (Halo: DCE DEPARTURE, 2026-10-25): index into video_vehicle_particle_pct[], the share of OpenCE's particles the vehicles' effects make (tyre dust and spray, damage smoke
                              * and fire, exhaust, the wreck's flames: src/vehicle_fx_density.h).
                              * QUALITY: Performance 50 %, Balanced 70 %, Fidelity 80 %. Stored in
                              * HALOCFG byte 319 bits 3-6 (index + 1, 0 = never
                              * stored: an older save takes its preset's, else 100 %), no version step. VIDEO_VEH_ANY is the wildcard settings_unpack uses while it migrates an old save (never a value the menu holds) */
    int cutscene_detail;  /* CUTSCENE DETAIL (2026-10-28), 0 low .. 3 super high (MODEL_TIER_*): the hero geometry (Chief, Cortana, Johnson, first person hands excluded) and the character pak of a baked cutscene.
                           * Performance and Balanced Medium, Fidelity High. Gameplay characters:
                           * Low at Performance and Balanced (level.c play_tier). Byte 323 bits 5-7
                           * (value + 1; 0 = never stored:
                           * settings_unpack takes OBJECT DETAIL's value or the preset). VIDEO_CUT_ANY is the wildcard of the migration (never held by the menu) */
    int armour_detail;    /* the Chief's detail map (OpenCE soso detail on his armour, level.c draw_hero_detail; the first person hands never draw it in play, F-FP-ARMS-NO-DETAIL); QUALITY: Performance
                           * off, Balanced and up on (2026-10-21); no menu row since 2026-12-07, the preset sets it */
    /* DEBUG (dev images only, menu_dev_image; 2026-10-27): settings byte 322 bits 0-2, default OFF, cleared in a release image (menu_sanitize).
     * debug_ship_cards: DISABLE VEHICLE CARDS (no enemy ship far card; a ship too small for its LOD draws its far mesh); debug_all_cards: DISABLE ALL CARDS (no
     * impostor card of any kind); debug_upfails: UPFAILS (every upload / load failure listed on screen and on the serial log). The cards take effect at the next load. */
    int debug_ship_cards, debug_all_cards, debug_upfails;
    int skull_party;    /* SKULLS tab, GRUNT BIRTHDAY PARTY (GitHub #33, 2026-11-06): a dev-image override that acts as if the Grunt Birthday Party skull were ON (headshot confetti and the
                         * party fanfare). Session only: HALOCFG byte 327 bit 7 is RETIRED (never written, ignored on read); the campaign only (never a match, FIREFIGHT or a cutscene), level.c skull_party_on */
    int skull_all;      /* SKULLS tab, ALL SKULLS (#473 F-SKULLBASHER, dev images only): every shipped skull's effect ON at once, the Boom skull in hand at each campaign start and the skull grenade ready (level.c skull_all_on); session only, never saved (settings.c); it touches no profile mask, so achievements and finds stay ON (maintainers wants to test them) */
    int debug_serial;   /* SERIAL LOG: flips the image's QUIET / FULL default (serial_tier.h), this session only (settings.c never saves it) */
    /* the rest of the DEBUG, COMPARE and TOOLS tabs (dev images only): MENU_DBG_* bits (settings bytes 322 bits 5-7 and 323), debug_ladder FORCE RAM LADDER 0 OFF,
     * 1 L1, 2 L1+L2, 3 L1+L2+L4 (byte 322 bits 3-4) */
    unsigned debug_bits;
    int debug_ladder;
    int eye_adapt;        /* (last: the fields before it keep their offsets) EYE ADAPT (#218, her idea 2026-11-09; REMOVED from the menu, 2026-11-20: always 0, an old save's bits are not read; Halo: DCE DEPARTURE, campaign play only, level.c expo_draw / src/eye_light.h): 1 ON, 0 OFF. A player row, OFF in every preset (2026-11-20; was Gouache's Performance OFF, Balanced and up ON).
                           * HALOCFG byte 344 bit 2 = stored, bit 3 = ON (no version step; a save without bit 2 takes its preset's: VIDEO_EYE_ANY while settings_unpack migrates) */
    int8_t flash_tune[FLT_ROWS];   /* (last) F-FLASH-TUNE: the DEBUG > RENDER flashlight rows (dev images only), a step from each row's default (flashlight_tune.h; 0 = the release look). This session only: settings.c neither saves
                                    * nor loads it, no preset sets it, a release image keeps it 0 (menu_sanitize) */
    int8_t look_diag;     /* (last) #266 b3 DEBUG > TOOLS LOOK DIAGONAL (dev images only): a step from AIM_LOOK_DIAG_K, -2 .. 2 = 0 / 25 / 50 / 75 / 100 %. This session only:
                           * settings.c neither saves nor loads it, no preset sets it, a release image keeps it 0 (menu_sanitize) */
    uint8_t detail_depth;   /* (last) #460 DEBUG > TOOLS DETAIL DEPTH (dev images only): 0 NORMAL, 1 SAME Z, 2 x4, 3 x16, 4 ALWAYS (level.c detail_depth_layer). This session only, as LOOK DIAGONAL */
    int8_t grade_brightness, grade_contrast;   /* (last) VIDEO BRIGHTNESS / CONTRAST (video_grade.h): a step from neutral, -10 .. 10 (0 = the plain picture, so a zeroed video_t is neutral), shown as 0 .. 100, 50 = normal; defaults 50 / 60 (menu.c video_defaults, video_grade.h). Not a QUALITY knob:
                            * no preset sets it and changing it never reads CUSTOM. HALOCFG bytes 361-362 (step + 10, optional, no version step; a save without them: neutral). Both ELFs; level.c video_grade_draw */
#if PVR_FX_SUBSET
    int8_t fx_bloom_on, fx_rays_on;   /* (last) 2026-11-12: EFFECTS BLOOM / GODRAYS On / Off, QUALITY knobs (OFF on Performance; -1 = a save without them takes the preset's, settings_unpack). The strengths below are the debug values behind them */
    uint8_t fx_bloom, fx_rays, fx_curve, fx_shafts;
    uint8_t fx_box, fx_edge, fx_copies, fx_halo, fx_read;   /* (last) #132 DEBUG > SH4DER BOX (0 OFF, 1..15 = size 0.30..1.00), RAY COPIES and GLOW PASSES (stored inverted: 0 = the old 6 copies / 3 passes, so a zeroed video_t keeps the old picture); this session only */
    int8_t fx_normal, fx_diffraction;   /* (last, 2026-11-20) EFFECTS NORMAL MAPS (the torch bump pass, F-TORCH-BUMP-B40: b40 only) and DIFFRACTION (the SH4FTS pass 0.65, only with GODRAYS): 1 ON, 0 OFF, VIDEO_EYE_ANY = a save without the bits takes the preset's. HALOCFG byte 363 bits 4-5 */
    uint8_t fx_vig, fx_grain;   /* CAMERA VIGNETTE / GRAIN: player rows, both ON by default (VIGNETTE #333, GRAIN 2026-11-15), held OFF on Performance (#311), HALOCFG byte 363 */
#endif
#if PVR_FX_LIVE
    uint8_t fx_fog_colour, fx_fog_dist;   /* (last) #312 DEBUG > LENS FOG COLOUR (0 DEFAULT, 1 TAG, 2 BLACK, 3..5 GREY 12 / 25 / 50 %) and FOG DISTANCE (0 = 90 % of the far clip, then 100, 80, 70, 60, 50 %): dev images, this session only */
                         /* (last) #303 DEBUG > SH4DER BLOOM / RAYS / CURVE (dev images only): a step each (pvr_fx.h SH4DER_FX_*_STEPS, 0 = OFF, CURVE 0 = STRAIGHT). This session only:
                           * settings.c neither saves nor loads them, no preset sets them, a release image keeps them 0 (menu_sanitize): the release picture is byte-identical */
#endif
} video_t;
/* Debug bits. Bits above MENU_DBG_ALL are never saved or loaded by settings.c: every boot
 * starts with them OFF. GOD, FREEZE, VIS_OFF, LIFT_OFF, PERCEPTION, BOULDER_HULLS, REJECT_OFF
 * and KEEP_ON are this session only (settings.c). */
enum {
    MENU_DBG_MEMLOG = 1u,
    MENU_DBG_LOGSCREEN = 2u,
    MENU_DBG_KEEPNAMES = 4u,
    MENU_DBG_HIDE_OFF = 8u,
    MENU_DBG_QUADS_OFF = 16u,
    MENU_DBG_ROCKS_OFF = 32u,
    MENU_DBG_BALANCED_OFF = 64u,
    MENU_DBG_SPHERE_OFF = 128u,
    MENU_DBG_GOD = 256u,
    MENU_DBG_FREEZE = 512u,
    MENU_DBG_VIS_OFF = 1024u,
    MENU_DBG_LIFT_OFF = 2048u,
    MENU_DBG_PERCEPTION = 4096u,
    MENU_DBG_BOULDER_HULLS = 8192u,
    MENU_DBG_REJECT_OFF = 16384u,
    MENU_DBG_KEEP_ON = 32768u,
    MENU_DBG_ALL = 65535u,
    MENU_DBG_GRENADE_FLEE = 65536u,   /* now GRENADE PROBE: the mover's walk test */
    MENU_DBG_DETOUR_MEMO = 131072u,
    MENU_DBG_AI_UNREACHABLE = 262144u,
    MENU_DBG_AI_SWARM = 524288u,
    MENU_DBG_AI_DETOUR_BUDGET = 1048576u,
    MENU_DBG_AI_SKIP_ASYNC = 2097152u,
    MENU_DBG_BSP_CHUNKS = 4194304u,
    MENU_DBG_AI_FAST_COLL = 8388608u,   /* set = AI FAST COLL OFF (default ON, 2026-12-05) */
    MENU_DBG_AI_HENS_EYES = 16777216u,   /* set = AI HENS EYES OFF (default ON, 2026-12-07) */
    MENU_DBG_TORCH_INT_OFF = 33554432u,   /* set = TORCH INTENSITY OFF (default ON, 2026-12-13) */
};
/* MULTIPLAYER (2026-11-05: every debug enhancement and cheat is OFF in a match, a match shows debug INFORMATION only). INFO = the bits that only show or log:
 * MEMLOG, LOGSCREEN, KEEPNAMES (with DEBUG INFO, SERIAL LOG and UPFAILS, which are not bits). CHEAT = every other bit: they change what is drawn, simulated or given (HIDE_OFF, QUADS_OFF,
 * ROCKS_OFF, BALANCED_OFF, SPHERE_OFF, GOD, FREEZE, VIS_OFF, LIFT_OFF, PERCEPTION, BOULDER_HULLS, REJECT_OFF, KEEP_ON), and with them the cards, FORCE RAM LADDER, TELEPORT and GIVE.
 * level.c video_apply_options masks the CHEAT bits when mp_mode is set; menu_dbg_row_locked greys their rows in the MP ELF. */
#define MENU_DBG_INFO (MENU_DBG_MEMLOG | MENU_DBG_LOGSCREEN | MENU_DBG_KEEPNAMES)
#define MENU_DBG_CHEAT (MENU_DBG_ALL & ~MENU_DBG_INFO)
/* #331 (Lead's executive call A, 2026-11-15): the bits that only change what is DRAWN (TREES = cross-quads, FAR ROCKS, BALANCED RULE, SPHERE CAP, VIS = the baked chunk culling) do not
 * lock the profile: QUADS / ROCKS / BALANCED / SPHERE are saved in HALOCFG, so one old compare toggle hid every skull on every boot with no prompt (b13 log: cheat 1 src 1,
 * no pickup). LOCKS = the bits that change play (HIDE = the AI awake range, GOD, FREEZE, LIFT, PERCEPTION, BOULDER HULLS, REJECT, KEEP); the MULTIPLAYER mask is still CHEAT. */
#define MENU_DBG_LOOK (MENU_DBG_QUADS_OFF | MENU_DBG_ROCKS_OFF | MENU_DBG_BALANCED_OFF | MENU_DBG_SPHERE_OFF | MENU_DBG_VIS_OFF)
#define MENU_DBG_LOCKS (MENU_DBG_CHEAT & ~MENU_DBG_LOOK)
#define MENU_DBG_LADDER_STEPS 4
/* TOOLS > TELEPORT TO CLUSTER (dev images): level.c gives the BSP's cluster count (menu_debug_clusters, 0 outside a level); the row's LEFT / RIGHT picks
 * menu_debug_pick, A asks for it (menu_debug_teleport, level.c moves the player there on the next gameplay frame and sets it back to -1). Not saved. */
extern int menu_debug_clusters, menu_debug_pick, menu_debug_teleport;
/* #293 DEBUG > COMPARE > CARVE START / CARVE END (dev images, 2026-11-11: "a debug slider to decide the ranges"): the baked light up to which the flashlight's dark
 * surround is full, and from which there is none, in steps of 0.05 (START 0.00 .. 0.60, END 0.20 .. 1.00). Not saved; the defaults are the release values
 * (SH4DER_TORCH_DARK_LO / _HI). level.c writes the light where the player stands and the surround's share for the rows' notes. */
#define MENU_CARVE_START_STEPS 13
#define MENU_CARVE_END_STEPS 17
#define MENU_CARVE_START_DEFAULT 6   /* 0.30 */
#define MENU_CARVE_END_DEFAULT 12    /* 0.80 */
extern int menu_carve_start, menu_carve_end;
extern int menu_mip_debug;   /* #512 DEBUG > MIP TEST: 0 GAME (the release), 1 SHARP 0.50, 2 SHARPEST 0.25, 3 SOFT 1.00; dev images, never saved */
#define MENU_MIP_DEBUG_STEPS 4
extern int menu_carve_lum_pct, menu_carve_share_pct;
#define MENU_NM_MULTI_DEFAULT 1   /* BEST 2 (2026-12-02: adaptive, default 2 passes, max 3; was BEST 4, 2026-11-30): what the NORMAL MAPS row ON runs in every image, level.c torch_c_on; the debug row's start */
#if PVR_FX_LIVE
/* F-NM-DEBUG-ROWS (2026-11-22, the torch walk demo's rows for the game's bump pass; dev tier PVR_FX_LIVE only, a release image has none of it): DEBUG > BUMP. Every value is this session only (never
 * saved, back to the release value at a release image's settings read), the defaults ARE the release behaviour. RANGE: how far the torch's bump reaches, 3 / 5 / 8 / 12 / 20 m or 100 % (no distance cut, no fade, the
 * cell, node and list budgets lifted threefold: level.c NM_ALL_BUDGET_X); AREA: the cone about the view axis, 75 .. 150 % of the torch's 31 degree edge; FADE: how much of that cone stays full (50 / 65 / 80 %);
 * LOAD reads last frame's cells, passes and list units. level.c writes the read-outs. AZIMUTH / MATERIAL / FLIP / CLEAR went with the grey-term passes (2026-11-23: one dot3 pass, "Bump"). */
#define MENU_NM_RANGE_STEPS 6
#define MENU_NM_RANGE_DEFAULT 1   /* 5 m */
#define MENU_NM_RANGE_ALL 5       /* 100 % */
#define MENU_NM_AREA_STEPS 4
#define MENU_NM_AREA_DEFAULT 0    /* 75 % (her "80 / 50", read as AREA 75 %, FADE 50 %, 2026-11-23: a dev row, trivial to change) */
#define MENU_NM_FADE_STEPS 3
#define MENU_NM_FADE_DEFAULT 0    /* 50 % */
extern int menu_nm_range, menu_nm_area, menu_nm_fade;
#if TORCH_C_DEBUG
#define MENU_NM_MULTI_STEPS 2     /* OFF (the b26 dot3 pass), BEST 2 (2026-12-03: BEST 3 gone, "no need for 3"; 8 PASSES, BEST 4 and FIXED went 2026-12-02) */
extern int menu_nm_multi;   /* F-TORCH-C-DEBUG: DEBUG > NORMAL > NORMAL MAP PASSES 0..1, session only, read by level.c at the next level load (a PARITYTEST image only) */
#endif
extern unsigned menu_nm_cells, menu_nm_cells_max, menu_nm_nodes, menu_nm_nodes_max, menu_nm_units, menu_nm_units_max;   /* last frame, and this level's caps */
static inline float menu_nm_range_m(int i) { static const float m[MENU_NM_RANGE_STEPS] = { 3.0f, 5.0f, 8.0f, 12.0f, 20.0f, 0.0f }; return m[i >= 0 && i < MENU_NM_RANGE_STEPS ? i : MENU_NM_RANGE_DEFAULT]; }
static inline float menu_nm_area_pct(int i) { static const float p[MENU_NM_AREA_STEPS] = { 75.0f, 100.0f, 125.0f, 150.0f }; return p[i >= 0 && i < MENU_NM_AREA_STEPS ? i : MENU_NM_AREA_DEFAULT]; }
static inline float menu_nm_fade_pct(int i) { static const float p[MENU_NM_FADE_STEPS] = { 50.0f, 65.0f, 80.0f }; return p[i >= 0 && i < MENU_NM_FADE_STEPS ? i : MENU_NM_FADE_DEFAULT]; }
#endif
static inline float menu_carve_start_value(void) { return (float)menu_carve_start * 0.05f; }
static inline float menu_carve_end_value(void) { return 0.20f + (float)menu_carve_end * 0.05f; }
/* #265 DEBUG > INFO > FAR ENEMY CAP / ENEMY FADE START (dev images, 2026-11-15: "debug test sliders instead of a fixed cap"): the most idle enemies the distance
 * fade draws (OFF, 4 .. 32, the furthest dropped first; a fighting enemy never counts) and where it starts (55 / 68 / 80 / 100 wu). Not saved; the defaults are the release
 * rule (OFF, ENEMY_FADE_WU 80): an untouched row changes nothing. level.c actor_veil_frame. */
#define MENU_ENEMY_CAP_STEPS 6
#define MENU_ENEMY_FADE_STEPS 4
#define MENU_ENEMY_FADE_DEFAULT 2   /* 80 wu */
extern int menu_enemy_cap, menu_enemy_fade;
/* #441 DEBUG > AI > AI MOVE HZ (dev images, 2026-11-18): the steps a second the campaign AI walks, 1 .. 30, 30 = every tick (OpenCE, the default and the release value). Stored as the Hz minus one so the
 * default is the last step; not saved; level.c actor_veil_frame turns it into gameplay_set_move_groups (round(30 / Hz)) each frame, so a change acts at once. */
#define MENU_AI_HZ_STEPS 31   /* 1 to 30 Hz (the #441 probe), then TIERS (F-AI-RATE-TIER): the enemy walk by range, NEAR 30 / FAR 20 / SUPER FAR 10 Hz */
#define MENU_AI_HZ_DEFAULT_IDX 30   /* TIERS: the release rule; 30 Hz = every enemy every tick, OpenCE */
extern int menu_ai_move_hz;
static inline int menu_ai_move_hz_tiers(void) { return menu_ai_move_hz < 0 || menu_ai_move_hz >= MENU_AI_HZ_STEPS - 1; }
static inline int menu_ai_move_hz_value(void) { return menu_ai_move_hz >= 0 && menu_ai_move_hz < MENU_AI_HZ_STEPS - 1 ? menu_ai_move_hz + 1 : MENU_AI_HZ_STEPS - 1; }   /* the probe's Hz; 30 under TIERS */
static inline int menu_enemy_cap_value(void) {   /* 0: no cap */
    static const unsigned char n[MENU_ENEMY_CAP_STEPS] = { 0, 4, 8, 12, 16, 32 };
    return n[menu_enemy_cap >= 0 && menu_enemy_cap < MENU_ENEMY_CAP_STEPS ? menu_enemy_cap : 0];
}
static inline float menu_enemy_fade_wu(void) {
    static const float wu[MENU_ENEMY_FADE_STEPS] = { 55.0f, 68.0f, 80.0f, 100.0f };
    return wu[menu_enemy_fade >= 0 && menu_enemy_fade < MENU_ENEMY_FADE_STEPS ? menu_enemy_fade : MENU_ENEMY_FADE_DEFAULT];
}
extern int menu_theatre_pick;   /* TOOLS > PLAY SCENE: theatre_scenes row (launch_level 15). Not saved. */
/* DEBUG TOOLS > GIVE OVER SHIELD / GIVE CAMO (dev images): A sets a bit here, level.c gives the item to the player on the next gameplay frame and clears it.
 * Session only, never saved, 0 on every BSP load. */
#define MENU_GIVE_SHIELD 1u
#define MENU_GIVE_CAMO 2u
extern unsigned menu_debug_give;
extern int menu_match_fx_off;   /* level.c: 1 while a FIREFIGHT run is loaded (always true in the MP ELF, menu_fx_row_forced); campaign 0 */
#define VIDEO_MATCH_RUNNING(m) ((m)->campaign_active ? 2 : 0)   /* video_preset_match's ignore_res: 2 in a running game = also skip the rows that need a load (menu_pause_locked); 1 (settings.c) = the resolution only */
int menu_fx_row_forced(int row);   /* #354: 1 for a VIDEO row a match / FIREFIGHT ignores (PARTICLES, VEHICLE PARTICLES, WATER RIPPLES, FILTER, EYE ADAPT, BLOOM, GODRAYS, DIFFRACTION, NORMAL MAPS, BRIGHTNESS, CONTRAST, VIGNETTE, GRAIN): dim, inert, the saved value shown. FIELD OF VIEW and the light rows stay live (level.c video_live) */
int menu_dbg_row_locked(int row);   /* the MP ELF: 1 for a DEBUG / COMPARE / TOOLS row that is not information (menu.h MENU_DBG_CHEAT, the cards, FORCE RAM LADDER, TELEPORT, GIVE): greyed, inert, reads OFF. The campaign ELF: 0 */
extern int (*menu_debug_cluster_valid)(int cluster);   /* level.c: 0 for a cluster with no chunk or the world-spanning one (shown EMPTY, NEXT CLUSTER skips it); NULL: every one */
/* 1 on a dev image (main.c reads /cd/devmode.bin at boot: 'DEVM' = dev; 6f's build writes it, promote_image.py patches it to 'RELS'): the VIDEO menu's DEBUG tab and
 * '-dev' in the version text. 0 (a release image, a missing file, host tests): no DEBUG tab and every debug row reads OFF. */
extern int menu_dev_image;
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
extern int xf_movca;   /* #438 / #436 FAST CACHE WRITES (DEBUG > RENDER, a PARITYTEST image only, this session only, never saved): level.c XF_LINE_PARTIAL, 1 movca (the default), 0 prefetch */
#endif
/* FISHING ROD (EXP): controls_dc.c writes these at every poll (a rod seen, X held, its raw axes); X held on the CROW_ROD row shows the raw axes on the note line. */
extern int menu_rod_seen, menu_rod_readout, menu_rod_raw[4];   /* raw X, Y, Z, reel */
extern float menu_rod_g[3];
extern unsigned menu_rod_word;
/* DREAMCAST MAGIC (src/gallery.h, level.c level_gallery): the extras model viewer's main menu row. Kill switch: 0 hides the row. */
#define GALLERY_MODE 1
/* FIREFIGHT (src/firefight.h, level.c level_firefight): the wave mode of the main menu, after DREAMCAST MAGIC. A Halo: DCE DEPARTURE, not OpenCE. Kill switch: 0 hides the row. */
#define FIREFIGHT_MODE 1
#define MENU_FF_ARENAS 16   /* firefight.h FF_PICKS (level.c asserts it): PURGATORY, TERMINUS, the real-level BEACHHEAD, HIGH GROUND (b30), ICEFALL, WHITEOUT (c40), then OUTPOST's six flat missions LANDFALL, SALT PAN, KESTREL YARD, VARGA RING, LOW CAIRN, DEAD LIGHT, then the Halo 2 war games LOCKOUT, ZANZIBAR, MIDSHIP, IVORY TOWER */
#define MENU_FF_SIDES 3   /* FLOOD, COVENANT, QUARANTINE (OUTPOST section 11: the side is offered only with OUTPOST_RELEASE and only when level_firefight_sides has its bit); level.c asserts the order */
#define MENU_FF_ROWS (OUTPOST_RELEASE ? 7 : 8)    /* FIGHT, ARENA, DIFFICULTY, FRAME RATE, PLAYERS, START, HIGH SCORES; non-release only: CODEX */
#define MENU_FF_ROW_DIFF 2   /* EASY / NORMAL / HEROIC / LEGENDARY (src/firefight_difficulty.h, docs/archive/outpost/OUTPOST_MISSIONS.md 3.1), default NORMAL = today's waves, kept in HALOFIRE (ffd_level_from_flags) */
#define MENU_FF_ROW_FPS 3
#define MENU_FF_ROW_PLAYERS 4   /* 1 to 4: you and up to three Chief bots (src/firefight_allies.h), kept in HALOFIRE (ffa_players_from_flags) */
#define MENU_FF_ROW_START 5
#define MENU_FF_ROW_SCORES 6
#define MENU_FF_ROW_CODEX 7   /* the CODEX of the bots (PAGE_FF_CODEX, src/firefight_bots.h) */
/* PAGE_OUTPOST (the hub): one row per OUTPOST screen, in this order; a piece that adds a screen adds its row here and in menu.c / menu_draw.c (op_*) */
enum { BRIEF_ROW_DIFFICULTY, BRIEF_ROW_START, BRIEF_ROWS };
enum { SQUAD_ROW_ADD, SQUAD_ROW_CONTINUE, SQUAD_ROWS };   /* #399: ADD SQUAD (OPEN ROSTER on the note) and CONTINUE */   /* PAGE_OP_BRIEFING: only DIFFICULTY is the player's (2026-10-26), then START */
enum { OP_ROW_STORY, OP_ROW_ROSTER, OP_ROW_BASE, OP_ROW_FIREFIGHT, OP_ROW_CODEX, OP_ROW_PROFILE, OP_ROW_FIELDOPS, OP_ROWS };   /* OP_ROW_FIELDOPS: FIELD OPS (VMU), the report of the VMU auto-check (outpost_train.h) */
/* PAGE_OP_BASE (docs/archive/outpost/OUTPOST_BASE.md): the six facilities (outpost_base.h OBA_*, the order of HALOPOST base[]), then PRACTICE (the SHOOTING RANGE run, launch 10) */
#define BASE_ROW_PRACTICE OPS_FACILITIES
#define BASE_ROWS (OPS_FACILITIES + 1)
/* PAGE_OP_CODEX (the hub's CODEX: the 21 people's cards, A talks) and PAGE_OP_TALK (docs/archive/outpost/OUTPOST.md 3.5: the topic list of one bot, the log of the talk; outpost_talk.h answers) */
#define MENU_TALK_LOG 6
#define MENU_TALK_LINE 96
#define MENU_TALK_MAX 24
enum { BASE_MSG_NONE, BASE_MSG_BOUGHT, BASE_MSG_SHORT, BASE_MSG_MAX, BASE_MSG_CLOSED, BASE_MSG_NOT_YET };   /* the card's status line after A */
/* PAGE_OP_PROFILE (your Spartan, O4): TAG, COLOUR, GENDER, INTERESTS (PAGE_OP_INTERESTS), the five backstory picks, ROMANCE FLAVOUR, RANDOMISE (a new profile only), CHARACTER ID (shown once made), DONE.
 * Once the profile is made (OPS_F_CREATED) only TAG and DONE can change; the other rows are shown dimmed.
 * FRIEND ID (Halo: DCE DEPARTURE, docs/archive/outpost/OUTPOST_SHARE_CODE.md) sits under TAG and exists only once the profile is made: while creating it is neither drawn nor reachable, and the cursor steps over it. */
enum { PROFILE_TAG, PROFILE_FRIEND, PROFILE_COLOUR, PROFILE_GENDER, PROFILE_INTERESTS, PROFILE_FIELD0, PROFILE_ROMANCE = PROFILE_FIELD0 + OPS_BACKSTORY, PROFILE_RANDOM, PROFILE_ID, PROFILE_DONE, PROFILE_ROWS };
/* DISCOGRAPHY (src/discography.h, discog_player.h; main.c discog_host): the music player of the main menu, after FIREFIGHT. A Halo: DCE DEPARTURE, not OpenCE. Kill switch: 0 hides the row. */
#define DISCOGRAPHY_MODE 1
#define MAIN_ROWS (5 + FIREFIGHT_MODE)   /* CAMPAIGN, MULTIPLAYER, [OUTPOST FIREFIGHT], EXTRAS, SETTINGS, CREDITS (11-04 night: ONI DATABASE, DISCOGRAPHY and THEATRE moved under EXTRAS) */
#define MAIN_TABLE_ROWS MAIN_ROWS
/* The MAIN MENU rows by id (2026-10-24: play modes first, then the extras, then the options, CREDITS last). menu_main_order is the ONE table of the display order: row -> id.
 * Every row keeps its id and its behaviour; only the order on screen is this table's. The pause menu's first row (RESUME) is the CAMPAIGN id and stays on top. */
typedef enum { MAIN_CAMPAIGN, MAIN_MULTIPLAYER, MAIN_FIREFIGHT, MAIN_GALLERY, MAIN_DISCOGRAPHY, MAIN_SETTINGS, MAIN_CREDITS, MAIN_RECORDINGS, MAIN_EXTRAS, MAIN_IDS } main_id_t;   /* GALLERY, DISCOGRAPHY, RECORDINGS keep their ids and behaviour but are rows of PAGE_EXTRAS, not of the main list */
/* PAGE_EXTRAS (11-04 night, like ODST's): ONI DATABASE (the model viewer, id MAIN_GALLERY), DISCOGRAPHY, THEATRE (RECORDINGS: a scene not seen yet shows ?????). A kill switch off (GALLERY_MODE, DISCOGRAPHY_MODE) leaves the row faint. */
#define PAGE_EXTRAS ((menu_page_t)(PAGE_DEBUG + 6))
/* #23 ACHIEVEMENTS and #33 SKULLS (Gouache's final look, 2026-11-06): two more EXTRAS rows and their pages, in both ELFs (the profile is one file: src/profile.h) */
#define PAGE_ACHIEVEMENTS ((menu_page_t)(PAGE_DEBUG + 11))
#define PAGE_SKULLS ((menu_page_t)(PAGE_DEBUG + 12))
/* #212: the first start's last question, TV FILTER (rows = VIDEO_CRT_*; A takes the row, B = OFF; both save the answer) */
#define PAGE_FILTER_ASK ((menu_page_t)(PAGE_DEBUG + 14))
enum { EXTRAS_ONI, EXTRAS_DISCOG, EXTRAS_THEATRE, EXTRAS_ACHIEVE, EXTRAS_SKULLS, EXTRAS_ROWS };
extern const uint8_t menu_main_order[MAIN_TABLE_ROWS];
extern int menu_codex_max_scroll;   /* see menu.c */
int menu_main_row_of(int id);   /* the display row of an id in the full list (no campaign running, no scene seen), -1 when that mode is switched off */
enum { DG_VIEW_LIST, DG_VIEW_ALBUM, DG_VIEW_PLAYER };   /* PAGE_DISCOG: PLAY ALL + albums, an album's tracks, the player */
enum { DG_BUTTON_BACK, DG_BUTTON_PAUSE, DG_BUTTON_NEXT, DG_BUTTON_LOOP_ONE, DG_BUTTON_LOOP_ALL, DG_BUTTONS };
#define SETTINGS_ROWS 6   /* the hub: controls, video, audio, console, theme, restore all defaults (GODMODE is DEBUG TOOLS only: 2026-10-28) */
#define SETTINGS_ROWS_MAX (SETTINGS_ROWS + 2)   /* + MASTER CHIEF before RESTORE ALL DEFAULTS when MENU_UNLOCK_H2_CHIEF is set, + DEBUG last on a dev image */
#define SETTINGS_ROWS_ALL (SETTINGS_ROWS_MAX + 2)   /* + LANGUAGE and SUBTITLES first, when the disc offers a language past English or subtitles (lang.h) */
enum { MENU_SUBS_FOLLOW, MENU_SUBS_OFF, MENU_SUBS_ON };   /* SUBTITLES: follow = ON past English, OFF in English (Gouache 11-13) */
enum { SROW_LANGUAGE, SROW_SUBTITLES, SROW_CONTROLS, SROW_VIDEO, SROW_AUDIO, SROW_CONSOLE, SROW_THEME, SROW_CHIEF, SROW_DEFAULTS, SROW_DEBUG, SROW_IDS };   /* the SETTINGS rows by id; an OUTPOST / FIREFIGHT run hides VIDEO and DEBUG */
enum { AROW_VOLUME, AROW_SOUNDS, AROW_DEFAULTS, AUDIO_ROWS };   /* SETTINGS > AUDIO */
enum { COROW_VMU, COROW_DEFAULTS, CONSOLE_ROWS };   /* SETTINGS > CONSOLE */
/* VMU SCREENS page (from SETTINGS): what each controller VMU LCD shows while a level plays (vmu.c draws them). VMU 1 and 2 are the first two
 * LCDs in Maple enumeration order, port A first (11-03: two VMUs only; an LCD past them is dark in a level). Each VMU picks any offered screen on its own; the same
 * screen may show on both. F-VMU-LOADOUT: the picker offers LOADOUT, CORTANA, FPS COUNTER, and the test screens (TRIS / VERTS, POSITION, FRAME TIME) only with
 * menu_dev_image; HALO LOGO is the title / loading picture, never picked. A saved screen that is not offered stays in the save and shows as that VMU's default. */
#if (defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER) || !defined(__sh__)   /* SH-4 campaign ELF stays the base; host tests run this path */
enum { VMU_SCREEN_FPS, VMU_SCREEN_LOGO, VMU_SCREEN_GEOMETRY, VMU_SCREEN_POSITION, VMU_SCREEN_FRAME, VMU_SCREEN_CORTANA, VMU_SCREEN_LOADOUT, VMU_SCREEN_LEADERBOARD, VMU_SCREEN_COUNT };   /* saved as the id (a nibble): append only */
#else
enum { VMU_SCREEN_FPS, VMU_SCREEN_LOGO, VMU_SCREEN_GEOMETRY, VMU_SCREEN_POSITION, VMU_SCREEN_FRAME, VMU_SCREEN_CORTANA, VMU_SCREEN_LOADOUT, VMU_SCREEN_COUNT };   /* saved as the id (a nibble): append only */
#endif
#define VMU_SLOTS 2
#define VMU_ROWS (VMU_SLOTS + 1)   /* the two VMUs, then restore defaults */
#define VMU_SPARE_DEFAULT (VMU_SCREEN_LOGO | VMU_SCREEN_GEOMETRY << 4)   /* HALOCFG's old VMU 3 / 4 nibbles (settings byte 314) when there is no save: an older build reads its own defaults */
#define VMU_SPARE_CHOSEN 0xFF   /* byte 314 once the player picked (or migration ran): never migrated again (Parity 11-03); an older build clamps nibble 15 */
const char *vmu_screen_name(int screen);               /* the menu label: LOADOUT, CORTANA, FPS COUNTER, HALO LOGO, TRIS / VERTS, POSITION, FRAME TIME */
const char *vmu_screen_note(int screen);               /* the card note of a screen */
void vmu_screens_defaults(int screens[VMU_SLOTS]);    /* LOADOUT, CORTANA */
int vmu_screen_offered(int screen);                    /* the picker lists it: LOADOUT, CORTANA, FPS; TRIS / VERTS, POSITION, FRAME TIME with menu_dev_image */
int vmu_screen_effective(const int *screens, int slot);   /* what VMU `slot` shows: the saved screen when offered, else the slot's default (screens NULL: the defaults) */
void vmu_screen_step(int screens[VMU_SLOTS], int slot, int back);   /* the next offered screen (back: the one before), wrapping */
void vmu_screens_migrate(int screens[VMU_SLOTS], uint8_t *spare);   /* a save still holding the old four defaults (CORTANA, FPS, LOGO, TRIS / VERTS) takes the new ones, once (spare -> VMU_SPARE_CHOSEN) */
/* #442 CONTROLLERS (SETTINGS > DEBUG > CONTROLLERS, dev images): what Maple answered, live, so one photo with the right stick moved says what a pad sends. controls_dc.c fills it at every poll
 * (a host test: zeros). Port p (0 = A): the main device's maple product name, the capability word (function_data[0]) and, for a controller, its raw buttons and axes (KOS cont_state_t: joyx joyy
 * joy2x joy2y ltrig rtrig); subf: the function words of the sub-devices (units 1..5, 0 = none). The verdict is the first controller's, the one the game plays (controls_second_stick_decide). */
typedef struct { uint8_t present, controller; uint32_t functions, caps, buttons, subf[5]; char name[31]; int8_t jx, jy, j2x, j2y; uint8_t lt, rt; } menu_ctl_port_t;
extern menu_ctl_port_t menu_ctl_port[4];
extern int menu_ctl_trusted, menu_ctl_seen, menu_ctl_second;   /* the first controller: its word has no bit a Sega pad never sets; the second stick was seen to move; the game plays a second stick */

/* The VIDEO page is tabs (L / R switch, wrapping), at most VIDEO_TAB_MAX_ROWS rows each, so a tab never scrolls. QUALITY is only DISPLAY's first
 * row; any change below reads CUSTOM. video_tab_rows names each tab's rows (menu.c handles a row by its id,
 * main.c draws it by the same table). */
enum { VIDEO_TAB_DISPLAY, VIDEO_TAB_CAMERA, VIDEO_TAB_DISTANCE, VIDEO_TAB_OBJECTS, VIDEO_TAB_EFFECTS, VIDEO_TABS, VIDEO_TAB_INFO = VIDEO_TABS, VIDEO_TAB_RENDER, VIDEO_TAB_COMPARE, VIDEO_TAB_TOOLS, VIDEO_TAB_AI, VIDEO_TAB_CONTROLLERS, PVR_FX_TAB_ENUM VIDEO_TAB_SKULLS,
       VIDEO_TABS_ALL };   /* INFO .. SKULLS (SH4DER before it: #303): PAGE_DEBUG's tabs (SETTINGS > DEBUG, dev images only), the same row table and input as PAGE_VIDEO */
typedef enum {
    VROW_QUALITY, VROW_WIDESCREEN, VROW_RESOLUTION, VROW_FRAME_RATE, VROW_CAMPAIGN_FOV, VROW_HUD_MARGIN, VROW_HUD_SIZE, VROW_FILTER, VROW_DEFAULTS,    /* DISPLAY (FIELD OF VIEW sits on CAMERA since #307; the id kept) */
    VROW_DRAW_DISTANCE, VROW_DETAIL_DISTANCE, VROW_OBJECT_DISTANCE, VROW_FAR_PROPS,              /* WORLD */
    VROW_OBJECT_DETAIL, VROW_CUTSCENE_DETAIL, VROW_OBJECT_LIGHTING, VROW_OBJECT_SHADOWS, VROW_AGE, /* OBJECTS: the CHEST MOTION row (AGE); ARMOUR DETAIL has no row (2026-12-07) */
    VROW_WALL_REFLECTIONS, VROW_REFLECTION_DISTANCE, VROW_VEHICLE_REFLECTIONS, VROW_ARMOUR_REFLECTIONS, /* REFLECTIONS */
    VROW_PARTICLES, VROW_VEHICLE_PARTICLES, VROW_FLASHLIGHT, VROW_ANTI_ALIASING, VROW_TEXTURE_FILTER, /* SHADERS: */ VROW_WEAPON_SHAKE /* #197: menu_t weapon_shake, not a video_t value */,
#if SHADERS_TEST
    VROW_SHADER_FORCE_DETAIL, VROW_SHADER_DETAIL_FADE,
#endif
                                                     /* EFFECTS */
    VROW_DEBUG_SHIP_CARDS, VROW_DEBUG_ALL_CARDS, VROW_DEBUG_UPFAILS,                                                                /* DEBUG (dev images only) */
    VROW_DEBUG_MEMLOG, VROW_DEBUG_LOGSCREEN, VROW_DEBUG_LADDER, VROW_DEBUG_KEEPNAMES, VROW_DEBUG_SERIAL,
    VROW_CMP_HIDE, VROW_CMP_TREES, VROW_CMP_ROCKS, VROW_CMP_BALANCED, VROW_CMP_SPHERE, VROW_CMP_PERCEPTION, VROW_CMP_BOULDER_HULLS, VROW_CMP_REJECT_OFF, VROW_CMP_KEEP_ON,   /* COMPARE */
    VROW_DEBUG_GRENADE_FLEE,   /* RENDER (#122) */
    VROW_DEBUG_INFO, VROW_TOOL_TELEPORT, VROW_TOOL_NEXT, VROW_TOOL_GOD, VROW_TOOL_FREEZE, VROW_TOOL_VIS, VROW_TOOL_LIFT, VROW_TOOL_GIVE_SHIELD, VROW_TOOL_GIVE_CAMO, VROW_TOOL_THEATRE                                                       /* TOOLS (then UPFAILS) */
    , VROW_SKULL_GRUNT                                                                              /* SKULLS (DEBUG page): GRUNT BIRTHDAY PARTY dev override, session only; players use EXTRAS > SKULLS */
    , VROW_EYE_ADAPT                                                                                /* EYE ADAPT (#218): left the menu (2026-11-20); the id stays so no other id moves, no table lists it */
    , VROW_FLASH_BEAM, VROW_FLASH_CORE, VROW_FLASH_EDGE, VROW_FLASH_REACH, VROW_FLASH_AMBER, VROW_FLASH_POWER, VROW_LAMP_FILL, VROW_LAMP_SWEEP, VROW_TOOL_LOOK_DIAG, VROW_TOOL_DETAIL_DEPTH, VROW_FLASH_CARVE_START, VROW_FLASH_CARVE_END
    , VROW_DEBUG_ENEMY_CAP, VROW_DEBUG_ENEMY_FADE   /* INFO (#265, the campaign ELF's table only): after every id that existed, so none moves before them */
    , VROW_BLOOM_ON, VROW_GODRAYS_ON, VROW_FX_VIG, VROW_FX_GRAIN   /* EFFECTS BLOOM / GODRAYS and CAMERA VIGNETTE / GRAIN (2026-11-12: On / Off player rows, the SH4DER subset; ids always present, a build without the subset never lists them) */
    , VROW_BRIGHTNESS, VROW_CONTRAST   /* CAMERA (VIDEO BRIGHTNESS / CONTRAST, video_grade.h, #307): after the campaign rows; the PVR_FX_ROW_ENUM ids (dev images) come two later than before: nothing stores a row id (settings.c saves values, not rows; m->video_row is a position, the tab tables name the ids by name) */
    , VROW_DEBUG_AI_MOVE_HZ, VROW_DEBUG_DETOUR_MEMO, VROW_DEBUG_AI_UNREACHABLE, VROW_DEBUG_AI_SWARM, VROW_DEBUG_AI_DETOUR_BUDGET, VROW_DEBUG_AI_SKIP_ASYNC, VROW_DEBUG_BSP_CHUNKS, VROW_DEBUG_AI_FAST_COLL, VROW_DEBUG_AI_HENS_EYES   /* AI (#441; BSP CHUNKS F-BSP-CHUNKS, AI FAST COLL F-AI-FAST-COLL, AI HENS EYES F-AI-HENS-EYES): after every id that existed */
    , VROW_DEBUG_TORCH_INT   /* INFO (campaign ELF's table only): TORCH INTENSITY, after every id that existed */
    , VROW_DEBUG_CTL_A, VROW_DEBUG_CTL_B, VROW_DEBUG_CTL_C, VROW_DEBUG_CTL_D, VROW_DEBUG_CTL_SECOND, VROW_DEBUG_CTL_SUBS   /* CONTROLLERS (#442, read only, both ELFs' tables): after every id that existed */
    , VROW_SKULL_ALL   /* SKULLS (DEBUG page): ALL SKULLS dev override (#473), session only; after every id that existed */
    , VROW_DIFFRACTION, VROW_NORMAL_MAPS   /* EFFECTS (2026-11-20, the SH4DER subset only): DIFFRACTION (child of GODRAYS) and NORMAL MAPS; after every id that existed */
    PVR_FX_ROW_ENUM   /* #303 SH4DER (DEBUG page, the campaign ELF acts; a match locks them). TOOLS: LOOK DIAGONAL (#266 b3) and DETAIL DEPTH (#460, in the slot DIRECT RENDER #278 left: no other id moves), the campaign ELF's table only, last. RENDER (F-FLASH-TUNE, the campaign ELF's table only): the BEAM shapes, then FLT_CORE .. FLT_POWER and the two lamp rows FLT_FILL, FLT_SWEEP (F-LIGHT-MODES) in this order; last of the rows that existed then (BRIGHTNESS / CONTRAST were added before PVR_FX_ROW_ENUM, so its ids moved by 2; nothing stores an id) */
#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE
    , VROW_DEBUG_XF_MOVCA   /* RENDER FAST CACHE WRITES (#438 / #436, a PARITYTEST image only): last, after every id that existed; a release ELF has no such id */
#endif
#if defined(NET_LOG) && NET_LOG
    , VROW_DEBUG_NET_LOG   /* INFO NET LOG, a PARITYTEST image only: last */
#endif
} video_row_id_t;
#if SHADERS_TEST
#define VIDEO_TAB_MAX_ROWS 11   /* the test image's campaign EFFECTS: 9 shader rows + WEAPON SHAKE (#197) + EYE ADAPT (#218) */
#else
#define VIDEO_TAB_MAX_ROWS 11   /* DEBUG > RENDER: 11 rows with the lamp rows (F-LIGHT-MODES); DISPLAY has 9, CAMERA 3 */
#endif
#if SHADERS_TEST
#define VIDEO_FORCE_DETAIL_VALUES 6   /* OFF, then video_force_detail wu */
#define VROW_SHADER_LAST VROW_SHADER_DETAIL_FADE
#endif
#define VIDEO_FOV_MIN 40
#define VIDEO_FOV_MAX 90
#define VIDEO_FOV_ANY (-1)
/* Performance (0): OpenCE's default 70 (F-LT-GRENADE, game/player_control.c:500, then the unit
 * tag's camera FOV); Balanced and Fidelity 60 */
static inline int video_preset_fov(int preset) { return preset == 0 ? 70 : 60; }
#define VIDEO_EYE_ANY (-1)   /* #218 EYE ADAPT: settings_unpack's wildcard for a save without it (never a value the menu holds) */
/* Balanced's own values (2026-11-10, HALOCFG v44 note in menu.c video_presets). The *_DEFAULT macros above stay: they are the
 * fallback for an unset value (level.c video_option) and the v42 table. */
#define VIDEO_PARTICLE_BALANCED 2     /* 96 (128 before the settings diet, 2026-11-15) */
#define VIDEO_REFLECTION_BALANCED 1   /* 7.2 wu = 22 m (settings diet 2026-11-15; 9 wu = 27 m before, 12 wu before that) */
#define VIDEO_VEH_BALANCED 2          /* VEHICLE PARTICLES 50 % (settings diet 2026-11-15; VIDEO_VEH_DEFAULT 70 % before, kept for the older rows) */
/* ROOM + WEAPONS (#437, b6 real-hardware ask; FULL before, #282); Fidelity too, Performance ROOM
 * LIGHTS; no preset is FULL */
#define VIDEO_LIGHTING_BALANCED VIDEO_LIGHTING_WEAPONS
#define VIDEO_LOOK_DIAG_PCT(step) (50 + 25 * (step))   /* #266 b3 LOOK DIAGONAL: the row's percent; aim.h AIM_LOOK_DIAG_K 0.5 + step x AIM_LOOK_DIAG_STEP 0.25 (tests/test_look_square.py pins both) */
#define VIDEO_FPS_CAP30 0
#define VIDEO_FPS_UNCAPPED 1
#define VIDEO_FPS_COUNT 2
extern const video_row_id_t video_tab_rows[VIDEO_TABS_ALL][VIDEO_TAB_MAX_ROWS];
extern const int video_tab_row_count[VIDEO_TABS_ALL];
/* FILTER (#155, a Halo: DCE addition): the picture's screen look. Stored in HALOCFG byte 343 (settings.c); no preset sets it */
enum { VIDEO_CRT_OFF, VIDEO_CRT_FLAT, VIDEO_CRT_TV, VIDEO_CRT_GRAMPA, VIDEO_CRT_COUNT };   /* #199 GRAMPA'S TV (menu: REC ROOM) last: a saved 0-2 keeps its meaning; an older build reads 3 as OFF */
#define HUD_MARGIN_MAX 3
#define HUD_SIZE_MAX 2   /* HUD SIZE: 0 100 %, 1 125 %, 2 150 % */
#define HUD_MARGIN_DEFAULT 2
#define VIDEO_RES_COUNT 3
#define VIDEO_RES_DEFAULT 1   /* 640x480 (the Balanced preset); 0 is the 320x240 video mode (level.c level_pvr_start), applied when a level starts */
#define VIDEO_RES_WIDE 2      /* EXPERIMENTAL 768x480 (DM_768x480): about a quarter of the texture RAM lost, 2X anti-aliasing off; a main-menu choice behind a live test (menu_wide_result) */
extern const int video_res_width[VIDEO_RES_COUNT];    /* 320 640 768 */
extern const int video_res_height[VIDEO_RES_COUNT];   /* 240 480 480: the menu shows WxH */
/* SCREEN SHAPE: the TV's shape. The frame is squeezed to it: video_xsq = (frame width / height) / (shape width / height), the horizontal scale of the 3D view and the
 * HUD (level.c xsq, scene.c, hud_game.c). 640x480 gives 1.0 on 4:3, 0.833 on 16:10, 0.75 on 16:9; 768x480 gives 1.0 on 16:10, 0.9 on 16:9 (4:3 is not offered there). */
#define VIDEO_SHAPE_43 0
#define VIDEO_SHAPE_1610 1
#define VIDEO_SHAPE_169 2
#define VIDEO_SHAPE_COUNT 3
float video_xsq(int res_index, int shape);
#define VIDEO_DRAW_COUNT 15   /* the percent steps 30..100; the two DYNAMIC values come after them, so the arrays of steps stay this long */
#define VIDEO_DRAW_DYNAMIC_STRONG VIDEO_DRAW_COUNT   /* "DYNAMIC (STRONG)": the v39-42 DYNAMIC (2026-10-28; byte 101), 30-90 %, steps twice as fast since v43 (dyndist.h dyndist_mode) */
#define VIDEO_DRAW_DYNAMIC (VIDEO_DRAW_COUNT + 1)   /* "DYNAMIC" (HALOCFG v43, byte 102): 50-90 %, the v42 speed. video_draw_scale[] has no entry for either */
#define VIDEO_DRAW_VALUES (VIDEO_DRAW_COUNT + 2)
static inline int video_draw_dynamic(int draw_distance) { return draw_distance == VIDEO_DRAW_DYNAMIC || draw_distance == VIDEO_DRAW_DYNAMIC_STRONG; }
/* The menu shows the steps, then DYNAMIC, then DYNAMIC (STRONG): the position of a value and back */
static inline int video_draw_pos(int v) { return v == VIDEO_DRAW_DYNAMIC ? VIDEO_DRAW_COUNT : v == VIDEO_DRAW_DYNAMIC_STRONG ? VIDEO_DRAW_COUNT + 1 : v; }
static inline int video_draw_at(int pos) { return pos == VIDEO_DRAW_COUNT ? VIDEO_DRAW_DYNAMIC : pos == VIDEO_DRAW_COUNT + 1 ? VIDEO_DRAW_DYNAMIC_STRONG : pos; }
#define VIDEO_DRAW_PERCENT_MIN 30   /* video_draw_scale[0] in percent (the saved byte is the percent) */
#define VIDEO_DRAW_INDEX(pct) (((pct) - VIDEO_DRAW_PERCENT_MIN) / 5)
#define VIDEO_DRAW_60 VIDEO_DRAW_INDEX(60)
#define VIDEO_DRAW_PERFORMANCE VIDEO_DRAW_INDEX(30)   /* the presets: 30 / DYNAMIC / 75 / 90% (Performance was 50%, above Balanced; 30% since 2026-10-25, lead 4d / hardware note 4) */
#define VIDEO_DRAW_DEFAULT VIDEO_DRAW_DYNAMIC         /* the Balanced preset (HALOCFG v43: the 50-90 % DYNAMIC; v39-42 today's DYNAMIC (STRONG), 90% before that, 40% from HALOCFG v28, 60% before) */
#define VIDEO_DRAW_FIDELITY VIDEO_DRAW_INDEX(75)      /* HALOCFG v43 (her Fidelity values 2026-11-02): a fixed 75% (90% in v39-42) */
#define VIDEO_DRAW_XTREME VIDEO_DRAW_INDEX(90)        /* a fixed 90% (2026-10-28: it stays) */
#define VIDEO_DRAW_MP VIDEO_DRAW_INDEX(100)           /* a MULTIPLAYER match draws at a fixed 100% (2026-11-06, Blood Gulch was culled at the ends at 90%); level.c MP_DRAW_OPTION, the one source */
extern const float video_draw_scale[VIDEO_DRAW_COUNT];   /* 0.30 to 1.00 in 0.05 steps (not indexed by DYNAMIC) */
int video_draw_percent(int index);   /* the menu's percent for a value: the step, or 90 (where it starts) for either DYNAMIC */
extern int menu_dyndist_live_pct;   /* level.c: the percent DYNAMIC is at right now, 0 when none runs (the row's note) */
#define VIDEO_DETAIL_LEVELS 4    /* the model tiers 0..3 (performance, balanced, fidelity, xtreme): CUTSCENE DETAIL's values, the engine tier of OBJECT DETAIL */
#define VIDEO_DETAIL_BALANCED 1  /* the balanced tier (its far/card rules; the gameplay models are Low, level.c play_tier, 2026-10-28) */
/* OBJECT DETAIL's stored values (HALOCFG v39, 2026-10-28): 0 the first DYNAMIC, then the four tiers one slot up; v43 appends 5. Both DYNAMIC values = the balanced tier's
 * model rules plus level.c FRAME FAR (while frames run past 34 ms the furthest characters take their far geometry); DYNAMIC (5) keeps the aim target (or the last one, until
 * a new one) at MEDIUM, DYNAMIC (STRONG) (0, the v39-42 DYNAMIC) does not. With any other value FRAME FAR is off. The menu order is video_object_order.
 * 2026-11-15 (Lead GO): the menu offers TWO values, DYNAMIC (5) and LOW (1); the stored numbers do not move (no settings version step). DYNAMIC (STRONG) (0), MEDIUM (2), HIGH (3) and
 * SUPER HIGH (4) stay defined as the engine's own tiers (the gallery's viewer, the migrations of older saves, CUTSCENE DETAIL) and read DYNAMIC from a save or the menu (video_object_sanitize). */
#define VIDEO_OBJECT_DETAIL_LEVELS 6   /* the stored range; the menu lists VIDEO_OBJECT_MENU of them */
#define VIDEO_OBJECT_MENU 2
#define VIDEO_OBJECT_DYNAMIC_STRONG 0
#define VIDEO_OBJECT_PERFORMANCE 1
#define VIDEO_OBJECT_BALANCED 2
#define VIDEO_OBJECT_FIDELITY 3
#define VIDEO_OBJECT_XTREME 4
#define VIDEO_OBJECT_DYNAMIC 5   /* HALOCFG v43 (2026-11-02) */
#define VIDEO_OBJECT_DETAIL_DEFAULT VIDEO_OBJECT_DYNAMIC   /* the Balanced preset */
extern const int video_object_order[VIDEO_OBJECT_MENU];   /* the menu's order: DYNAMIC, LOW */
/* The value a save or the menu may hold: LOW, else DYNAMIC (a retired value, or one out of range, reads DYNAMIC). */
static inline int video_object_sanitize(int object_detail) { return object_detail == VIDEO_OBJECT_PERFORMANCE ? VIDEO_OBJECT_PERFORMANCE : VIDEO_OBJECT_DYNAMIC; }
static inline int video_object_dynamic(int object_detail) { return object_detail == VIDEO_OBJECT_DYNAMIC || object_detail == VIDEO_OBJECT_DYNAMIC_STRONG; }
/* The engine tier (0..3) of an OBJECT DETAIL value: either DYNAMIC the balanced tier, 1..4 the tier one below; out of range the top tier (as level.c's fallback). */
static inline int video_object_tier(int object_detail) {
    if (video_object_dynamic(object_detail)) return VIDEO_DETAIL_BALANCED;
    return object_detail >= 1 && object_detail < VIDEO_OBJECT_DETAIL_LEVELS ? object_detail - 1 : VIDEO_DETAIL_LEVELS - 1;
}
#define VIDEO_CUT_DEFAULT 1      /* CUTSCENE DETAIL of Performance and Balanced: MEDIUM */
#define VIDEO_CUT_ANY 255
#define VIDEO_PARTICLE_COUNT 4     /* 32 64 96 XTREME (index 3, HALOCFG v21: attachment emitters at OpenCE counts, level.c att_update) */
#define VIDEO_PARTICLE_DEFAULT 1   /* 64 */
#define VIDEO_PARTICLE_XTREME 3
extern const int video_particle_cap[VIDEO_PARTICLE_COUNT];   /* 32 64 96 256 (fx.h FX_MAX; index 2 was 128 before the settings diet) */
#define VIDEO_VEHICLE_PARTICLE_COUNT 8
#define VIDEO_VEH_ANY 255          /* settings_unpack's wildcard while an old save is migrated: video_preset_match ignores the field */
#define VIDEO_VEH_PERFORMANCE 2    /* 50 % */
#define VIDEO_VEH_DEFAULT 4        /* 70 %: the fallback and the older rows (v42, v43); Balanced is VIDEO_VEH_BALANCED since the settings diet */
#define VIDEO_VEH_FIDELITY 5       /* 80 % */
#define VIDEO_VEH_XTREME 7         /* 100 %: OpenCE's counts */
extern const uint8_t video_vehicle_particle_pct[VIDEO_VEHICLE_PARTICLE_COUNT];   /* 25 40 50 60 70 80 90 100 */
#define VIDEO_DETAIL_DISTANCE_COUNT 7
#define VIDEO_DETAIL_DISTANCE_DEFAULT 5   /* 16 wu: Balanced (v28; 6 wu before) */
#define VIDEO_DETAIL_DISTANCE_PERFORMANCE 0   /* off: Performance draws no detail layers */
extern const float video_detail_distance[VIDEO_DETAIL_DISTANCE_COUNT];   /* world units: 0 (off) 3 6 9 12 16 24 */
#define VIDEO_BUMP_DISTANCE_COUNT 7
#define VIDEO_BUMP_DISTANCE_DEFAULT 1   /* 3 wu: Balanced (v28; 6 wu before) */
/* world units: 0 (off) 3 6 9 12 16 24; F-BUMP-REMOVE: read by the a10 monitors screen only
 * (Performance 0, Balanced 3, Fidelity 9) */
extern const float video_bump_distance[VIDEO_BUMP_DISTANCE_COUNT];
#define VIDEO_OBJECT_DISTANCE_COUNT 6
#define VIDEO_OBJECT_DISTANCE_DEFAULT 1   /* 16 wu: Balanced (v37, 2026-10-22; 24 wu in v28-36, 36 wu before) */
#define VIDEO_OBJECT_DISTANCE_FAR (VIDEO_OBJECT_DISTANCE_COUNT - 1)   /* the last entry is 0 = the far clip */
extern const float video_object_distance[VIDEO_OBJECT_DISTANCE_COUNT];   /* world units: 12 16 24 36 55, then 0 (the far clip, shown FAR) */
#define VIDEO_REFL_OFF 0
#define VIDEO_REFL_BASIC 1
#define VIDEO_REFL_MEDIUM 2
#define VIDEO_REFL_FULL 3
#define VIDEO_REFL_LEVELS 4
/* WALL REFLECTIONS stores one more value, appended so no saved index moves (HALOCFG v25): 4 = GLASS ONLY (the level's, objects' and vehicles' glass in
 * chrome, no wall shine). The menu steps the five in cost order (video_wall_order): OFF, GLASS ONLY, CHROME (1), TINTED CHROME (2), REAL MAP (3). Every
 * glass follows this row (2026-10-21: glass matters more than wall shine): video_wall_glass 0 tint only, 1 chrome, 2 the real map. */
#define VIDEO_WALL_GLASS 4
#define VIDEO_WALL_COUNT 5
extern const uint8_t video_wall_order[VIDEO_WALL_COUNT];
extern const uint8_t video_wall_glass[VIDEO_WALL_COUNT];
extern const uint8_t video_wall_shine[VIDEO_WALL_COUNT];   /* the walls' own level (VIDEO_REFL_*): GLASS ONLY = OFF */
/* OBJECT LIGHTING (#282, 2026-11-11: "There's not much frametime difference. We can get rid of the rest. ROOM becomes SIMPLE and MAX becomes FULL."): the menu is
 * two choices, SIMPLE (stored 1, the old ROOM) and FULL (stored 3, the old MAX); Performance
 * SIMPLE, Balanced and Fidelity FULL. The stored numbers keep their meaning,
 * so no HALOCFG step and an old save loads either way: menu_sanitize maps every retired value to the nearest kept one (video_lighting_kept): FIXED SUN (0) -> SIMPLE (no live
 * lamps, as SIMPLE), ROOM + LAMPS (2) and LAMPS (4) -> FULL (both ran the live lamps; FULL is ROOM + LAMPS without the wall cap). level.c only ever holds 1 or 3, so its
 * ordered tests read: >= LIGHTMAP always true, >= LIGHTS = FULL. (F-LIGHT-MODES 2026-11-10 had four: ROOM, LAMPS, ROOM + LAMPS, MAX.) */
#define VIDEO_LIGHTING_SIMPLE 0     /* RETIRED (FIXED SUN): stored by old saves only, read as SIMPLE. level.c still falls back to the fixed sun where a BSP has no light grid; the old preset tables of settings.c name it */
#define VIDEO_LIGHTING_LIGHTMAP 1   /* SIMPLE (ROOM before). OpenCE: ambient + two coloured lights from the lightmap under the object (objlight.h) */
#define VIDEO_LIGHTING_LIGHTS 2     /* the ordered tests' FULL threshold (ROOM + LAMPS until #282). Held only as VIDEO_LIGHTING_WEAPONS, which level.c runs as LIGHTMAP + weapon_world_on */
#define VIDEO_LIGHTING_WEAPONS 2    /* ROOM + WEAPONS (#437): SIMPLE's objects and baked lamps, plus the muzzle and sword lights live on the walls */
#define VIDEO_LIGHTING_LIGHTS_FULL 3   /* FULL (MAX, ROOM + ALL LAMPS before): LIGHTMAP + the placed objects' dynamic lights on models and on every wall in their radius, as OpenCE (dynlight.h; 2026-10-21; HALOCFG v26) */
#define VIDEO_LIGHTING_LAMPS 4      /* RETIRED (LAMPS, 2026-11-10 .. #282: the live lights over a flat ambient): read as FULL */
#define VIDEO_LIGHTING_COUNT 5
#define VIDEO_LIGHTING_MENU 3       /* the choices the menu shows */
extern const int video_lighting_order[VIDEO_LIGHTING_MENU];   /* the menu's order: ROOM LIGHTS, ROOM + WEAPONS, FULL LIGHTING */
extern const uint8_t video_lighting_kept[VIDEO_LIGHTING_COUNT];   /* a stored value -> the value held (a retired one: its replacement) */
int video_lighting_pos(const video_t *v);   /* the menu position of the held value */
#define VIDEO_LIGHTING_DEFAULT VIDEO_LIGHTING_LIGHTMAP
#define VIDEO_AGE_OFF 0        /* AGE (video_t.age): 0 is off, 1..99 the setting (the CHEST MOTION row's slider); the default is 30 */
#define VIDEO_AGE_DEFAULT 35   /* 2026-11-10: 35 (30 from 2026-11-04, 35 in v0.5.5 b1); a saved value stays as saved at every version, no HALOCFG step (a saved 30 keeps 30) */
#define VIDEO_AGE_MAX 99
#define VIDEO_SHADOW_COUNT 17
#define VIDEO_SHADOW_HIGH 16        /* REMOVED 2026-12-02 (SHADOW MAP removed, F-SHADOW-MAP-REMOVE; a saved 16 loads as ROCKFORT LOW, video_shadow_kept). Was "SHADOW MAP HIGH" (2026-11-30, F-SHADOW-ROUTE-B-HIGH): SHADOW MAP LOW plus the actors' self-shadow in cutscenes */
#define VIDEO_SHADOW_CAST 4         /* "16 CAST" */
#define VIDEO_SHADOW_VOLUME_4 5     /* "4 VOLUME": the Balanced preset's (HALOCFG v24) */
#define VIDEO_SHADOW_DEFAULT VIDEO_SHADOW_FOGGY_HILL   /* Balanced and RESTORE DEFAULTS: ROCKFORT LOW again (2026-12-02, F-SHADOW-MAP-REMOVE: SHADOW MAP removed). Was SH4DOW MAP 2026-11-27 to 2026-12-01 (history tables pin VIDEO_SHADOW_MAP); FOGGY HILL (2026-10-23: "Set Foggy Hills as default Balanced shadow"); FAIRY in v37-38; FOGGY HILL = 16 + LIGHT LIMBS in v29-36, 16 + SOFT LIMBS in v28, 8 blobs in v25-27, 4 VOLUME in v24 */
#define VIDEO_SHADOW_VOLUME_8 6     /* "8 VOLUME": the Fidelity preset's */
#define VIDEO_SHADOW_VOLUME 7       /* "16 VOLUME" (index 5 in HALOCFG v23) */
#define VIDEO_SHADOW_SOFT 8         /* "16 + SOFT LIMBS": the Balanced preset's since HALOCFG v28 (appended as a test value, so no saved index moved) */
#define VIDEO_SHADOW_SOFT_FULL 9    /* "16 + FULL LIMBS" (2026-10-21, appended: no saved index moved): the soft columns from the legs and forearms too; retired 2026-10-23,
                                    * since 2026-10-24 the stored value of FOGGY HILL (HIGH) (VIDEO_SHADOW_FOGGY_HILL_HIGH; an older image reads it as FOGGY HILL) */
#define VIDEO_SHADOW_SOFT_LIGHT 10  /* "16 + LIGHT LIMBS": the full limbs' columns follow the room's light (OpenCE's shadow vector) */
#define VIDEO_SHADOW_WORLD_SERIES_LOW 11   /* DEPRECATED 2026-10-25 (user: only the colour one stays; menu_sanitize loads it as WORLD SERIES, video_shadow_kept). Was "WORLD SERIES (LOW)" (2026-10-22, appended: no saved index moved, no HALOCFG step): the characters' own posed low mesh as hard shadow volumes (shadow_mesh.h,
                                        * after John Brooks' World Series Baseball 2K2 character shadows), with the LIGHT LIMBS soft shading over it; vehicles keep their box */
#define VIDEO_SHADOW_WORLD_SERIES 12   /* "WORLD SERIES" (2026-10-25: the only WORLD SERIES value left, "(COLOUR)" dropped from the label; its stored value never moved). Was "WORLD SERIES (COLOUR)", the stored value that was "(HIGH)" until 2026-10-23 (2026-10-22, appended, no HALOCFG step, in no preset): Brooks' two-volume tint on every
                                               * receiver (64 B vertices: the floor's TA budget halves). Since 2026-10-23 it includes the vehicle volumes (a saved one loses nothing, it gains them) */
#define VIDEO_SHADOW_MAP 13   /* REMOVED 2026-12-02 (F-SHADOW-MAP-REMOVE: a saved 13 loads as ROCKFORT LOW, video_shadow_kept; no HALOCFG step). Was "SHADOW MAP LOW" / "SH4DOW MAP" 2026-11-27 (F-SHADOW-MAP): software floor shadow mapping, the stored value of the CALIBUR layer it replaced.
                           * Was: "CALIBUR" (2026-10-25: CALIBUR (LOW) removed, the HIGH one is the only CALIBUR, "(HIGH)" dropped from the label; its stored value never moved). Was "CALIBUR (HIGH)" (2026-10-23: "give vehicles shadows too. Offer it as new Low/High in shadow settings for both", appended: no saved index moved, no
                                        * HALOCFG step): CALIBUR (LOW) and the vehicles' own body outline as volumes too */
#define VIDEO_SHADOW_WORLD_SERIES_HIGH 14   /* DEPRECATED 2026-10-25 (loads as WORLD SERIES). Was "WORLD SERIES (HIGH)" (2026-10-23, appended): WORLD SERIES (LOW) and the vehicle volumes */
#define VIDEO_SHADOW_YOKOSUKA 15   /* RETIRED 2026-11-27 (CALIBUR and YOKOSUKA removed; a saved 15 loaded as SH4DOW MAP, since 2026-12-02 as ROCKFORT LOW, video_shadow_kept); was "YOKOSUKA" (2026-11-03, appended: no saved index moved, no HALOCFG step, in no preset; an older image clamps it to 14 and reads WORLD SERIES) */
/* Menu names (2026-10-22; Dreamcast-only values, OpenCE has no shadow option): 16 blobs ITALIAN, 16 CAST FAIRY, 16 VOLUME CALIBUR (HEDGEHOG (HIGH) until
 * 2026-10-23), 16 + LIGHT LIMBS FOGGY HILL. 4 and 8 blobs, 4 and 8 VOLUME (HEDGEHOG (LOW) / (MED)), 16 + SOFT LIMBS and 16 + FULL LIMBS are DEPRECATED: kept in the
 * code and the tables, never offered by the menu; menu_sanitize moves a saved one to the value that replaced it (video_shadow_kept). */
#define VIDEO_SHADOW_ITALIAN 3
#define VIDEO_SHADOW_FAIRY VIDEO_SHADOW_CAST
#define VIDEO_SHADOW_CALIBUR_LOW VIDEO_SHADOW_VOLUME   /* DEPRECATED 2026-10-25 (loads as CALIBUR, video_shadow_kept). Was "CALIBUR (LOW)" (2026-10-23: "Update Hedgehog to do the same as World Series ... Rename it CALIBUR ... ONE value"): HEDGEHOG (HIGH)'s stored value 7, now every
                                                    * character's own body outline as the volume (clustered far mesh, shadow_mesh.h), our look (a darker shade than WORLD SERIES), no limb prisms */
#define VIDEO_SHADOW_HEDGEHOG_LOW VIDEO_SHADOW_VOLUME_4   /* DEPRECATED 2026-10-23: HEDGEHOG (LOW) / (MED) are never offered; menu_sanitize loads them as CALIBUR (video_shadow_kept; 2026-10-25: the former CALIBUR (HIGH)) */
#define VIDEO_SHADOW_HEDGEHOG_MED VIDEO_SHADOW_VOLUME_8
#define VIDEO_SHADOW_FOGGY_HILL VIDEO_SHADOW_SOFT_LIGHT   /* "FOGGY HILL (LOW)" since 2026-10-24: a saved FOGGY HILL reads as it, no step */
#define VIDEO_SHADOW_FOGGY_HILL_HIGH VIDEO_SHADOW_SOFT_FULL   /* "FOGGY HILL (HIGH)" (2026-10-24): LOW, and the nearest 4 characters' soft limb shade in gameplay */
#define VIDEO_SHADOW_MENU 6   /* the values the menu steps through (video_shadow_order): OFF, CHAO, FAIRY, ROCKFORT LOW, ROCKFORT HIGH, WORLD SERIES (YOKOSUKA retired 2026-11-27; SHADOW MAP LOW / HIGH removed 2026-12-02).
                              * Labels CHAO / ROCKFORT since 2026-11-03: the code keeps the ITALIAN / FOGGY_HILL identifiers */
extern const uint8_t video_shadow_order[VIDEO_SHADOW_MENU];
extern const uint8_t video_shadow_kept[VIDEO_SHADOW_COUNT];   /* a value -> itself, a deprecated one -> its replacement (4 / 8 blobs ITALIAN, 4 / 8 VOLUME CALIBUR, SOFT / FULL LIMBS FOGGY HILL) */
extern const int video_shadow_cap[VIDEO_SHADOW_COUNT];   /* 0 (off) 4 8 16 16 8 16 16 16 16 16 16 objects with a round shadow per frame, nearest first */
/* N VOLUME: at most N heroes get the hard limb volumes (2026-10-21: 4 / 8 / 16); every other caster keeps the round shadow */
extern const uint8_t video_shadow_heroes[VIDEO_SHADOW_COUNT];
extern const uint8_t video_shadow_soft_actors[VIDEO_SHADOW_COUNT];   /* FOGGY HILL (HIGH) 4: the nearest characters' soft limb shade in gameplay too */
extern const uint8_t video_shadow_layers[VIDEO_SHADOW_COUNT];   /* 1: the foot cones' extra light layers within half the cone range (FAIRY, both FOGGY HILL (LOW since 2026-10-26), CALIBUR, WORLD SERIES); ITALIAN and OFF 0 */
/* 1: the Chief also gets a volume while seated in a vehicle (CALIBUR (HIGH), WORLD SERIES (HIGH) / (COLOUR), 2026-10-23: both his volume and the vehicle's); 0: none while he rides.
 * Volume shadows are cutscenes only otherwise (2026-10-21); gameplay keeps the round shadows. */
extern const uint8_t video_shadow_seated[VIDEO_SHADOW_COUNT];
/* 1: the round shadow leans away from the room's light (OpenCE's shadow vector, object_lights.c:2392-2406: the "16 CAST" value); 0: straight
 * under the object (2026-10-21: round shadows directly beneath the characters). Packed in the OBJECT SHADOWS value, no new row. */
extern const uint8_t video_shadow_cast[VIDEO_SHADOW_COUNT];
/* 1 (FAIRY, 2026-10-22): the nearest 6 characters cast two foot cones each, set by the nearest light (level.c fairy_capture, shadow.h shadow_foot_quad);
 * characters past the sixth cast none, vehicles keep their box. 2 (FOGGY HILL): the same cones for the nearest six, and the round blob for everything else
 * (shadow.h shadow_fairy_choice), on top of its soft limb shade (video_shadow_soft 3). */
extern const uint8_t video_shadow_fairy[VIDEO_SHADOW_COUNT];
/* PVR modifier volumes (src/shadow_volume.h, the user's ruling 2 of docs/archive/graphics/CE_FIDELITY_PLAN.md): 0 none; 1 (4 / 8 VOLUME) the hero limb volumes of
 * the Chief, Keyes, Johnson; 2 (16 VOLUME) also every speaking cutscene character. Only heroes get volumes (2026-10-21: the caster prism
 * read as a square); everyone else keeps the round shadow. Any value above 0 opens the opaque modifier list when a level starts (VRAM: level.c
 * level_pvr_start). */
extern const uint8_t video_shadow_volume[VIDEO_SHADOW_COUNT];
/* 2 (WORLD SERIES (HIGH)): as 1, and the receivers (the BSP, the heroes' opaque parts) go out as two-volume polygons tinted inside the volumes (level.c ta_mod2).
 * 1 (WORLD SERIES (LOW)): a character's volume is its own posed low mesh (level.c ws_capture, src/shadow_mesh.h), clustered to fit; no limb prisms any more (user
 * 2026-10-23): a character with no room, over the frame's triangle budget or too near the camera takes FAIRY's cones / the round blob. Only within shadow.h SHADOW_VOLUME_RANGE
 * of the camera. 0: none (CALIBUR, 3, was removed 2026-11-27). */
extern const uint8_t video_shadow_mesh[VIDEO_SHADOW_COUNT];
/* 1 (WORLD SERIES (HIGH), WORLD SERIES (COLOUR); 2026-10-23): a vehicle within shadow.h SHADOW_VOLUME_RANGE of the camera (measured from its hull) also casts its own
 * clustered far mesh as a volume, in gameplay as well as in cutscenes and the viewer (level.c shadow_vehicle_of); a vehicle beyond it, or with no room, keeps its feathered box (always,
 * shadow.h SHADOW_VEHICLES). 0: the box only. */
extern const uint8_t video_shadow_vehicles[VIDEO_SHADOW_COUNT];
/* The soft self-shadow of the cutscene characters (level.c head_ss_part_vertices: per vertex CPU, no modifier list, no VRAM). 0: none (OFF, the Performance
 * preset's); 1 (every other value up to "16 + SOFT LIMBS"): five columns straight down, a hero's head, neck, torso and both arms; 2 ("16 + FULL LIMBS"): up to
 * 14 columns, the legs and forearms too; 3 ("16 + LIGHT LIMBS"): those columns along OpenCE's shadow vector (the room's light) instead of down. */
extern const uint8_t video_shadow_soft[VIDEO_SHADOW_COUNT];
#define VIDEO_AA_OFF 0   /* OpenCE's default: the Xbox drew without any */
#define VIDEO_AA_2X 1
#define VIDEO_AA_COUNT 2
#define VIDEO_TF_OFF 0          /* TEXTURE FILTER (2026-11-27): point sampled, mip bias 1.00 */
#define VIDEO_TF_FAKE_AF 1      /* the default and every preset's: 0.75 on models, a slope bias on the world's chunks */
#define VIDEO_TF_BILINEAR 2     /* bilinear + 0.75, as every image before it */
#define VIDEO_TF_COUNT 3        /* the row's values */
#define VIDEO_TF_PLAIN 3        /* the gallery's: no row, never saved, no bias (the viewer sets its own per pass) */
/* #199 b5 v2 (2026-11-09): FILTER AERIALS plays without 2X anti-aliasing (the 640 picture, the dot mask pixel-true), REC ROOM plays at 320x240 (the TV's own
 * 240 lines; the anti-aliasing as the player set it). The stored values never change: another filter gives the player's own back; old saves and the presets are untouched.
 * level.c level_pvr_start / pvr_mode_matches read these, so they apply at the next load; cutscenes and the gallery keep the stored resolution (level.c video_low). */
static inline int video_res_locked(const video_t *v) { return v->crt_filter == VIDEO_CRT_GRAMPA; }   /* the RESOLUTION row greyed */
static inline int video_res_effective(const video_t *v) { return video_res_locked(v) ? 0 : v->res_index; }   /* 0: 320x240 */
static inline int video_aa_locked(const video_t *v) { return v->res_index == VIDEO_RES_WIDE || v->crt_filter == VIDEO_CRT_TV; }   /* the ANTI-ALIASING row greyed: 768x480, AERIALS */
static inline int video_aa_on(const video_t *v) { (void)v; return 0; }   /* ANTI-ALIASING 2X removed (2026-12-05, fill-bound: GPU screen 89.1 ms at 640x480 AA 2X): never on, any save */
#define VIDEO_REFLECTION_DISTANCE_COUNT 6
#define VIDEO_REFLECTION_DISTANCE_DEFAULT 2   /* 12 wu: Balanced (v37, 2026-10-22; 24 wu in v28-36, 9 wu in v25-27) */
extern const float video_reflection_distance[VIDEO_REFLECTION_DISTANCE_COUNT];   /* world units: 6 7.2 12 16 24 32 (index 1 was 9 before the settings diet) */

/* Quality presets (DISPLAY tab, first row): one choice sets the resolution, anti-aliasing and every performance option. Widescreen and
 * the HUD margin are the player's display, not a quality level, and are left alone. The label reads CUSTOM whenever the options do not
 * match a preset exactly (changing one, or loading such a save); picking a preset, or RESTORE DEFAULTS (Balanced), sets them all. */
#define VIDEO_PRESETS 3   /* PERFORMANCE, BALANCED and FIDELITY */
#define VIDEO_PRESET_CUSTOM VIDEO_PRESETS
#define VIDEO_PRESET_PERFORMANCE 0
#define VIDEO_PRESET_DEFAULT 1   /* Balanced */
#define VIDEO_PRESET_FIDELITY 2
typedef struct { int res_index, draw_distance, object_detail, particles, flash_objects, detail_distance, bump_distance,
                 reflection_environment, reflection_vehicles, reflection_armour, object_lighting, object_shadows,
                 reflection_distance, anti_aliasing, object_distance, armour_detail, vehicle_particles, cutscene_detail, far_props, texture_filter, eye_adapt;
#if PVR_FX_SUBSET
                 /* BLOOM / GODRAYS: QUALITY knobs since 2026-11-12 (OFF on Performance and,
                  * #333, Balanced; ON on Fidelity); fx_lens_off: VIGNETTE and GRAIN must be OFF
                  * too (Performance, #311: no full-screen layer at all) */
                 int fx_bloom_on, fx_rays_on, fx_lens_off, fx_normal, fx_diffraction;
#endif
               } video_preset_t;
#if PVR_FX_SUBSET
#define PVR_FX_PRESET(on) , on, on, !(on), 0, 0   /* a preset row's BLOOM / GODRAYS columns, and VIGNETTE / GRAIN held OFF where those are; NORMAL MAPS and DIFFRACTION OFF */
#define PVR_FX_PRESET_QUIET , 0, 0, 0, 0, 0     /* #333 (b6): BLOOM and GODRAYS OFF, VIGNETTE / GRAIN free (Balanced); NORMAL MAPS and DIFFRACTION OFF */
#define PVR_FX_PRESET_FIDELITY , 1, 1, 0, 1, 1   /* Fidelity (2026-11-20): BLOOM ON as before, GODRAYS, NORMAL MAPS and DIFFRACTION ON */
#else
#define PVR_FX_PRESET(on)
#define PVR_FX_PRESET_QUIET
#define PVR_FX_PRESET_FIDELITY
#endif
/* The SHINE rows are gone (2026-11-12): WALL + GLASS SHINE LOW, VEHICLE SHINE CHROME YOURS, CHARACTER SHINE FINER at every preset but Performance, which keeps its own (OFF / OFF / the base visor). video_shine_lock (menu.c)
 * puts a loaded or changed video_t on the rule, menu_sanitize and settings_unpack call it: an old
 * save with MAX reads the locked values, no version step, the saved bytes (VIDEO_MORE_AT + 6..8)
 * keep being written. */
#define VIDEO_SHINE_LOCK_WALL VIDEO_WALL_GLASS   /* LOW: shine on glass only */
#define VIDEO_SHINE_LOCK_VEHICLE VIDEO_REFL_BASIC   /* CHROME, YOURS */
#define VIDEO_SHINE_LOCK_ARMOUR VIDEO_REFL_MEDIUM   /* FINER */
void video_shine_lock(video_t *v);
extern const video_preset_t video_presets[VIDEO_PRESETS];   /* performance, balanced, fidelity */
/* #333: the rows video_preset_match / video_apply_preset read: video_presets, or (settings_unpack only, an older save) the rows before #333 */
extern const video_preset_t *video_preset_rows;
void video_presets_saved(int old);
int video_preset_of(const video_t *video);   /* 0..VIDEO_PRESETS-1, or VIDEO_PRESET_CUSTOM */
void video_apply_preset(video_t *video, int preset);
/* FIREFIGHT's FRAME RATE row (Halo: DCE DEPARTURE, not OpenCE: the Xbox game is 30): the video options a run uses. 30 (rate60 0): the saved ones as they are.
 * 60: the saved ones with every QUALITY knob set to PERFORMANCE (video_apply_preset) and the frame paced to every vblank (frame_rate UNCAPPED); what no preset sets
 * (screen shape, HUD margin, AGE) stays the player's. In memory only: level_firefight hands it to the run and puts the saved set back (HALOCFG is not written for it). */
void video_firefight_profile(const video_t *saved, int rate60, video_t *out);
void video_match_profile(const video_t *saved, video_t *out);
int menu_match_video_locked(int row);

#define DEBUG_INFO_FOGGY 4   /* the Foggy Hill shadow screen: tubes and times, nothing else */
#define DEBUG_INFO_KOS 5     /* the KOS panel: Pie, Memory and the SH4 performance counters (level.c perf overlay); after FOGGY so a saved 0..4 keeps its meaning */
#define DEBUG_INFO_TIERS 6   /* OFF, SIMPLE, VERBOSE, ASSETS, FOGGY, KOS */

/* The pause page (ui_widget_event_handler_functions.c :1523-1527: restart at checkpoint, restart level, return to main menu): rows RESUME GAME, RESTART CHECKPOINT, RESTART LEVEL, SETTINGS, SAVE, SAVE AND QUIT (#135: no MAIN MENU row, SAVE AND QUIT leaves). */
#define PAUSE_ROWS 6   /* #135 (2026-11-08): no MAIN MENU row, it only offered the settings SETTINGS already opens */
#define PAUSE_ROW_RESTART_LEVEL 2
#define PAUSE_ROW_SETTINGS 3
#define PAUSE_ROW_SAVE 4   /* #79: SAVE writes the VMU with the game paused (level.c resident_pause) */
#define PAUSE_ROW_SAVE_QUIT 5
typedef struct {
    menu_page_t page;
    uint8_t run_active;  /* session only: the pause menu's SETTINGS pages are open over an OUTPOST / FIREFIGHT run (level.c firefight_overlay_frame): the MAIN MENU lists no VIDEO row then (2026-10-26) */
    uint8_t code_pos;    /* the title's DEBUG MODE code: steps matched so far (menu.c update) */
    uint32_t played;     /* RECORDINGS (src/theatre.h): a bit per row of the scenes seen, settings bytes 330-333 */
    int rec_row;         /* PAGE_RECORDINGS: the highlighted row */
    uint8_t main_seen;   /* the campaign_active the MAIN MENU's rows were last laid out for (menu_main_rows): the cursor follows its row when it changes */
    int main_row, settings_row, controls_row, audio_row, console_row, video_row, video_tab, campaign_row;   /* video_row: the row within the video_tab */
    int pause_row, debug_info; /* diagnostics persistent. debug_info: 0 off, 1 simple, 2 verbose, 3 assets, 4 Foggy Hill, 5 KOS */
    int vmu_screen[VMU_SLOTS], vmu_row;  /* VMU SCREENS: the screens persistent (as saved: vmu_screen_effective says what shows), the cursor session only */
    uint8_t vmu_spare;   /* HALOCFG byte 314: the old VMU 3 / 4 nibbles as read, VMU_SPARE_CHOSEN after a pick, RESTORE DEFAULTS or migration */
    int remap_row, remap_slot;      /* REMAP page cursor; remap_slot 0 TAP, 1 HOLD on the button rows (the action rows: slot 1 / 2) */
    int remap_pick, remap_choice;   /* #516: a slot's action is being picked (A opened it): remap_choice indexes menu_remap_choices */
    int remap_capture;              /* 1: waiting for the next input to bind (main.c / level.c read the devices) */
    int remap_settle;               /* 1: a capture just ended; the menu sees no input until every button is let go (menu_remap_settle) */
    int wide_choice;                /* PAGE_WIDE_TEST: 0 ACCEPT CHANGES (left), 1 CANCEL (right; where the focus starts) */
    uint64_t wide_deadline;         /* PAGE_WIDE_TEST: ms when the test reverts by itself */
    int wide_test;                  /* RESOLUTION stepped to 768x480 WIDE: main.c runs the live test (level.c level_wide_test) and calls menu_wide_result; the value is not set until it is accepted */
    uint8_t pause_save;             /* #79 pause SAVE row: 1 asked (menu.c), 2 the SAVING corner is on screen, the write is the next frame (level.c resident_pause); 0 idle */
    char pause_save_result[64];     /* #79: the last SAVE row result line (level_save_message), cleared when the pause opens */
    uint8_t pause_save_failed;      /* the SAVE row's write failed: the result line in the warning colour (the line is in the player's language) */
    uint8_t pause_confirm;          /* #215: the confirm card open for this pause row + 1 (RESTART CHECKPOINT, RESTART LEVEL, SAVE AND QUIT), 0 none */
    uint8_t pause_confirm_yes;      /* #215: YES lit; the card opens on NO */
    uint8_t pause_no_checkpoint;    /* #215: level.c resident_pause: SAVE AND QUIT would save nothing (no checkpoint yet) */
    uint8_t filter_pop;             /* #199 b5 v2 (Gouache's spec): the FILTER note card open for this value (VIDEO_CRT_TV / VIDEO_CRT_GRAMPA), 0 none; A / B, an arrow or MENU_FILTER_POP_MS close it */
    uint64_t filter_pop_at;         /* ... menu_update's now when it opened (ms) */
    int defaults_choice;            /* PAGE_DEFAULTS_CONFIRM: 0 keep (the default), 1 restore */
    int campaign_active, difficulty; /* session only; no settings save migration */
    char help[640];                  /* PAGE_HELP: the screen's text, lines split by '\n' */
    int help_scroll;                 /* first wrapped help line; session only */
    char objective[160];             /* the current objective's text (the level sets it when the pause screen opens), empty: none. 160: a30's dia_* objectives run 100-139
                                      * characters (her a30b pause, 2026-11-02: cut at 95 after "> W"); every other map's are 73 or under */
    int level;                       /* level select: map.h index (OpenCE main.c:717 order), session only */
    int start_section;               /* 0 on a release image (2026-11-03 order: START POINT row removed): the map's first section; a dev image's START POINT row (F-DEBUG-START-POINTS)
                                      * picks a10's section or a map's BSP start (map_start_count); main.c hands it to level_set_start_section, session only */
    controls_t controls;
    video_t video;
    int dirty;                 /* a persistent setting changed; main() saves it and clears the flag */
    int unlocks;               /* MENU_UNLOCK_* and MENU_FLAG_* bits, kept in HALOCFG byte 321 (settings.c): once found, kept for good */
    int scheme_row;            /* PAGE_SCHEME_ASK: the highlighted scheme (CONTROLS_SCHEMES rows), session only */
    int theme;                 /* F-THEME-DOSSIER: the menus' look, 0 FEET FIRST, 1 DOSSIER (settings byte 327 bit 0) */
    int theme_asked;           /* the first start's THEME question was answered (byte 327 bit 1) */
    int theme_row;             /* PAGE_THEME_ASK: the highlighted theme, drawn live; `theme` holds the one in use until A */
    int experience_asked;      /* the first start's EXPERIENCE question was answered (byte 327 bit 2; a save older than v43 counts as answered) */
    /* PAGE_EXPERIENCE: the highlighted row = VIDEO_PRESET_* (0..2), session only */
    int experience_row;
    uint8_t filter_asked;      /* #212: the first start's TV FILTER question was answered (byte 344 bit 1; a save without it has not been asked) */
    uint8_t filter_row;        /* PAGE_FILTER_ASK: the highlighted row = VIDEO_CRT_*, session only */
    int scheme_warn_choice;    /* PAGE_SCHEME_WARN: 0 KEEP DUAL STICK, 1 CHOOSE ANOTHER, session only */
    int music_enabled, music_volume, effects_enabled;
    int heartbeat;             /* F-RUMBLE-HEARTBEAT HEARTBEAT (SETTINGS > CONTROLS): 1 ON (default; the Jump Pack beats while the shield is down), 0 OFF. HALOCFG byte 344 bit 7, stored inverted (1 = OFF), so a save without the byte reads ON (settings.c) */
    int weapon_shake;          /* #173 WEAPON SHAKE: 1 ON (default; the view kicks on each shot of the first person weapon, OpenCE player_effects.c camera shake), 0 OFF. HALOCFG byte 344 bit 0, stored inverted (1 = OFF), so a save without the byte reads ON (settings.c) */
    int rumble_strength;       /* RUMBLE STRENGTH: an index into menu_rumble_percent, 0..RUMBLE_STRENGTH_STEPS - 1 (OFF, 25, 50, 75, 100, 125, 150 %); HALOCFG byte 321 bits 5-7 (settings.c) */
    int ff_side, ff_row, ff_arena;   /* PAGE_FIREFIGHT: the side the waves are made of (firefight_waves.h FF_SIDE_*: 0 FLOOD, 1 COVENANT), the arena (firefight.h FF_ARENA_*: 0 PURGATORY, 1 TERMINUS) and the row (MENU_FF_ROW_*: 0 FIGHT, 1 ARENA, 2 DIFFICULTY, 3 FRAME RATE,
                                      * 4 PLAYERS, 5 START, 6 HIGH SCORES, 7 CODEX); session only. FRAME RATE (30 / 60) is ff_table.flags FFR_FLAG_FPS30, DIFFICULTY its bits 4-6, kept in HALOFIRE (not HALOCFG) */
    int dg_view, dg_row, dg_album, dg_button;   /* PAGE_DISCOG: the view (DG_VIEW_*), the highlighted row of the list / album, the album being browsed, the player's button; session only */
    uint8_t dg_present[DISCOG_MAX_TRACKS];     /* the tracks whose file is on this disc (main.c probes them when the page opens); the lists show only these */
    uint32_t dg_length_ms[DISCOG_MAX_TRACKS];  /* each present track's length (its DCM header) */
    discog_player_t dg_player;                 /* what plays; main.c discog_host applies it to the audio stream and reports the clock back */
    int ff_codex_row, ff_codex_scroll;   /* PAGE_FF_CODEX: the bot (0..FFB_BOTS - 1) and the first line of its profile shown; session only */
    ops_t op;                  /* OUTPOST: the session copy of the save (HALOPOST); main.c loads it at start (menu.op = outpost) and writes it back when op_dirty is set and the player has left the editing pages, and around a run */
    char profile_tag_ok[OPS_TAG_LEN + 1];   /* PAGE_OP_PROFILE: the last callsign that was allowed; a page left with a not allowed one gets it back */
    uint32_t profile_rnd;      /* PAGE_OP_PROFILE: the RANDOMISE generator (mixed from the player's presses, no clock in the menu) */
    int op_dirty, profile_row, profile_edit, profile_pos, int_row;   /* op changed; PAGE_OP_PROFILE: the highlighted row (PROFILE_*), the TAG being edited and its letter; PAGE_OP_INTERESTS: the highlighted interest (session only) */
    int au_old, au_new;        /* PAGE_OP_ARMOUR_UP: the tier before the run and the one it reached (outpost_armour.h OA_*); main.c sets them with the page after a run */
    int story_back;   /* main.c: the page after an auto-played report, 0 none */
    int cdx_tab, story_row, story_doc, reward_next, au_next;   /* PAGE_OP_CODEX: 0 PEOPLE (the people), 1 ARCHIVE (the documents); story_row: the highlighted document (its id, 0..OD_DOCS - 1); story_doc: the document main.c reads (launch 11); PAGE_OP_REWARD and PAGE_OP_ARMOUR_UP: the page A goes on to (0: FIREFIGHT) */
    int cdx_row, cdx_scroll;   /* PAGE_OP_CODEX: the highlighted person (0..OPS_ROSTER - 1) and the first line of the card shown */
    int talk_id, talk_sel, talk_stage, talk_pending, talk_choice_kind, talk_choice_n, talk_topic_n, talk_log_n;   /* PAGE_OP_TALK: who, the highlighted row, 0 topics / 1 choices, the topic waiting for its choice, ... (outpost_talk.c fills the lists) */
    uint8_t talk_topics[MENU_TALK_MAX], talk_choice[MENU_TALK_MAX], talk_who[MENU_TALK_LOG];   /* topic ids (outpost_chat.h OCT_T_*), the choices of a slot topic, who said each log line: 0 you, 1 the bot, 2 a note */
    char talk_log[MENU_TALK_LOG][MENU_TALK_LINE];
    int base_row, base_msg;    /* PAGE_OP_BASE: the highlighted row (a facility or BASE_ROW_PRACTICE) and the last answer (BASE_MSG_*; session only) */
    int squad_row, squad_open, note_next, rost_back;   /* #399: the highlighted row of PAGE_OP_SQUAD_ASK / PAGE_OP_ROSTER_NOTE (SQUAD_ROW_*), the open seats the ask names, the page the note's rows go on to, the page B on the ROSTER returns to (0: the hub) */
    int rost_row;              /* PAGE_OP_ROSTER: the highlighted roster row (0..menu_op_roster_rows - 1: the 21 people, one row per imported friend, then IMPORT; session only) */
    /* PAGE_OP_IMPORT (the pad grid of a friend's FRIEND ID; session only): imp_code the symbols typed (imp_n of OPSH_SYMBOLS), imp_cell the cursor on the IMP_COLS x IMP_ROWS grid, imp_stage IMP_*, imp_err the last refusal (OPSH_E_*, 0 none),
     * imp_slot the slot named by a duplicate or a send home, imp_row the highlighted slot of the full squad, imp_pending 1 when a decoded code waits for a free slot, imp_decoded that code. */
    char imp_code[OPSH_SYMBOLS + 1];
    int imp_n, imp_cell, imp_stage, imp_err, imp_slot, imp_row, imp_pending;
    ops_share_t imp_decoded;
    int story_menu_row;   /* STORY: CONTINUE / CONTRACTS (session only) */
    int con_row, brief_n, brief_row, brief_from, launch_contract;   /* CONTRACTS: the highlighted contract (0..OPC_CONTRACTS - 1); PAGE_OP_BRIEFING: the contract shown (1..27), its row (BRIEF_ROW_*) and the page B returns to; launch_contract: the contract main.c starts with launch 13 (outpost_chain.h) */
    uint32_t con_present;      /* bit n - 1: contract n's map is on the disc in the drive (main.c contracts_present: map.bin found; refreshed when STORY opens and after a disc swap). A contract that is open but not present is still startable: START asks for the disc (disc_prompt_ensure) */
    uint8_t single_image;      /* every map is on this disc (the emulator / GDemu image; main.c from disc_single_image at boot): no "Disc N." / "DISC n" text, no prompt */
    const ost_img_t *story;    /* outpost_story.bin while STORY, CONTRACTS or the BRIEFING is on screen (main.c loads and frees it), NULL: the briefing shows the chain table's lines only */
    int op_row, op_codex_hub;  /* PAGE_OUTPOST: the highlighted row (OP_ROW_*); op_codex_hub: the CODEX page was opened from the hub, so B goes back to the hub (session only) */
    ot_report_t train_report;  /* FIELD OPS (VMU): the auto-check at start (outpost_train_scan, main.c); session only */
    int train_new;             /* the check merged a character: its report is shown on the next OUTPOST visit, then cleared (session only) */
    ffr_table_t ff_table;      /* PAGE_FF_SCORES: the best sixteen runs (firefight_record.h), read from HALOFIRE at start by main.c, updated by level_firefight, saved by main.c */
    int ff_score_row, ff_saved;   /* the highlighted run; ff_saved: 1 the file is on the card, 0 no card or unwritten */
    unsigned ff_sides;         /* the sides this disc can host, one bit each; above MENU_FF_DISC_SHIFT 4 bits per side: the disc that hosts a side not here, 0 none (main.c sets it from level_firefight_sides) */
    unsigned ff_arenas[MENU_FF_SIDES];     /* per side (FF_SIDE_*): the ARENA row's picks its host offers, one bit each (main.c, level_firefight_arenas); 0: PURGATORY and TERMINUS */
    /* 14 restart the running level (pause menu), 1 new, 2 resume, 3 checkpoint, 4 abandon, 5
     * continue the VMU save, 6 DREAMCAST MAGIC (main.c level_gallery), 7 CREDITS (main.c
     * level_credits), 9 FIREFIGHT (main.c level_firefight), 17 MULTIPLAYER bots (MP ELF, main.c
     * level_multiplayer), 19 the other half's binary (F15.exec, main.c exec_hop; 18 is the MP
     * pause's CARNAGE), 20 MULTIPLAYER online ticket (MP ELF) */
    int launch_level;
    int save_present, save_map, save_difficulty, save_won;   /* a campaign save on the VMU (main.c reads its header): the CAMPAIGN page then offers CONTINUE */
    unsigned previous, direction;
    uint64_t repeat_at, hold_since;   /* hold_since: when the held direction started */
    uint32_t held_ms;                 /* how long the direction has been held */
    char load_error[145];             /* (145 + ach_row + skull_row + mp_crossplay + load_error_back + mp_armour + mp_name + extras_row:  menu_t keeps its size, the frame cache holds a copy) a failed level load, shown as a pop-up over the page until OK (menu_show_load_error); empty: none */
    uint8_t extras_row;               /* PAGE_EXTRAS: the row (EXTRAS_*) */
    uint8_t ach_row, skull_row;       /* PAGE_ACHIEVEMENTS: the highlighted row (of the shown ones); PAGE_SKULLS: the highlighted skull row (of the shipped ones) */
    uint8_t mp_crossplay;             /* UI-13 PC CROSSPLAY, FIND MATCH (MENU_XPLAY_FIND) and LOCAL (LAN) (MENU_XPLAY_LAN): HALOCFG byte 327 bits 4 and 5 as stored, kept by both ELFs; default OFF */
    uint8_t load_error_back;          /* the pop-up's kind, MENU_POP_*: 0 the failed load, 1 F15.exec's hop (main.c: no title, B BACK, Gouache 11-04), 2.. a MULTIPLAYER failure (menu_mp_fail); menu_show_load_error sets 0 */
    char mp_name[MENU_MP_NAME_LEN + 1]; /* UI-09 CUSTOMISE NAME: up to 8 characters A-Z 0-9 and a hyphen in place 2 or 3, a 0 ends it; empty reads SPARTAN; HALOCFG bytes 335..342 (both ELFs keep it) */
    uint8_t mp_armour;                /* UI-09 CUSTOMISE, HALOCFG byte 334 as stored, kept by both ELFs: bits 0-5 ARMOUR (0 not set yet, else 1 + the OpenCE profile_color_table row 0..17,
                                       * src/mp_colours.h), bits 6-7 SEX (11-05: MENU_MP_SEX_*, MULTIPLAYER's own; 0 in an older save: not set, the OUTPOST profile's) */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER   /* the MP ELF's -D (disc 3): the MULTIPLAYER page (PAGE_MP, below); the campaign's menu_t is as it was */
    uint32_t mp_lan_revision;   /* the LOCAL (LAN) list's change counter (src/net/menu_net.c): the title menu redraws only when menu_t changes, so a new row bumps it */
    int mp_allow_modem;   /* ALLOW MODEM (F-DC-HOST-BBA-LIST): 1 a BBA host takes dial-up players, then 4 players at most and no vehicles; 0 (default) broadband only; not saved */
    int mp_cap;    /* PLAYERS: most consoles in the room, host included; 0 = the link default (BBA 8, modem 2); menu_mp_cap() clamps it */
    int mp_late;   /* JOIN IN PROGRESS: 1 a new console may join a running match (default, F-NET-REJOIN); a rejoin into a held slot is always on */
    int mp_row, mp_type, mp_map, mp_bots, mp_team, mp_score, mp_skill;   /* the row (MP_ROW_*, or the browser's), MP_TYPE_* (SLAYER 0 ... RACE 6), the match map (MAP_MP_FIRST + mp_map), 0..7 bots, RED 0 / BLUE 1, menu_mp_score index, MP_SKILL_*; session only (HALOCFG unchanged) */
    uint8_t mp_custom_row;            /* CUSTOMISE: the row (MP_CUSTOM_*) */
    uint8_t mp_host_row, mp_round_edit, mp_lobby_page, mp_online_row, mp_big_row, mp_big_cur, mp_big_cap;   /* F-MP-ROOM-RULES: the lobby's row (0 START, 1 CHANGE GAME in a room back from a match, then LEAVE: menu_mp_host_rows, #487); SET UP MATCH is open from the room */
    int mp_round_keep[5];             /* type, map, bots, score, late, to put back on B */
    uint8_t mp_opt_row, mp_opt_page, mp_opt_sub;   /* GAME OPTIONS (UI-12): the hub's row (MPO_HUB_*), the page opened (MPO_PAGE_*), its row; the choices live in menu_mp_opt_store (menu_mp_opt.h) */
    uint8_t mp_pause;                 /* PAGE_PAUSE is a match's (level.c mp_pause_*: over the running game): its rows are MP_PAUSE_* */
    uint32_t mp_directory_revision;  /* invalidate cached menu when signed rows change */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC
    uint32_t mp_crossplay_revision;  /* the same for the public list */
#endif
    uint32_t mp_setup_revision;      /* asynchronous VMU readiness card */
    uint8_t mp_join_listed;   /* JOIN reached from a match-list row: no address, no port */
    uint8_t mp_join_row, mp_join_pos, mp_join_edit, mp_leave_row;   /* JOIN: the row (MP_JOIN_*), the digit edited (0..16), editing; LEAVE MULTIPLAYER: the row */
    uint8_t mp_start_wait;            /* the lobby's START alone (bots) with a link up: the link closes first, then the match (menu_update, once the link is down) */
    uint8_t mp_join_wait_s;           /* #484: seconds a join has waited for the host (menu_net_tick, 255 at most; 0 when no join is under way): the JOIN page's "no answer yet" */
    uint8_t mp_hub_row, mp_kind, mp_kind_row, mp_opt_back;   /* UI-13: the hub's row (MP_HUB_*, remembered), the match kind picked (MP_KIND_*), FIND MATCH / LOCAL (LAN)'s row, GAME OPTIONS opened from SET UP MATCH (B goes back there) */
    uint8_t mp_join_digits[MENU_MP_JOIN_DIGITS];   /* JOIN: the address and port as typed, session only */
#if DCE_OPENCE
    uint8_t mp_native;               /* PC native admission: session only, consumes old alignment byte; default OFF */
#endif
    menu_net_view_t mp_net;           /* HOST / JOIN / the dot: menu_net_tick */
#endif
    uint8_t language;                 /* F-LANG-TABLE: lang.h lang_t, HALOCFG byte 364; menu_init's 0 = English; no RESTORE DEFAULTS touches it */
    uint8_t subtitles;                /* F-LANG-TABLE SUBTITLES: MENU_SUBS_*, HALOCFG byte 365 */
} menu_t;
int menu_shadow_blocked(const menu_t *m, int value);   /* OBJECT SHADOWS in a running game: 1 for a value across the volume bit (needs a load); the type is live */
int menu_pause_locked(const menu_t *m, int row);   /* 2026-11-23: 1 for a VIDEO row that only takes effect at a load, in a running game (the pause menu): greyed, inert, one note (MENU_MAIN_ONLY_NOTE: set it from the main menu) */
/* PAGE_OP_IMPORT: the 64 case-sensitive symbols on a grid of 8 columns x 8 rows (cell k is opsh_alphabet[k]); the stages */
#define IMP_COLS 8
#define IMP_ROWS 8
#define IMP_CELLS (IMP_COLS * IMP_ROWS)
enum { IMP_GRID, IMP_CONFIRM, IMP_FULL, IMP_SENDHOME };   /* typing the code / the card of the decoded friend / the 8 held, pick one to send home / the last question */
static inline int menu_profile_row_shown(const menu_t *m, int row) { return row != PROFILE_FRIEND || (m->op.flags & OPS_F_CREATED) != 0; }   /* PROFILE_FRIEND only once the profile is made */
/* ROSTER rows: the OPS_ROSTER people, one row per imported friend (slot order), then the IMPORT row */
static inline unsigned menu_op_roster_rows(const menu_t *m) { return OPS_ROSTER + ops_import_count(&m->op) + 1u; }
static inline int menu_op_roster_import(const menu_t *m, int row) {   /* the import slot of a ROSTER row, -1 for a person or the IMPORT row */
    int k = row - OPS_ROSTER;
    if (k < 0) return -1;
    for (int i = 0; i < OPS_IMPORTS; i++) if (m->op.import[i].flags & 1u) { if (k == 0) return i; k--; }
    return -1;
}
static inline int menu_op_roster_row_of(const menu_t *m, unsigned slot) {   /* the ROSTER row of an import slot (0 when it is not held) */
    int row = OPS_ROSTER;
    for (unsigned i = 0; i < OPS_IMPORTS; i++) if (m->op.import[i].flags & 1u) { if (i == slot) return row; row++; }
    return 0;
}
/* the name the friend being imported will have: the next free counter of its TAG, after the slot a send home frees when that is the step on screen */
static inline void menu_imp_new_name(const menu_t *m, char out[8]) {
    unsigned used[OPS_IMPORTS], n = 0, c = 0;
    for (int i = 0; i < OPS_IMPORTS; i++) if ((m->op.import[i].flags & 1u) && !(m->imp_stage == IMP_SENDHOME && m->imp_pending && (unsigned)i == (unsigned)m->imp_slot) && !memcmp(m->op.import[i].tag, m->imp_decoded.tag, OPS_TAG_LEN)) used[n++] = m->op.import[i].counter;
    for (; c <= OPS_COUNTERS; c++) { unsigned k = 0; while (k < n && used[k] != c) k++; if (k == n) break; }
    char tag[OPS_TAG_LEN];
    dce_memcpy(tag, m->imp_decoded.tag, OPS_TAG_LEN);
    opsh_name(tag, c, out);
}
#define MENU_FF_DISC_SHIFT 8
/* The disc whose host map a side needs when this disc cannot host it (the FIGHT card's note, pass 2: "On disc 2: ..."), 0 none to ask for */
static inline unsigned menu_ff_side_disc(const menu_t *m, int side) { return side >= 0 && side < MENU_FF_SIDES ? m->ff_sides >> (MENU_FF_DISC_SHIFT + 4 * side) & 15u : 0u; }
/* FIGHT row: a side is offered when the disc can host it; QUARANTINE (side 2) only with OUTPOST_RELEASE */
static inline int menu_ff_side_ok(const menu_t *m, int side) { return side >= 0 && side < MENU_FF_SIDES && (m->ff_sides >> side & 1u) && (OUTPOST_RELEASE || side < 2); }
/* F-FF-DISC-PROMPT: the FIGHT row also offers a side another disc hosts (the card's "On disc n"); START asks for that disc (main.c ff_disc_ready), as a contract does */
static inline int menu_ff_side_pickable(const menu_t *m, int side) { return menu_ff_side_ok(m, side) || menu_ff_side_disc(m, side) != 0; }
/* FIREFIGHT's PLAYERS row (OUTPOST_RELEASE): a match seats the recruited bots of the ROSTER seats, in seat order (outpost_team.h ot_apply's rule), so the row offers 1 + that many players and no more.
 * ids[] gets the seated roster rows (up to three); without OUTPOST_RELEASE the three companions are always there. The stored choice (HALOFIRE) is kept as it is; what the page shows and steps is the choice clamped. */
static inline unsigned menu_ff_bots_seated(const menu_t *m, uint8_t ids[OPS_SLOTS]) {
    unsigned n = 0;
    if (!OUTPOST_RELEASE) return OPS_SLOTS;
    for (unsigned s = 0; s < OPS_SLOTS; s++) {
        const unsigned id = m->op.slot[s];
        if (ops_id_recruited(&m->op, id)) { if (ids) ids[n] = (uint8_t)id; n++; }   /* a recruited roster bot (id < 21) or a kept friend (21..28): ot_apply seats both */
    }
    return n;
}
static inline unsigned menu_ff_players_max(const menu_t *m) { return 1u + menu_ff_bots_seated(m, NULL); }
static inline unsigned menu_ff_players_of(const menu_t *m, unsigned stored) { const unsigned top = menu_ff_players_max(m); return stored > top ? top : stored; }
#define MENU_FF_FREEPLAY_MASK 0xF03Fu   /* picks 0..5 and 12..15 stay free play too (2026-10-25 arenas; a contract plays the same piece, outpost_chain.h opc_pick_is_contract, but a custom run writes nothing to the chain); 6..11 are legacy contract-only rooms */
/* FIREFIGHT's ARENA row: the picks the chosen side's host offers (one bit each, MENU_FF_ARENAS; none known: the flat PURGATORY and TERMINUS), and a choice kept inside them. */
static inline unsigned menu_ff_arena_mask(const menu_t *m) {
    const unsigned mask = (m->ff_side >= 0 && m->ff_side < MENU_FF_SIDES ? m->ff_arenas[m->ff_side] : 0u) & MENU_FF_FREEPLAY_MASK;
    return mask ? mask : 3u;
}
static inline void menu_ff_arena_fit(menu_t *m) {
    const unsigned mask = menu_ff_arena_mask(m);
    if (m->ff_arena < 0 || m->ff_arena >= MENU_FF_ARENAS || !(mask >> m->ff_arena & 1u)) {
        m->ff_arena = 0;
        while (m->ff_arena < MENU_FF_ARENAS - 1 && !(mask >> m->ff_arena & 1u)) m->ff_arena++;
    }
}

void menu_init(menu_t *menu);
/* The MAIN MENU rows shown now. With a campaign running (m->campaign_active: the pause / main menu over it) OUTPOST FIREFIGHT, DREAMCAST MAGIC and DISCOGRAPHY are not listed at all ( * 2026-10-25: they drop the map in memory, so they belong to the title); CAMPAIGN (RESUME), SETTINGS, VIDEO, CONTROLS and CREDITS stay. From the title every row shows. menu_main_order stays the one
 * table of the order; main_row is a row of THIS list. */
int menu_main_rows(const menu_t *menu);
int menu_recording_rows(const menu_t *menu);          /* RECORDINGS: the rows listed (the LEGENDARY ending is absent until seen) */
int menu_recording_id(const menu_t *menu, int row);   /* a listed row -> src/theatre.h recordings[] */
int menu_main_id(const menu_t *menu, int row);   /* the id (main_id_t) of a shown row, CAMPAIGN for a row out of range */
int menu_main_shown_row_of(const menu_t *menu, int id);   /* the shown row of an id, -1 when it is hidden or switched off */
/* The live test of 768x480 WIDE ended: accepted sets the resolution (and the wide rules, video_wide_fix); anything else leaves every value as it was. Clears wide_test. */
void menu_wide_result(menu_t *menu, int accepted);
/* The live test screen (PAGE_WIDE_TEST, drawn by main.c in the 768x480 mode): focus on CANCEL, ACCEPT CHANGES is LEFT then A; A on CANCEL, B or WIDE_TEST_MS without
 * a decision cancel. step returns -1 while it runs, 0 cancelled, 1 accepted; it reads the pad only, so it works on a blank screen. */
#define WIDE_TEST_MS 10000
void menu_wide_test_begin(menu_t *menu, uint64_t now);
int menu_wide_test_step(menu_t *menu, unsigned input, uint64_t now);
/* The QUALITY label: video_preset_of with the resolution compared (ignore_res 0) or not (a
 * running game cannot change it). */
int video_preset_match(const video_t *v, int ignore_res);
void menu_sanitize(menu_t *menu);   /* clamp every persistent field to its valid range (used after loading a save) */
menu_sound_t menu_update(menu_t *menu, unsigned input, uint64_t now);
#define MENU_FILTER_POP_MS 4000u    /* #199 the FILTER note card: gone by itself after 4 s */
#define MENU_FILTER_POP_FADE_MS 100u   /* ... fading in and out over 6 frames */
/* Finishes a capture: binds the pressed input (CONTROLS_CAPTURE_CLEAR empties the slot, 0 cancels) to the cursor's slot. */
#define CONTROLS_CAPTURE_CLEAR 0xffffu
void menu_remap_apply(menu_t *menu, unsigned input);
/* After a capture: the menu input to use this frame, 0 while the press that ended the capture (START to clear, a bound A) is still held; else that press is ACCEPT and opens the capture again (b12). */
unsigned menu_remap_settle(menu_t *menu, unsigned input);
/* Shared bounded text layout for modal help; preserves explicit newlines. */
#define MENU_HELP_COLUMNS 48
#define MENU_HELP_VISIBLE 10
const char *menu_help_line(const char *text, char line[MENU_HELP_COLUMNS + 1]);
/* LEVEL select: is this map selectable? Every map on both discs, always, for now (2026-10-22: dev: all ten available; later only what a save
 * game has unlocked). The ONE place a save's unlocks plug in; a map on the other disc is still selectable (starting it asks for the disc: src/disc_prompt.c). */
int menu_map_unlocked(unsigned map);
/* DREAMCAST MAGIC's unlocks (2026-10-23: "once people unlock him, he and the song stay unlocked. Tie it to settings VMU save"): the hidden Halo 2
 * Chief found (the first A on his blank row) names his row on every later visit and adds the HALO 2 THEME track and the HALO 2: OLD MOMBASA backdrop. */
#define MENU_UNLOCK_H2_CHIEF 1u
/* The first start asks which control scheme the player has (2026-10-24: platform UI, not OpenCE). The answer is a by-content bit of the same byte 321, no version step: a save
 * without the bit (or no save at all, or a 321 byte save) asks once, the answer sets it and the settings save. */
#define MENU_FLAG_SCHEME_ASKED 2u
/* SETTINGS > MASTER CHIEF: 0 the first model, 1 the alternate one (level_set_alt_chief). Bit 2 of the same byte 321, no version step; offered and honoured only
 * with MENU_UNLOCK_H2_CHIEF; RESTORE DEFAULTS clears it, never the unlock. */
#define MENU_FLAG_ALT_CHIEF 4u
/* The OBJECT SHADOWS presets of 2026-10-24 (Performance FAIRY, Fidelity FOGGY HILL (HIGH)): a save
 * that was exactly one of those presets with the
 * old FOGGY HILL takes the new value once (settings_unpack); this bit of byte 321 records that it ran, no version step. */
#define MENU_FLAG_SHADOW_PRESETS 8u
/* Performance's DRAW DISTANCE went from 50% to 30% (2026-10-25: Performance must be lower than Balanced's 40%): a save that was exactly Performance with 50% takes 30% once
 * (settings_unpack); this bit of byte 321 records that it ran, no version step. */
#define MENU_FLAG_DRAW30 16u
#define MENU_UNLOCK_MASK 31u    /* byte 321 bits 0-4: the unlocks and flags above; bits 5-7 hold RUMBLE STRENGTH (settings.c) */
#define MENU_RUMBLE_SHIFT 5
#define RUMBLE_STRENGTH_STEPS 7
#define RUMBLE_STRENGTH_DEFAULT 3   /* 75 % (2026-10-29; was 100 %, the tuned level, index 4) */
int menu_rumble_percent(int index);                   /* 0 OFF, 25, 50, 75, 100, 125, 150; an index out of range reads the default, 75 */
int menu_settings_rows(const menu_t *m);              /* SETTINGS_ROWS, or SETTINGS_ROWS_MAX when the MASTER CHIEF row is offered */
int menu_settings_row_id(const menu_t *m, int row);   /* the SROW_* id of a SETTINGS row */
int menu_subtitles_on(const menu_t *m);              /* SUBTITLES as it reads: the stored choice, or follow the language */
/* #159 (Gouache): a stepped row's value at an end hides the chevron that would do nothing (its space kept); a wrapping or flipping row keeps both */
#define MENU_END_FIRST 1u   /* LEFT does nothing */
#define MENU_END_LAST 2u    /* RIGHT does nothing */
unsigned menu_video_row_ends(const menu_t *m, int id);                  /* a VIDEO / DEBUG row by id (video_row_id_t) */
unsigned menu_row_ends(const menu_t *m, menu_page_t page, int row);   /* CONTROLS LOOK SPEED / RUMBLE, AUDIO MUSIC VOLUME, the campaign's DIFFICULTY; 0 any other */
int menu_help_lines(const char *text);
/* The pad's part of the menu input (controls_dc.c adds START and the keyboard): D-pad and left stick for UP / DOWN / LEFT / RIGHT, A, B, the triggers for the tabs. With a second analog stick (PantherDC,
 * USB4Maple: controls_input_t.second_stick) the right stick UP / DOWN also gives UP / DOWN, the same threshold, in the menus only. One bit per direction, so the D-pad and the sticks never fire twice. */
unsigned menu_pad_input(const controls_input_t *in);
/* The keyboard's part of the menu input (controls_dc.c adds it when a keyboard is plugged in, as HID usages): the arrows, Enter or Space for A, Escape or Backspace for B,
 * Q / PgUp and E / PgDn for the tabs. Any other key gives 0. */
unsigned menu_key_input(const controls_input_t *in);
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* A character typed on a keyboard (A-Z, 0-9, '-', 8 for Backspace) while the
 * Customise name is being edited; ignored anywhere else. */
void menu_type(menu_t *m, char c);
#endif
/* A level load failed (main.c, after level_campaign / level_firefight): the whole text is shown as a pop-up until A, ENTER, START or B dismisses it. While it is up the page behind
 * gets no input (menu_update swallows every press but those). NULL or empty text shows nothing. */
void menu_show_load_error(menu_t *m, const char *text);
#if defined(DCE_DISC_GATE) && DCE_DISC_GATE
/* DISC GATE (GD-ROM images only, Makefile DISC_GATE): the one pop-up of every disc prompt the menu asks for (2026-12-04, generic): no title, B BACK only (A does not
 * close it: the caller passes B alone), kind MENU_POP_DISC drawn as the hop card. menu_disc_gate: main.c's modal for a network JOIN (the match maps'
 * disc, disc_prompt.h disc_gate_run with the menu drawing): 1 the disc reads, 0 B. Set by main.c; NULL in a host test. */
void menu_disc_popup(menu_t *m, unsigned disc);
extern int (*menu_disc_gate)(menu_t *m);
#endif
unsigned menu_pad_dpad(const controls_input_t *in);   /* only the D-pad's four directions as INPUT_* bits (the gallery's KEY LIGHT grab keeps these and drops the sticks') */
#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER
/* MULTIPLAYER hub and shared setup (MP ELF only). User-requested navigation around
 * existing offline and network paths; OpenCE port/linux/game/menu_functions.c:
 * multiplayer_mode_set / multiplayer_host keep mode selection separate from setup.
 * LOCAL remains the offline-bot adaptation, launch_level 17 in main.c.
 * Outside the menu_page_t list (its line is pinned and the campaign's enum stays as it is): the next value after it. */
#define PAGE_MP ((menu_page_t)(PAGE_DEBUG + 1))
/* UI-13 (docs/archive/ui/MP_OPTIONS_TREE.md "FINAL: MULTIPLAYER by type"): PAGE_MP is SET UP MATCH, reached from a FIND MATCH, LOCAL (LAN) or HEAD-TO-HEAD (IP) HOST; its START opens the
 * lobby (PAGE_MP_HOST). PC CROSSPLAY shows from LOCAL (LAN) only (the type page's own bit); START over a map crossplay cannot play does nothing. */
enum { MP_ROW_TYPE, MP_ROW_MAP, MP_ROW_XPLAY, MP_ROW_BOTS, MP_ROW_TEAM, MP_ROW_SCORE, MP_ROW_SKILL, MP_ROW_CAP, MP_ROW_LATE, MP_ROW_MODEM, MP_ROW_VEHICLES, MP_ROW_OPTIONS, MP_ROW_START, MP_ROWS };   /* GAME TYPE, MAP, PC CROSSPLAY, BOTS, TEAM (team types only), SCORE, BOT SKILL, JOIN IN PROGRESS (network rules only), GAME OPTIONS, START */
/* the MULTIPLAYER hub (MAIN's row) and the FIND MATCH / LOCAL (LAN) page; HEAD-TO-HEAD (IP) is PAGE_MP_JOIN with a HOST row (MP_JOIN_HOST). OpenCE: LOCAL (LAN) = "LAN"
 * (strings.xml join_game_mode); HEAD-TO-HEAD (IP) ADAPTs its SERVER ADDRESS page; FIND MATCH is the signed directory (PAGE_MP_BROWSER, and a listed host). */
#define PAGE_MP_HUB ((menu_page_t)(PAGE_DEBUG + 9))
#define PAGE_MP_KIND ((menu_page_t)(PAGE_DEBUG + 10))
/* F-MP-CONSOLE-LIST (Gouache FINAL, 2026-11-23): the hub rows are ids; FIND MATCH is the crossplay list (Chupathingy's public list, joined by the native session: tracker row F-MP-CONSOLE-LIST) (PAGE_MP_KIND with native admission on: JOIN, HOST) and shows only
 * in a crossplay image (DCE_OPENCE; 11-05 rule: hidden, no faint row, like the old PC CROSSPLAY row). CONSOLE LIST is the signed console list (PAGE_MP_KIND, native off: ONLINE SETUP,
 * JOIN, HOST); ONLINE SETUP is its first row, no longer a hub row. mp_hub_row holds an id; menu_mp_hub_shown says which ids are on screen. */
enum { MP_HUB_OFFLINE, MP_HUB_ONLINE, MP_HUB_FIND, MP_HUB_CONSOLE, MP_HUB_LAN, MP_HUB_H2H, MP_HUB_CUSTOM,
       MP_HUB_OPTIONS, MP_HUB_ROWS };   /* her new MULTIPLAYER menu 2026-11-30: PLAY ONLINE is the one online row (CROSSPLAY ON -> the FIND MATCH list, OFF -> the CONSOLE LIST); FIND and CONSOLE stay as ids the PLAY ONLINE page opens, never on the hub */   /* OFFLINE (BOTS) first (the cursor's first stop, Gouache 11-05); a hairline between HEAD-TO-HEAD (IP) and CUSTOMISE */
static inline int menu_mp_hub_shown(int id) {
    return id != MP_HUB_FIND && id != MP_HUB_CONSOLE;
}
/* PLAY ONLINE (2026-11-30): CROSSPLAY ON / OFF (remembered: the saved MENU_XPLAY_FIND bit; a build without the Chupathingy list has no row) and GO ONLINE, nothing else.
 * GO ONLINE opens what FIND MATCH (ON) or CONSOLE LIST (OFF) opened before. */
#define PAGE_MP_ONLINE ((menu_page_t)(PAGE_DEBUG + 16))
/* A room of more than MP_BIG_ROOM players asks first (PROCEED / BACK, the cursor on BACK): the Dreamcast's recommended most. */
#define PAGE_MP_BIG ((menu_page_t)(PAGE_DEBUG + 17))
#define MP_BIG_ROOM 16
enum { MP_ONLINE_XPLAY, MP_ONLINE_GO };
static inline int menu_mp_online_has_xplay(void) {
#if DCE_OPENCE
    return 1;
#else
    return 0;
#endif
}
static inline int menu_mp_online_xplay(const menu_t *m) { return menu_mp_online_has_xplay() && (m->mp_crossplay & MENU_XPLAY_FIND) != 0; }
/* the id of the next shown hub row from `row` in direction `dir` (+1 / -1), wrapping */
static inline int menu_mp_hub_step(int row, int dir) {
    do row = (row + dir + MP_HUB_ROWS) % MP_HUB_ROWS; while (!menu_mp_hub_shown(row));
    return row;
}
/* the shown row nearest to a stored id (an id that is hidden in this image reads as the first row) */
static inline int menu_mp_hub_row_of(int id) { return id >= 0 && id < MP_HUB_ROWS && menu_mp_hub_shown(id) ? id : MP_HUB_OFFLINE; }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
/* MULTIPLAYER > ONLINE SETUP: the card's status (set up, valid until a date, or not set up) and its one action (SET UP, RENEW NOW, CHECK VMU). B cancels a running setup; the link a setup opened closes with that cancel or a failed setup, and is handed on when the setup finishes. */
#define PAGE_MP_SETUP ((menu_page_t)(PAGE_DEBUG + 15))   /* + 12 is PAGE_SKULLS, + 13 PAGE_MP_BROWSER, + 14 PAGE_FILTER_ASK (the two were both + 14 after the PR #222 merge: ONLINE SETUP opened the TV FILTER question) */
#endif
enum { MP_KIND_FIND, MP_KIND_LAN, MP_KIND_H2H, MP_KIND_OFFLINE };   /* menu_t mp_kind: the hub row picked. OFFLINE (BOTS): SET UP MATCH with the bots unlocked (1..7), no CROSSPLAY row, START begins the match at once: no link, no lobby */
static inline int menu_mp_offline(const menu_t *m) { return m->mp_kind == MP_KIND_OFFLINE; }
enum { MP_KIND_XPLAY, MP_KIND_JOIN, MP_KIND_HOST, MP_KIND_ROWS, MP_KIND_SETUP = MP_KIND_XPLAY };   /* LOCAL (LAN): CROSSPLAY, JOIN, HOST. CONSOLE LIST (kind FIND, native off): ONLINE SETUP (a console setup build only), JOIN, HOST. FIND MATCH (kind FIND, native on): JOIN, HOST */
/* HOST / JOIN (F-NET-JOIN-UI, a DEPARTURE: OpenCE joins from a LAN broadcast list, network_client_manager.c:586 / :648; a broadcast never crosses a modem or a
 * router, so the address is typed) and LEAVE MULTIPLAYER (the confirm when leaving would close the link). Look: her sheet 3 (2026-11-03). */
#define PAGE_MP_HOST ((menu_page_t)(PAGE_DEBUG + 2))
#define PAGE_MP_JOIN ((menu_page_t)(PAGE_DEBUG + 3))
#define PAGE_MP_LEAVE ((menu_page_t)(PAGE_DEBUG + 4))
/* FIND MATCH > JOIN: the signed match list (F-PVP-DCE-DIRECTORY). Listed rows hide the address; DIRECT CONNECT opens PAGE_MP_JOIN. */
#define PAGE_MP_BROWSER ((menu_page_t)(PAGE_DEBUG + 13))
enum { MP_JOIN_ADDRESS, MP_JOIN_PORT, MP_JOIN_GO, MP_JOIN_ROWS, MP_JOIN_HOST = MP_JOIN_ROWS };   /* ADDRESS, PORT, JOIN (STATUS is a line, not a row); HEAD-TO-HEAD (IP) adds HOST */
static inline int menu_mp_join_rows(const menu_t *m) { return MP_JOIN_ROWS + (m->mp_kind == MP_KIND_H2H); }
#if DCE_OPENCE
/* Native admission status, separate from DN refusal codes. No launch implied. */
enum { MENU_NATIVE_WAIT_PLAYER = 1, MENU_NATIVE_UNSUPPORTED,
       MENU_NATIVE_GAME_PENDING, MENU_NATIVE_REJECTED, MENU_NATIVE_CONNECTION, MENU_NATIVE_GAME_RUNNING, MENU_NATIVE_SETUP,
       MENU_NATIVE_VERSION,
       MENU_NATIVE_NO_VPN,   /* the host refused our address: a VPN, Tor or data centre one (halo_join_reasons.h JOIN_REASON_NO_VPN, codes 8 and 9) */
       MENU_NATIVE_PASSWORD, MENU_NATIVE_FULL, MENU_NATIVE_NOT_OPEN, MENU_NATIVE_DISCORD, MENU_NATIVE_ADDRESS_FULL,   /* src/net/join_reasons.h: codes 3, 4, 5, 10-12, 13 (F-MP-JOIN-REASONS-L8) */
       MENU_NATIVE_GAME_OVER,
       MENU_NATIVE_RULES, MENU_NATIVE_MAP,
       MENU_NATIVE_MODE };   /* #538: the host's game type is not one a native match plays (BAD_RULES on an engine past Race, or a refused variant: opence_content_variant_refused) */   /* #501: the host's rules (opence_content BAD_RULES) or map (BAD_MAP) are not ones this disc plays: the cause named on the lobby line */   /* the game ended and the room closed after its report: no next-round stay yet (F-MP-LOBBY-C13-INTERIM) */
#endif
enum { MP_LEAVE_STAY, MP_LEAVE_DISCONNECT, MP_LEAVE_ROWS };
/* CUSTOMISE (UI-09, docs/archive/ui/CUSTOMISE_BRIEF.md "Her rows", Gouache): what other players see of you. NAME is menu_t mp_name (8 characters, HALOCFG 335..342; the
 * OUTPOST TAG stays 4 and is not touched), COLOUR is mp_armour bits 0-5 (byte 334), SEX its bits 6-7 (its own, changed any time; not set yet: the OUTPOST profile's gender, so nobody's body flips on update). B or DONE: back to MULTIPLAYER. */
#define PAGE_MP_CUSTOM ((menu_page_t)(PAGE_DEBUG + 5))
/* GAME OPTIONS (UI-12, docs/archive/ui/MP_OPTIONS_TREE.md): the hub (MODE, PLAYERS, ITEMS, INDICATORS, DREAMCAST, RESTORE DEFAULTS) and the page a hub row opens. PAGE_DEBUG + 6 is EXTRAS. */
#define PAGE_MP_OPT ((menu_page_t)(PAGE_DEBUG + 7))
#define PAGE_MP_OPTP ((menu_page_t)(PAGE_DEBUG + 8))
enum { MP_CUSTOM_NAME, MP_CUSTOM_COLOUR, MP_CUSTOM_SEX, MP_CUSTOM_DONE, MP_CUSTOM_ROWS };   /* 11-04: NAME, COLOUR, SEX */
#define MENU_MP_ARMOURS 18   /* OpenCE profile_color_table rows (src/mp_colours.h MP_PROFILE_COLOURS; main.c asserts it) */
#define MENU_MP_ARMOUR_BITS 63u
#define MENU_MP_ARMOUR_DEFAULT 0u   /* the row a match uses when none is stored (white); a new player gets a random row at boot (main.c) */
int menu_mp_name_rejected(void);   /* 1 while the last typed name was refused as reserved (the NAME note says so) */
enum { MENU_MP_SEX_UNSET, MENU_MP_SEX_MALE, MENU_MP_SEX_FEMALE };   /* mp_armour >> 6 (3 reads as MALE) */
static inline int menu_mp_female(const menu_t *m) { return m->mp_armour >> 6 ? m->mp_armour >> 6 == MENU_MP_SEX_FEMALE : m->op.gender == OPS_GENDER_FEMALE; }
static inline int menu_mp_armour(const menu_t *m) { return m->mp_armour & MENU_MP_ARMOUR_BITS ? (m->mp_armour & MENU_MP_ARMOUR_BITS) - 1 : 0; }   /* the row; main.c seeds an unset one at boot (0-2 random, the brief) */
static inline int menu_mp_opt_page(menu_page_t p) { return p == PAGE_MP_OPT || p == PAGE_MP_OPTP; }
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
static inline int menu_mp_net_page(menu_page_t p) { return p == PAGE_MP_HOST || p == PAGE_MP_JOIN || p == PAGE_MP_LEAVE || p == PAGE_MP_SETUP; }
#else
static inline int menu_mp_net_page(menu_page_t p) { return p == PAGE_MP_HOST || p == PAGE_MP_JOIN || p == PAGE_MP_LEAVE; }
#endif
static inline int menu_mp_page(menu_page_t p) { return p == PAGE_MP || p == PAGE_MP_HUB || p == PAGE_MP_ONLINE || p == PAGE_MP_BIG || p == PAGE_MP_KIND || p == PAGE_MP_BROWSER || p == PAGE_MP_CUSTOM || menu_mp_opt_page(p) || menu_mp_net_page(p); }
/* PC native admission (MP_OPENCE images only): session-only, never the saved CROSSPLAY rows. */
static inline int menu_mp_crossplay_on(const menu_t *m) {
#if DCE_OPENCE
    return m->mp_native != 0;
#else
    (void)m; return 0;
#endif
}
/* The page behind the hub's CONSOLE LIST row: kind FIND with native admission off (the signed console list). FIND MATCH is the same kind with it on. */
static inline int menu_mp_console_list(const menu_t *m) { return m->mp_kind == MP_KIND_FIND && !menu_mp_crossplay_on(m); }
/* The first row of the kind page: FIND MATCH has no CROSSPLAY row (always native, F-MP-CONSOLE-LIST); CONSOLE LIST starts on ONLINE SETUP in a console setup build and on JOIN otherwise; LOCAL (LAN) has its CROSSPLAY */
static inline int menu_mp_kind_first(const menu_t *m) {
    if (m->mp_kind != MP_KIND_FIND) return MP_KIND_XPLAY;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
    return menu_mp_crossplay_on(m) ? MP_KIND_JOIN : MP_KIND_SETUP;
#else
    return MP_KIND_JOIN;
#endif
}
/* The joined guest's LOBBY rows (F-LOBBY16): READY <-> NOT READY and LEAVE in a DC-hosted room; a PC host's room (native admission, no ready on its wire: Delta has none)
 * START SOONER and LEAVE on a player host, LEAVE only on a dedicated server (C10/L7, Delta peer.md "Lobby ready"; mp_net.can_start bit 0, menu_net.c native_tick). */
static inline int menu_mp_lobby_guest_rows(const menu_t *m) { return menu_mp_crossplay_on(m) ? 1 + (m->mp_net.can_start & 1) : 2; }
/* The last row of the kind page: #483 (Gouache 11-30): no HOST row where this build cannot host the match (a PC crossplay host: FIND MATCH, and LOCAL (LAN) with CROSSPLAY PC in POC) */
static inline int menu_mp_kind_last(const menu_t *m) {
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
    return menu_mp_crossplay_on(m) ? MP_KIND_JOIN : MP_KIND_HOST;
#else /* POC-ONLY BASELINE */
    return m->mp_kind == MP_KIND_FIND && menu_mp_crossplay_on(m) ? MP_KIND_JOIN : MP_KIND_HOST;
#endif /* POC-ONLY END */
}
/* PC CROSSPLAY of the kind picked (HEAD-TO-HEAD (IP) has none). ON: no bots and only the maps both sides have (menu_mp_map_shared). The lock is the setting, fail-safe: a guest is only ever a DCE console (net_proto.h net_host_join_request takes a HELLO with NET_MAGIC, NET_PROTO and this
 * build, any other is refused), so no wire field has to say "PC" for the count to be 0. main.c passes 0 bots while it holds; the saved count is untouched. */
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
static inline int menu_mp_crossplay(const menu_t *m) { return menu_mp_crossplay_on(m) && (m->mp_kind == MP_KIND_FIND || m->mp_kind == MP_KIND_LAN); }
#else /* POC-ONLY BASELINE */
static inline int menu_mp_crossplay(const menu_t *m) { return m->mp_crossplay & (m->mp_kind == MP_KIND_FIND ? MENU_XPLAY_FIND : m->mp_kind == MP_KIND_LAN ? MENU_XPLAY_LAN : 0u); }
#endif /* POC-ONLY END */
/* LOCAL (LAN) CROSSPLAY: NONE, PC (no bots, the 13 Halo CE maps; Parity 11-05: OpenCE ui_widget_game_data_input_functions.c:2425-2495 maps 0-12). Upstream's XBOX value went with its probe (F-MP-XBOX-PROBE, left out): a saved bit 6 reads NONE and is kept. */
enum { MENU_LAN_NONE, MENU_LAN_PC, MENU_LAN_XPLAYS };
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
static inline int menu_mp_lan_xplay(const menu_t *m) { return menu_mp_crossplay_on(m) ? MENU_LAN_PC : MENU_LAN_NONE; }
#else /* POC-ONLY BASELINE */
static inline int menu_mp_lan_xplay(const menu_t *m) { return m->mp_crossplay & MENU_XPLAY_LAN ? MENU_LAN_PC : MENU_LAN_NONE; }
#endif /* POC-ONLY END */
/* F-DC-HOST-BBA-LIST (2026-11-23): a console on a phone line HOSTS one-on-one only (Slayer to 10, no bots, no vehicles); a BBA host may ALLOW MODEM, then 4 players at most and no
 * vehicles. The link is the one the menus hold (F-NET-CONNECT-FIRST), so the row reads it the moment SET UP MATCH opens. */
#define MP_MODEM_HOST_SCORE 10   /* kills: the phone line's match */
static inline int menu_mp_modem_host(const menu_t *m) { return m->mp_kind != MP_KIND_OFFLINE && m->mp_net.link == NET_LINK_MODEM; }
static inline int menu_mp_dialup_room(const menu_t *m) { return menu_mp_modem_host(m) || (m->mp_kind != MP_KIND_OFFLINE && m->mp_allow_modem); }   /* vehicles are off */
static inline int menu_mp_bots_locked(const menu_t *m) { return menu_mp_crossplay(m) || menu_mp_modem_host(m); }
int menu_mp_map_shared(int map);   /* the map index (MAP_MP_FIRST + map) is one a PC has too: a Halo CE map, not a Halo 2 arena on a CE folder (map.c mp_maps folder != id) */
/* The link for those pages: src/net/menu_net.c (MP ELF only, over net_play.h). Weak: NULL in a host test that links menu.c alone, where HOST / JOIN do
 * nothing. Game thread only; none of them waits (the bring-up and the close run on the link's work thread). */
/* Definitions must be strong: COFF/Clang otherwise leaves these weak hooks
 * unresolved even when menu_net.c is linked. Menu-only tests keep null hooks. */
#ifdef MENU_NET_IMPLEMENTATION
#define MENU_NET_OPTIONAL
#else
#define MENU_NET_OPTIONAL __attribute__((weak))
#endif
void menu_net_tick(menu_t *m) MENU_NET_OPTIONAL;    /* every frame (menu_update): poll, then m->mp_net; LINK FAILED closes the link (Senior) */
struct directory_browser_view;
void menu_directory_refresh(menu_t *m) MENU_NET_OPTIONAL;
void menu_mp_open_list(menu_t *m);   /* menu.c: the online match list, fetched at once */
void menu_directory_cancel(void) MENU_NET_OPTIONAL;
const struct directory_browser_view *menu_directory_view(void) MENU_NET_OPTIONAL;
const menu_xp_roster_t *menu_xp_roster(void) MENU_NET_OPTIONAL;
int menu_xp_host_tag(void) MENU_NET_OPTIONAL;   /* the joined game's host tag: 0 none (the list did not say), 1 DEDICATED SERVER, 2 PLAYER HOSTED (menu_native_details.h) */
int menu_xp_row_host_tag(unsigned row) MENU_NET_OPTIONAL;   /* #493: the JOIN list's selected row (0-based on the page): MENU_HOST_TAG_*, the details pane's first line */
const char *menu_net_room_name(void) MENU_NET_OPTIONAL;   /* 12-03: the joined room's name (list / LAN / address), NULL when none */
int menu_directory_join(menu_t *m, unsigned row) MENU_NET_OPTIONAL;
#if defined(DCE_CHUPATHINGY_POC) && DCE_CHUPATHINGY_POC /* POC-ONLY BEGIN */
int menu_directory_page(menu_t *m, int delta) MENU_NET_OPTIONAL;
int menu_directory_modem(const menu_t *m) MENU_NET_OPTIONAL;
#else /* POC-ONLY BASELINE */
#endif /* POC-ONLY END */
struct directory_setup_view;
const struct directory_setup_view *menu_online_view(void) MENU_NET_OPTIONAL;
void menu_online_cancel(void) MENU_NET_OPTIONAL;
#if defined(DIRECTORY_CONSOLE_SETUP) && DIRECTORY_CONSOLE_SETUP
int menu_online_capture(void) MENU_NET_OPTIONAL;   /* console setup running: only BACK reaches the menu */
void menu_online_open(menu_t *m) MENU_NET_OPTIONAL;   /* ONLINE SETUP page opened: check the VMU (a console record syncs by itself) */
void menu_online_act(menu_t *m) MENU_NET_OPTIONAL;    /* A on that page: SET UP (offer, link, silent key, save), RENEW NOW (a fresh signed-time sync) or CHECK VMU */
#endif
int menu_net_host(menu_t *m) MENU_NET_OPTIONAL;     /* HOST: open or keep the link, wait for a player, this page's setup and callsign */
int menu_net_ready_toggle(menu_t *m) MENU_NET_OPTIONAL;   /* F-LOBBY16: a guest's READY <-> NOT READY (DC-hosted room, wire v8) */
int menu_net_start_sooner(void) MENU_NET_OPTIONAL;   /* C10/L7: a PC player host's lobby: ask its countdown to hurry (one packet 17 a press); 0 not sent */
int menu_net_host_ready(void) MENU_NET_OPTIONAL;    /* #483: the last link's workers are done: a START held for them presses again (mp_start_wait 3) */
int menu_net_joining(void) MENU_NET_OPTIONAL;       /* #484: a join is under way (picked, reaching the host, or waiting for its answer): B cancels it, REFRESH and DISCONNECT wait */
int menu_net_join_busy(void) MENU_NET_OPTIONAL;     /* #484: a join is under way or still closing: no list fetch starts beside it */
void menu_net_host_refused(const menu_t *m, const char *why) MENU_NET_OPTIONAL;   /* #483: the one MPHOST row of a HOST press the menu refuses itself */
int menu_net_join(menu_t *m) MENU_NET_OPTIONAL;     /* JOIN: the address and port typed (m->mp_join_digits) */
int menu_net_start(void) MENU_NET_OPTIONAL;        /* host READY -> LOAD; authoritative checks repeated on press */
int menu_net_room(void) MENU_NET_OPTIONAL;         /* after a match: 1 host, 2 guest of a room still up, 0 none */
int menu_net_round_rules(menu_t *m) MENU_NET_OPTIONAL;   /* in a room back from a match: this map and these rules for the next round */
int menu_net_load_ready(void) MENU_NET_OPTIONAL;   /* current LOAD not yet taken by the level */
void menu_net_end(void) MENU_NET_OPTIONAL;          /* B on HOST / JOIN: the session ends (BYE), the link stays */
void menu_net_leave(void) MENU_NET_OPTIONAL;        /* DISCONNECT, or START with bots: the session ends, the link closes */
#if DCE_OPENCE
int menu_net_crossplay(menu_t *m, int enabled) MENU_NET_OPTIONAL;
#endif
int menu_console_list_gated(void) MENU_NET_OPTIONAL;   /* F-MP-CONSOLE-LIST: 1 when the CONSOLE LIST has nothing to join or list on (a console setup disc with no DIRDCE.CFG): the hub row is faint, A does nothing, its note says so. NULL / 0: not gated */
int menu_net_connecting(void) MENU_NET_OPTIONAL;   /* F-NET-STARTING-REFUSAL: the held link is still dialling: a CROSSPLAY toggle or a JOIN refused now says Still connecting (the JOIN site builds in every MP build) */
#undef MENU_NET_OPTIONAL
uint32_t menu_mp_join_ip(const menu_t *m);              /* the typed address (a << 24 | ...), 0 when it is not one a host can have */
uint16_t menu_mp_join_port(const menu_t *m);            /* the typed port, 0 when none */
/* 11-05: every MULTIPLAYER failure is a pop-up with the plain reason (Gouache's box and words, docs/archive/ui/MP_OPTIONS_TREE.md "MULTIPLAYER failure
 * pop-ups"; Parity checks each is true to its cause), never a silent return; the serial row the link / session prints stays. menu_mp_fail shows one: the
 * reason's title (MENU_POP_*) in load_error_back, its words in load_error. Returns the menu tick (MENU_MOVE) for the press that caused it. */
enum { MP_FAIL_ADDRESS, MP_FAIL_PORT, MP_FAIL_CLOSING_JOIN, MP_FAIL_CLOSING_HOST, MP_FAIL_NO_LINK, MP_FAIL_DHCP, MP_FAIL_DIALTONE, MP_FAIL_CARRIER, MP_FAIL_LOGIN,
       MP_FAIL_PORT_BUSY_HOST, MP_FAIL_PORT_BUSY_JOIN, MP_FAIL_NOMEM, MP_FAIL_NET_START, MP_FAIL_LINK_LOST, MP_FAIL_NO_ANSWER, MP_FAIL_REFUSED, MP_FAIL_VERSION,
       MP_FAIL_HOST_LOST, MP_FAIL_DATA, MP_FAIL_PLAYER_DATA, MP_FAIL_ROOM_VEHICLES, MP_FAIL_STILL_CONNECTING, MP_FAIL_COUNT };
menu_sound_t menu_mp_fail(menu_t *m, int why);
#if defined(MP_SPECTATE) && MP_SPECTATE
extern int menu_mp_spectate;   /* a dev image: Y on START watches the offline match (level.c) */
#endif
#define MENU_MP_BOTS_MAX 7     /* MP_LOCAL_PLAYERS - 1 (mp_engine.h; main.c asserts it) */
/* a network match: one of the 8 places stays open for a player who joins */
#define MENU_MP_NET_BOTS_MAX 7
#define MENU_MP_SKILLS 4       /* EASY, NORMAL, HEROIC, LEGENDARY: MP_SKILL_* (mp_bot.h; main.c asserts it) */
#include "mp_types.h"   /* the GAME TYPE row and each type's SCORE row (F15.mode) */
#define MENU_MP_TYPES MP_TYPE_COUNT   /* SLAYER, TEAM SLAYER, CTF, KING, CRAZY KING, ODDBALL, RACE */
/* SCORE: the type's own unit (kills, captures, minutes, laps) from mp_settings.h; the default is the retail variant's (SLAYER 15, TEAM SLAYER 50, CTF 3, KING 5 ...). */
static inline int menu_mp_score_count(int type) { return mp_type_score_count(type); }
static inline int32_t menu_mp_score(int type, int index) { return mp_type_score_to_win(type, index); }   /* the engine's score_to_win (ticks for the time types) */
static inline int menu_mp_score_default(int type) { return mp_type_score_default(type); }
/* The setup our network match can carry (mp_lobby.h mp_lobby_rules_valid). Another setup plays offline with bots (LOCAL, HEAD-TO-HEAD) or cannot be listed (FIND MATCH). */
/* Every match map (mp_data.h MP_DATA_NET_MAPS; src/net/menu_net.c asserts it); the menu offers
 * a Map Pack map only when this disc has it. */
#define MENU_MP_NET_MAPS 34
static inline int menu_mp_net_rules(const menu_t *m) {
    const int score = mp_type_score_value(m->mp_type, m->mp_score);
    const int map_ok = m->mp_map >= 0 && m->mp_map < MENU_MP_NET_MAPS;
    return m->mp_type >= 0 && map_ok && net_game_valid((unsigned)m->mp_type, (unsigned)score);
}
/* Decision 2026-12-10 (#532): bots on a network match leave a place for a player: 6 at most (OFFLINE (BOTS) 1..7), and JOIN IN PROGRESS is on and locked while they play.
 * The saved mp_bots / mp_late are kept; these are what the match gets. */
static inline int menu_mp_bots_max(const menu_t *m) { return menu_mp_offline(m) ? MENU_MP_BOTS_MAX : MENU_MP_NET_BOTS_MAX; }
static inline int menu_mp_net_bots(const menu_t *m) { return menu_mp_bots_locked(m) || m->mp_bots < 0 ? 0 : m->mp_bots > MENU_MP_NET_BOTS_MAX ? MENU_MP_NET_BOTS_MAX : m->mp_bots; }
/* PLAYERS: the room size a host picks. A BBA room: 2..32 in steps of 2, default 8; a phone line room: 2..4, default 2.
 * Above MENU_MP_CAP_SAFE the menu warns (EXP). */
#define MENU_MP_CAP_BBA_DEFAULT 8
#define MENU_MP_CAP_BBA_MAX 32
#define MENU_MP_CAP_MODEM_DEFAULT 2
#define MENU_MP_CAP_MODEM_MAX 4
#define MENU_MP_CAP_SAFE 16
static inline int menu_mp_cap(const menu_t *m) {
    const int modem = menu_mp_modem_host(m);
    const int max = modem ? MENU_MP_CAP_MODEM_MAX : m->mp_net.w5500 ? 8 : MENU_MP_CAP_BBA_MAX;
    int cap = m->mp_cap > 0 ? m->mp_cap : (modem ? MENU_MP_CAP_MODEM_DEFAULT : MENU_MP_CAP_BBA_DEFAULT);
    if (cap > max) cap = max;
    if (cap < 2) cap = 2;
    return modem ? cap : cap & ~1;
}
static inline int menu_mp_cap_step(const menu_t *m, int dir) {
    const int modem = menu_mp_modem_host(m);
    const int step = modem ? 1 : 2;
    const int max = modem ? MENU_MP_CAP_MODEM_MAX : m->mp_net.w5500 ? 8 : MENU_MP_CAP_BBA_MAX;
    const int count = (max - 2) / step + 1;
    const int at = (menu_mp_cap(m) - 2) / step;
    return 2 + ((at + dir + count) % count) * step;
}
/* JOIN IN PROGRESS is an ordinary option, ON by default, with or without bots */
static inline int menu_mp_late_locked(const menu_t *m) { (void)m; return 0; }
static inline int menu_mp_late(const menu_t *m) { return m->mp_late != 0; }
/* A match's pause page (b3 note 7): OpenCE's multiplayer pause widget pauses nothing (interface/ui_widget.c:3803-3806, 8268-8293 ui\shell\multiplayer_game\pause_game\1p_pause_game) and
 * only its player's input is cleared (game/player_control.c:611-626, :655-659). No checkpoint, no level restart, no main menu: CARNAGE REPORT (launch 18, F15.e), RESUME GAME (2), SETTINGS, QUIT MATCH (4). */
enum { MP_PAUSE_CARNAGE, MP_PAUSE_RESUME, MP_PAUSE_SETTINGS, MP_PAUSE_QUIT, MP_PAUSE_ROWS, MP_PAUSE_LAUNCH_CARNAGE = 18 };
#endif
#endif
