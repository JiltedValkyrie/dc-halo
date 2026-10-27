/* FIREFIGHT chat: the data you extend in ONE place: the intents the bots understand (typed text and the wheel), the orders each one gives, the cooldown of every situation and the
 * wheel's wedges. DEPARTURE, not OpenCE (no Firefight, no bots, no chat in OpenCE). Portable data, used by src/firefight_chat.h, host tested by tests/firefight_chat_test.c.
 *
 * A rule is { intent, reply situation, orders, phrases }. phrases is a '|' list of NORMALISED text: lower case, letters and digits only, apostrophes removed ("im down", "lets go"),
 * words separated by one space. The typed text is normalised the same way and padded with a space each side, a phrase matches whole words ("gun" never matches "gunner"); the
 * longest matching phrase wins, a tie goes to the earlier rule. To teach the bots a new word, add it to a rule's phrases; a new command is a new rule (and an intent in the enum,
 * a reply situation in firefight_bots.h with lines for the three bots). */
#ifndef DCE_FIREFIGHT_CHAT_DATA_H
#define DCE_FIREFIGHT_CHAT_DATA_H

#include <stdint.h>
#include "firefight_bots.h"

typedef enum {
    FFI_NONE, FFI_FOLLOW_TIGHT, FFI_COVER, FFI_AWAY, FFI_HELP, FFI_ATTACK, FFI_HOLD, FFI_FOLLOW, FFI_AMMO, FFI_WEAPON, FFI_THANKS, FFI_SORRY, FFI_NICE, FFI_WTF, FFI_LOL, FFI_HI,
    FFI_WHO, FFI_DRIVE, FFI_GET_IN, FFI_GUNNER, FFI_STOP, FFI_GET_OUT, FFI_UNKNOWN, FFI_COUNT
} ffc_intent_t;

/* What the bots' AI reads (src/firefight_allies.h: ffa_t.orders[slot - 1]); a rule changes only the fields it names (-1 = leave). */
#define FFB_ORDERS_DEFINED 1
enum { FFB_FOLLOW_LOOSE, FFB_FOLLOW_NORMAL, FFB_FOLLOW_TIGHT, FFB_FOLLOW_FAR };   /* TIGHT about 3 wu, FAR about 14 wu */
enum { FFB_STANCE_NORMAL, FFB_STANCE_COVER, FFB_STANCE_HOLD, FFB_STANCE_PUSH };   /* COVER: hold near the player and prefer the enemies near him; PUSH: more aggressive, farther out */
enum { FFB_DRIVE_NONE, FFB_DRIVE_DRIVE, FFB_DRIVE_PICK_UP, FFB_DRIVE_GUNNER, FFB_DRIVE_STOP, FFB_DRIVE_GET_OUT };   /* a vehicle order; only acted on when a vehicle is in the arena */
typedef struct {
    uint8_t follow, stance, vehicle;   /* FFB_FOLLOW_*, FFB_STANCE_*, FFB_DRIVE_* */
    float revive_first_until;          /* the director clock (seconds) until which reviving the player beats everything else */
} ffb_orders_t;

typedef struct { int8_t follow, stance, vehicle; uint8_t revive_first; } ffc_order_change_t;   /* revive_first: 1 = revive first for FFC_REVIVE_FIRST_S seconds */
#define FFC_REVIVE_FIRST_S 20.0f
#define FFC_REGROUP_S 10.0f   /* a FOLLOW order: the bot walks to the player for this long whatever it is fighting (it shoots on the way) */
#define FFC_NO_CHANGE { -1, -1, -1, 0 }

typedef struct {
    uint8_t intent, reply;            /* ffc_intent_t, ffc_situation_t */
    ffc_order_change_t orders;
    const char *phrases;
} ffc_rule_t;

static const ffc_rule_t ffc_rules[] = {
    { FFI_FOLLOW_TIGHT, FFC_S_R_FOLLOW_TIGHT, { FFB_FOLLOW_TIGHT, FFB_STANCE_NORMAL, -1, 0 }, "get close|stay close|come here|on me|to me|closer|stick close|tight|come closer|get over here" },
    { FFI_COVER,        FFC_S_R_COVER,        { FFB_FOLLOW_NORMAL, FFB_STANCE_COVER, -1, 0 },  "cover me|watch my back|watch my six|got my six|protect me|cover" },
    { FFI_AWAY,         FFC_S_R_AWAY,         { FFB_FOLLOW_FAR, FFB_STANCE_NORMAL, -1, 0 },    "go away|back off|give me space|too close|stand back|space|farther|further away|leave me alone|spread out" },
    { FFI_HELP,         FFC_S_R_HELP,         { FFB_FOLLOW_TIGHT, -1, -1, 1 },                 "help me|help|revive|revive me|im down|i am down|medic|need help|need a medic" },
    { FFI_ATTACK,       FFC_S_R_ATTACK,       { -1, FFB_STANCE_PUSH, -1, 0 },                  "attack|push|charge|kill them|engage|go go|advance|fight|push forward" },
    { FFI_HOLD,         FFC_S_R_HOLD,         { -1, FFB_STANCE_HOLD, -1, 0 },                  "hold|stay|wait|hold position|dont move|stay here|hold here" },
    { FFI_FOLLOW,       FFC_S_R_FOLLOW,       { FFB_FOLLOW_NORMAL, FFB_STANCE_NORMAL, -1, 0 }, "follow|follow me|move up|with me|come with me|come along|lets go|regroup|fall in" },
    { FFI_AMMO,         FFC_S_R_AMMO,         FFC_NO_CHANGE,                                   "ammo|out of ammo|how much ammo|magazine|mags" },
    { FFI_WEAPON,       FFC_S_R_WEAPON,       FFC_NO_CHANGE,                                   "weapon|weapons|what gun|which gun|gun|what are you using|loadout" },
    { FFI_THANKS,       FFC_S_R_THANKS,       FFC_NO_CHANGE,                                   "thanks|thank you|thx|ty|cheers|appreciate it|thanks a lot" },
    { FFI_SORRY,        FFC_S_R_SORRY,        FFC_NO_CHANGE,                                   "sorry|my bad|oops|my fault|apologies|didnt mean to|sorry about that" },
    { FFI_NICE,         FFC_S_R_NICE,         FFC_NO_CHANGE,                                   "nice|good job|well done|great|gg|awesome|good shot|nice shot|nice one|good work" },
    { FFI_WTF,          FFC_S_R_WTF,          FFC_NO_CHANGE,                                   "wtf|what the|wth|seriously|cmon|what is this|ugh|what was that|are you kidding" },
    { FFI_LOL,          FFC_S_R_LOL,          FFC_NO_CHANGE,                                   "lol|haha|hehe|funny|lmao|ha ha" },
    { FFI_HI,           FFC_S_R_HI,           FFC_NO_CHANGE,                                   "hi|hello|hey|yo|sup|greetings|hiya|good morning" },
    { FFI_WHO,          FFC_S_R_WHO,          FFC_NO_CHANGE,                                   "who are you|your name|who r u|introduce yourself|what is your name" },
    { FFI_DRIVE,        FFC_S_R_DRIVE,        { -1, -1, FFB_DRIVE_DRIVE, 0 },                  "drive|you drive|take the wheel|driver|take us|drive us" },
    { FFI_GET_IN,       FFC_S_R_GET_IN,       { -1, -1, FFB_DRIVE_PICK_UP, 0 },                "get in|pick me up|hop in|come get me|taxi|pick up|give me a ride" },
    { FFI_GUNNER,       FFC_S_R_GUNNER,       { -1, -1, FFB_DRIVE_GUNNER, 0 },                 "gunner|man the gun|take the gun|turret|gun seat|on the gun" },
    { FFI_STOP,         FFC_S_R_STOP,         { -1, -1, FFB_DRIVE_STOP, 0 },                   "stop|halt|park|brake|stop the car|stop here" },
    { FFI_GET_OUT,      FFC_S_R_GET_OUT,      { -1, -1, FFB_DRIVE_GET_OUT, 0 },                "get out|bail|dismount|out of the car|exit|bail out" },
};
#define FFC_RULES ((int)(sizeof(ffc_rules) / sizeof(ffc_rules[0])))

/* Who a typed command is for: a bot's name, callsign or armour colour addresses that bot only; these words address everyone. */
/* The nicknames a player may use for a bot, besides what ffc_names_make takes from the bible (ffb_people: the callsign, the armour colour, the first name and the surname, and every prefix
 * of 3 letters or more of the callsign, first name and surname: "tam", "ouk", "rez", "sorr"). A nickname of 1 or 2 letters only counts when a comma or colon follows it ("q: cover me"). */
static const char *const ffc_nicknames[FFB_BOTS] = { "reefy|tammy|tami", "dovvy|dovy|rezzy", "quills|quilly|sorrie|q" };
static const char *const ffc_address_all = "all|everyone|team|squad|guys|everybody";

/* An unknown line gets a shrug from one bot. A command that the table knows but the vehicle rules cannot act on (no vehicle in the arena) still gets its reply: "get in" with no vehicle
 * is answered, the order is stored, nothing happens until one exists. */

/* Cooldown in seconds of each EVENT situation (the same situation does not speak again inside it), and the chance (percent) that an occurrence speaks at all. */
static const struct { float cooldown; uint8_t chance; } ffc_event_rules[FFC_S_EVENTS] = {
    [FFC_S_KILL] = { 14.0f, 35 }, [FFC_S_HEADSHOT] = { 7.0f, 60 }, [FFC_S_MULTIKILL] = { 8.0f, 90 }, [FFC_S_BIG_ENEMY] = { 10.0f, 100 }, [FFC_S_CARRIER] = { 10.0f, 100 },
    [FFC_S_WAVE_START] = { 0.0f, 100 }, [FFC_S_WAVE_CLEAR] = { 0.0f, 100 }, [FFC_S_WAVE_10] = { 0.0f, 100 },
    [FFC_S_PLAYER_LOW] = { 10.0f, 100 }, [FFC_S_PLAYER_DOWN] = { 5.0f, 100 }, [FFC_S_REVIVING] = { 4.0f, 100 }, [FFC_S_GOT_REVIVED] = { 0.0f, 100 },
    [FFC_S_BOT_DOWN] = { 6.0f, 100 }, [FFC_S_BOT_REVIVED] = { 0.0f, 100 }, [FFC_S_FRIENDLY_FIRE] = { 5.0f, 100 }, [FFC_S_PICKUP] = { 8.0f, 60 },
    [FFC_S_AMMO_OUT] = { 10.0f, 100 }, [FFC_S_IDLE] = { 25.0f, 100 }, [FFC_S_GAME_OVER] = { 0.0f, 100 }, [FFC_S_VICTORY] = { 0.0f, 100 },
    [FFC_S_V_OFFER] = { 12.0f, 100 }, [FFC_S_V_GET_IN] = { 10.0f, 100 }, [FFC_S_V_HOLD_ON] = { 10.0f, 100 }, [FFC_S_V_REFUSE] = { 12.0f, 100 },
    [FFC_S_V_NICE_SHOT] = { 8.0f, 60 }, [FFC_S_V_CRASH] = { 6.0f, 100 }, [FFC_S_V_ABANDON] = { 6.0f, 100 },
};
/* Events a bot says about ITSELF (it is the named speaker); the others pick a speaker by talkativeness. */
#define FFC_SELF_SPEAKER(s) ((s) == FFC_S_BOT_DOWN || (s) == FFC_S_BOT_REVIVED || (s) == FFC_S_FRIENDLY_FIRE || (s) == FFC_S_REVIVING || (s) == FFC_S_V_OFFER || (s) == FFC_S_V_REFUSE || (s) == FFC_S_V_CRASH)

/* The wheel: 8 wedges clockwise from the top. Wedges 6 and 7 are the vehicle commands while a vehicle is in the arena. */
typedef struct { const char *label; uint8_t intent; } ffc_wedge_t;
#define FFC_WEDGES 8
static const ffc_wedge_t ffc_wedges[FFC_WEDGES] = {
    { "FOLLOW ME", FFI_FOLLOW_TIGHT }, { "COVER ME", FFI_COVER }, { "ATTACK", FFI_ATTACK }, { "HELP ME", FFI_HELP },
    { "HOLD", FFI_HOLD }, { "GO AWAY", FFI_AWAY }, { "THANKS", FFI_THANKS }, { "NICE", FFI_NICE },
};
static const ffc_wedge_t ffc_wedges_vehicle[2] = { { "PICK ME UP", FFI_GET_IN }, { "DRIVE", FFI_DRIVE } };   /* replace wedges 6 and 7 while a vehicle is in the arena */

#endif
