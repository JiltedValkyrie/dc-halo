/* OUTPOST voices: the player's and the bots' combat lines, from Halo 2's marine and sergeant dialogue banks (docs/archive/outpost/OUTPOST.md section 2).
 *
 * Halo: DCE DEPARTURE, not OpenCE: OpenCE has no Halo 2 and no OUTPOST. The clips are imported at build time from the user's own Halo 2 disc
 * (tools/assets/h2snd.py), 8 banks: male marine_perez / aussie / timid / cross and the sergeants sgt_gruff / sgt_cautious, female marine_tough / sassy.
 * Data: sfx/outpost_voice.bin (DCOV) and two blocks per voice in the sfx play group, a full one (ov_<bank>_f) and a trimmed one (ov_<bank>_t: hurt,
 * death, surprise and sighted only). Without the table, a block or the Halo 2 import every call here is silent and nothing else changes.
 *
 * The action map (one table: a port event plays a clip only when the bank has the matching leaf, else no voice; the leaf lists are tools/assets/h2snd.py EVENTS):
 *   OV_HURT 20_cry pain / pain_mdm / pain_mjr   OV_DEATH 20_cry dth*   OV_SURPRISE 21_yelp   OV_SIGHTED 01_alert   OV_DANGER 02_danger warn*
 *   OV_KILL 07_exclaim chr_kllfoe   OV_TAUNT 16_taunt tnt   OV_THANKS 12_respond thnk*   OV_OK 12_respond ok*   OV_VEHICLE 14_vehicle entervcl_*
 *   OV_ALLYDOWN 07_exclaim lmnt_deadally.
 * Not mapped on purpose: jump and reload (Halo 2 has no such leaf) and the orders (the chat text speaks for the player).
 *
 * The voices give way to the vehicle (the 1:1 rule: gameplay is never traded for a voice): ov_prepare runs at the END of the FIREFIGHT sound load, after the weapons,
 * the vehicle loops and the footsteps, and loads a voice only when it fits what is left of the AICA budget (ov_prepare). The order of loss: the highest match slot's
 * voice first, then inside a voice its full block (the trimmed one is tried), the player's voice last. */
#ifndef OUTPOST_VOICE_H
#define OUTPOST_VOICE_H

#include <stdint.h>

/* the events, in the order of tools/assets/h2snd.py EVENTS */
enum { OV_HURT, OV_DEATH, OV_SURPRISE, OV_SIGHTED, OV_DANGER, OV_KILL, OV_TAUNT, OV_THANKS, OV_OK, OV_VEHICLE, OV_ALLYDOWN, OV_EVENTS };
/* the voices, in the order of tools/assets/h2snd.py BANKS: male 0..5, female 6..7 */
enum { OV_MALE_FIRST = 0, OV_MALE_COUNT = 6, OV_FEMALE_FIRST = 6, OV_FEMALE_COUNT = 2, OV_VOICES = 8 };
#define OV_NONE 255
#define OV_CAST 4                    /* the characters of a run: 0 the player, 1..3 the bots (match slots) */
#define OV_FORMS 2                   /* 0 full, 1 trimmed */
#define OV_GUARD_MARGIN (16u * 1024u)   /* a block loads only when its size plus this still fits the free AICA budget (docs/archive/outpost/OUTPOST.md section 2.3) */
#define OV_TICKS_PER_SECOND 30u

typedef struct {
    char name[17];
    uint8_t gender;                  /* 0 male, 1 female */
    uint8_t ready;                   /* 0 silent, 1 full block resident, 2 trimmed block resident */
    struct { char block[17]; uint32_t bytes; uint32_t tags[OV_EVENTS]; } form[OV_FORMS];
} ov_voice_t;

/* ---- the DCOV table ---- */
int ov_parse(const uint8_t *data, unsigned size);    /* 0 ok, -1 not a DCOV table (everything stays silent) */
int ov_load(const char *path);                        /* ov_parse of the file; -1 when there is none */
void ov_reset(void);                                  /* forget the table, the cast and the resident flags (a level change); ov_parse / ov_load keep the cast */
unsigned ov_voice_count(void);
const ov_voice_t *ov_voice(unsigned index);          /* NULL out of range */

/* the voice a character gets: male or female, by a stable seed (crc32 of the TAG for the player, a roster field for a bot); never a named character's */
unsigned ov_pick(unsigned female, uint32_t seed);

/* ---- the cast and the load ---- */
void ov_set_cast(const uint8_t voices[OV_CAST]);     /* voice index per character, OV_NONE for nobody; an empty cast loads nothing */
/* Loads the cast's voices in character order (0 first = the last to be dropped). Before each block it reads the AICA budget left (sfx_budget_bytes() - sfx_resident_bytes());
 * a voice whose full block plus OV_GUARD_MARGIN does not fit is tried as the trimmed block, then stays silent (an sfx_preload_block that does not fit fails whole and falls
 * through the same way). Two characters with one voice share it. Returns the number of voices resident and prints "OUTPOST voices: N of M loaded, X KB free". */
int ov_prepare(void);
unsigned ov_ready(unsigned character);               /* 0 silent, 1 full, 2 trimmed */

/* ---- speaking ---- */
/* The sfx tag `character` says for `event` at `tick` (30 Hz), 0 when it stays silent: no voice, no clip for the event in the resident form, the same event inside
 * its cooldown, or the character still speaking something at least as important. The caller plays the tag (sfx_play for the player, world_sound for a bot). */
uint32_t ov_say(unsigned character, unsigned event, uint32_t tick);
unsigned ov_priority(unsigned event);                /* 0..255, death highest */
unsigned ov_cooldown_ticks(unsigned event);

/* firefight_allies.h events (FFA_E_*, the same values: level.c _Static_asserts them) to speech: fills who[] / what[] (up to 2 lines: the one who speaks, and another who
 * answers), returns the count. A kind the table does not speak for returns 0. `alive_other` is a bot slot (1..3) other than `slot` that is alive, or 0. */
enum { OV_FFA_BOT_DOWN, OV_FFA_BOT_REVIVED, OV_FFA_REVIVING, OV_FFA_BOT_KILL, OV_FFA_FRIENDLY_FIRE, OV_FFA_PLAYER_DOWN, OV_FFA_PLAYER_REVIVED, OV_FFA_PLAYER_DEAD, OV_FFA_BOT_DEAD };
unsigned ov_from_ally_event(unsigned kind, int slot, int alive_other, unsigned who[2], unsigned what[2]);

#endif
