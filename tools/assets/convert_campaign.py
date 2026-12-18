#!/usr/bin/env python3
"""Compile the a10 Dreamcast adaptation, with an auditable approximation manifest.

This is deliberately not an HSC interpreter. It preserves selected gameplay
threads' control flow, exact volume/AI scopes, devices, checkpoints and final
timeouts. Camera bodies are replaced by acknowledged in-engine scene events. Omitted
presentation/AI direction is listed per source node in campaign/runtime_audit.json.
Unrecognized predicate/flow operations fail conversion instead of deadlocking.
No retail cache or ISO is needed: uses inspector JSON and relocated tags.pak.
"""
import argparse
import hashlib
import json
import math
from pathlib import Path
import struct
import sys

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht
import convert_ai
import actor_kinds
import campaign_maps
import placed_bodies
from campaign_maps import a10 as A10
from inspect_campaign import PackedMap, plain, cstring, span

NONE = 0xFFFFFFFF
STAGE_GLOBAL = 127
MAX_SPAWNS = 1280   # src/campaign.h CAMPAIGN_MAX_SPAWNS
DISC1_SPAWNS = 768   # src/campaign.h CAMPAIGN_DISC1_SPAWNS: a map before c10 keeps the 768 row save layout (savegame.c save_spawn_rows); its runtime rows count too
MAX_ENCOUNTERS = 96   # src/campaign.h CAMPAIGN_MAX_ENCOUNTERS: campaign.c validate refuses a spawn row of a higher encounter (c40 has 67 encounters, c20 81)
DISC1_ENCOUNTERS = 64   # src/campaign.h CAMPAIGN_DISC1_ENCOUNTERS: a map before c10 keeps the 64 encounter save layout (savegame.c save_encounter_words)
DISC1_MAPS = ("a10", "a30", "a50", "b30", "b40")   # map.h index < CAMPAIGN_DISC2_MAP
OPS = {n: i for i, n in enumerate(("end", "wait", "delay", "set", "event", "branch", "jump", "switch"))}   # switch: CAMP_OP_SWITCH (#359)
PRED = {n: i for i, n in enumerate(("const", "global", "volume", "bsp", "living", "device", "difficulty",
                                 "not", "and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max", "strength", "sound_time",
                                 "random_range", "actors_volume", "can_see", "quiet", "action", "grenades", "saving", "cl_status", "shield", "random_int", "conv_status", "look_inverted", "joystick_normal",
                                 "group", "safe_save", "safe_speak", "living_fraction", "game_time",
                                 "veh_seat_test", "veh_in_volume", "veh_rec_time", "camera_time", "weapon_readied", "night_vision", "veh_going", "reverted", "ai_status", "nonswarm", "/", "hud_timer", "obj_health", "player_health", "device_power", "allegiance_broken", "conv_variant", "conv_hold", "random_pick", "jump_table"))}   # random_pick, jump_table: CAMP_P_RANDOM_PICK, CAMP_P_JUMP_TABLE (#359); nonswarm: CAMP_P_NONSWARM (c40 / d20); /: CAMP_P_DIV; reverted: CAMP_P_REVERTED (work item F); veh_going: CAMP_P_VEH_GOING (work item E); the nine before it: src/campaign.h CAMP_P_GROUP .. CAMP_P_GAME_TIME (P-A4), CAMP_P_VEH_SEAT_TEST, CAMP_P_VEH_IN_VOLUME (P-B5), CAMP_P_VEH_REC_TIME, CAMP_P_CAMERA_TIME (P-C2)
WEAPON_KINDS = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle", "weapons\\plasma pistol\\plasma pistol", "weapons\\plasma rifle\\plasma rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\shotgun\\shotgun", "weapons\\rocket launcher\\rocket launcher", "weapons\\needler\\needler")   # WPN_* order (src/weapon.h, export_weapons.py ORDER)
EVENT = {n: i for i, n in enumerate(("movie", "spawn", "erase", "checkpoint", "objective", "equipment",
                                   "teleport", "door", "dialogue", "win", "bsp", "tutorial", "kill", "music",
                                   "rumble_set", "rumble_start", "rumble_stop", "nav_on", "nav_off", "effect", "actor", "help", "object", "ai", "conversation", "screen", "shake", "player", "camera", "wake", "choreo", "vehicle", "allegiance", "hud_timer", "lost", "target", "anim", "perm", "sound_class", "gc", "sound_at"))}   # allegiance: CAMP_ALLEGIANCE (lane B, wave 2); hud_timer: CAMP_HUD_TIMER (d40)
PLAYER_AUX = {"unzoom": 16, "damage_scale": 15, "grenades": 11, "input": 0, "hud_show": 1, "hud_blink": 2, "max": 3, "current": 4, "invert_pitch": 5, "rumble": 6, "damage": 7, "facing": 8, "suspended": 9, "ignored": 10, "preferred": 12, "no_damage": 13, "dialogue_triggers": 14}   # src/campaign.h CAMP_PLAYER_*
HUD_PIECES = {"crosshair": 0, "health": 1, "shield": 2, "motion_sensor": 3}                                         # CAMP_HUD_*
VEH_OPS = {"teleport": 2, "enter": 3, "exit": 4, "enterable": 5, "free_riders": 10,                                 # src/campaign.h CAMP_VEH_* (P-B5)
           "load_magic": 7, "hover": 8, "recording": 9, "cargo": 11,                                                  # P-C2
           "load_squad": 12, "unload": 13, "camera": 14,                                                              # P-C3, P-C5 (camera_set_relative)
           "go_to": 15,                                                                                               # work item E: ai_go_to_vehicle (CAMP_VEH_GO_TO)
           "door": 16, "collideable": 17,                                                                             # work item F: unit_open / unit_close (CAMP_VEH_DOOR), object_set_collideable (CAMP_VEH_COLLIDEABLE)
           "first_person": 18, "aim": 19,                                                                             # A2: camera_set_first_person / recording_play of a CAMERA_UNITS biped (CAMP_VEH_FIRST_PERSON, CAMP_VEH_AIM)
           "ai_exit": 20,                                                                                             # 9c P1: ai_exit_vehicle (CAMP_VEH_AI_EXIT)
           "ai_encounter": 21, "enterable_distance": 22, "enterable_team": 23, "enterable_type": 24,                 # 9c P3: ai_vehicle_encounter, ai_vehicle_enterable_* (CAMP_VEH_AI_ENCOUNTER ..)
           "enterable_actors": 25, "enterable_disable": 26, "no_damage": 27}
# 9c P3: hs `actor_type` (OpenCE ai/actor_types.h :13-31, the enum order of the script constant) -> the port kind (gameplay.h GP_*); a type with no port kind -> VEH_NO_KIND
ACTOR_TYPE_KINDS = {0: actor_kinds.GP_ELITE, 1: actor_kinds.GP_JACKAL, 2: actor_kinds.GP_GRUNT, 3: actor_kinds.GP_HUNTER, 7: actor_kinds.GP_MARINE, 8: actor_kinds.GP_CREW,
                    9: actor_kinds.GP_FLOODCOMBAT, 10: actor_kinds.GP_INFECTION, 11: actor_kinds.GP_CARRIER, 12: actor_kinds.GP_MONITOR, 13: actor_kinds.GP_SENTINEL_K}
VEH_NO_KIND = 255   # CAMP_VEH_ENTERABLE_TEAM / _TYPE arg: an OpenCE team / actor type the port has no faction / kind for (engineer, assassin, player, none, mounted weapon; default, unused7..9)
CAMP_AI_NAMED = 0xC0000000   # src/campaign.h: an ai reference of a named biped (kind 3 | the scenario object name)
SPAWN_LEADER_SHIFT = 18      # src/campaign.h CAMPAIGN_SPAWN_LEADER_SHIFT: the marine squad's unique leader (1 sgt johnson, 2 sgt lehto, 3 random), on the squad's first row
SPAWN_NAMED_SHIFT = 8        # src/campaign.h CAMPAIGN_SPAWN_NAMED_SHIFT: the object name + 1 of a named biped in the spawn row flags
BANSHEE_RECORDING_BASE = 900   # P-C4: the "recording" of a Banshee flight = this + the scenario command list index (a30's real recordings are 0..62); the path is baked from the command list, not from a recording
VEH_ANY = 1023                                                                                                     # CAMP_VEH_ANY: an EXIT of whatever vehicle the unit sits in
VEH_UNIT_PLAYER, VEH_UNIT_SELF = NONE, NONE - 1                                                                    # CAMP_VEH_UNIT_PLAYER, CAMP_VEH_UNIT_SELF
CAMERA_AUX = {"cinematic": 0, "control": 1, "set": 2, "skip": 3, "near_clip": 4, "dead": 5}                                                              # CAMP_CAMERA_*
FADE_FUNCTIONS = ("linear", "early", "very early", "late", "very late", "cosine")   # FunctionType (tag enum order) = objfunc.h OBJFUNC_TRANSITION_* = OpenCE transition types
SCREEN_FX = 6                                                                                                      # CAMP_SCREEN_FX (#364)
SCREEN_FLASH = 5                                                                                                   # CAMP_SCREEN_FLASH
NAV_OBJECT = 0x80000000   # src/campaign.h CAMP_NAV_OBJECT: a nav event whose reference is a scenario object name, not a cutscene flag
NAV_ACTOR = 0x40000000    # src/campaign.h CAMP_NAV_ACTOR: ... the first living unit of an ai reference: kind in bits 24-25, the reference's low 24 bits
PLAYER_TEAM = 1           # players.c:1264 player->team_index = 1 (game.h _game_team_player): the team the one player is on
# game.h _game_team_* -> the port's faction (src/gameplay.h GP_*, gameplay.c gameplay_faction_of_team; tests/test_campaign_allegiance.py pins the two together): the player is GP_PLAYER (6, appended
# after GP_UNUSED6 so spawn rows keep their numbers), human GP_HUMAN (1, the marines), covenant 2, flood 3, sentinel 4, unused6 5 (GP_UNUSED6: marine_suicidal, hostile to every team);
# default (0) and unused7..9 are GP_NEUTRAL (0), nobody's enemy and nobody's friend
TEAM_FACTION = {1: 6, 2: 1, 3: 2, 4: 3, 5: 4, 6: 5}   # 6: GP_PLAYER (own team since the player-faction refactor, 2026-10-30)
GAME_TEAMS = 10           # NUMBER_OF_GAME_TEAMS (game/game_allegiance.h), src/campaign.h CAMPAIGN_GAME_TEAMS
GAME_TEAM_NONE = 0xFFFF   # a team datum of NONE: ai_scripting_allegiance / _remove do nothing for it
INLINE_STATIC = ("test_looking_tech",)   # static scripts whose body runs in the caller's thread
STAGING_NOTES = {
    "unit_enter_vehicle": "The player is not seated in the cryo tube: the controls are locked by player_enable_input and the view is the player's",
    "unit_exit_vehicle": "Only the a10 cryotube player's source exit animation is rendered; vehicle seat simulation is omitted",
    "unit_open": "Only the a10 cryotube source hatch animation is rendered",
    "unit_close": "The cryotube graph has no closing clip; its source closing state returns to the bind pose",
    "object_beautify": "The visible Chief body is rendered by the cryotube exit choreography; object_beautify itself has no separate render state",
    "player_camera_control": "Only gates the zoom rotation (player_control.c:759), which input control already disables",
    "game_skip_ticks": "main.c:1650 skips up to 15 ticks at once to hide the stutter of a cinematic start: nothing to hide here",
    "cinematic_screen_effect_set_convolution": "The screen warp and blur (convolution) need a post effect pass the console cannot afford",
}
CONV_LINE_TEMP = 112   # F103b: four scratch globals, the ai_conversation_line of a conversation another statement polls (its lines run in their own dormant track)
SHAKE_TEMP = 116   # six scratch globals: max translation (3) then max rotation (3) of a player effect
SFX_LOOP_TEMP = 111   # #363: one scratch global, the loop snd! tag of the scripted sfx loop that plays (0 none): src/level.c script_loop_update starts it again after a revert or a load
SFX_LOOP_START = 3   # #363: CAMP_MUSIC aux low byte: a scripted sfx loop starts (src/level.c CAMP_MUSIC_SFX_LOOP)
TOLD_TEMP = 124   # #362: one scratch global, the told-to-advance of the conversation a script advances (ai_communication.c:2711 ai_conversation_advance, conversation_datum told_to_advance)
CONVERSATION_LINE_TOLD = 8   # ai_communication.c:604 _ai_conversation_line_wait_after_until_told_to_advance_bit (bit 3)
TIMER_TEMP = 122   # two scratch globals: the minutes and seconds of hud_set_timer_time / hud_set_timer_warning_time (CAMP_HUD_TIMER reads them at the event)
TIMER_OPS = {"hud_set_timer_time": 0, "hud_set_timer_warning_time": 1, "hud_set_timer_position": 2, "show_hud_timer": 3, "pause_hud_timer": 4}   # src/campaign.h CAMP_TIMER_*
RUMBLE_TEMP_LOW, RUMBLE_TEMP_HIGH = 125, 126
RANDOM_SITES = 64          # begin_random sites with a run mask of their own (src/campaign.h CAMPAIGN_RANDOM_SITES, #359)
RANDOM_EXACT_MAX = 16      # begin_random children the 16-bit run mask holds (CAMPAIGN_RANDOM_CHILDREN); more run in order
MAX_INLINE_DEPTH = 4       # nested static script bodies inlined into one call site (spec D1)
SKIP_ERRORS = (ValueError, KeyError, IndexError, TypeError)   # what skip-and-log mode records instead of raising
SKIP_CONSTANTS = {}        # op name -> constant of a skipped predicate outside a gating context (default 0); one entry per op that needs another


class MapSkip(ValueError):
    """A call the map module says to skip and log (campaign_maps SKIPPED_STATICS)."""


def named_bipeds(inventory, module):
    """Work item E: the scenario bipeds the map module's NAMED_BIPEDS ({object name: (encounter, squad)}) turns into units of a squad. OpenCE creates such a biped with
    object_create and makes it an actor of the squad with ai_attach (ai_script.c); the port makes it a spawn row of that squad, placed by its object_create. Returns
    {object name index: {object, encounter, squad, ref (the squad reference, kind 2), row (the scenario biped placement)}}; {} for a map without any."""
    found = {}
    if not inventory.get("encounters"): return found   # a synthetic inventory of a test or the census fixtures: no scenario to look the squad up in
    for name, (encounter_name, squad_name) in getattr(module, "NAMED_BIPEDS", {}).items():
        index = next((i for i, n in enumerate(inventory.get("object names", [])) if n.get("name") == name and n.get("object type") == "biped"), None)
        ei = next((i for i, e in enumerate(inventory.get("encounters", [])) if e["name"] == encounter_name), None)
        if index is None or ei is None: raise ValueError(f"{getattr(module, 'NAME', '?')}: NAMED_BIPEDS names {name} / {encounter_name}/{squad_name}, which the scenario does not have")
        si = next((i for i, s in enumerate(inventory["encounters"][ei]["squads"]) if s["name"] == squad_name), None)
        row = next((b for b in inventory.get("bipeds", []) if b["name"] == index), None)
        if si is None or row is None: raise ValueError(f"{getattr(module, 'NAME', '?')}: NAMED_BIPEDS {name}: no squad {squad_name} in {encounter_name} or no placement of the biped")
        found[index] = {"object": name, "encounter": ei, "squad": si, "ref": 2 << 30 | si << 16 | ei, "row": row}
    return found
THREADS = A10.THREADS   # the a10 tracks (campaign_maps/a10.py); every map module says its own


ACTOR_DESTROY = 4   # src/campaign.h CAMP_ACTOR_DESTROY (object_destroy of a list_get of ai_actors; value = the list element)
CHAIR_TYPES = ("chair pod", "chair pilot")                                                                       # a10's bridge chairs (#365)
ACTOR_SEAT = 6                                                                                                    # CAMP_ACTOR_SEAT (#365)
ACTOR_AUX = {"object_cannot_take_damage": 0, "object_can_take_damage": 1, "unit_doesnt_drop_items": 2, "units_set_current_vitality": 3, "units_set_desired_flashlight_state": 5}   # 4 ACTOR_DESTROY
MAX_TRACKS = 192   # src/campaign.h CAMPAIGN_MAX_TRACKS (96 until CAMPAIGN_VERSION 5, 160 until 6)
MAX_CONVERSATIONS = 64   # src/campaign.h CAMPAIGN_MAX_CONVERSATIONS (32 until CAMPAIGN_VERSION 5): the status table ai_conversation_status reads
TRACK_DORMANT = 0x100    # src/campaign.h CAMPAIGN_TRACK_DORMANT: bit 8 of a track's gate, a dormant script that runs only after a CAMP_WAKE of it
SAVE_AUX = {"game_save": 0, "game_save_no_timeout": 1, "game_save_totally_unsafe": 2, "game_save_cancel": 3}
HELP_AUX = {"show_hud_help_text": 0, "enable_hud_help_flash": 1, "hud_set_help_text": 2, "display_scenario_help": 3, "player_action_test_reset": 4}
# player_control.c:1681-1756: the action bits src/campaign.h CAMP_ACT_*
ACTION_TESTS = {"player_action_test_primary_trigger": 1, "player_action_test_grenade_trigger": 2, "player_action_test_jump": 4,
                "player_action_test_action": 8, "player_action_test_zoom": 16, "player_action_test_look_relative_left": 32,
                "player_action_test_look_relative_right": 64, "player_action_test_look_relative_up": 128,
                "player_action_test_look_relative_down": 256, "player_action_test_look_relative_all_directions": 480,
                "player_action_test_accept": 512, "player_action_test_back": 1024}
# src/ai.h AI_OP_*: the CAMP_AI event value
AI_OPS = {"ai_magically_see_encounter": 0, "ai_magically_see_players": 1, "ai_try_to_fight": 2, "ai_try_to_fight_player": 3,
          "ai_try_to_fight_nothing": 4, "ai_braindead": 5, "ai_playfight": 6, "ai_force_active": 7, "ai_free": 8, "ai_migrate": 9,
          "ai_defend": 10, "ai_attack": 11, "ai_retreat": 12, "ai_maneuver": 12,   # ai_maneuver: ai_script.c:1148 ai_scripting_maneuver, the body ai_scripting_retreat (:1143) calls, so AI_OP_RETREAT
          "ai_follow_target_players": 13, "ai_follow_target_disable": 13,
          "ai_timer_expire": 14, "ai_command_list": 15, "ai_command_list_advance": 16, "ai_command_list_by_unit": 17,
          "ai_disregard": 18, "ai_maneuver_enable": 19,   # 18, 19: AI_OP_DISREGARD, AI_OP_MANEUVER_ENABLE (P-A4)
          "ai_land": 20,   # 20: AI_OP_LAND, the dropship interim (P-A5): not an hs function, only emitted when the map module sets DROPSHIP_INTERIM
          "ai_active": 21,  # 21: AI_OP_ACTIVE, hs `ai` (ai_globals_ai_active, ai.c:556), work item F
          "ai_automatic_migration_target": 22,  # 22: AI_OP_AUTO_MIGRATION (ai_script.c:1462), work item J2a: extra 0 / 1
          # ai_script.c:2702 ai_scripting_migrate_and_speak = ai_scripting_migrate_internal(source, target, generate_stimulus TRUE, advancing): the migration of ai_migrate, plus the
          # stimulus that makes the units say "advance" or "retreat" (speech: units have no such line yet, so only the migration is kept, docs/archive/campaign/CAMPAIGN_RUNTIME.md a50 J2a)
          "ai_migrate_and_speak": 9,
          "ai_renew": 23,           # 23: AI_OP_RENEW (ai_script.c:3353): full vitality for the living actors of the reference
          "ai_allow_dormant": 24,
          "ai_set_blind": 25,       # 25: AI_OP_SET_BLIND (ai_script.c:1707 -> encounter_set_blind): extra 0 / 1, the reference's encounter
          "ai_set_deaf": 26,        # 26: AI_OP_SET_DEAF (ai_script.c:1681 -> encounter_set_deaf)
          "ai_spawn_actor": 27,     # 27: AI_OP_SPAWN_ACTOR (ai_script.c:3013 -> encounters.c:1846 encounter_spawn_actor): one more unit in the squad; the level clones a squad row (c40 / d20)
          "ai_teleport": 28,        # 28: AI_OP_TELEPORT: object_teleport of a named biped (FREE_ACTORS); not an hs function name, emitted only for that case
          "ai_follow_distance": 29,
          "ai_link_activation": 30,  # 30: AI_OP_LINK_ACTIVATION (ai_script.c:3732): extra = the linked encounter's reference
          "ai_teleport_to_starting_location": 31, "ai_teleport_to_starting_location_if_unsupported": 31,
          "unit_impervious": 32, "ai_prefer_target": 33, "object_set_melee_attack_inhibited": 34, "ai_berserk": 35, "ai_follow_target_ai": 36}  # 36: AI_OP_FOLLOW_AI (ai_script.c:1556): extra = the target ai reference (CAMPAIGN_NONE disables)  # 32: AI_OP_IMPERVIOUS (unit_scripting_commands.c:225) on (ai_actors ref)  # 31: AI_OP_TELEPORT_START (ai_script.c:4102): extra 1 = only a unit with no floor under it  # 29: AI_OP_FOLLOW_DISTANCE (ai_script.c:1508): extra = the float bits of the distance in wu (encounter->follow_target_distance)
AI_REF_ARG2 = {"ai_magically_see_encounter", "ai_try_to_fight", "ai_migrate", "ai_migrate_and_speak", "ai_link_activation", "ai_follow_target_ai"}
AI_FLAG_ARG2 = {"ai_berserk", "ai_braindead", "ai_playfight", "ai_force_active", "ai_maneuver_enable", "ai_automatic_migration_target", "ai_allow_dormant", "ai_set_blind", "ai_set_deaf"}
THREAD_NAMES = {name for name, _ in THREADS}
OBJECT_PVS_SET, OBJECT_PVS_CLEAR = 2, 3   # src/campaign.h CAMP_OBJECT_PVS_SET / _CLEAR (F103a)
RANDOM_DEVICE_STEPS = 8   # F106: a (real_random_range lo hi) device position as this many equally likely steps
DEVICE_AUX = {"device_set_position": 0, "device_set_power": 1, "device_operates_automatically_set": 2,
              "device_set_position_immediate": 3, "device_group_set": 4, "device_group_set_immediate": 5,
              "device_one_sided_set": 6, "device_set_never_appears_locked": 7, "device_group_change_only_once_more_set": 8}   # 6..8: CAMP_DOOR_ONE_SIDED / NEVER_LOCKED / ONCE_MORE
CHEAT_BSP = A10.CHEAT_BSP


def name32(value):
    raw = value.encode("ascii")
    if len(raw) > 31:
        raise ValueError(f"runtime name too long: {value}")
    return raw.ljust(32, b"\0")


class Dur(float):
    """A tick count that comes from a sound's length (scripted_sound_durations): the only compile input of the script that is a clip duration. It changes when audio is re-encoded
    and nothing else in the package follows from it (no branch, no list index: a duration is only the float operand of a sound_time test or of a sleep_until timeout), so the
    layout id (layout_trailer) hashes it as 0 while the package hash keeps the value."""


def fnv1a(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & NONE
    return value


def label_hash(text):
    """src/campaign.h campaign_label_hash: FNV-1a over the lower case text, folded to 16 bits. A seat label is compared whole and without case (_stricmp)."""
    value = fnv1a(text.lower().encode("ascii"))
    return (value ^ (value >> 16)) & 0xffff


def free_bsp(directory, bsp_files, position, empty=()):
    """The one BSP whose chunk bounds (0.5 wu slack) hold the point, else None (FREE_ACTORS rows: a biped placement has no encounter to say its BSP)."""
    hit = [b for b, name in enumerate(bsp_files) if name not in empty and
           any(all(box[j] - .5 <= position[j] <= box[j + 3] + .5 for j in range(3)) for box in chunk_bounds(directory / "bsp" / f"{name}.dcb"))]
    return hit[0] if len(hit) == 1 else None


def chunk_bounds(path):
    """Read only the bounds needed for device ownership, with no NumPy dependency."""
    data=path.read_bytes()
    count=struct.unpack_from("<I",data,16)[0]
    offset=struct.unpack_from("<I",data,72)[0]
    span(data,offset,count*48,"BSP chunk bounds")
    return [struct.unpack_from("<6f",data,offset+i*48+20) for i in range(count)]


def volume_record(v):
    """Inverse basis is baked offline. No normalization/division on Dreamcast."""
    if v.get("type") not in ("rotational", "oriented"):
        raise ValueError(f"unsupported volume type: {v.get('type')}")
    f, u = v["rotation vector forward"], v["rotation vector up"]
    left = (u[1] * f[2] - u[2] * f[1], u[2] * f[0] - u[0] * f[2], u[0] * f[1] - u[1] * f[0])
    # Halo frame columns: forward, left, up. Inverse = transpose for unit axes.
    # Bake full inverse for source roundoff without assuming a world-aligned box.
    a, b, c = f, left, u
    cross = lambda x, y: (x[1]*y[2]-x[2]*y[1], x[2]*y[0]-x[0]*y[2], x[0]*y[1]-x[1]*y[0])
    bc, ca, ab = cross(b, c), cross(c, a), cross(a, b)
    det = sum(a[n] * bc[n] for n in range(3))
    if not math.isfinite(det) or abs(det) < 0.00001:
        raise ValueError(f"degenerate trigger {v['name']}")
    basis = [q / det for row in (bc, ca, ab) for q in row]
    values = [*v["starting corner"], *basis, *v["ending corner offset"]]
    if not all(math.isfinite(x) for x in values) or min(values[-3:]) <= 0:
        raise ValueError(f"invalid trigger {v['name']}")
    return struct.pack("<32s15f", name32(v["name"]), *values)


class Pack:
    """Read one relocated tag at a time; dependencies retain shared tag names."""
    def __init__(self, directory):
        self.stream = (directory / "tags.pak").open("rb")
        head = self.stream.read(8)
        if head[:4] != b"DCTG":
            raise ValueError("bad tags.pak")
        count, = struct.unpack_from("<I", head, 4)
        self.entries = {}
        for _ in range(count):
            tag, cls, offset, size = struct.unpack("<I4sII", self.stream.read(16))
            self.entries[tag] = offset, size
        index = (directory / "tagindex.bin").read_bytes()
        if index[:4] != b"DCTI":
            raise ValueError("bad tagindex.bin")
        count, = struct.unpack_from("<I", index, 4)
        span(index, 8, count * 12, "tag index")
        self.tags = {}
        for i in range(count):
            cls, offset, _ = struct.unpack_from("<4sII", index, 8 + i*12)
            self.tags[i] = ht.Tag(None, i, cls[::-1].decode("ascii"), i, cstring(index, offset), 0)
        self.cache = {}

    def node(self, index):
        if index not in self.cache:
            offset, size = self.entries[index]
            self.stream.seek(offset)
            blob = self.stream.read(size)
            if len(blob) != size:
                raise ValueError("truncated tag")
            mapping = PackedMap(blob, self.tags)
            self.cache[index] = ht.Node(mapping, ht.CLASS_STRUCT[self.tags[index].cls], 0)
        return self.cache[index]

    def dep(self, node, key):
        value = node[key]
        return value.id if value else NONE


def effect_info(pack, tag):
    """(first snd! part, largest damage cutoff radius of its damaging jpt! parts) of an effe tag (hs effect_new)."""
    sound, radius = NONE, 0.0
    for event in pack.node(tag)["events"]:
        for part in event["parts"]:
            ref = part["type"]
            if not ref: continue
            cls = pack.tags[ref.id].cls
            if cls == "snd!" and sound == NONE: sound = ref.id
            elif cls == "jpt!":
                jpt = pack.node(ref.id)
                upper = jpt["damage upper bound"]
                if max(upper if isinstance(upper, (tuple, list)) else (upper,)) > 0:
                    cut = jpt["radius"]
                    radius = max(radius, float(max(cut) if isinstance(cut, (tuple, list)) else cut))
    return sound, radius


DEVFX_KEYS = ("open", "close", "opened", "closed", "depowered", "repowered", "delay effect")   # devi positive_start, negative_start, positive_stop, negative_stop, depowered, repowered, delay (device_definitions.h :63-71)
CONTROL_FX_KEYS = ("on", "off", "deny")                                                         # ctrl on / off / denied effect (device_controls.c :205-216)
def bsp_mask(containing):
    """The devfx.bin 'DBSP' mask of a placement: a bit per scenario BSP index whose bounds hold it, all ones when none does (or past index 31)."""
    mask = 0
    for b in containing:
        if not 0 <= b < 32:
            return 0xFFFFFFFF
        mask |= 1 << b
    return mask or 0xFFFFFFFF


DEVFX_ROW = "<12I"   # campaign/devfx.bin 'DCDX' rows, 48 bytes (src/devices.h device_fx_*): object name, the 7 device effects, on / off / denied (NONE for a machine), the machine or control tag index


def device_effect_sound(pack, node, key):
    """The snd! a device effect plays (devices.c device_effect_new :929-970: a snd! impulse, else effect_new_from_object): the dependency itself, else the first snd! part of the effe; NONE without."""
    try: ref = node[key]
    except KeyError: return NONE   # a hand-made node of a unit test has no effects
    if not ref: return NONE
    cls = pack.tags[ref.id].cls
    if cls == "snd!": return ref.id
    return effect_info(pack, ref.id)[0] if cls == "effe" else NONE


def has_lsnd_attachment(pack, node):
    """The tag has a looping sound attachment (objects.c attachments_new): vehsfx.bin version 3 (tools/assets/vehicle_audio.py) bakes its loops, found by the tag index."""
    try: attachments = node["attachments"]
    except KeyError: return False   # a hand-made node of a unit test
    return any(a["type"] and pack.tags[a["type"].id].cls == "lsnd" for a in attachments)


def device_fx_row(pack, node, name_index, keys, tag=NONE):
    """One DCDX row, None when the device plays no effect sound and its tag has no looping sound."""
    sounds = [device_effect_sound(pack, node, k) for k in keys]
    sounds += [NONE] * (10 - len(sounds))
    if not any(s != NONE for s in sounds) and not has_lsnd_attachment(pack, node): return None
    return struct.pack(DEVFX_ROW, name_index, *sounds, tag)


def script_sound_distances(map_name):
    """#191: tag -> (minimum, maximum) wu of a snd! of the maintainer's map, read on first use (tags.pak omits the snd! tags, as scripted_sound_durations notes):
    its own distances, else its sound class's (sound_definitions.c :59-81, ambient_bank.snd_distances), as device_sound_distances."""
    import ambient_bank
    cache = {}
    def distances(tag):
        if "map" not in cache: cache["map"] = ht.load_map(map_name)
        tags = cache["map"].tags
        if tag >= len(tags) or tags[tag].cls != "snd!": raise ValueError(f"sound {tag} does not bind to a source snd! tag")
        n = tags[tag].node
        return ambient_bank.snd_distances(float(n["minimum distance"]), float(n["maximum distance"]), str(n["sound class"]))
    return distances


def device_sound_distances(source, rows):
    """{snd! tag: (minimum, maximum)} for every sound the DCDX rows name: the snd!'s own distances, else its sound class (OpenCE sound_definitions.c :59-81 sound_definition_get_minimum_distance
    / _maximum_distance; sound_classes.c via ambient_bank.CLASS_DISTANCES). The runtime's device sounds use them (level.c device_sound). `source` is the maintainer's map (halotags.load_map):
    tags.pak omits the snd! tags, as scripted_sound_durations notes. A tag that is no snd! of the source gets no row (the runtime falls back to the device_door class)."""
    import ambient_bank
    out = {}
    for row in rows:
        for t in struct.unpack(DEVFX_ROW, row)[1:11]:
            if t == NONE or t in out: continue
            if t >= len(source.tags) or source.tags[t].cls != "snd!": continue
            n = source.tags[t].node
            out[t] = ambient_bank.snd_distances(float(n["minimum distance"]), float(n["maximum distance"]), str(n["sound class"]))
    return out


DEVFX_DIST_MAGIC = b"DDST"
DEVFX_BSP_MAGIC = b"DBSP"
BLIP_SIZES = {"medium": 0, "small": 1, "large": 2}   # hud_blip_type (motion_sensor.c :128-130): index into scale[] {0, -0.75, 1.0}


def blips_blob(source):
    """campaign/blips.bin: 'DCBL' | n u32 | n x {model tag u32, blip size u32}: the `motion sensor blip size` (unit definition blip_type, motion_sensor.c :1139-1170) of every biped and
    vehicle of the map whose size is not medium, keyed by the unit's model tag (what the actors and vehicle types of the runtime carry). None when every unit is medium."""
    out = {}
    for t in source.tags:
        if t.cls not in ("bipd", "vehi"): continue
        size = BLIP_SIZES.get(str(t.node["motion sensor blip size"]), 0)
        model = t.node["model"]
        if size and model: out[model.tag.index] = max(out.get(model.tag.index, 0), size)
    if not out: return None
    if len(out) > 64: raise ValueError(f"{len(out)} units with a non-medium blip size: the runtime table holds 64")
    return b"DCBL" + struct.pack("<I", len(out)) + b"".join(struct.pack("<II", k, out[k]) for k in sorted(out))


def devfx_blob(rows, source=None, bsps=None):
    """campaign/devfx.bin: 'DCDX' | count u32 | count x DEVFX_ROW, then (with a pack) 'DDST' | n u32 | n x {snd! tag u32, minimum f32, maximum f32}: the distances of the sounds the rows name
    (src/devices.h device_fx_distance; a file without the section falls back to the device_door class). None when no device of the map plays a sound."""
    rows = [r for r in rows if r]
    if not rows: return None
    blob = b"DCDX" + struct.pack("<I", len(rows)) + b"".join(rows)
    if source is not None:
        dist = device_sound_distances(source, rows)
        blob += DEVFX_DIST_MAGIC + struct.pack("<I", len(dist)) + b"".join(struct.pack("<Iff", t, *dist[t]) for t in sorted(dist))
    if bsps:   # 'DBSP' | n | n x {object name, mask}: the scenario BSPs each device is placed in (a bit per index of every BSP whose bounds hold it; one in no BSP: all ones). Planner and runtime preload per BSP
        masks = {}
        for name_index, mask in bsps:
            masks[name_index] = masks.get(name_index, 0) | mask
        blob += DEVFX_BSP_MAGIC + struct.pack("<I", len(masks)) + b"".join(struct.pack("<II", k, masks[k]) for k in sorted(masks))
    return blob


def damage_info(pack, tag):
    """What the player sees and feels of a jpt! damage effect (hs damage_new): its snd!, damage, screen flash and the two vibration motors."""
    jpt = pack.node(tag)
    upper = jpt["damage upper bound"]
    scalar = lambda v: float(max(v) if isinstance(v, (tuple, list)) else v)
    # halotags' names are shifted against OpenCE's damage_definition: "damage lower bound" is damage_minimum and "damage upper bound" the pair (damage_lower_bound, damage_upper_bound)
    lowest = float(min(upper) if isinstance(upper, (tuple, list)) else upper)
    player_rows = [float(jpt[k]) for k in ("cyborg armor", "cyborg energy shield")]
    return dict(sound=pack.dep(jpt, "sound"), damage=scalar(upper), lower=lowest, player_modifiers=player_rows, only_shields=bool(int(jpt["damage flags"]) & 64), flash_type=jpt["type"], fade=jpt["fade function"],
                intensity=float(jpt["maximum intensity"]), color=[float(x) for x in jpt["color"]], duration=float(jpt["duration"]),
                low=(float(jpt["low frequency vibrate frequency"]), float(jpt["low frequency vibrate duration"]), jpt["low frequency vibrate fade function"]),
                high=(float(jpt["high frequency vibrate frequency"]), float(jpt["high frequency vibrate duration"]), jpt["high frequency vibrate fade function"]))


def sfx_loops(manifest):
    """The lsnd tags of the audio manifest whose loop track plays a sound of the sfx pak (the dialogue index streams music, dialog and cutscene only):
    {lsnd tag: (lower case name, first track's start snd! tag or NONE, its loop snd! tag, its gain)}."""
    pak = {}
    for entry in manifest.get("entries", []): pak[entry["tag"]] = entry["pak"]
    rows = {}
    for sound in manifest.get("loops", []):
        if sound["tracks"] and pak.get(sound["tracks"][0].get("loop")) == "sfx":
            track = sound["tracks"][0]
            rows[sound["tag"]] = ((sound.get("name") or "").lower(), NONE if track.get("start") is None else track["start"], track["loop"], float(track.get("gain", 1.0)))
    return rows


def squad_location_row(squad, k):
    """The starting location of the squad's actor number k: the first cycle takes the REQUIRED locations first (encounters.c:1552, squad->required_locations cleared as each is picked,
    :1592), then the others; when every location was used the set is refilled WITHOUT preferring the required ones again (:1612), so later cycles run in the tag's order.
    OpenCE picks at random inside each step (not matched). Stable: the tag's order inside each group."""
    locations = squad["starting locations"]
    n = len(locations)
    return squad_locations(squad)[k] if k < n else locations[(k - n) % n]


def squad_locations(squad):
    """The squad's starting locations in the order its actors take them: the REQUIRED ones (flag bit 0, squad->required_locations, encounters.c:2456) first, then the others
    (encounters.c:1552 encounter_get_actor_starting_location). Stable inside each group (OpenCE picks at random there; the port keeps the tag's order)."""
    return sorted(squad["starting locations"], key=lambda location: not location["flags"] & 1)


def squad_difficulty_counts(squad):
    """OpenCE ai/encounters.c:2205 encounter_create: the actors a squad places on easy, normal, hard, impossible (game_difficulty_level_get 0..3)."""
    low, high = squad["normal diff count"], squad["insane diff count"]
    return (low, low, (low + high) // 2, high)


CUSTOM_SOUNDS = frozenset({"sound" + chr(92) + "sfx" + chr(92) + "ui" + chr(92) + "grunt_birthday_party"})   # sounds the port appends to the audio manifest (tools/assets/fanfare_audio.py NAME): no source snd! tag, so no source duration


def custom_sound_ticks(entry):
    """A custom sound's length in 30 Hz ticks from its own ADPCM entry (samples / rate), the same integer truncation as a source sound's milliseconds."""
    samples, rate = entry.get("samples"), entry.get("rate")
    if type(samples) is not int or type(rate) is not int or samples <= 0 or rate <= 0:
        raise ValueError(f"invalid custom scripted sound length for tag {entry.get('tag')}")
    return samples * 1000 // rate * 30 // 1000


def scripted_sound_durations(manifest, map_name):
    """OpenCE scripted_sound_new countdown in 30 Hz ticks, from source tags. A custom sound (CUSTOM_SOUNDS: appended by the port, no source snd!) takes its length from its own manifest entry."""
    if manifest.get("map") != map_name:
        raise ValueError("audio manifest belongs to a different map")
    custom = {entry["tag"]: entry for entry in manifest["entries"] if entry.get("sound") in CUSTOM_SOUNDS}
    playable = {entry["tag"] for entry in manifest["entries"]} - set(custom)
    source_ms = manifest.get("source_sound_duration_ms")
    if source_ms is None:
        # Older converted audio lacks the source timing field. Read the maintainer's
        # map only for this offline fallback; snd! was omitted from tags.pak.
        source = ht.load_map(map_name)
        source_ms = {}
        for tag in playable:
            if tag >= len(source.tags) or source.tags[tag].cls != "snd!":
                raise ValueError(f"sound {tag} does not bind to source snd! tag")
            source_ms[str(tag)] = source.tags[tag].node["longest permutation length"]
    durations = {}
    for tag in playable:
        ms = source_ms.get(str(tag))
        if type(ms) is not int or not 0 <= ms <= 3600000:
            raise ValueError(f"invalid source scripted sound duration for tag {tag}")
        durations[tag] = ms * 30 // 1000  # OpenCE game_sound.c integer truncation.
    for tag, entry in custom.items():
        durations[tag] = custom_sound_ticks(entry)
    return durations


def silent_conversation_durations(manifest):
    """Work item J2a: the 30 Hz tick length of every source snd! of the audio manifest (`source_sound_duration_ms`, the longest permutation, OpenCE game_sound.c integer
    truncation), playable on the console or not. A map module with SILENT_CONVERSATIONS times its ai_conversation lines from this when the console has no clip for them (a50: its
    dialogue stream is not built), so the script flow and ai_conversation_status are OpenCE's and only the voice is missing."""
    return {int(tag): ms * 30 // 1000 for tag, ms in manifest.get("source_sound_duration_ms", {}).items() if type(ms) is int and 0 <= ms <= 3600000}


class DryRunDurations(dict):
    """--dry-run of a map whose audio is not built: every scripted sound lasts 30 ticks (the output is never written)."""
    def __bool__(self): return True   # Compiler does `sound_durations or {}`
    def __contains__(self, key): return True
    def __getitem__(self, key): return 30
    def get(self, key, default=None): return 30


class Compiler:
    def __init__(self, inventory, scripts, sound_durations=None, tag_classes=None, effect_info=None, damage_info=None, sfx_loops=(),
                 strict=True, module=None, tag_paths=None, sound_distances=None):
        self.inv, self.scripts = inventory, scripts
        self.map = module or A10   # campaign_maps module: threads, hand-built tracks, cutscene movies, skipped statics
        self.strict = strict       # False: skip-and-log mode (spec D1), an unsupported operation is recorded instead of failing the conversion
        self.threads = tuple(self.map.threads(inventory, scripts))
        self.thread_names = {name for name, _ in self.threads}
        self.statics = {s["name"]: s for s in inventory.get("scripts", []) if s.get("script type") == "static"}
        self.skips = []              # skip-and-log mode: one row per skipped node {script, node, op, kind, reason, behaviour, polarity}
        self.skipped_nodes = set()   # datums of the skipped predicate calls
        self.gated = []              # waits whose condition is only skipped predicates and constants
        self.gate = None             # (not parity, only logic between the wait and the leaf) while a sleep_until condition compiles
        self.inline_stack = []       # static scripts being inlined, outermost first
        # calls of bypassed scenes whose bridge snap the `if` before them emitted
        self.bypass_snapped = set()
        self.random_sites = 0        # begin_random sites that took a mask global
        self.track_overflow = 0      # non-strict only: tracks past MAX_TRACKS (a dry run reports it, a real write refuses)
        self.sfx_loop_rows = dict(sfx_loops) if isinstance(sfx_loops, dict) else {}   # #363: lsnd tag -> (name, start snd!, loop snd!, gain)
        self.sfx_loops = set(sfx_loops)   # lsnd tags whose sounds are sfx clips (tools/audio/convert_audio.py pak 'sfx'): no streamed track to play
        self.damage_info = damage_info or (lambda tag: None)   # jpt! tag -> damage_info() dict
        self.effect_info = effect_info or (lambda tag: (NONE, 0.0))   # effe tag -> (first snd! tag, damage cutoff radius)
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.roots = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        self.globals = {g["name"]: i for i, g in enumerate(inventory["globals"])}
        # J1 (a50): a map module with PRUNE_UNUSED_GLOBALS drops the scenario globals no script node reads or writes (a50 has 128, the table 128 with 12 scratch slots), the others
        # are renumbered in scenario order. gslot maps a scenario global index to its table slot; a map without the flag keeps the identity (a10, a30 and every older package unchanged)
        referenced = {n["data"] & 0xffff for n in scripts["nodes"] if n["flags"] & 4}
        keep = [i for i in range(len(inventory["globals"])) if i in referenced] if getattr(self.map, "PRUNE_UNUSED_GLOBALS", False) else list(range(len(inventory["globals"])))
        self.gslot_map = {orig: slot for slot, orig in enumerate(keep)}
        self.pruned_globals = [inventory["globals"][i]["name"] for i in range(len(inventory["globals"])) if i not in self.gslot_map]
        if len(keep) >= STAGE_GLOBAL:
            raise ValueError("too many scenario globals")
        if len(keep) > RUMBLE_TEMP_LOW:
            raise ValueError("scenario globals overlap rumble scratch slots")
        self.global_count = len(keep)
        self.initial = [0.0] * 128
        self.initial_scenario = [0.0] * max(len(inventory["globals"]), 1)   # compile-time value of every scenario global (constant() reads a global initialiser through it)
        self.code, self.pred, self.tracks, self.audit = [], [], [], []
        self.track_start = 0
        self.owner = "initializers"
        self.sound_durations = sound_durations or {}
        self.silent_durations = {}   # tag -> ticks of a conversation line the console has no clip for (the module's SILENT_CONVERSATIONS, package())
        self.silent_sounds = set()   # the tags that were timed that way: no audio exists for them, so they are not in the audit's sound_tags
        self.tag_classes = tag_classes
        self.sound_distances = sound_distances   # #191: snd! tag -> (minimum, maximum) wu (script_sound_distances); None: a sourced impulse plays unspatialized as before
        self.tag_paths = tag_paths   # tag index -> path (the build has the tag index; the census has none, so weapon_readied stays skipped there)
        self.npc_real = 0   # depth inside `or` / `not` (F98: unit volume tests are real everywhere now; kept for the save / restore bookkeeping)
        self.dormant_names = []   # dormant scripts a `wake` starts: each becomes a dormant track (CAMP_WAKE, spec D2), in the order they were first woken
        self.park_patches = []    # [code index, script]: a (sleep -1 <script>) of a thread, patched to the script's track in build() (PARK_THREADS maps)
        self._park_targets = None  # park_targets(): the scripts some script parks with (sleep -1 <script>)
        self._polled = None       # F103b: polled_conversations
        self._nonblocking = None  # item 7: nonblocking_conversations
        self._stoppable = None    # item 7: conv_stoppable
        self.conv_lines = {}      # F103b: conversation index -> its line scratch global
        self._advanced = None     # #362: conv_advanced
        self.conv_told = {}       # #362: conversation index -> its told-to-advance scratch global
        self.wake_patches = []    # [code index, script]: the track index of a CAMP_WAKE's script is only known once every track exists
        self.volumes = {v["name"]: i for i, v in enumerate(inventory["trigger volumes"])}
        self.dropship_rows = []      # P-A5: one row per vehicle_load_magic of an ai squad into a c_dropship {script, vehicle, ref, label, flag, unloads, landed}
        self.dropship_done = set()   # (script, vehicle) whose squad the interim already put at the landing flag
        self.flights = []            # P-C4: one row per (Banshee, command list) a script flies {object, name_index, list, recording, start, mode}; runtime_audit.json "banshee_flights", baked by recorded_paths.py
        self.banshee_flag = {}       # P-C4: Banshee object name index -> the cutscene flag it was last teleported to (where its first flight starts)
        self.banshee_last = {}       # P-C4: Banshee object name index -> the command list of its latest flight (where the next one starts)
        # PLACED_DEAD_OBJECTS maps (a30): the objects_attach / custom_animation a script runs on a placed-dead biped are baked into bodies.bin, not emitted
        self.dead_names = placed_bodies.dead_bipeds(inventory) if getattr(self.map, "PLACED_DEAD_OBJECTS", False) else {}
        self.body_attach = {}        # child object name -> (parent object name, parent marker)
        self.body_custom = {}        # unit object name -> (antr tag index, clip name)
        self.pilot_driven = {}       # P-C4: ai reference (a30: one squad = one pilot) -> every Banshee whose driver seat its pilots took
        self.camera_seats = {}       # A2: CAMERA_UNITS biped object name -> (vehicle object name, seat index) of its unit_enter_vehicle (an invisible seat)
        self.aim_tracks = []         # A2: one row per recording_play of a seated CAMERA_UNITS biped {unit, vehicle, name_index, recording}; runtime_audit.json "aim_tracks", baked by recorded_paths.py
        self.named_bipeds = named_bipeds(inventory, self.map)   # work item E: the scenario bipeds that are spawn rows of a squad (a30: gunner)
        if getattr(self.map, "FREE_ACTORS", False):
            # ai_script.c:3513 ai_scripting_attach_free: actor_create_for_unit(unit, variant) with NO encounter. The port's units are spawn rows, so each biped a script attaches free is a
            # named row (CAMP_AI_NAMED | its object name, as NAMED_BIPEDS) in encounter FREE = the scenario's encounter count: no scenario encounter, squad or platoon reference matches it
            # (OpenCE: the actor is in none, so ai_living_count and the other encounter counts never see it); its variant is the call's; its row is made by the object_create.
            free = len(inventory.get("encounters", []))
            names = inventory.get("object names", [])
            for e in scripts["expressions"]:
                for call in e.get("calls", []):
                    if call["name"] != "ai_attach_free" or len(call["arguments"]) < 2: continue
                    index = self.nodes[call["arguments"][0]]["data"] & 0xffff
                    row = next((b for b in inventory.get("bipeds", []) if b["name"] == index), None)
                    if index in self.named_bipeds or row is None or index >= len(names) or names[index].get("object type") != "biped": continue
                    self.named_bipeds[index] = {"object": names[index]["name"], "encounter": free, "squad": 0, "ref": 2 << 30 | free, "row": row,
                                                "free": True, "variant": self.nodes[call["arguments"][1]]["data"] & 0xffff, "flags": []}
            for e in scripts["expressions"]:   # the cutscene flags a script teleports each one to (a biped stored outside every BSP takes the BSP of its first flag)
                for call in e.get("calls", []):
                    if call["name"] == "object_teleport" and len(call["arguments"]) == 2:
                        index = self.nodes[call["arguments"][0]]["data"] & 0xffff
                        if index in self.named_bipeds and self.named_bipeds[index].get("free"): self.named_bipeds[index]["flags"].append(self.nodes[call["arguments"][1]]["data"] & 0xffff)
        self.cryo_tubes = {row["name"]: i for i, row in enumerate(inventory.get("object names", []))
                           if row.get("object type") == "vehicle" and row.get("name") in ("cryotube_1", "cryotube_2")}
        for e in scripts["expressions"]:
            if e["category"] == "global":
                self.initial_scenario[e["index"]] = self.constant(e["root"])
                if e["index"] in self.gslot_map: self.initial[self.gslot_map[e["index"]]] = self.initial_scenario[e["index"]]

    def parse(self, datum):
        node = self.nodes[datum]
        if node["flags"] & 1:
            return None, [], node
        child = self.nodes[node["child"]]
        name = self.inv["scripts"][node["index_union"]]["name"] if node["flags"] & 2 else child["text"]
        args, nxt = [], child["next"]
        while nxt != NONE:
            args.append(nxt)
            nxt = self.nodes[nxt]["next"]
        return name, args, node

    def effect_tag(self, datum, at):
        """The effe tag of an effect argument: a tag constant, or a global of type effect that no script sets (d40's $explosion_large_no ...): hs_runtime
        evaluates a global to its value, which is its initialization expression (scenario globals) until a `set`; a global a script sets is skipped."""
        n = self.nodes[datum]
        if not n["flags"] & 4:
            return n["data"] & 0xffff
        index = n["data"] & 0xffff
        row = self.inv["globals"][index] if index < len(self.inv.get("globals", [])) else None
        if row is None or row["type"] != "effect" or index in self.set_globals():
            raise MapSkip(f"{self.owner}: effect global {row['name'] if row else index} is set by a script: its value is not a constant at {at}")
        init = row["initialization expression index"] & NONE
        if init == NONE or init not in self.nodes:
            raise MapSkip(f"{self.owner}: effect global {row['name']} has no initial value at {at}")
        return self.nodes[init]["data"] & 0xffff

    def effect_global_values(self, index, at):
        """The effect tags an effect global can hold: its initial value and the constant of every `(set <global> <value>)` (d40's $current_explosion: set to $explosion_medium_no /
        $explosion_large_no). A set whose value is not constant is a MapSkip."""
        values = {int(self.initial_scenario[index]) & 0xffff}
        for n in self.nodes.values():
            if n["flags"] & 1 or n.get("child", NONE) == NONE or n["child"] not in self.nodes:
                continue
            child = self.nodes[n["child"]]
            if child.get("text") != "set" or child.get("next", NONE) not in self.nodes: continue
            target = self.nodes[child["next"]]
            if target["data"] & 0xffff != index or target.get("next", NONE) not in self.nodes: continue
            try: values.add(int(self.constant(target["next"])) & 0xffff)
            except ValueError: raise MapSkip(f"{self.owner}: effect global {index} is set to a non-constant at {at}")
        return sorted(values)

    def set_globals(self):
        """Indices of the globals some script `set`s (cached)."""
        if getattr(self, "_set_globals", None) is None:
            found = set()
            for n in self.nodes.values():
                if n["flags"] & 1 or n.get("child", NONE) == NONE or n["child"] not in self.nodes:
                    continue
                child = self.nodes[n["child"]]
                if child.get("text") == "set" and child.get("next", NONE) in self.nodes:
                    found.add(self.nodes[child["next"]]["data"] & 0xffff)
            self._set_globals = found
        return self._set_globals

    def changes_only_once(self, name):   # devices.c:1028-1046 device_add_scenario_information: a runtime group takes the device's changes_only_once bit (2), a scenario group its own bit 0
        for m in self.inv.get("machines", ()):
            if m.get("name") == name:
                g = m.get("position group", -1)
                if g is None or g < 0: return bool(m.get("device flags", 0) & 4)
                groups = self.inv.get("device groups", ())
                return g < len(groups) and bool(groups[g].get("flags", 0) & 1)
        return False

    def constant(self, datum):
        name, args, n = self.parse(datum)
        if n["flags"] & 4:
            return self.initial_scenario[n["data"] & 0xffff]
        if name:
            values = [self.constant(a) for a in args]
            if name == "*": return math.prod(values)
            if name == "+": return sum(values)
            if name == "-": return values[0] - values[1]
            if name == "max": return max(values)
            if name == "/": return values[0] / values[1]
            raise ValueError(f"{self.owner}: nonconstant {name}")
        kind, v = n["type_id"], n["data"]
        if kind == 6: return struct.unpack("<f", struct.pack("<I", v))[0]
        if kind == 7: return struct.unpack("<h", struct.pack("<H", v & 0xffff))[0]
        if kind == 8: return struct.unpack("<i", struct.pack("<I", v))[0]
        if kind == 5: return float(bool(v & 0xff))
        return float(v & 0xffff)

    def timeout_ticks(self, datum):
        """A sleep_until timeout: a constant, or (sound_impulse_time <snd!>) which is that sound's source length in ticks."""
        name, args, _ = self.parse(datum)
        if name != "sound_impulse_time":
            return self.constant(datum)
        tag = self.sound_tag(args[0])
        return Dur(self.script_sound_ticks(tag, f"missing sound duration for timeout {tag}"))

    def script_sound_ticks(self, tag, error):
        """The ticks a scripted sound plays (OpenCE scripted_sound_new): the console's clip, else, for a module with SILENT_CONVERSATIONS, the source snd! length (the sound is silent)."""
        if tag in self.sound_durations: return Dur(self.sound_durations[tag])
        if tag in self.silent_durations:
            self.silent_sounds.add(tag)
            return Dur(self.silent_durations[tag])
        raise ValueError(error)

    def sleep_period(self, datum, args):
        """The sleep_until period in ticks for the WAIT's c field (PERF_PLAN phase 6 item 6). OpenCE hs_runtime.c:2497-2573: the arguments are
        (condition [period [timeout]]), the period defaults to 30 ticks (:2518) and the thread sleeps MAX(1, period) between evaluations (:2559)."""
        if len(args) < 2:
            return 30
        try:
            ticks = int(self.constant(args[1]))
        except ValueError:
            if self.strict:
                raise ValueError(f"{self.owner}: nonconstant sleep_until period at {datum}")
            self.note(datum, "Nonconstant sleep_until period: OpenCE's default 30 ticks")
            return 30
        return max(1, min(ticks, 32767))

    def wake_script(self, script):
        """`(wake script)` from the hand-built tracks, and from compiled code for a dormant script: CAMP_WAKE of its track (hs_runtime.c hs_wake:
        sleep_until = 0 on a live thread, never queued). The script gets a dormant track in the order it is first woken; the event's track index is
        patched in build()."""
        if script not in self.dormant_names:
            self.dormant_names.append(script)
        self.wake_patches.append((self.event("wake", NONE), script))

    def thread_parks(self, script):
        """Whether the thread script's body calls (sleep -1) anywhere: such a thread is asleep until a `wake` (hs_evaluate_sleep, hs_runtime.c:2575-2650)."""
        stack = [self.roots[script]["root"]]
        seen = set()
        while stack:
            datum = stack.pop()
            if datum == NONE or datum in seen or datum not in self.nodes:
                continue
            seen.add(datum)
            name, args, node = self.parse(datum)
            if name is None:
                continue
            if name == "sleep" and len(args) == 1:   # (sleep N script) is the thread sleep/kill of another script, not this one's own sleep
                try:
                    if self.constant(args[0]) == -1: return True
                except (ValueError, KeyError, TypeError, IndexError):
                    pass
            stack.extend(args)
        return False

    def park_targets(self):
        """The scripts that some script parks with (sleep -1 <script>) on a PARK_THREADS map (hs_evaluate_sleep, hs_runtime.c:2575-2650): a (wake) of such a thread must reach the VM, because the thread is
        asleep (the dormant bit) although its own body never calls (sleep -1). Without this a wake of a parked thread was noted as "already a running track" and compiled to nothing: b40's 15 wakes of its
        parked turret, ghost and jeep threads (kill_all_continuous parks them at tick 0) never resumed them."""
        if self._park_targets is None:
            found = set()
            if getattr(self.map, "PARK_THREADS", False):
                seen = set()
                for root in self.roots.values():
                    stack = [root["root"]]
                    while stack:
                        datum = stack.pop()
                        if datum == NONE or datum in seen or datum not in self.nodes:
                            continue
                        seen.add(datum)
                        name, args, node = self.parse(datum)
                        if name is None:
                            continue
                        if name == "sleep" and len(args) == 2:
                            try:
                                if self.constant(args[0]) == -1:
                                    found.add(self.inv["scripts"][self.nodes[args[1]]["data"] & 0xffff]["name"])
                            except (ValueError, KeyError, TypeError, IndexError):
                                pass
                        stack.extend(args)
            self._park_targets = found
        return self._park_targets

    def sleep_forever(self):
        """`(sleep -1)`: hs_evaluate_sleep gives the calling thread sleep_until NONE-1, so it sleeps until a `wake` of it (hs_wake) and never otherwise.
        A wait on a false condition without a timeout is exactly that: nothing but CAMP_WAKE gets the track past it."""
        pred = len(self.pred)
        self.token("const", value=0)
        self.emit("wait", pred, 1, value=-1)

    def scale_constant(self, datum):
        """A sound scale: a constant, or the middle of a (real_random_range a b) (the port plays one volume per call site)."""
        name, args, _ = self.parse(datum)
        if name == "real_random_range": return (self.constant(args[0]) + self.constant(args[1])) * 0.5
        return self.constant(datum)

    def placed_body_call(self, name, args, datum):
        """objects_attach (hs objects_scripting_attach, objects.c:4213) / custom_animation (unit_scripting_custom_animation) on a biped the scenario
        places dead: the transform and the pose are baked into campaign/bodies.bin (placed_bodies.py) instead of emitted. True when handled; False
        for any other call (the caller then reports it as unsupported, as before)."""
        if not self.dead_names or self.owner not in getattr(self.map, "PLACED_DEAD_SCRIPTS", ()):
            return False   # only the scripts the map module names: cutscene_intro also attaches and animates pilot_intro, in a pod that flies, alive
        if name == "objects_attach":
            if len(args) != 4: return False
            parent, child = self.nodes[args[0]]["data"] & 0xffff, self.nodes[args[2]]["data"] & 0xffff
            marker, child_marker = self.nodes[args[1]].get("text", ""), self.nodes[args[3]].get("text", "")
            if child not in self.dead_names or child_marker or self.inv["object names"][parent]["object type"] != "scenery": return False
            self.body_attach[child] = (parent, marker)
            self.note(datum, f"The placed-dead body {self.inv['object names'][child]['name']} is put at the {marker!r} marker of its parent (campaign/bodies.bin)")
            return True
        if len(args) != 4: return False
        unit = self.nodes[args[0]]["data"] & 0xffff
        if unit not in self.dead_names: return False
        self.body_custom[unit] = (self.nodes[args[1]]["data"] & 0xffff, self.nodes[args[2]].get("text", ""))
        self.note(datum, f"The placed-dead body {self.inv['object names'][unit]['name']} plays {self.body_custom[unit][1]!r} when its model's graph has it (campaign/bodies.bin)")
        return True

    def player_effect_events(self, info):
        """The screen flash, the two vibration motors and the sound of a damage effect on the player (player_effects.c; hs damage_new / damage_object)."""
        ticks, intensity = int(round(info["duration"] * 30)), int(round(max(0.0, min(1.0, info["intensity"])) * 255))
        rgb = [int(round(max(0.0, min(1.0, c)) * 255)) for c in info["color"][1:4]]   # real_argb_color: alpha first
        # #349: player_effects.c:792-794 evaluates the jpt's fade_function on maximum * time left / duration; its index (FunctionType: linear, early, very early, late, very late, cosine =
        # objfunc.h OBJFUNC_TRANSITION_*) rides in bits 24-31 (hud_game.c), 0 linear as every package before it
        fade = FADE_FUNCTIONS.index(info["fade"])
        if ticks > 0xffff: raise ValueError(f"{self.owner}: screen flash of {ticks} ticks")
        self.event("screen", ticks | intensity << 16 | fade << 24, SCREEN_FLASH, rgb[0] << 16 | rgb[1] << 8 | rgb[2])
        for motor, (frequency, duration, _) in enumerate((info["low"], info["high"])):
            if frequency > 0 and duration > 0: self.event("player", int(round(duration * 30)) | motor << 16, PLAYER_AUX["rumble"], frequency)
        if info["sound"] != NONE: self.event("dialogue", info["sound"], 1, 1.0)

    def screen_fx(self, datum, name, args):
        """#364: hs cinematic_screen_effect_start / _stop / _set_filter / _set_filter_desaturation_tint in play (OpenCE rasterizer/rasterizer_cinematics.c :193 start, :463 stop,
        :246 set_filter, :402 tint; drawn while the script has control, :286-385) as CAMP_SCREEN aux CAMP_SCREEN_FX | op << 8 (src/campaign.h). The four filter intensities and the
        tint ride as bytes (/ 255): 0..1 values, as every call of the ten maps. The additive flag is not kept: the port's one quad is additive (src/level.c screen_fx_draw)."""
        try:
            v = [float(self.constant(a)) for a in args]
        except ValueError:
            return self.note(datum, "A screen filter value the script computes: not drawn")
        byte = lambda x: int(round(x * 255))
        if name.endswith("_start"): self.event("screen", int(v[0] != 0), SCREEN_FX)
        elif name.endswith("_stop"): self.event("screen", 0, SCREEN_FX | 1 << 8)
        elif any(not 0.0 <= x <= 1.0 for x in (v[:3] if name.endswith("_tint") else v[:4])):
            self.note(datum, "A screen filter value outside 0..1: not drawn")
        elif name.endswith("_tint"): self.event("screen", byte(v[0]) << 16 | byte(v[1]) << 8 | byte(v[2]), SCREEN_FX | 3 << 8)
        else: self.event("screen", byte(v[0]) | byte(v[1]) << 8 | byte(v[2]) << 16 | byte(v[3]) << 24, SCREEN_FX | 2 << 8, max(0.0, v[5]))

    def note(self, datum, reason):
        self.audit.append({"script": self.owner, "node": datum, "operation": self.parse(datum)[0], "adaptation": reason})

    def allegiance(self, name, args, datum):
        """(ai_allegiance <team> <team>) / (ai_allegiance_remove <team> <team>): ai/ai_script.c:3297 ai_scripting_allegiance and :2758 ai_scripting_allegiance_remove.
        CONFIRMED (OpenCE): both do nothing for a NONE team (`team_index0 != NONE && team_index1 != NONE`); the create form calls game_allegiance_create (game/game_allegiance.c:477),
        which sets the pair's ally and friendly bits (game_allegiance_broken(.., FALSE, FALSE)) so game_team_is_enemy (:192) turns false both ways; the remove form calls
        game_allegiance_remove (:555), which clears both bits for good. The create form of the player and a human or sentinel team also arms an incident counter
        (suspicious, threshold 5, a decay time by difficulty): a betrayal breaks the friendship. NOT MODELLED by the port (docs/archive/campaign/CAMPAIGN_RUNTIME.md).
        The runtime keeps one friendly bit per faction pair (gameplay_t.friend_mask). The player has a team of its own (GP_PLAYER) since the player-faction refactor, so the player and
        human pair is a real pair: the port starts them as friends (every mission script's first call, FIREFIGHT / OUTPOST have none) and the remove form makes them enemies, as in OpenCE."""
        teams = []
        for arg in args[:2]:
            node = self.nodes[arg]
            if len(args) != 2 or not node["flags"] & 1 or node["flags"] & 4: raise ValueError(f"{self.owner}: {name} of something other than two literal teams at {datum}")
            teams.append(node["data"] & 0xffff)
        if GAME_TEAM_NONE in teams:
            self.note(datum, f"{name} with a NONE team: ai_script.c does nothing")
            return
        if any(team >= GAME_TEAMS for team in teams): raise ValueError(f"{self.owner}: {name} of a team past the {GAME_TEAMS} game teams at {datum}")
        first, second = (TEAM_FACTION.get(team, 0) for team in teams)
        if not first or not second:
            raise ValueError(f"{self.owner}: {name} {teams[0]} {teams[1]} joins a team without a faction in the port (default or unused: nobody's enemy already) at {datum}")
        if first == second:
            raise ValueError(f"{self.owner}: {name} {teams[0]} {teams[1]} joins a team with itself: one faction in the port, nothing to ally (ai_allegiance of one team) at {datum}")
        self.event("allegiance", teams[0], teams[1], 0.0 if name.endswith("remove") else 1.0)
        self.note(datum, f"OpenCE game_allegiance_{'remove' if name.endswith('remove') else 'create'} of teams {teams[0]} and {teams[1]}: factions {first} and {second} are "
                         f"{'enemies again' if name.endswith('remove') else 'not enemies'} (gameplay_set_allegiance); the player's pair with the humans / sentinels keeps OpenCE's incident counter (gameplay.c allegiance_incident, #358)")

    def cryo_enter(self, args):
        """`(unit_enter_vehicle (player0) cryotube_N "ct-driver")` of a10: CAMP_CHOREO_PLAYER_ENTER on the tube (OpenCE units.c
        unit_scripting_enter_vehicle seats the unit; the port draws the Chief at the tube's driver marker while a scripted camera is on, until
        unit_exit_vehicle). True when handled; False for any other unit or vehicle (the caller keeps its note)."""
        if not self.cryo_tubes or len(args) < 2: return False
        target, _, _ = self.parse(args[0])
        if target not in ("player0", "player1"): return False
        node = self.nodes[args[1]]
        if not node["flags"] & 1: return False
        index = node["data"] & 0xffff
        rows = self.inv["object names"]
        tube = rows[index].get("name") if index < len(rows) else None
        if tube not in self.cryo_tubes or self.cryo_tubes[tube] != index: return False
        self.event("choreo", index, 3)
        self.note(args[1], "OpenCE units/units.c unit_scripting_enter_vehicle seats the player in the cryotube driver seat; the port draws the Chief seated at the tube's driver marker while a scripted camera is on")
        return True

    def vehicle_arg(self, datum):
        """(scenario object name, palette type name) when `datum` is a leaf that names a placed vehicle of the scenario, else None."""
        call, call_args, _ = self.parse(datum)
        if call == "unit" and len(call_args) == 1: datum = call_args[0]   # (unit <vehicle>): the same object seen as a unit (hs_library_external.c hs_unit), d20 recording_play (unit enc5_7_dropship) n
        node = self.nodes[datum]
        if not node["flags"] & 1 or node["flags"] & 4: return None
        index = node["data"] & 0xffff
        rows = self.inv.get("object names", [])
        if index >= len(rows) or rows[index].get("object type") != "vehicle": return None
        for row in self.inv.get("vehicles", []):
            if row["name"] == index:
                return index, self.inv["vehicle palette"][row["type"]]["name"]["path"].replace("\\", "/").split("/")[-1]
        return None

    def dropship_row(self, datum):
        """The latest dropship_rows row of the c_dropship named by `datum` in the script being compiled, else None."""
        found = self.vehicle_arg(datum)
        if not found or found[1] != "c_dropship": return None
        return next((r for r in reversed(self.dropship_rows) if r["script"] == self.owner and r["vehicle"] == found[0]), None)

    def sim_vehicle(self, datum):
        """The object name index of a named vehicle whose type the runtime simulates (the map module's SIMULATED_VEHICLES), else None."""
        simulated = getattr(self.map, "SIMULATED_VEHICLES", ())
        found = self.vehicle_arg(datum) if simulated else None
        return found[0] if found and found[1] in simulated else None

    def seat_mask(self, datum, text):
        """The seat mask of a script's seat substring over the type of the named vehicle `datum` (units.c vehicle_scripting_find_available_seats and vehicle_scripting_unload:
        a seat matches when its lower case label contains the substring; the empty text matches every seat). Bit n = the n'th seat of the type. The labels are the map
        module's SEAT_LABELS (tests/test_vehicle_squads.py checks them against vehicles.json)."""
        found = self.vehicle_arg(datum)
        labels = getattr(self.map, "SEAT_LABELS", {}).get(found[1]) if found else None
        if not labels: raise ValueError(f"{self.owner}: no seat labels for the vehicle of {datum} in the map module's SEAT_LABELS")
        if len(labels) > 16: raise ValueError(f"{self.owner}: {found[1]} has {len(labels)} seats, the seat mask has 16 bits")
        needle = text or ""   # units.c :4941 / :5291: strstr(lowered label, the script text) -- the TEXT is not lowered, so a capital in it matches nothing (no shipped script has one)
        mask = sum(1 << n for n, label in enumerate(labels) if needle in label.lower())
        if not mask: raise ValueError(f"{self.owner}: seat text {text!r} matches no seat of {found[1]} at {datum}")
        return mask

    def pilots_loaded(self, ref, vname):
        """P-C4: vehicle_load_magic of the pilots of ai reference `ref` into the driver seat of Banshee `vname`."""
        driven = self.pilot_driven.setdefault(ref, [])
        if vname not in driven: driven.append(vname)

    def banshee_command(self, ref, list_index, datum):
        """P-C4: ai_command_list `list_index` to ai reference `ref`. The pilots sit in Banshees (AI order actions/action_obey.c, a go to of a unit that drives a vehicle is
        flown by the vehicle, ai/actor_moving.c _actor_vehicle_driver_directional_flying): the list is flown by the Banshees the reference's pilots drive. a30 names one
        squad per pilot (lz_banshee/pilot_1 flies pass_banshee_1, pilot_2 pass_banshee_2), so the reference alone says which ship flies."""
        targets = self.pilot_driven.get(ref, [])
        if not targets: return
        atoms = self.inv["command lists"][list_index]["commands"]
        kinds = [str(a["atom type"]) for a in atoms]
        odd = sorted({k for k in kinds if k not in ("set radius", "go to", "die")})
        if odd or "go to" not in kinds: raise ValueError(f"{self.owner}: a Banshee flight of command list {list_index} holds {odd or 'no go to'} at {datum}: only set radius, go to and die are flown")
        mode = 2 if kinds[-1] == "die" else 0
        for vname in targets:
            self.veh_event("recording", vname, BANSHEE_RECORDING_BASE + list_index, float(mode))
            if not any(f["name_index"] == vname and f["list"] == list_index for f in self.flights):
                if vname in self.banshee_last: start = {"after": self.banshee_last[vname]}
                elif vname in self.banshee_flag: start = {"flag": self.banshee_flag[vname]}
                else: raise ValueError(f"{self.owner}: Banshee {vname} flies command list {list_index} before any teleport to a cutscene flag at {datum}")
                self.flights.append({"object": self.inv["object names"][vname]["name"], "name_index": vname, "list": list_index,
                                     "recording": BANSHEE_RECORDING_BASE + list_index, "start": start, "mode": "die" if mode == 2 else "hover"})
            self.banshee_last[vname] = list_index

    def veh_event(self, op, name, arg=0, value=0.0):
        """CAMP_VEHICLE: aux = op | the vehicle's object name << 8 (src/campaign.h)."""
        self.event("vehicle", arg, VEH_OPS[op] | name << 8, value)

    def custom_anim(self, name, args, datum):
        """hs custom_animation <unit> <graph> "<clip>" <interpolate> / custom_animation_list (ai_actors <ref>) ... / unit_stop_custom_animation <unit> (units.c unit_start_user_animation,
        unit_scripting_stop_custom_animation) on a named biped of the module (NAMED_BIPEDS, free actors) or the units of an ai reference: CAMP_ANIM, value = the clip's index in the
        module's CUSTOM_CLIPS (campaign/customanim.bin; convert_anims.py bakes the clips under CUSTOM_CLIP_SOURCES) | 256 when the animation interpolates in. True when compiled."""
        unit = args[0]
        node = self.nodes[unit]
        if name == "custom_animation_list":
            owner, owner_args, _ = self.parse(unit)
            if owner != "ai_actors": return False
            ref = self.nodes[owner_args[0]]["data"]
        elif self.named_biped(unit) is not None:
            ref = CAMP_AI_NAMED | self.named_biped(unit)
        else:
            return False
        if name == "unit_stop_custom_animation":
            self.event("anim", ref, 0, 0.0)
            return True
        clips = [c.lower() for c in getattr(self.map, "CUSTOM_CLIPS", ())]
        text = (self.nodes[args[2]].get("text") or "").lower()
        if text not in clips: return False
        self.event("anim", ref, 1, float(clips.index(text) | (256 if self.constant(args[3]) != 0 else 0)))
        return True

    def seat_note(self, args, datum):
        """hs unit_set_seat <unit> "<seat>" (units.c unit_scripting_set_seat: the unit's animation seat, a label of its antr `units`: stand, crouch, alert ...). It compiles to nothing where the
        module's UNIT_SEAT_NOTES ({object name: (seat label, why)}) says it changes nothing in the port: the unit is no actor (a50's lift marines, b30's cutscene chief) or its antr has no seat of that
        name (OpenCE's call then finds no seat and keeps the unit's: d40's grunt has no "noncombat"). True when noted."""
        node = self.nodes[args[0]]
        if not node["flags"] & 1 or node["flags"] & 4: return False
        rows = self.inv.get("object names", [])
        name = node["data"] & 0xffff
        entry = getattr(self.map, "UNIT_SEAT_NOTES", {}).get(rows[name]["name"]) if name < len(rows) else None
        if not entry or (self.nodes[args[1]].get("text") or "").lower() != entry[0]: return False   # only the seat label the note was written for
        why = entry[1]
        self.note(datum, f"unit_set_seat {rows[name]['name']} {entry[0]!r}: {why}")
        return True

    def sound_class_gain(self, args, datum):
        """hs sound_class_set_gain "<class substring>" <gain> <ticks> (sound/sound_classes.c sound_class_set_gain: every class whose name contains the string): CAMP_SOUND_CLASS, arg the
        string's entry in campaign/customanim.bin (the module's SOUND_CLASS_ARGS, after the clips and permutations), aux the ticks, value the gain. True when compiled."""
        text = (self.nodes[args[0]].get("text") or "")
        wanted = list(getattr(self.map, "SOUND_CLASS_ARGS", ()))
        if text not in wanted: return False
        index = len(getattr(self.map, "CUSTOM_CLIPS", ())) + len(getattr(self.map, "PERMUTATIONS", ())) + wanted.index(text)
        self.event("sound_class", index, max(0, int(self.constant(args[2]))), float(self.constant(args[1])))
        return True

    def set_permutation(self, args, datum):
        """hs object_set_permutation <object> "<region>" "<permutation>" (hs_library_external.c:638 -> objects.c object_permute_region) on a scenario object name or one unit of an ai
        reference ((list_get (ai_actors ref) n)): CAMP_PERM, value = the module PERMUTATIONS entry's index in campaign/customanim.bin (after CUSTOM_CLIPS) | (n + 1) << 8. True when compiled."""
        pairs = [(r.lower(), p.lower()) for r, p in getattr(self.map, "PERMUTATIONS", ())]
        want = ((self.nodes[args[1]].get("text") or "").lower(), (self.nodes[args[2]].get("text") or "").lower())
        if want not in pairs: return False
        index = len(getattr(self.map, "CUSTOM_CLIPS", ())) + pairs.index(want)
        node = self.nodes[args[0]]
        if node["flags"] & 1 and not node["flags"] & 4:
            name = node["data"] & 0xffff
            rows = self.inv.get("object names", [])
            if name >= len(rows) or name >= MAX_OBJECTS or rows[name].get("object type") in ("biped", "vehicle"): return False
            self.event("perm", name, 0, float(index))
            return True
        unit, unit_args, _ = self.parse(args[0])
        if unit != "list_get": return False
        owner, owner_args, _ = self.parse(unit_args[0])
        n = int(self.constant(unit_args[1]))
        if owner != "ai_actors" or not 0 <= n < 255: return False
        self.event("perm", self.nodes[owner_args[0]]["data"], 1, float(index | (n + 1) << 8))
        return True

    def damage_target(self, datum):
        """The object name index of a scenario object leaf the map module lists in DAMAGE_TARGETS (campaign/targets.bin, src/dmgtarget.h), else None."""
        node = self.nodes[datum]
        if not node["flags"] & 1 or node["flags"] & 4: return None
        index = node["data"] & 0xffff
        rows = self.inv.get("object names", [])
        return index if index < len(rows) and rows[index].get("name") in getattr(self.map, "DAMAGE_TARGETS", ()) else None

    def nav_actor_reference(self, datum):
        """(unit (list_get (ai_actors <squad or platoon>) 0)) -> the CAMP_NAV_ACTOR reference of a nav point, None for any other object expression."""
        node = self.nodes[datum]
        if node["flags"] & 1:
            return None
        outer, outer_args, _ = self.parse(datum)
        if outer != "unit" or len(outer_args) != 1 or self.nodes[outer_args[0]]["flags"] & 1:
            return None
        inner, inner_args, _ = self.parse(outer_args[0])
        if inner != "list_get" or self.nodes[inner_args[0]]["flags"] & 1:
            return None
        owner, owner_args, _ = self.parse(inner_args[0])
        if owner != "ai_actors" or int(self.constant(inner_args[1])) != 0:
            return None
        ref = self.nodes[owner_args[0]]["data"]
        if ref >> 30 not in (1, 2):
            return None
        return NAV_ACTOR | (ref >> 30) << 24 | ref & 0xffffff

    def named_biped(self, datum):
        """The object name index of a scenario object name leaf that is one of the module's named bipeds, else None."""
        node = self.nodes[datum]
        if not node["flags"] & 1 or node["flags"] & 4: return None
        index = node["data"] & 0xffff
        rows = self.inv.get("object names", [])
        return index if index in self.named_bipeds and index < len(rows) and rows[index].get("object type") == "biped" else None

    def camera_unit(self, datum):
        """A2: the object name index of a scenario biped leaf the map module lists in CAMERA_UNITS (it exists in the port only as a camera), else None."""
        node = self.nodes[datum]
        if not node["flags"] & 1 or node["flags"] & 4: return None
        index = node["data"] & 0xffff
        rows = self.inv.get("object names", [])
        if index >= len(rows) or rows[index].get("object type") != "biped": return None
        return index if rows[index]["name"] in getattr(self.map, "CAMERA_UNITS", ()) else None

    def impulse_source(self, datum):
        """#191: the source object of sound_impulse_start (hs.c:10519 sound_impulse_start_definition, game_sound.c:525 scripted_sound_new) as the CAMP_SOUND_AT value and
        list_get n: a named biped's spawn row (CAMP_AI_NAMED), a unit of an ai reference ((unit) (list_get (ai_actors <ref>) n)), or any other scenario object name
        (-(name + 1): a device, a vehicle). None: no source (NONE, a variable, another expression): unspatialized, as OpenCE plays NONE."""
        node = self.nodes[datum]
        if node["flags"] & 1:
            if node["flags"] & 4 or node["data"] == NONE: return None
            index = node["data"] & 0xffff
            if index >= len(self.inv.get("object names", [])): return None
            if self.named_biped(datum) is not None:
                if index >= 1 << 14: raise ValueError(f"{self.owner}: named biped {index} past the CAMP_SOUND_AT source field")
                return 3 << 22 | index, 0
            return -(index + 1.0), 0
        name, args, _ = self.parse(datum)
        if name == "unit" and len(args) == 1: name, args, _ = self.parse(args[0])
        if name != "list_get" or len(args) != 2 or self.nodes[args[0]]["flags"] & 1: return None
        owner, owner_args, _ = self.parse(args[0])
        if owner != "ai_actors": return None
        n, ref = int(self.constant(args[1])), self.nodes[owner_args[0]]["data"]
        scope, child, encounter = ref >> 30, (ref >> 16) & 255, ref & 0xffff
        if scope > 2 or ref & 0x3f000000 or encounter >= 1 << 14 or not 0 <= n < 256:
            raise ValueError(f"{self.owner}: ai reference 0x{ref:08x} item {n} past the CAMP_SOUND_AT source field")
        return scope << 22 | child << 14 | encounter, n

    def impulse_start(self, args):
        """sound_impulse_start sound source scale: CAMP_DIALOGUE aux 1 without a source, CAMP_SOUND_AT (src/campaign.h) with one, at that object, heard over the snd!'s own
        distances (its sound class's when it has none: ambient_bank.snd_distances), 1/64 wu."""
        tag, scale = self.sound_tag(args[0]), self.scale_constant(args[2])
        source = self.impulse_source(args[1]) if self.sound_distances is not None else None
        if source is None:
            return self.event("dialogue", tag, 1, scale)
        value, n = source
        lo, hi = (min(65535, max(0, round(float(d) * 64))) for d in self.sound_distances(tag))
        volume = max(0, min(255, int(struct.unpack("<f", struct.pack("<f", scale))[0] * 255)))   # the runtime's (int)(value * 255) of the aux 1 event
        return self.event("sound_at", tag | n << 16 | volume << 24, lo | max(lo, hi) << 16, float(value))

    def veh_unit(self, datum):
        """The unit of unit_enter_vehicle / unit_exit_vehicle as (CAMP_VEH_UNIT arg, n + 1): the player, a living unit of an ai reference, or the vehicle itself."""
        name, args, node = self.parse(datum)
        if name in ("player0", "players"): return VEH_UNIT_PLAYER, 0
        named = self.named_biped(datum)
        if named is not None: return CAMP_AI_NAMED | named, 1   # the unit of the spawn row of that name (CAMP_AI_NAMED: the one spawn), count 1 = the first living unit of that reference
        if name == "unit":
            target, target_args, _ = self.parse(args[0])
            if target == "list_get":
                index = int(self.constant(target_args[1]))
                owner, owner_args, _ = self.parse(target_args[0])
                if owner == "ai_actors" and 0 <= index < 255: return self.nodes[owner_args[0]]["data"], index + 1
        elif name is None and self.sim_vehicle(datum) is not None: return VEH_UNIT_SELF, 0
        raise ValueError(f"{self.owner}: unsupported unit of a vehicle seat op at {datum}: a named biped has no unit in the port (only the player and ai_actors units seat)")

    def sound_tag(self, datum, looping=False):
        raw = self.nodes[datum]["data"]
        tag = raw & 0xffff
        if self.tag_classes is not None and self.tag_classes.get(tag) != ("lsnd" if looping else "snd!"):
            raise ValueError(f"{self.owner}: original sound datum 0x{raw:08x} does not bind to expected tag class")
        return tag

    def emit(self, op, a=0, b=0, c=0, value=0.0):
        self.code.append([OPS[op], a, b, c, value if isinstance(value, Dur) else float(value)])
        return len(self.code)-1

    def event(self, kind, arg=0, aux=0, value=0.0):
        return self.emit("event", EVENT[kind], arg, aux, value)

    def movie_settle(self):
        """OpenCE hs_runtime.c keeps every thread running while a cinematic plays; the port's one pending event stops them all and the scene blocks.
        A music thread (music_a10_0N: sleep_until (not $play_music_a10_0N), sound_looping_stop) is polled a period after the mission thread cleared its
        flag, so a flag cleared just before the movie was answered only after the scene and the level music played under it. 12 ticks (0.4 s, three
        updates at 7.5 fps) give those threads their stop before the scene starts."""
        start = len(self.pred); self.token("const", value=12)
        self.emit("delay", start, 1)

    def movie_events(self, script):
        """The `movie` event of every scene of `script` (campaign_maps CINEMATIC_SCENES); a scene with "difficulty" plays only when
        game_difficulty_get_real is one of them (the script's own branches on it are folded per scene by build_cinematics.py)."""
        for index, (_, name, options) in enumerate(campaign_maps.cinematic_scenes(self.map)):
            if name != script or "tail" in options: continue
            levels = tuple(options.get("difficulty", ()))
            if not levels:
                self.event("movie", index)
                continue
            start = len(self.pred)
            for n, level in enumerate(levels):
                self.token("difficulty"); self.token("const", value=level); self.token("=")
                if n: self.token("or")
            branch = self.emit("branch", start, len(self.pred) - start)
            self.event("movie", index)
            self.code[branch][3] = len(self.code)

    def line_variants(self, conversation, conversation_index, line, participant):
        """[(snd tag, branch index or None)] of one conversation line: the variant its participant speaks (ai_communication.c :3531-3600 ai_conversation_find_participant).
        OpenCE picks, per participant and conversation, the variant whose dialogue variant number is the speaking unit's own (or 0 = any unit); a unit whose number is not listed
        takes one of the listed numbers below 100 at random (seed_random_range :3591). Here: a listed 0 or a scripted number (100 and up: the sergeant) is that variant, as
        OpenCE's match on the unit that has it; otherwise the line branches on CAMP_P_CONV_VARIANT (the level draws the conversation's seed when it begins), so every line of
        that participant in that conversation keeps one variant. DEPARTURE: the speaking unit's own voice is not matched (the port picks the variant, not the unit)."""
        sounds = [(line.get(f"variant {k}") or {}).get("tag_index", NONE) for k in range(1, 7)]   # a fixture line may name variant 1 only
        numbers = []
        if 0 <= participant < len(conversation["participants"]):
            numbers = list(conversation["participants"][participant].get("variant numbers") or [])
        numbers = (numbers + [0xFFFF] * 6)[:6]
        listed = [k for k in range(6) if numbers[k] != 0xFFFF and sounds[k] != NONE]
        fixed = next((k for k in listed if numbers[k] == 0 or numbers[k] >= 100), None)
        if fixed is not None or len(listed) <= 1 or conversation_index >= 256:
            k = fixed if fixed is not None else (listed[0] if listed else 0)
            if sounds[k] != NONE:
                yield sounds[k], None
            elif sounds[0] != NONE:
                yield sounds[0], None
            return
        choices = [k for k in listed if numbers[k] < 100]
        for i, k in enumerate(choices):   # a generator: each branch is emitted right before its own line (the caller emits the line, then patches the branch target)
            start = len(self.pred)
            self.token("conv_variant", conversation_index | participant << 8 | len(choices) << 16)
            self.token("const", value=i)
            self.token("=")
            yield sounds[k], self.emit("branch", start, 3)

    def token(self, op, arg=0, value=0.0):
        self.pred.append([PRED[op], arg, value if isinstance(value, Dur) else float(value)])

    def expression(self, datum):
        """A predicate. Skip-and-log mode (spec D1): an unsupported one emits ONE constant chosen by the call site: the value that lets a
        sleep_until gate pass when only and / or / not lie between the wait and the predicate (1 at an even `not` depth, 0 at an odd one),
        else 0 (the op's table constant, SKIP_CONSTANTS). Every skip is recorded."""
        if self.strict:
            return self._expression(datum)
        pred_len, npc, stack = len(self.pred), self.npc_real, len(self.inline_stack)
        gate_in, name = self.gate, self.parse(datum)[0]
        if gate_in is not None:
            parity, direct = gate_in
            self.gate = (parity ^ 1, direct) if name == "not" else gate_in if name in ("and", "or") else (parity, False)
        try:
            self._expression(datum)
        except SKIP_ERRORS as error:
            del self.pred[pred_len:]
            del self.inline_stack[stack:]
            self.npc_real = npc
            gating = gate_in is not None and gate_in[1]
            value = float(gate_in[0] == 0) if gating else getattr(self.map, "SKIP_VALUES", {}).get(name, SKIP_CONSTANTS.get(name, 0.0))   # a map module may say what its skipped predicate reads (d40)
            self.skipped_nodes.add(datum)
            polarity = ("gate-odd" if gate_in[0] else "gate-even") if gating else "value"
            self.skip("predicate", datum, error, f"constant {value:g}", polarity)
            self.token("const", value=value)
        finally:
            self.gate = gate_in

    def statement(self, datum):
        """A statement. Skip-and-log mode: an unsupported one emits nothing (the code, predicates and notes it started are rolled back)."""
        if self.strict:
            return self._statement(datum)
        code_len, pred_len, audit_len = len(self.code), len(self.pred), len(self.audit)
        npc, gate, stack = self.npc_real, self.gate, len(self.inline_stack)
        wakes, dormant, parks = len(self.wake_patches), len(self.dormant_names), len(self.park_patches)
        try:
            self._statement(datum)
        except SKIP_ERRORS as error:
            del self.code[code_len:]
            del self.pred[pred_len:]
            del self.audit[audit_len:]
            del self.inline_stack[stack:]
            self.npc_real, self.gate = npc, gate
            del self.wake_patches[wakes:], self.dormant_names[dormant:], self.park_patches[parks:]   # a rolled back wake leaves no event and no track behind
            self.skip("action", datum, error, "emits nothing", "none")

    def skip(self, kind, datum, error, behaviour, polarity):
        op = self.parse(datum)[0] if datum in self.nodes else None
        self.skips.append({"script": self.owner, "node": datum, "op": op or "?", "kind": kind, "reason": str(error),
                           "behaviour": behaviour, "polarity": polarity})

    def skipped_rows(self):
        """runtime_audit.json `skipped`: the skips folded by (script, op, kind, behaviour, polarity) with a count."""
        rows = {}
        for k in self.skips:
            key = (k["script"], k["op"], k["kind"], k["behaviour"], k["polarity"])
            row = rows.setdefault(key, {"script": k["script"], "op": k["op"], "kind": k["kind"], "count": 0, "behaviour": k["behaviour"],
                                        "polarity": k["polarity"], "reason": k["reason"].split(" at ")[0]})
            row["count"] += 1
        return list(rows.values())

    def condition_value(self, start, length):
        """The value of a predicate range made only of constants and logic / arithmetic, or None when it reads the world."""
        names = {i: n for n, i in PRED.items()}
        binary = ("and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max", "/")
        stack = []
        for op, arg, value in self.pred[start:start + length]:
            name = names[op]
            if name == "const": stack.append(value)
            elif name == "not": stack.append(float(not stack.pop()))
            elif name in binary:
                b, a = stack.pop(), stack.pop()
                stack.append({"and": float(bool(a) and bool(b)), "or": float(bool(a) or bool(b)), "=": float(a == b), "!=": float(a != b),
                              "<": float(a < b), "<=": float(a <= b), ">": float(a > b), ">=": float(a >= b), "+": a + b, "-": a - b,
                              "*": a * b, "max": max(a, b), "/": a / b if b else math.copysign(math.inf, a) if a else math.nan}[name])
            else: return None
        return stack[-1] if len(stack) == 1 else None

    def scene_with_vm(self, name, options, datum):
        """A scene whose script also carries campaign effects (a30 cutscene_bridge: the AI and the player's input are switched off, the players are teleported to the scene's base and
        back, the checkpoint script is woken). options["vm"] names the functions of the script's top level statements the campaign VM still runs, in the script's order; the
        statements before options["movie_at"] run, the scene plays where that statement stands (the camera, the cast, the fades, the sounds and the sleeps are in the scene), the
        ones after run. A teleport counts only when it moves a player (object_teleport (player0) ...): the cast's teleports are the scene's."""
        keep = set(options["vm"])
        bypass = name in getattr(self.map, "CINEMATIC_BYPASS", ())
        if bypass and datum not in self.bypass_snapped:
            raise ValueError(f"{self.owner}: bypassed scene {name} is not the body of an if, "
                             f"so its bridge snap has no place")
        inline = tuple(getattr(self.map, "CINEMATIC_WAKE_VM_SKIP", ()))
        _, statements, _ = self.parse(self.roots[name]["root"])
        played, taken = False, []
        self.inline_stack.append(name)
        try:
            for a in statements:
                function, arguments, _ = self.parse(a)
                if function == options["movie_at"] and not played:
                    if not bypass:
                        self.movie_settle()
                        self.movie_events(name)
                    played = True
                if function not in keep:
                    continue
                if function == "object_teleport" and self.parse(arguments[0])[0] not in ("player0", "player1"):
                    continue
                if function == "wake" and self.inv["scripts"][self.nodes[arguments[0]]["data"] & 0xffff]["name"].startswith(inline):
                    continue   # CINEMATIC_WAKE_VM_SKIP: the scene plays this script inline; woken here too (after the scene) its music loop would start again 26-44 ticks later, in the level
                self.statement(a)
                taken.append(function)
        finally:
            self.inline_stack.pop()
        if not played:
            raise ValueError(f"{self.owner}: scene script {name} has no {options['movie_at']} statement")
        if bypass:
            self.note(datum, f"{name}: scene BYPASSED (CUTSCENE_BRIDGE_BYPASS), no picture; "
                             f"the campaign runs {', '.join(taken)}")
        else:
            self.note(datum, f"{name}: scene delegated to the in-engine cinematic, "
                             f"the campaign runs {', '.join(taken)} around it")

    def bypass_scene_snaps(self, name, datum):
        """A bypassed scene's device_set_position (top level statements) becomes a snap.

        The device is at its end position at once, where the scene would slide it. This runs
        before the `if` that guards the scene, so the device is out whether or not the
        condition holds. The scene's own statements stay behind the `if`, as in OpenCE."""
        _, statements, _ = self.parse(self.roots[name]["root"])
        for a in statements:
            function, arguments, _ = self.parse(a)
            if function != "device_set_position":
                continue
            device = self.nodes[arguments[0]]["data"] & 0xffff
            value = self.constant(arguments[1])
            self.event("door", device, DEVICE_AUX["device_set_position_immediate"], value)
            self.note(a, f"{name}: device_set_position becomes a snap (bypassed scene)")
        self.bypass_snapped.add(datum)

    def inline_static(self, name, datum, value=False):
        """A call of a static script runs its body in the caller's thread (hs_runtime.c: a static script is a procedure): compiled again at every
        call site. `value`: the call is a predicate (a script that returns a value). Recursion and bodies nested deeper than
        MAX_INLINE_DEPTH fail (skip-and-log mode records them)."""
        if name in self.map.SKIPPED_STATICS:
            raise MapSkip(f"{self.owner}: static script {name} is skipped by the map: {self.map.SKIPPED_STATICS[name]}")
        if not value and name in [script for _, script, options in campaign_maps.cinematic_scenes(self.map) if "tail" not in options]:
            # a static script that is a baked scene (CINEMATIC_SCENES): the body plays as the in-engine scene, the thread waits for it (d40 x70_finale)
            options = next(options for _, script, options in campaign_maps.cinematic_scenes(self.map) if script == name and "tail" not in options)
            if "vm" in options:
                self.scene_with_vm(name, options, datum)
                return
            self.movie_settle()
            self.movie_events(name)
            self.note(datum, f"{name} body delegated to acknowledged in-engine cinematic")
            return
        info = self.statics.get(name, {})
        if info.get("parameters"):
            raise ValueError(f"{self.owner}: static script {name} has parameters (MISSING: no a10 or a30 script passes any)")
        if name in self.inline_stack or len(self.inline_stack) >= MAX_INLINE_DEPTH:
            raise ValueError(f"{self.owner}: static script {name} recurses or nests deeper than {MAX_INLINE_DEPTH} bodies")
        root = self.roots[name]["root"]
        self.inline_stack.append(name)
        try:
            if value:
                body, body_args, _ = self.parse(root)
                if body != "begin" or len(body_args) != 1:
                    raise ValueError(f"{self.owner}: value script {name} is not a single expression")
                self.expression(body_args[0])
            else:
                self.statement(root)
        finally:
            self.inline_stack.pop()

    def begin_random(self, datum, args):
        """hs_runtime.c:2368-2423 hs_evaluate_begin_random: re-entered once per child; each entry draws random_range(0, n) and runs the first
        child not yet run at (draw + index) % n; the entry that finds every child run draws too and returns. Emitted as a loop on
        CAMP_P_RANDOM_PICK (the draw, the walk and the site's run mask in the VM, #359) and CAMP_OP_SWITCH: the pick goes through a table of
        n + 1 16-bit targets (CAMP_P_JUMP_TABLE rows, two a row) to its child, each child ends in the next pick, the pick n leaves. A site past RANDOM_SITES or with more than RANDOM_EXACT_MAX children runs them once each IN ORDER
        (labelled: the same effects and total time, not the random order), strict mode refuses."""
        n = len(args)
        if n == 0:
            return
        if n > RANDOM_EXACT_MAX or self.random_sites >= RANDOM_SITES:
            if self.strict:
                raise ValueError(f"{self.owner}: begin_random of {n} children does not fit the run masks")
            for child in args:
                self.statement(child)
            self.note(datum, f"begin_random of {n} children: each child runs once, in order, not in a random order "
                             f"(more than {RANDOM_EXACT_MAX} children or {RANDOM_SITES} sites do not fit the run masks)")
            return
        site = self.random_sites
        self.random_sites += 1
        table = len(self.pred)
        for _ in range((n + 2) // 2): self.token("jump_table")   # the n + 1 targets, two a row, filled in below
        def pick(initialize):
            start = len(self.pred); self.token("random_pick", site, value=n)
            self.emit("switch", start, 1, table, value=initialize)
        targets = []
        pick(1)
        for body in args:
            targets.append(len(self.code))
            self.statement(body)
            pick(0)
        targets.append(len(self.code))   # the way out: the pick is n, every child has run
        for k, to in enumerate(targets):
            if to > 0xffff: raise ValueError(f"{self.owner}: begin_random target {to} past the 16-bit switch table")
            self.pred[table + k // 2][1] |= to << (16 * (k & 1))

    def _expression(self, datum):
        name, args, n = self.parse(datum)
        if name is None:
            if n["flags"] & 4: self.token("global", self.gslot_map[n["data"] & 0xffff])
            else: self.token("const", value=self.constant(datum))
        elif name in ("and", "or", "=", "!=", "<", "<=", ">", ">=", "+", "-", "*", "max", "/"):
            self.npc_real += name == "or"
            self.expression(args[0])
            for arg in args[1:]:
                self.expression(arg)
                self.token(name)
            self.npc_real -= name == "or"
        elif name == "not":
            self.npc_real += 1
            self.expression(args[0]); self.token("not")
            self.npc_real -= 1
        elif name == "real_random_range":
            self.expression(args[0]); self.expression(args[1]); self.token("random_range")
        elif name == "random_range":
            self.expression(args[0]); self.expression(args[1]); self.token("random_int")
        elif name in ("volume_test_objects", "volume_test_objects_all", "volume_test_object") and self.sim_vehicle(args[1]) is not None:
            # hs_library_external.c hs_trigger_volume_test_objects over the one vehicle (P-B5): its bounding sphere centre in the volume; no such object leaves `all`
            volume = self.nodes[args[0]]["data"] & 0xffff
            if volume >= 8388608: raise ValueError(f"{self.owner}: volume index {volume} does not fit a vehicle volume test")
            self.token("veh_in_volume", self.sim_vehicle(args[1]), volume * 2 + (name == "volume_test_objects_all"))
        elif name == "ai_allegiance_broken":
            # ai_script.c:2778 ai_scripting_allegiance_broken: the two teams are allies (game_team_is_ally, permanent) AND enemies (game_team_is_enemy, the allegiance currently broken by
            # game_allegiance_incident, game_allegiance.c). Only the player's pairs with the human and sentinel teams carry an incident counter (ai_script.c:3326); the runtime keeps it
            # (gameplay.c allegiance_incident, CAMP_P_ALLEGIANCE_BROKEN, arg 0 the humans, 1 the sentinels). Any other pair never breaks: the constant 0.
            teams = sorted(self.nodes[arg]["data"] & 0xffff for arg in args[:2] if self.nodes[arg]["flags"] & 1 and not self.nodes[arg]["flags"] & 4)
            if teams == [PLAYER_TEAM, 2]: self.token("allegiance_broken", 0)
            elif teams == [PLAYER_TEAM, 5]: self.token("allegiance_broken", 1)
            else:
                self.token("const", value=0.0)
                self.note(datum, "ai_allegiance_broken: a pair without an incident counter never breaks")
        elif name == "recording_time" and self.sim_vehicle(args[0]) is not None:
            # cutscene/recorded_animations.c recorded_animation_time (P-C2): the ticks the object's recording has left, 0 when none plays; the level answers (CAMP_VQ_REC_TIME)
            self.token("veh_rec_time", self.sim_vehicle(args[0]))
        elif name == "recording_time":
            raise MapSkip(f"{self.owner}: recording_time of a vehicle the runtime does not simulate (dropship, lifepod: phase C) at {datum}")
        elif name == "ai_going_to_vehicle":
            # ai/ai_script.c ai_scripting_going_to_vehicle :2078 (work item E): the number of actors whose action is the vehicle action with this vehicle; the level answers (CAMP_VQ_GOING)
            vname = self.sim_vehicle(args[0])
            if vname is None: raise MapSkip(f"{self.owner}: ai_going_to_vehicle of a vehicle the runtime does not simulate at {datum}")
            self.token("veh_going", vname)
        elif name == "vehicle_test_seat_list" and getattr(self.map, "SIMULATED_VEHICLES", ()):
            # units.c unit_scripting_vehicle_test_seat_list (P-B5): some seat labelled EXACTLY text (_stricmp) holds a unit that is in the list
            vname = self.sim_vehicle(args[0])
            if vname is None: raise MapSkip(f"{self.owner}: vehicle_test_seat_list of a vehicle the runtime does not simulate at {datum}")
            if self.parse(args[2])[0] not in ("players", "player0"): raise ValueError(f"{self.owner}: vehicle_test_seat_list over a unit list other than the players at {datum}")
            label = self.nodes[args[1]].get("text") or ""
            self.token("veh_seat_test", vname, label_hash(label))
        elif name in ("volume_test_objects", "volume_test_objects_all", "volume_test_object"):
            if self.parse(args[1])[0] not in ("players", "player0", "player1"):
                # F98: always the real test (OpenCE sleeps until the units are inside). It used to be approximated complete outside `or` / `not` while command lists
                # and migrations moved no unit; both walk now (gameplay.c a->goal) and level.c feeds the live positions (campaign_spawn_pos), so a wait ends on arrival.
                # hs_library_external.c:210 over the living units of an ai reference; `list_get n` picks the nth of them
                target, target_args, _ = self.parse(args[1])
                index = -1
                if target == "list_get":
                    index = int(self.constant(target_args[1]))
                    target, target_args, _ = self.parse(target_args[0])
                if target in ("players", "player0", "player1"):
                    # F110 (c20 fall_killerz, d40 enc5_*): (list_get (players) n) is the nth player, not an ai reference. One local player: n 0 is the real player test (the body centre,
                    # F109), n >= 1 names no object: nothing is inside (FALSE: scenario.c:901), except volume_test_objects_all, whose result starts TRUE over a list with no entries
                    # (hs_library_external.c:210; the NONE-to-empty-list step is medium confidence). It compiled as a constant TRUE for all before and hit the player every tick.
                    if index >= 1: self.token("const", value=1 if name == "volume_test_objects_all" else 0)
                    else: self.token("volume", self.nodes[args[0]]["data"] & 0xffff)
                    return
                if target != "ai_actors" and not self.npc_real:
                    # an object list the runtime has no live positions for (c20, d40: named objects, not an ai reference): the old arrival approximation, noted
                    self.note(datum, "volume test over a non-ai object list approximated complete")
                    self.token("const", value=1)
                    return
                if target != "ai_actors" or not 0 <= index + 1 < 256:
                    raise ValueError(f"{self.owner}: unsupported object list in volume test at {datum}")
                volume = self.nodes[args[0]]["data"] & 0xffff
                if volume >= 256: raise ValueError(f"{self.owner}: volume index {volume} does not fit a volume test")
                self.token("actors_volume", self.nodes[target_args[0]]["data"], ((index + 1) * 256 + volume) * 2 + (name == "volume_test_objects_all"))
            else:
                self.token("volume", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "structure_bsp_index": self.token("bsp")
        elif name == "game_difficulty_get_real": self.token("difficulty")   # hs.c:9454 game_difficulty_level_get_evaluate: the actual setting, easy included
        elif name == "game_difficulty_get":   # hs.c:9439 game_difficulty_level_get_ignore_easy_evaluate: "lies to you and will never return easy, instead returning normal"
            self.token("difficulty"); self.token("const", value=1); self.token("max")
        elif name == "ai_living_count": self.token("living", self.nodes[args[0]]["data"])
        elif name == "hud_get_timer_ticks": self.token("hud_timer")   # hud_messaging.c:822 scripted_hud_get_timer_ticks (CAMP_P_HUD_TIMER)
        elif name == "ai_nonswarm_count": self.token("nonswarm", self.nodes[args[0]]["data"])   # ai_script.c:2014: the living units that are not infection forms (CAMP_P_NONSWARM)
        elif name == "ai_strength": self.token("strength", self.nodes[args[0]]["data"])
        elif name == "device_get_position": self.token("device", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "device_get_power": self.token("device_power", self.nodes[args[0]]["data"] & 0xffff)   # devices.c device_get_power: campaign_t.state.door_power (CAMP_P_DEVICE_POWER)
        elif name == "device_set_position":
            device=self.nodes[args[0]]["data"] & 0xffff
            desired=self.constant(args[1])
            # This one a10 condition repeats a command already emitted in the
            # same thread, testing for FALSE (= no group change). Do not silently
            # reinterpret other side-effecting predicates as pure booleans.
            previous_close=any(i[0]==OPS["event"] and i[1]==EVENT["door"] and
                               i[2]==device and i[3]==0 and i[4]==desired
                               for i in self.code[self.track_start:])
            if (self.owner,datum,device,desired)!=("mission_containment_1",4243986819,31,0.0) or not previous_close or not self.changes_only_once(device):
                raise ValueError(f"{self.owner}: unsupported REQUIRED device position predicate at {datum}")
            # #366: exact, no note. containment_1_door_3 changes only once (scenario device flags 5, bit 2 = 4: changes_only_once): the earlier close spends its group
            # (devices.c:771-779 device_group_change sets changed_once), so OpenCE's automatic open (device_machines.c:278) and this repeat are refused: FALSE
            self.token("const", value=0)
        elif name in ("objects_can_see_object", "objects_can_see_flag"):
            # hs_library_external.c:312-365: the player's head and looking vector against the point (units.c:2936 unit_can_see_point)
            if self.parse(args[0])[0] not in ("players", "player0"):
                raise ValueError(f"{self.owner}: {name} from something other than the player at {datum}")
            degrees = int(round(self.constant(args[2])))
            if not 0 < degrees < 1024: raise ValueError(f"{self.owner}: view cone of {degrees} degrees at {datum}")
            if name == "objects_can_see_flag":
                self.token("can_see", 0xC1000000 | (self.nodes[args[1]]["data"] & 0xffff), degrees)
            else:
                target, target_args, node = self.parse(args[1])
                if target is None:   # a placed machine by object name
                    self.token("can_see", 0xC0000000 | (node["data"] & 0xffff), degrees)
                else:
                    index = 0
                    if target == "list_get":
                        index = int(self.constant(target_args[1]))
                        target, target_args, _ = self.parse(target_args[0])
                    if target != "ai_actors": raise ValueError(f"{self.owner}: unsupported object in {name} at {datum}")
                    self.token("can_see", self.nodes[target_args[0]]["data"], (index + 1) * 1024 + degrees)
        elif name == "ai_command_list_status":
            # ai_script.c:4354: the highest status of the units of the list (1 finished, 2 waiting for the advance, 3 running)
            target, target_args, _ = self.parse(args[0])
            if target == "list_get":   # (list_get (ai_actors ref) n): c20's monitor1_10 / _11 on the monitor's encounter (one unit). The port's status is the reference's highest
                inner, inner_args, _ = self.parse(target_args[0])   # (ai.c ai_command_list_status), so with more than one unit it is not only the nth one's: noted
                if inner != "ai_actors": raise ValueError(f"{self.owner}: command list status of a non-ai object list at {datum}")
                self.note(datum, "ai_command_list_status of one list_get element: the status of its ai reference's units")
                target, target_args = inner, inner_args
            if target != "ai_actors": raise ValueError(f"{self.owner}: command list status of a non-ai object list at {datum}")
            self.token("cl_status", self.nodes[target_args[0]]["data"])
        elif name == "unit_get_shield":
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: shield of a non-player at {datum}")
            self.token("shield")
        elif name == "unit_get_health":
            # hs.c:7339 -> units/unit_scripting_commands.c:171 unit_scripting_get_health: -1 for no object, 0 once dead, else the body vitality (0..1). The player; a named biped of the
            # module's NAMED_BIPEDS (its spawn row: not placed yet = no object); a simulated named vehicle (the level answers, CAMP_VQ_HEALTH). Any other object is skipped.
            target, target_args, _ = self.parse(args[0])
            if target == "unit" and self.parse(target_args[0])[0] == "list_get":   # (unit (list_get (players) 0)): the first player
                inner, inner_args, _ = self.parse(self.parse(target_args[0])[1][0])
                if inner == "players" and int(self.constant(self.parse(target_args[0])[1][1])) == 0: target = "player0"
            if target in ("player0", "players"):
                self.token("player_health")
            elif self.named_biped(args[0]) is not None:
                biped_index = self.named_biped(args[0])
                biped_name = self.named_bipeds[biped_index]["object"]
                if biped_name in getattr(self.map, "UNPLACED_ALIVE", ()):
                    # DREAMCAST DEPARTURE (2026-10-29, a50 game_lost_script, lead's ruling): object_health returns -1 while this biped's spawn row is not yet
                    # active (not placed; src/campaign.c object_health), and a bare `(<= health 0)` reads -1 <= 0 as true, so a lost/death check wired to this
                    # biped's health would fire before it exists. Proven safe for a50 (not a blanket fix): compiled track order shows enc_spawn_captain (which
                    # places captain_keyes via object_create, the first statement of its body with nothing blocking it) is woken at statement 3 of 34 in
                    # mission_prison, with several sleep/sleep_until statements between that and statement 34's wake of game_lost_script -- many ticks pass
                    # before game_lost_script's wait first runs, so captain_keyes is always placed well before it (tools/assets trace, 2026-10-29; see
                    # docs/archive/campaign/CAMPAIGN_RUNTIME.md "a50's ending gates"). This guard is added anyway because that is inference from compiled order, not a boot-proven
                    # guarantee (a skipped prison section, an interrupted tick or a checkpoint revert mid-wait are not ruled out). RPN (stack grows left to
                    # right, binary ops consume the top two, first pushed `op` second pushed): 1; health; 0; >=; -  gives (1 - (health>=0)): 0 while placed
                    # (health is -1, 0 or in (0,1]), 1 while unplaced. ; 1000000.0; *  scales that to 0 or a value no real health reaches. ; health; +  adds
                    # the real (or dead, or absent) health back in: unplaced -> about 1000000 - 1 (far above 0, so "not dead yet"); dead -> 0 + 0 = 0 exactly
                    # (a real death still reads as dead); alive -> 0 + health = health, unaffected. object_health ITSELF is unchanged: this is a per-call
                    # substitution, scoped to biped names the map module lists in UNPLACED_ALIVE (a50 only today), not a change to any other map or use of
                    # unit_get_health (b40's dialog_ext_a_c wraith checks are untouched).
                    self.token("const", value=1.0)
                    self.token("obj_health", biped_index)
                    self.token("const", value=0.0)
                    self.token(">=")
                    self.token("-")
                    self.token("const", value=1000000.0)
                    self.token("*")
                    self.token("obj_health", biped_index)
                    self.token("+")
                else:
                    self.token("obj_health", biped_index)
            elif self.sim_vehicle(args[0]) is not None:
                self.token("obj_health", self.sim_vehicle(args[0]))
            elif self.damage_target(args[0]) is not None:
                # d40 enc5_1: the `invisible damage detector` bipeds are damage targets (campaign/targets.bin, src/dmgtarget.h): the level answers with their body vitality
                # (CAMP_VQ_HEALTH, -1 none, 0 depleted, thousandths), as it does for a simulated vehicle
                self.token("obj_health", self.damage_target(args[0]))
            else:
                raise ValueError(f"{self.owner}: unit_get_health of an object the runtime does not track (not the player, a NAMED_BIPEDS biped or a SIMULATED_VEHICLES vehicle) at {datum}")
        elif name == "unit_get_total_grenade_count":
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: grenade count of a non-player at {datum}")
            self.token("grenades")
        elif name in ACTION_TESTS:
            self.token("action", ACTION_TESTS[name])
        elif name == "game_all_quiet":
            self.token("quiet")   # game.c:523, published by the level
        elif name == "cinematic_skip_start":
            self.note(datum, "Presentation witness/safety test approximated true")
            self.token("const", value=1)
        elif name == "sound_impulse_time":
            tag=self.sound_tag(args[0])
            self.token("sound_time", tag, self.script_sound_ticks(tag, f"missing sound duration for required script query {tag}"))
        elif name == "player0_look_pitch_is_inverted":
            self.token("look_inverted")
        elif name == "player0_joystick_set_is_normal":
            self.token("joystick_normal")   # the level answers from the control scheme: a look stick or a mouse is the normal set
        elif name == "game_saving":
            self.token("saving")   # main_saving_map
        elif name == "game_reverted":
            self.token("reverted")   # game_state.c game_state_reverted (work item F: the cinematic skip)
        elif name == "game_is_cooperative":
            self.note(datum, "Single-player query: no second player")
            self.token("const", value=0)
        elif name == "list_count":
            # object_lists.c object_list_count of hs_library_external.c hs_players: one entry per player whose unit_index != NONE
            if self.parse(args[0])[0] != "players": raise ValueError(f"{self.owner}: list_count of a list other than (players) at {datum}")
            self.note(datum, "Single-player query: the players list holds the one living player unit")
            self.token("const", value=1)
        elif name == "ai_conversation_status":
            self.token("conv_status", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "ai_conversation_line":
            # ai_script.c:1128 ai_scripting_conversation_line -> ai_communication.c:2691 ai_conversation_line: the line_index of the conversation_datum of that
            # scenario conversation, 999 when it has none (not begun, unable to begin, or finished and deleted). The port's ai_conversation runs its lines inline in the
            # calling thread (it blocks until the last line and its delay), so a later read in that thread finds the conversation finished: 999, as OpenCE after the end.
            # F103b: a polled conversation runs in its own track (conversation_track) and keeps its line in a scratch global: -1 queued (ai_communication.c:5216), the line index while it
            # plays (+1 a line, :5681), 999 once it has none (:2691: not begun, unable, finished)
            slot = self.conv_line_slot(self.nodes[args[0]]["data"] & 0xffff)
            self.token("global", slot)
        elif name == "device_group_get":
            # devices.c:824 device_group_get_value: the group's actual value (the level publishes it, campaign_t.group_value)
            group = self.nodes[args[0]]["data"] & 0xffff
            if group >= len(self.inv["device groups"]): raise ValueError(f"{self.owner}: device group {group} does not exist at {datum}")
            self.token("group", group)
        elif name == "game_safe_to_save":
            self.token("safe_save")   # game.c:538, published by the level from the conditions the port has data for (docs/archive/campaign/CAMPAIGN_RUNTIME.md)
        elif name == "game_safe_to_speak":
            self.token("safe_speak")   # game.c:595
        elif name == "ai_living_fraction":
            self.token("living_fraction", self.nodes[args[0]]["data"])   # ai_script.c:2026
        elif name == "ai_status":
            self.token("ai_status", self.nodes[args[0]]["data"])   # ai_script.c:2988 ai_scripting_status (hs.c:14369): the maximum ai_scripting_assess_status of the reference's actors; the level answers (src/ai.c ai_status)
        elif name == "game_time":
            self.token("game_time")
        elif name == "unit_has_weapon_readied":
            # unit_scripting_commands.c:274: the definition of the unit's current weapon is the tag. The weapon tag path names the port's WPN_* kind (src/weapon.h order)
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: weapon readied of a non-player at {datum}")
            path = self.tag_paths.get(self.nodes[args[1]]["data"] & 0xffff) if self.tag_paths else None
            if path is None: raise ValueError(f"{self.owner}: no tag path to resolve the readied weapon at {datum}")
            if path.lower() not in WEAPON_KINDS: raise ValueError(f"{self.owner}: readied weapon {path} is not a port weapon at {datum}")
            self.token("weapon_readied", WEAPON_KINDS.index(path.lower()))
        elif name == "unit_solo_player_integrated_night_vision_is_active":
            self.token("night_vision")   # units.c:2441, published by the level (zoomed with the sniper rifle)
        elif name == "camera_time":
            self.token("camera_time")   # camera_scripting.c scripted_camera_time: the ticks left of the camera_set transition (P-C2: the extraction cutscenes sleep on it); the level publishes it
        elif name in self.statics and name in self.roots and self.statics[name].get("return type") != "void":
            self.inline_static(name, datum, value=True)   # a value script (player_count): its single expression, per call site
        else:
            raise ValueError(f"{self.owner}: unsupported REQUIRED predicate {name} at {datum}")

    def skippable_body(self, args):
        """`(if (cinematic_skip_start) (body))` of a map whose module lists the body in SKIPPABLE_BODIES (a30: cutscene_intro; c20: cinematic_intro as a step of a begin). Every other use keeps the approximated-true predicate."""
        bodies = getattr(self.map, "SKIPPABLE_BODIES", ())
        if not bodies or len(args) != 2 or self.parse(args[0])[0] != "cinematic_skip_start":
            return False
        body, children, _ = self.parse(args[1])
        # c20 mission: (if (cinematic_skip_start) (begin (set cinematic_ran true) (wake intro_cutscene_aux) (cinematic_intro))): the listed script is one step of a begin
        return body in bodies or (body == "begin" and any(self.parse(a)[0] in bodies for a in children))

    def expr_range(self, datum):
        start = len(self.pred)
        self.expression(datum)
        return start, len(self.pred)-start

    def _statement(self, datum):
        name, args, n = self.parse(datum)
        if name is None: return
        if name == "begin":
            for a in args: self.statement(a)
        elif name == "if" and self.skippable_body(args):
            # work item F. The scenario's static script `cinematic_skip_start` is (begin (cinematic_skip_start_internal) (game_save_totally_unsafe) (sleep_until (not (game_saving)) 1)
            # (not (game_reverted))): the window opens (cinematics.c:163), the game saves right away, and when the player presses accept in the window main_skip_cinematic reverts to that
            # save (player_control.c:1820, main.c:2037); the script then resumes after the save with game_reverted true, so the body is not run (the else of the if is empty).
            self.event("camera", 1, CAMERA_AUX["skip"])
            self.event("checkpoint", 0, SAVE_AUX["game_save_totally_unsafe"])
            start = len(self.pred); self.token("saving"); self.token("not")
            self.emit("wait", start, 2, 1, value=-1.0)
            start = len(self.pred); self.token("reverted"); self.token("not")
            branch = self.emit("branch", start, 2)
            self.statement(args[1])
            jump = self.emit("jump")
            self.code[branch][3] = len(self.code)
            self.code[jump][1] = len(self.code)
            self.note(datum, "OpenCE cinematic_skip_start: the skip window, the save, the wait for it and the revert test are compiled (the body is skipped after a revert)")
        elif name == "if":
            # Movie replacement executes once regardless of watched/skipped path.
            scenes = campaign_maps.cinematic_scenes(self.map)
            movie = self.parse(args[1])[0] if len(args) > 1 else None
            if self.parse(args[0])[0] == "cinematic_skip_start" and scenes and self.map.NAME == "a10" and movie not in [script for _, script, _ in scenes]:
                raise ValueError("unexpected cinematic body")   # a10 (STRICT): every skip window is one of its three movies
            if self.parse(args[0])[0] == "cinematic_skip_start" and movie in [script for _, script, options in scenes if "tail" not in options]:
                if movie != "x10": self.event("checkpoint", 0, SAVE_AUX["game_save_totally_unsafe"])   # cinematic_skip_start (a10 script): save before the scene
                if movie != "x10": self.movie_settle()
                self.movie_events(movie)
                self.note(datum, f"{movie} body delegated to acknowledged in-engine cinematic")
                return
            scene_name = self.parse(args[1])[0]
            if scene_name in getattr(self.map, "CINEMATIC_BYPASS", ()):
                self.bypass_scene_snaps(scene_name, args[1])
            start, length = self.expr_range(args[0])
            branch = self.emit("branch", start, length)
            self.statement(args[1])
            jump = self.emit("jump")
            self.code[branch][3] = len(self.code)
            if len(args) > 2: self.statement(args[2])
            self.code[jump][1] = len(self.code)
        elif name == "sleep_until":
            skips, outer = len(self.skips), self.gate
            self.gate = None if self.strict else (0, True)   # skip-and-log mode: a skipped predicate here takes the proceed value
            try:
                start, length = self.expr_range(args[0])
            finally:
                self.gate = outer
            timeout = -1.0
            if len(args) >= 3:
                ticks = self.timeout_ticks(args[2])
                timeout = Dur(ticks / 30) if isinstance(ticks, Dur) else ticks / 30
            self.emit("wait", start, length, self.sleep_period(datum, args), value=timeout)
            if len(self.skips) > skips:   # D1 report: a wait that is made only of skipped predicates and constants proceeds on purpose
                value = self.condition_value(start, length)
                if value is not None:
                    self.gated.append({"script": self.owner, "node": datum, "timeout": timeout if timeout >= 0 else None,
                                       "predicates": sorted({k["op"] for k in self.skips[skips:] if k["kind"] == "predicate"}),
                                       "passes": bool(value), "deadlock_risk": not value and timeout < 0})
        elif name == "sleep":
            if len(args) > 1:
                # (sleep N <script>): hs_evaluate_sleep (hs_runtime.c:2575-2650) puts ANOTHER thread to sleep. Only -1 (until woken) has users (b40's kill_all_continuous and dialog_*_clear): a map whose module sets
                # PARK_THREADS gets a CAMP_WAKE aux 1 = the target's dormant bit (a later wake clears it, as hs_wake ends the sleep). Every other map keeps the bridge adaptation (the cancellation is skipped).
                try: forever = self.constant(args[0]) == -1
                except ValueError: forever = False   # a non-constant argument keeps the bridge adaptation (a note), it does not roll the operation back
                if getattr(self.map, "PARK_THREADS", False) and forever:
                    script = self.inv["scripts"][self.nodes[args[1]]["data"] & 0xffff]["name"]
                    self.park_patches.append((self.event("wake", NONE, 1), script))
                    self.note(datum, f"(sleep -1 {script}): the thread is parked until a wake (CAMP_WAKE aux 1)")
                    return
                self.note(datum, "Original thread cancellation unnecessary after bridge adaptation")
                return
            try: forever = self.constant(args[0]) == -1
            except ValueError: forever = False
            if forever:
                self.sleep_forever()
                return
            start, length = self.expr_range(args[0])
            self.emit("delay", start, length)
        elif name == "set":
            start, length = self.expr_range(args[1])
            self.emit("set", self.gslot_map[self.nodes[args[0]]["data"] & 0xffff], start, length)
        elif name in ("ai_place", "ai_erase", "ai_kill", "ai_kill_silent"):
            # ai_script.c ai_scripting_kill_internal(ref, silent) (:624): actor_kill of every actor of the reference; the silent form only leaves out the death vocalisation (units have none here)
            self.event({"ai_place":"spawn", "ai_erase":"erase", "ai_kill":"kill", "ai_kill_silent":"kill"}[name], self.nodes[args[0]]["data"])
        elif name in SAVE_AUX:
            # main.c:1616 / :1624 / :987 / :915. The save itself happens when the world is safe (game_safe_to_save), not here.
            self.event("checkpoint", 0, SAVE_AUX[name])
        elif name in DEVICE_AUX:
            # aux: 0 set_position (group change), 1 set_power, 2 operates_automatically_set, 3 set_position_immediate (group snap),
            # 4 device_group_set (arg = group index), 5 device_group_set_immediate. hs.c:7600-7654.
            device = self.nodes[args[0]]["data"] & 0xffff
            target, target_args, _ = self.parse(args[1])
            if target == "real_random_range" and name in ("device_set_position", "device_set_position_immediate"):
                # F106 (c10 flicker_bridge: (device_set_position bridge_c (real_random_range 0.5 1.0)); skipped, bridge_c stayed at 0): the event carries a constant, so the
                # range is cut into RANDOM_DEVICE_STEPS equal steps and one is picked by chained re-rolls (step k of the r left: random_range 0 1 < 1 / r), each step equally likely.
                lo, hi = self.constant(target_args[0]), self.constant(target_args[1])
                jumps = []
                for k in range(RANDOM_DEVICE_STEPS):
                    left = RANDOM_DEVICE_STEPS - k
                    branch = None
                    if left > 1:
                        start = len(self.pred)
                        self.token("const", value=0.0); self.token("const", value=1.0); self.token("random_range"); self.token("const", value=1.0 / left); self.token("<")
                        branch = self.emit("branch", start, len(self.pred) - start)
                    self.event("door", device, DEVICE_AUX[name], lo + (k + 0.5) * (hi - lo) / RANDOM_DEVICE_STEPS)
                    if branch is not None:
                        jumps.append(self.emit("jump"))
                        self.code[branch][3] = len(self.code)
                for j in jumps: self.code[j][1] = len(self.code)
                self.note(datum, f"random device position: {RANDOM_DEVICE_STEPS} equal steps of the range")
            else:
                self.event("door", device, DEVICE_AUX[name], self.constant(args[1]))
        elif name == "player_add_equipment":
            if self.parse(args[0])[0] == "player0":
                # players.c:4694 player_add_equipment (unit, profile, reset_equipment): aux 1 = reset_equipment (the unit's weapons and grenades are deleted first)
                profile = self.nodes[args[1]]["data"] & 0xffff
                if profile >= MAX_PROFILES: raise ValueError(f"{self.owner}: player_add_equipment profile {profile} past the {MAX_PROFILES} the runtime keeps at {datum}")
                self.event("equipment", profile, int(len(args) > 2 and self.constant(args[2]) != 0))
        elif name == "ai_conversation" and (self.nodes[args[0]]["data"] & 0xffff) in self.polled_conversations():
            # F103b: hs.c:9215 / ai_script.c:2794 ai_conversation does not block its thread; the conversation runs on its own (OpenCE ai_communication). Only a conversation whose
            # line some statement polls (ai_conversation_line) gets its own dormant track: the others keep running inline (their status waits read the same either way).
            k = self.nodes[args[0]]["data"] & 0xffff
            self.set_constant(self.conv_line_slot(k), -1.0)
            self.wake_script(f"conversation:{k}")
            self.note(datum, "polled conversation runs in its own track (non-blocking, as OpenCE); ai_conversation_line reads its scratch global")
        elif name == "ai_conversation" and (self.nodes[args[0]]["data"] & 0xffff) in self.nonblocking_conversations():
            # hs.c:15238 / ai_script.c:2794 ai_conversation starts the conversation and returns: the statement after it runs now, the lines run in the conversation's own dormant track. The begin
            # stays here, so ai_conversation_status reads as OpenCE's the same tick. A second start of a running one does not restart it (ai_communication.c:5157 a new datum, overwrite only of a
            # full table; its participants are refused already conversing, :3414; status is the MAX of the datums, :2570): the first keeps playing.
            k = self.nodes[args[0]]["data"] & 0xffff
            self.conversation_compiles(k)   # a line the console cannot time rolls the whole statement back (statement), as the inline form
            start=len(self.pred);self.token("conv_status",k);self.token("const",value=1);self.token("!=")
            running=self.emit("branch",start,3)
            self.event("conversation",k,0)
            self.wake_script(f"conversation:{k}")
            self.code[running][3]=len(self.code)
            self.note(datum, "conversation runs in its own track (non-blocking, as OpenCE); the statement after it runs now")
        elif name == "ai_conversation":
            conversation_index=self.nodes[args[0]]["data"] & 0xffff
            self.conversation_body(conversation_index, self.inv["ai conversations"][conversation_index], datum)
        elif name == "sound_impulse_start": self.impulse_start(args)
        elif name in ("sound_looping_start", "sound_looping_stop") and self.script_sfx_loop(self.sound_tag(args[0], True)) is not None:
            # #363 (2026-11-14, the skip census): game_sound.c:758 scripted_looping_sound_start / :743 _stop of a looping sound made of sfx clips (d40 engine_critical, a10's
            # zapper: the plasma charging loop). The map module names the ones the runtime keeps resident (SCRIPT_SFX_LOOPS: play block "scrloop", a10 the "wpncharge" loop it
            # already holds). Scratch global SFX_LOOP_TEMP holds the playing loop's clip (revert and load bring it back); CAMP_MUSIC aux 3 plays the start clip (aux >> 8) and the loop.
            _, start_clip, loop_clip, gain = self.script_sfx_loop(self.sound_tag(args[0], True))
            if self.global_count > SFX_LOOP_TEMP: raise ValueError(f"{self.owner}: {name} needs the loop scratch global {SFX_LOOP_TEMP}, which {self.global_count} scenario globals overlap")
            if name == "sound_looping_start":
                self.set_constant(SFX_LOOP_TEMP, float(loop_clip))
                self.event("music", loop_clip, SFX_LOOP_START | (start_clip & 0xffff) << 8, self.constant(args[2]) * gain)
            else:   # the stop ends this loop only (the port keeps one scripted sfx loop)
                start=len(self.pred);self.token("global",SFX_LOOP_TEMP);self.token("const",value=float(loop_clip));self.token("=")
                playing=self.emit("branch",start,3)
                self.set_constant(SFX_LOOP_TEMP, 0.0)
                self.code[playing][3]=len(self.code)
        elif name in ("sound_looping_start", "sound_looping_stop") and self.sound_tag(args[0], True) in self.sfx_loops:
            # an sfx looping sound (the shield charger's plasma charging hum): the console's looping voices belong to the ambience bank
            self.note(datum, "A looping sound made of sfx clips has no scripted loop channel; omitted")
        elif name == "sound_looping_start": self.event("music",self.sound_tag(args[0],True),0,self.constant(args[2]))
        elif name == "sound_looping_stop": self.event("music",self.sound_tag(args[0],True),1)
        elif name == "sound_looping_set_alternate": self.event("music",self.sound_tag(args[0],True),2,float(self.constant(args[1]) != 0))
        elif name == "game_lost" and getattr(self.map, "GAME_LOST", False):
            self.event("lost")   # hs.c:10279 main_lost_map_evaluate: the revert 92 game ticks later (main.c:2213); the map module opts in (d40's timer)
        elif name in TIMER_OPS:
            # interface/hud_messaging.c :696 / :715 / :723 / :736 / :784, the scripted HUD timer (d40's escape): CAMP_HUD_TIMER, applied to the snapshot by campaign_ack
            op = TIMER_OPS[name]
            if op <= 1:   # minutes and seconds may be globals (d40: the difficulty's time): set into two scratch globals, read by the event
                if self.global_count > TIMER_TEMP: raise ValueError(f"{self.owner}: {name} needs the timer scratch globals {TIMER_TEMP}..{TIMER_TEMP + 1}, which {self.global_count} scenario globals overlap")
                for k in range(2): self.set_expression(TIMER_TEMP + k, args[k])
                self.event("hud_timer", TIMER_TEMP, op)
            elif op == 2:
                x, y, corner = (int(self.constant(a)) for a in args[:3])
                self.event("hud_timer", (x & 0xffff) | (y & 0xffff) << 16, op, float(corner))
            else:
                self.event("hud_timer", 0, op, float(self.constant(args[0]) != 0))
        elif name in ("player_effect_set_max_translation", "player_effect_set_max_rotation"):
            # player_effects.c:672 / :397: horizontal, vertical, depth (units) / yaw, pitch, roll (degrees); the shake is scaled by the effect ramp
            base = SHAKE_TEMP + (3 if name.endswith("rotation") else 0)
            if self.global_count > SHAKE_TEMP: raise ValueError(f"{self.owner}: {name} needs the shake scratch globals {SHAKE_TEMP}..{SHAKE_TEMP + 5}, which {self.global_count} scenario globals overlap")
            for k in range(3): self.set_expression(base + k, args[k])
            self.event("shake", base, int(name.endswith("rotation")))
        elif name in ("player_effect_rumble", "player_effect_impact"):
            # static scripts of the scenario (set the shake and rumble maxima and start the effect): compiled in place
            self.statement(self.roots[name]["root"])
        elif name == "hud_set_objective_text":
            self.event("objective", self.nodes[args[0]]["data"] & 0xffff)
        elif name == "player_enable_input":
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["input"])
        elif name.startswith("hud_show_") and name[9:] in HUD_PIECES:
            self.event("player", HUD_PIECES[name[9:]], PLAYER_AUX["hud_show"], float(self.constant(args[0]) != 0))
        elif name.startswith("hud_blink_") and name[10:] in HUD_PIECES:
            self.event("player", HUD_PIECES[name[10:]], PLAYER_AUX["hud_blink"], float(self.constant(args[0]) != 0))
        elif name in ("unit_set_maximum_vitality", "unit_set_current_vitality") and self.named_biped(args[0]) is None:
            # unit_scripting_commands.c:21 / :46 on the player: body and shield absolute (maximum: object_initialize_vitality, damage.c:420)
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: {name} on a non-player at {datum}")
            body, shield = self.constant(args[1]), self.constant(args[2])
            if not (0 <= body <= 65535 and shield == int(shield) and 0 <= shield <= 65535): raise ValueError(f"{self.owner}: vitality {body} {shield} at {datum}")
            self.event("player", int(shield), PLAYER_AUX["max" if name.endswith("maximum_vitality") else "current"], body)
        elif name == "player0_look_invert_pitch":
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["invert_pitch"])
        elif name == "damage_new":
            # hs damage_new at a cutscene flag: a damage effect with no damage (a10's shield charger zapper) leaves the player its screen flash,
            # vibration and sound; the flag lies inside the trigger volume the player stands in when the script fires it (yellow_square)
            info = self.damage_info(self.nodes[args[0]]["data"] & 0xffff)
            if info is None or info["damage"] > 0: raise ValueError(f"{self.owner}: damage_new of a damaging effect at {datum}")
            if info["flash_type"] != "lighten" or any(m[2] != "linear" for m in (info["low"], info["high"])):   # the screen's fade_function is evaluated (#349); the motors' are not
                raise ValueError(f"{self.owner}: damage effect with another flash or fade at {datum}")
            self.player_effect_events(info)
            self.note(datum, "Damage effect applied to the player unconditionally: the zapper's flag lies in the volume the player is held in")
        elif name == "damage_object":
            # hs_library_external.c hs_damage_object :807 -> damage_data_new + object_cause_damage (damage.c :1410) on the object; a30's one use is con_emitter_death on (player0) and
            # (player1) inside the beam emitter volumes. damage.c :1458-1465: total = ((1 - scale) * damage_minimum + random_range(lower bound, upper bound) * scale) * multiplier with the
            # scale and multiplier 1 (damage_data_new), so the amount is random_range(lower, upper) of the tag; owner team NONE: no difficulty factor (:1493-1499). The player's material
            # modifiers are not applied by the runtime (its raw damage goes straight into the shield and body pools): the tag must hold 1.0 for the cyborg rows, checked here.
            who, who_args, _ = self.parse(args[1])
            if who == "list_get" and self.parse(who_args[0])[0] == "players":   # (list_get (players) n): the n'th player; single player has the one
                who = "player0" if int(self.constant(who_args[1])) == 0 else "player1"
            if who == "player1":
                self.note(datum, "Single player: player1 does not exist (object_cause_damage needs an object)")
                return
            if who != "player0": raise ValueError(f"{self.owner}: damage_object of a non-player at {datum}")
            info = self.damage_info(self.nodes[args[0]]["data"] & 0xffff)
            if info is None or not info.get("damage", 0) > 0 or info.get("lower") is None: raise ValueError(f"{self.owner}: damage_object of a tag without damage at {datum}")
            # a blow that kills whatever the shield and body rows do to it (the kill boxes, c40's 500 / 1000 damage): the cyborg's pools are 75 / 75 at most 150 on any difficulty, so the
            # material rows (shield x0.5) and the screen effect do not change the outcome, and the dead player's screen is the death view
            lethal = not info["only_shields"] and info["lower"] * min(info["player_modifiers"]) >= 300.0
            scaled = not lethal and (info["only_shields"] or any(abs(m - 1.0) > 1e-6 for m in info["player_modifiers"]))   # c40's generator pulse (only_hurts_shields, damage flag bit 6), d40's oven
            standard = info["flash_type"] == "lighten" and (scaled or all(m[2] == "linear" for m in (info["low"], info["high"])))   # the screen's fade_function is evaluated (#349); scaled: the motor fades run linear (DEPARTURE)
            if not lethal and not standard:
                raise ValueError(f"{self.owner}: damage effect with another flash or fade at {datum}")
            if scaled:
                armor, shield = info["player_modifiers"]
                self.event("player", struct.unpack("<I", struct.pack("<f", shield))[0], PLAYER_AUX["damage_scale"], 0.0 if info["only_shields"] else armor)
            self.event("player", struct.unpack("<I", struct.pack("<f", float(info["lower"])))[0], PLAYER_AUX["damage"], float(info["damage"]))
            if standard: self.player_effect_events(info)
            self.note(datum, "damage.c object_cause_damage on the player: random_range(lower bound, upper bound) of the tag through the shield and body pools (gameplay raw damage), plus the effect's flash, vibration and sound")
        elif name == "object_set_collideable":
            # objects.c object_scripting_set_collideable :763: the _object_no_collisions_bit of the object. Consumers in OpenCE: collisions.c :1794 (object features of a sphere query) and
            # vehicles.c :2677 (the plane / fighter floor and ceiling push, both 0 on the a30 BSPs). The runtime keeps the bit on the vehicle (checkpointed); the port's ships have no
            # collision geometry for the player, the AI or the Warthog at all, so nothing reads it yet (docs/archive/feature/VEHICLES.md "Ship presentation").
            vname = self.sim_vehicle(args[0])
            if vname is None: raise ValueError(f"{self.owner}: unsupported REQUIRED action {name} at {datum}")
            self.veh_event("collideable", vname, int(self.constant(args[1]) != 0))
            self.note(datum, "OpenCE objects.c object_scripting_set_collideable: the vehicle's no-collisions bit; the port has no collision of a kinematic ship to switch")
        elif name == "ai":
            # hs ai (ai.c :556 ai_globals_ai_active): ai_update :1946 then skips the conversations, the encounters and the actors (a frozen world: actors_freeze)
            self.event("ai", 0, int(self.constant(args[0]) != 0), AI_OPS["ai_active"])
            self.note(datum, "OpenCE ai.c ai_globals_ai_active: no AI update while off, the actors are frozen")
        elif name == "sound_impulse_stop":
            self.event("dialogue", self.sound_tag(args[0]), 3)   # game_sound.c: the impulse stops, a line queued behind it is dropped
        elif name == "cinematic_start":
            self.event("camera", 1, CAMERA_AUX["cinematic"])
        elif name == "cinematic_stop":
            self.event("camera", 0, CAMERA_AUX["cinematic"])
        elif name == "camera_control":
            self.event("camera", int(self.constant(args[0]) != 0), CAMERA_AUX["control"])
        elif name == "cinematic_set_near_clip_distance":
            # rasterizer_cinematics.c:474-482 rasterizer_set_near_clip_distance: kept until cinematic_stop (cinematics.c:257) or the next call; 0 = the default
            self.event("camera", 0, CAMERA_AUX["near_clip"], self.constant(args[0]))
        elif name == "camera_set_dead" and self.named_biped(args[0]) is not None:
            # camera_scripting.c:150 scripted_camera_set_dead: the scripted camera becomes the dead camera (dead_camera.c) of the unit; the port keeps named bipeds as spawn rows
            self.event("camera", CAMP_AI_NAMED | self.named_biped(args[0]), CAMERA_AUX["dead"])
        elif name == "camera_set":
            point = self.nodes[args[0]]["data"] & 0xffff
            if point >= len(self.inv["cutscene camera points"]): raise ValueError(f"{self.owner}: camera point {point} does not exist at {datum}")
            self.event("camera", point, CAMERA_AUX["set"], self.constant(args[1]))
        elif name == "object_teleport":
            drop = self.dropship_row(args[0])
            if drop is not None and self.nodes[args[1]]["flags"] & 1: drop["flag"] = self.nodes[args[1]]["data"] & 0xffff   # P-A5: where the dropship lands; the teleport itself stays skipped
            vname = self.sim_vehicle(args[0])
            if vname is not None:   # hs_object_teleport of a named, simulated vehicle to a cutscene flag (P-B5): position and facing of the flag, at rest
                self.veh_event("teleport", vname, self.nodes[args[1]]["data"] & 0xffff)
                if self.vehicle_arg(args[0])[1] == "banshee":   # P-C4: a flight starts where the Banshee was last put, and a teleport ends the one before it
                    self.banshee_flag[vname] = self.nodes[args[1]]["data"] & 0xffff
                    self.banshee_last.pop(vname, None)
                return
            if self.named_biped(args[0]) is not None:   # FREE_ACTORS: hs_object_teleport (:1037) of a named biped: its unit to the cutscene flag (AI_OP_TELEPORT); a biped that does not exist is not moved
                flag = self.nodes[args[1]]["data"] & 0xffff
                if flag >= len(self.inv.get("cutscene flags", [])): raise ValueError(f"{self.owner}: object_teleport to flag {flag} beyond the cutscene flags at {datum}")
                self.event("ai", CAMP_AI_NAMED | self.named_biped(args[0]), flag, AI_OPS["ai_teleport"])
                return
            unit_arg, unit_args, _ = self.parse(args[0])
            if unit_arg == "list_get" and self.parse(unit_args[0])[0] == "ai_actors" and self.nodes[args[1]]["flags"] & 1:
                # hs_object_teleport :1037 of `(list_get (ai_actors ref) n)`: that one living unit of the reference to the cutscene flag (AI_OP_TELEPORT, flag | (n + 1) << 16); b30 cutscene_shaftb_goal
                owner, owner_args, _ = self.parse(unit_args[0])
                element = int(self.constant(unit_args[1]))
                flag = self.nodes[args[1]]["data"] & 0xffff
                if not 0 <= element < 255 or flag >= len(self.inv.get("cutscene flags", [])): raise ValueError(f"{self.owner}: unsupported unit list or flag in object_teleport at {datum}")
                self.event("ai", self.nodes[self.parse(unit_args[0])[1][0]]["data"], flag | (element + 1) << 16, AI_OPS["ai_teleport"])
                return
            if self.parse(args[0])[0] == "player1":   # hs_library_external.c hs_object_teleport :1037 does nothing for NONE, and (player1) is NONE in single player (a30's extraction cutscenes)
                self.note(datum, "Single player: player1 does not exist, hs_object_teleport of NONE does nothing")
                return
            if self.parse(args[0])[0] not in ("player0", "players"): raise ValueError(f"{self.owner}: teleport of a non-player at {datum}")
            self.event("teleport", self.nodes[args[1]]["data"] & 0xffff)
        elif name in ("unit_set_current_vitality", "unit_set_maximum_vitality") and self.named_biped(args[0]) is not None:
            # unit_scripting_commands.c:93 / :123 on a named biped (its spawn row): the current vitality is the absolute body health over the UNSCALED maximum (CAMP_ACTOR_HEALTH, as
            # units_set_current_vitality); the shield must be zero. The maximum vitality only caps what the unit regains: the port's actors do not regenerate body health, so setting it changes
            # nothing a player can see beyond the current value the same script sets next (noted)
            if self.constant(args[2]) != 0.0: raise ValueError(f"{self.owner}: nonzero shield vitality at {datum}")
            if name == "unit_set_current_vitality":
                self.event("actor", CAMP_AI_NAMED | self.named_biped(args[0]), ACTOR_AUX["units_set_current_vitality"], self.constant(args[1]))
            else:
                self.note(datum, f"unit_set_maximum_vitality of the named biped {self.named_bipeds[self.named_biped(args[0])]['object']}: no body regeneration in the port, the current vitality set next is what shows")
        elif name == "unit_impervious" and self.parse(args[0])[0] == "ai_actors":
            # unit_scripting_commands.c:225: _unit_impervious_bit on the units of an ai reference (AI_OP_IMPERVIOUS: no ping reaction to a hit, units.c:7132)
            self.event("ai", self.nodes[self.parse(args[0])[1][0]]["data"], int(self.constant(args[1]) != 0), AI_OPS["unit_impervious"])
        elif name == "ai_prefer_target" and self.parse(args[0])[0] in ("ai_actors", "players"):
            # ai_script.c:4073 ai_scripting_prefer_target: _unit_preferred_target_bit on the units of the list (actor_perception.c:3816 prop->preferred_target, preferred_weight 2)
            if self.parse(args[0])[0] == "players": self.event("player", int(self.constant(args[1]) != 0), PLAYER_AUX["preferred"])
            else: self.event("ai", self.nodes[self.parse(args[0])[1][0]]["data"], int(self.constant(args[1]) != 0), AI_OPS["ai_prefer_target"])
        elif name == "object_set_melee_attack_inhibited" and self.parse(args[0])[0] == "list_get" and self.parse(self.parse(args[0])[1][0])[0] == "ai_actors":
            # damage.c:809 on one unit of an ai reference (list_get (ai_actors ref) n): AI_OP_NO_MELEE, extra = on | (n + 1) << 8; the unit never starts a melee charge (action_charge.c:939)
            _, lg, _ = self.parse(args[0]); _, owner_args, _ = self.parse(lg[0]); n = int(self.constant(lg[1]))
            if not 0 <= n < 255: raise ValueError(f"{self.owner}: list_get index {n} at {datum}")
            self.event("ai", self.nodes[owner_args[0]]["data"], int(self.constant(args[1]) != 0) | (n + 1) << 8, AI_OPS["object_set_melee_attack_inhibited"])
        elif name == "garbage_collect_now":
            # objects.c:514 garbage_collect_now: force_garbage_collection, the next pass deletes every garbage object not seen by a player (a body that is not placed dead)
            self.event("gc")
        elif name == "unit_suspended" and self.parse(args[0])[0] in ("player0", "player1", "players"):
            # units.c:2308 unit_scripting_suspended: SET_FLAG(_unit_suspended_bit), the velocity zeroed; bipeds.c:4003 then holds the biped at its position (no fall, no walk). (player1) is NONE in single player.
            if self.parse(args[0])[0] == "player1":
                self.note(datum, "Single player: player1 does not exist, unit_suspended of NONE does nothing")
            else:
                self.event("player", int(self.constant(args[1]) != 0), PLAYER_AUX["suspended"])
        elif name == "object_set_facing" and self.parse(args[0])[0] in ("player0", "player1", "players"):
            # hs_library_external.c hs_object_orient (:948) with set_facing: the player's look turns to the flag's facing (player_control_set_facing); the position stays. (player1) is NONE in single player.
            if self.parse(args[0])[0] == "player1":
                self.note(datum, "Single player: player1 does not exist, hs_object_set_facing of NONE does nothing")
            else:
                self.event("player", self.nodes[args[1]]["data"] & 0xffff, PLAYER_AUX["facing"])
        elif name in ("unit_open", "unit_close"):
            object_index = self.nodes[args[0]]["data"] & 0xffff
            row = self.inv["object names"][object_index] if object_index < len(self.inv["object names"]) else {}
            tube = row.get("name")
            if tube in self.cryo_tubes and self.cryo_tubes[tube] == object_index:
                action = 0 if name == "unit_open" else 1
                self.event("choreo", object_index, action)
                self.note(datum, "OpenCE units/units.c unit_open/unit_close selects the cryotube unit-seat opening/closing state; the a10 graph has stand opening only")
            elif self.sim_vehicle(args[0]) is not None:
                # work item F: units.c unit_open :5436 / unit_close :5448 -> unit_animation_set_state(opening / closing), whose clip is the unit seat animation slot 27 / 28 of the
                # vehicle's graph (units.c :10656). The runtime plays it on the vehicle's door nodes; a type whose graph has no such clip (the Warthog, the Pelican) draws nothing.
                self.veh_event("door", self.sim_vehicle(args[0]), 1 if name == "unit_open" else 0)
                self.note(datum, "OpenCE units/units.c unit_open/unit_close: the vehicle plays its unit seat opening/closing clip once and holds the last frame; no blend from the previous pose")
            else:
                self.note(datum, STAGING_NOTES[name])
        elif name == "unit_exit_vehicle":
            target, _, _ = self.parse(args[0])
            tube = {"player0": "cryotube_1", "player1": "cryotube_2"}.get(target)
            if tube in self.cryo_tubes:
                self.event("choreo", self.cryo_tubes[tube], 2)
                self.note(datum, "OpenCE units/units.c unit_try_and_exit_seat selects seat animation slot 8; cryotube CT-driver uses the player's CT-driver exit clip")
            elif target == "player1" and getattr(self.map, "SIMULATED_VEHICLES", ()):
                self.note(datum, "Single player: player1 does not exist")   # hs unit (player1) is NONE with one player: unit_scripting_exit_vehicle does nothing
            elif getattr(self.map, "SIMULATED_VEHICLES", ()):
                # units.c unit_scripting_exit_vehicle (P-B5): the unit leaves the seat it sits in (the exit clip, then unit_exit_seat_end); a vehicle as the unit leaves
                # its carrier. No carrier exists before phase C (a30's eleven calls all name a Warthog that stands on the ground), so those are no-ops at run time.
                unit, _ = self.veh_unit(args[0])
                vname = self.sim_vehicle(args[0]) if unit == VEH_UNIT_SELF else VEH_ANY
                self.veh_event("exit", vname, unit, 0.0)
            else:
                self.note(datum, STAGING_NOTES[name])
        elif name == "unit_enter_vehicle" and self.camera_unit(args[0]) is not None:
            # A2: units.c unit_scripting_enter_vehicle of a CAMERA_UNITS biped (a30: `(unit_enter_vehicle chief intro_pod_2 "stand")`). The seat's tag flags have
            # _unit_seat_invisible_bit (unit_definitions.h :53; the module's CAMERA_SEATS, pinned against vehicles.json by tests/test_campaign_a30.py), so the seated unit
            # is never drawn; what is left of it is its camera (camera_set_first_person) and its aim (recording_play). Nothing is emitted here.
            unit = self.camera_unit(args[0])
            vname = self.sim_vehicle(args[1])
            found = self.vehicle_arg(args[1])
            label = (self.nodes[args[2]].get("text") or "").lower()
            labels = [l.lower() for l in getattr(self.map, "SEAT_LABELS", {}).get(found[1] if found else None, ())]
            if vname is None or label not in labels or (found[1], label) not in getattr(self.map, "CAMERA_SEATS", ()):
                raise ValueError(f"{self.owner}: unit_enter_vehicle of the camera unit {self.inv['object names'][unit]['name']} into a seat that is not one of the module's invisible CAMERA_SEATS at {datum}")
            self.camera_seats[unit] = (vname, labels.index(label))
            self.note(datum, f"{self.inv['object names'][unit]['name']} sits in the invisible {label!r} seat (unit_seat_invisible_bit): not drawn; its first person camera and aim follow the vehicle")
        elif name == "camera_set_first_person":
            # A2: camera_scripting.c scripted_camera_set_first_person :225 (mode first person, relative object = the unit) -> first_person_camera_fake every update
            unit = self.camera_unit(args[0])
            if unit is None or unit not in self.camera_seats:
                raise ValueError(f"{self.owner}: camera_set_first_person of a unit that is not a seated CAMERA_UNITS biped at {datum}")
            vname, seat = self.camera_seats[unit]
            self.veh_event("first_person", vname, seat)
        elif name == "recording_play" and self.camera_unit(args[0]) is not None:
            # A2: cutscene/recorded_animations.c recorded_animation_play on the seated camera unit: unit_control every tick sets its desired aiming vector, which is its
            # aiming vector at once (the cyborg's aiming velocity / acceleration maxima are 0, units.c :5839). The aim is baked into vehpaths.bin under (vehicle, recording).
            unit = self.camera_unit(args[0])
            if unit not in self.camera_seats:
                raise MapSkip(f"{self.owner}: recording_play of the biped {self.inv['object names'][unit]['name']} outside a vehicle: recorded unit control of a unit the port does not have at {datum}")
            vname, _ = self.camera_seats[unit]
            recording = self.nodes[args[1]]["data"] & 0xffff
            self.veh_event("aim", vname, recording)
            row = {"unit": self.inv["object names"][unit]["name"], "vehicle": self.inv["object names"][vname]["name"], "name_index": vname, "recording": recording}
            if row not in self.aim_tracks: self.aim_tracks.append(row)
            self.note(datum, f"recording_play of {row['unit']}: only its aim is played (the first person camera's forward, vehpaths.bin row {row['vehicle']} / {recording})")
        elif name == "unit_enter_vehicle" and getattr(self.map, "SIMULATED_VEHICLES", ()):
            # units.c unit_scripting_enter_vehicle (P-B5): the first seat whose label equals the text (without case) and is empty. A carrier the port does not
            # simulate (the Pelican of the cargo seat: phase C) is a skipped, logged op: the cargo vehicle then simply stands at its placement.
            vname = self.sim_vehicle(args[1])
            if vname is None: raise MapSkip(f"{self.owner}: unit_enter_vehicle of a vehicle the runtime does not simulate (a carrier or a lifepod: phase C) at {datum}")
            if self.parse(args[0])[0] == "player1":
                self.note(datum, "Single player: player1 does not exist")   # no second unit to seat
                return
            unit, count = self.veh_unit(args[0])
            label = self.nodes[args[2]].get("text") or ""
            if not label: raise ValueError(f"{self.owner}: unit_enter_vehicle with an empty seat label at {datum}")
            if unit == VEH_UNIT_SELF:
                # a VEHICLE entering a carrier's seat (the jeeps' "cargo" seat of a Pelican, P-C2): the cargo is parented to the carrier (units.c unit_enter_seat -> object_attach_to_marker)
                self.veh_event("cargo", vname, self.sim_vehicle(args[0]), label_hash(label))
                return
            self.veh_event("enter", vname, unit, label_hash(label) | count << 16)
        elif name in ("recording_play_and_hover", "recording_play_and_delete", "recording_play"):
            # cutscene/recorded_animations.c recorded_animation_play_internal (P-C2): the baked path of (object, recording) starts this tick
            vname = self.sim_vehicle(args[0])
            if vname is None and self.vehicle_arg(args[0]) is None:   # A2: a biped (or any non-vehicle unit) was mislabelled as a vehicle before
                raise MapSkip(f"{self.owner}: {name} of a unit that is not a vehicle: recorded unit control of a unit the port does not have at {datum}")
            if vname is None: raise MapSkip(f"{self.owner}: {name} of a vehicle the runtime does not simulate at {datum}")
            # J1 (a50): a map module with RECORDING_PLAY_ENDS_IN_HOVER allows the plain recording_play of a ship. OpenCE recorded_animations.c recorded_animation_play (:633) sets no
            # end flag, so the ship is left to its physics when the recording ends (:361-366); all six a50 calls are followed by `(sleep (- (recording_time x) 60)) (sleep 60)
            # (vehicle_hover x true)`, i.e. the hover starts at that tick (the same hold that recorded_animation_play_and_hover gets at :376-378). The port holds the last pose
            # of the baked path from the recording's end (mode 0, recorded_paths.py "hover"). Departure: the hold begins up to a tick or two before the script's vehicle_hover.
            if name == "recording_play" and self.vehicle_arg(args[0])[1] != "lifepod_entry" and not getattr(self.map, "RECORDING_PLAY_ENDS_IN_HOVER", False):
                raise ValueError(f"{self.owner}: recording_play (no end action) of a ship has no a30 use and no baked path rule at {datum}")
            # P-C5: the intro pods' recording_play (the thread ends, the pod is left to its physics until the script destroys it): the baked path carries the uncontrolled tail
            # and the runtime holds its last pose (mode 0, like play_and_hover; recorded_paths.py A30_POD_CHAINS)
            # A recording a baked scene's wake started (OpenCE runs the woken thread during the cinematic; the port's VM waits for the movie): the module's
            # RECORDING_HEAD_START gives the ticks the scene ran on after the wake, and the path starts that far in (value = mode + 4 x ticks, src/campaign.c).
            head = int(getattr(self.map, "RECORDING_HEAD_START", {}).get(self.owner, 0))
            if not 0 <= head < 8192: raise ValueError(f"{self.owner}: RECORDING_HEAD_START {head} out of range at {datum}")
            self.veh_event("recording", vname, self.nodes[args[1]]["data"] & 0xffff, float(name == "recording_play_and_delete") + 4.0 * head)
        elif name == "camera_set_relative":
            # camera/camera_scripting.c scripted_camera_set (relative_object_index = the object): the cutscene camera point is an offset from the object. P-C5 keeps the jump
            # only (a30's one use has 0 ticks); the level follows the object each frame
            vname = self.sim_vehicle(args[2])
            if vname is None: raise MapSkip(f"{self.owner}: camera_set_relative to an object the runtime does not simulate at {datum}")
            point = self.nodes[args[0]]["data"] & 0xffff
            if point >= len(self.inv["cutscene camera points"]): raise ValueError(f"{self.owner}: camera point {point} does not exist at {datum}")
            # camera_scripting.c scripted_camera_set interpolates the camera from its current pose to the point over `ticks`, the point staying an offset of the object (b30's
            # cutscene_extraction_exit: 13:19 at once, then 13:20 over 240 ticks, both on the extraction Pelican): the event's value is the ticks (level.c script_camera_set_relative)
            ticks = self.constant(args[1])
            if not 0 <= ticks <= 32767: raise ValueError(f"{self.owner}: camera_set_relative transition of {ticks} ticks at {datum}")
            self.veh_event("camera", vname, point, float(ticks))
        elif name == "ai_attach_free" and self.named_biped(args[0]) is not None and self.named_bipeds[self.named_biped(args[0])].get("free"):
            self.note(datum, f"ai_attach_free of {self.named_bipeds[self.named_biped(args[0])]['object']}: its named spawn row (no encounter) is the actor")
        elif name == "ai_attach" and self.named_biped(args[0]) is not None:
            # ai_script.c ai_scripting_attach: the unit becomes an actor of the squad. The named biped is that squad's spawn row already, so there is nothing left to do - when it is the squad the module says
            index = self.named_biped(args[0])
            if self.nodes[args[1]]["data"] != self.named_bipeds[index]["ref"]:
                raise ValueError(f"{self.owner}: ai_attach of {self.named_bipeds[index]['object']} to a squad other than the module's NAMED_BIPEDS squad at {datum}")
            self.note(datum, f"ai_attach of the named biped {self.named_bipeds[index]['object']}: its spawn row already belongs to the squad")
        elif name in ("ai_vehicle_encounter", "ai_vehicle_enterable_distance", "ai_vehicle_enterable_team", "ai_vehicle_enterable_actor_type", "ai_vehicle_enterable_actors",
                      "ai_vehicle_enterable_disable"):
            # 9c P3, ai/ai_script.c ai_scripting_vehicle_encounter :3063 (the vehicle's fake encounter / squad: its riders move into it) and ai_scripting_vehicle_enterable_* :1733-1915
            # (the slot of ai_globals->enterable_vehicles an actor in certain combat may board on its own, actions.c :3875). Only a vehicle the runtime simulates has a slot or riders.
            vname = self.sim_vehicle(args[0])
            if vname is None: raise MapSkip(f"{self.owner}: {name} of a vehicle the runtime does not simulate at {datum}")
            if name in ("ai_vehicle_encounter", "ai_vehicle_enterable_actors"):
                ref = self.nodes[args[1]]["data"] & 0xffffffff
                if not self.nodes[args[1]]["flags"] & 1 or (ref != 0xffffffff and ref >> 30 > 2): raise ValueError(f"{self.owner}: {name} of something other than an ai reference at {datum}")
                self.veh_event("ai_encounter" if name == "ai_vehicle_encounter" else "enterable_actors", vname, ref)
            elif name == "ai_vehicle_enterable_distance":
                radius = float(self.constant(args[1]))
                if not 0.0 <= radius < 16777216.0: raise ValueError(f"{self.owner}: {name} radius {radius} out of the event's range at {datum}")
                self.veh_event("enterable_distance", vname, 0, radius)
            elif name == "ai_vehicle_enterable_team":
                team = actor_kinds.team_name(int(self.constant(args[1])))   # hs `team`: game.h _game_team_* order
                faction = actor_kinds.FACTION_OF_TEAM.get(team)
                self.veh_event("enterable_team", vname, VEH_NO_KIND if faction is None else faction)
                if team == "player": self.note(datum, "ai_vehicle_enterable_team player: units placed on the player team are GP_HUMAN actors in the port (actor_kinds FACTION_OF_TEAM), so the bit admits the human faction; the player himself is not an actor")
            elif name == "ai_vehicle_enterable_actor_type":
                self.veh_event("enterable_type", vname, ACTOR_TYPE_KINDS.get(int(self.constant(args[1])), VEH_NO_KIND))
            else:
                self.veh_event("enterable_disable", vname)
        elif name == "ai_exit_vehicle":
            # 9c P1: ai/ai_script.c:3840 ai_scripting_exit_vehicle: every actor of the reference that sits in a vehicle calls unit_try_and_exit_seat. It names no vehicle, so it is
            # real on every map (where nothing is seated, as on b40 whose palette is not simulated, it does nothing at run time, as OpenCE's iterator finds no rider there).
            ref = self.nodes[args[0]]["data"]
            if not self.nodes[args[0]]["flags"] & 1: raise ValueError(f"{self.owner}: ai_exit_vehicle of something other than an ai reference at {datum}")
            self.veh_event("ai_exit", VEH_ANY, ref, 0.0)
        elif name in ("ai_go_to_vehicle", "ai_go_to_vehicle_override"):
            # ai/ai_script.c ai_scripting_go_to_vehicle(_override) -> :4500 (work item E): the units of the reference walk to the free seats whose lower case label holds the text, nearest first,
            # one seat each (src/vehicle.c vehicle_board_order). The seat text is a compile time mask like vehicle_load_magic's; bit 16 of the value is the override form.
            vname = self.sim_vehicle(args[1])
            if vname is None: raise MapSkip(f"{self.owner}: {name} to a vehicle the runtime does not simulate at {datum}")
            ref = self.nodes[args[0]]["data"]
            if ref >> 30 > 2 or not self.nodes[args[0]]["flags"] & 1: raise ValueError(f"{self.owner}: {name} of something other than an ai reference at {datum}")
            self.veh_event("go_to", vname, ref, float(self.seat_mask(args[1], self.nodes[args[2]].get("text") or "") | (65536 if name.endswith("override") else 0)))
        elif name == "vehicle_hover":
            vname = self.sim_vehicle(args[0])
            if vname is None: raise MapSkip(f"{self.owner}: vehicle_hover of a vehicle the runtime does not simulate at {datum}")
            self.veh_event("hover", vname, int(self.constant(args[1]) != 0))
        elif name == "unit_set_enterable_by_player":
            # units.c unit_set_enterable_by_player: the _unit_not_enterable_by_player bit, the player's seat offer. Only simulated vehicles have a seat offer.
            vname = self.sim_vehicle(args[0])
            if vname is None: raise MapSkip(f"{self.owner}: unit_set_enterable_by_player of a vehicle the runtime does not simulate at {datum}")
            self.veh_event("enterable", vname, int(self.constant(args[1]) != 0))
        elif name == "vehicle_load_magic":
            # units.c vehicle_load_magic: the squad is put into the carrier's seats at once. No carrier before phase C, so the squad stays where ai_place put it (vehicles
            # spec P-A5 default); the audit lists it. A c_dropship load of ai_actors is the only shape a30 uses besides the two player loads of the lifepod.
            found = self.vehicle_arg(args[0])
            what, what_args, _ = self.parse(args[2])
            if found and found[1] in CHAIR_TYPES and what == "ai_actors" and getattr(self.map, "CHAIR_SEATS", False):
                # #365 (2026-11-14, the skip census): a10 bridge_flavor seats the bridge crew in the pod / pilot chairs (units.c vehicle_scripting_load_magic -> unit_enter_seat; the
                # chairs' one seat is "pchair-driver" at marker "seat"). It fell to the note below: the crew stood beside their chairs. a10 simulates no vehicle, so CAMP_ACTOR_SEAT
                # names the chair object and src/level.c chair_seats_frame holds the units at its seat marker in the seat's idle.
                self.event("actor", self.nodes[what_args[0]]["data"], ACTOR_SEAT, float(found[0]))
                return
            vname = self.sim_vehicle(args[0])
            if vname is not None and what is None and self.named_biped(args[2]) is not None and found[1] in ("pelican", "c_dropship"):
                # units.c vehicle_scripting_load_magic of ONE unit (a scenario biped the module turns into a squad unit): the same seating as the squad form, the reference is its spawn row
                named = self.named_biped(args[2])
                self.veh_event("load_squad", vname, CAMP_AI_NAMED | named, self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                self.note(datum, f"vehicle_load_magic of the named biped {self.named_bipeds[named]['object']}: a campaign spawn row of its squad")
                return
            if vname is not None and what == "ai_actors" and found[1] == "pelican" and getattr(self.map, "PELICAN_SQUAD_LOADS", False):
                # J2b (a50): the reinforcement Pelicans (pelican_area4_a .. pelican_hangar_b) carry a placed squad: units.c vehicle_scripting_load_magic over "rider", the same seating as a dropship's
                # (a30's Pelicans only ever carry the player and Warthogs, so a30 keeps its package: the flag is a50's)
                self.veh_event("load_squad", vname, self.nodes[what_args[0]]["data"], self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                return
            if vname is not None and what == "ai_actors" and found[1] == "c_dropship":
                # P-C3: units.c vehicle_scripting_load_magic of an encounter squad into the dropship's matching free seats, at once (the level keeps the riders resident)
                self.dropship_rows.append({"script": self.owner, "vehicle": found[0], "ref": self.nodes[what_args[0]]["data"],
                                           "label": self.nodes[args[1]].get("text") or "", "flag": None, "unloads": 0, "landed": False, "rides": True})
                self.veh_event("load_squad", vname, self.nodes[what_args[0]]["data"], self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                return
            if vname is not None and what == "ai_actors" and found[1] == "banshee":
                # P-C4: units.c vehicle_scripting_load_magic of the pilots into the Banshee's driver seat (the seat is both driver and gunner in the tag), at once
                ref = self.nodes[what_args[0]]["data"]
                self.veh_event("load_squad", vname, ref, self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                self.pilots_loaded(ref, vname)
                return
            # #356 (2026-11-14, the skip census): the covenant gun turret too (d40 enc7_7: enc7_7_cov/left_gunner, right_gunner into enc7_7_turret_left / _right; b40 ext_a_setup: ext_a_turret_a).
            # It fell to the note below, so the turrets stood empty and the gunners fought on foot. vehicle_ride_load seats a simulated, non-kinematic vehicle's gunner seat (sim_seat)
            # as units.c vehicle_scripting_load_magic -> unit_enter_seat -> unit_update_driver_and_gunner does.
            if vname is not None and what == "ai_actors" and found[1] in ("wraith", "ghost", "c gun turret"):
                # #272 (b2 / b13: no Wraith ever fires): units.c vehicle_scripting_load_magic of a squad into a simulated Wraith's / Ghost's matching free seats ("driver": the
                # Wraith's wraith-driver, the Ghost's G-driver / G-driver elite), at once. It fell to the note below: the Wraiths stood empty. The runtime seats them as OpenCE
                # (src/vehicle.c vehicle_ride_load: the alien scout's driver seat, the Wraith's driver + gunner by its seat flags, unit_update_driver_and_gunner). c40 e5_a .. e62_a, b40.
                self.veh_event("load_squad", vname, self.nodes[what_args[0]]["data"], self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                return
            if vname is not None and what == "list_get" and found[1] in ("banshee", "banshee_oldplayback") and getattr(self.map, "BANSHEE_LIST_PILOTS", False):
                # d20 ending_banshees, d40 trench_attack_banshee_1 / _2 (#357): one Elite of a one-unit squad into the driver seat (units.c vehicle_scripting_load_magic); the module says so
                owner, owner_args, _ = self.parse(what_args[0])
                if owner != "ai_actors" or int(self.constant(what_args[1])) != 0:
                    raise ValueError(f"{self.owner}: vehicle_load_magic of a list_get other than the first of ai_actors at {datum}")
                ref = self.nodes[owner_args[0]]["data"]
                self.veh_event("load_squad", vname, ref, self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                self.pilots_loaded(ref, vname)
                return
            if vname is not None and what in ("player0", "player1"):
                # P-C2: the player is put into the seat at once (the extraction Pelican's p-riderlf); the second player does not exist here
                label = self.nodes[args[1]].get("text") or ""
                if not label: raise ValueError(f"{self.owner}: vehicle_load_magic with an empty seat label at {datum}")
                if what == "player0": self.veh_event("load_magic", vname, VEH_UNIT_PLAYER, label_hash(label))
                else: self.note(datum, "Single player: player1 does not exist")
                return
            if found and found[1] == "c_dropship" and what == "ai_actors":
                self.dropship_rows.append({"script": self.owner, "vehicle": found[0], "ref": self.nodes[what_args[0]]["data"],
                                           "label": self.nodes[args[1]].get("text") or "", "flag": None, "unloads": 0, "landed": False})
            self.note(datum, "Omitted staging/presentation; simplified combat AI and preplaced world used")
        elif name == "vehicle_unload":
            # units.c vehicle_unload: the riders leave through the seat's door. There is no carrier before phase C: the op is skipped and logged (default), or, with the map
            # module's DROPSHIP_INTERIM (vehicles spec P-A5, Decision 3, needs ), the first unload of a loaded squad puts it at the dropship's landing flag.
            drop = self.dropship_row(args[0])
            if drop is not None: drop["unloads"] += 1
            if self.sim_vehicle(args[0]) is not None:
                # P-C3: the riders of those seats leave the (simulated) ship (units.c vehicle_scripting_unload); the interim landing is not needed. Any script may unload a
                # ship, not only the one that loaded it (a30 always does, in one script)
                self.veh_event("unload", self.sim_vehicle(args[0]), 0, self.seat_mask(args[0], self.nodes[args[1]].get("text") or ""))
                return
            if not getattr(self.map, "DROPSHIP_INTERIM", False) or drop is None or drop["flag"] is None:
                raise ValueError(f"{self.owner}: unsupported REQUIRED action {name} at {datum}")
            if (self.owner, drop["vehicle"]) not in self.dropship_done:
                self.dropship_done.add((self.owner, drop["vehicle"]))
                drop["landed"] = True
                self.event("ai", drop["ref"], drop["flag"], AI_OPS["ai_land"])
                self.note(datum, "Dreamcast adaptation (P-A5 interim, HYPOTHESIS, not OpenCE): the loaded squad is put on a ring around the dropship's landing flag at its first unload; no dropship, no seat doors")
        elif name == "unit_enter_vehicle" and self.cryo_enter(args):
            pass
        elif name == "object_set_ranged_attack_inhibited" and self.vehicle_arg(args[0]) is not None:
            # #360 (2026-11-14, the skip census): damage.c:796 sets the object's _object_ranged_attack_inhibited_bit; the only reader is actors.c:1023 actor_has_ranged_weapon, on the
            # actor's OWN unit (a biped). No actor's unit is a vehicle, so on a vehicle the bit changes nothing (d40 enc6_5_dropship: false; its gun turret's gunner is
            # enc6_5_turret's, ai_go_to_vehicle "gunner", and no c_dropship seat label holds "gunner", units.c:5288 vehicle_scripting_find_available_seats).
            self.note(datum, "object_set_ranged_attack_inhibited of a vehicle: OpenCE reads the bit only on an actor's own unit (actors.c:1023), so it changes nothing")
        elif name == "ai_conversation_advance":
            # #362 (2026-11-14, the skip census): ai_communication.c:2711 sets told_to_advance of the running conversation; a line flagged wait_after_until_told_to_advance (bit 3) holds
            # after its delay until then (:5488-5505, the flag is cleared when the hold begins, so an advance before it is lost). It was an "Omitted staging" note: the next line ran at once.
            k = self.nodes[args[0]]["data"] & 0xffff
            slot = self.conv_told_slot(k)
            if slot is None: self.note(datum, "ai_conversation_advance of a conversation no line of which waits to be told (or a10's inline conversations, DEPARTURE): nothing reads the flag")
            else: self.set_constant(slot, 1.0)
        elif name == "ai_dialogue_triggers":   # ai.c:566 ai_globals_dialogue_triggers_enabled (CAMP_PLAYER_DIALOGUE_TRIGGERS): src/aivox.c's idle chatter and communication lines
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["dialogue_triggers"])
        elif name == "ai_grenades":   # ai_script.c ai_scripting_grenades -> ai.c:1905 ai_globals->grenades_enabled (CAMP_PLAYER_GRENADES)
            self.event("player", int(self.constant(args[0]) != 0), PLAYER_AUX["grenades"])
        elif name in ("unit_enter_vehicle", "object_beautify", "player_camera_control",
                      "game_skip_ticks", "cinematic_screen_effect_set_convolution"):
            self.note(datum, STAGING_NOTES[name])
        elif name in ("cinematic_screen_effect_start", "cinematic_screen_effect_stop", "cinematic_screen_effect_set_filter", "cinematic_screen_effect_set_filter_desaturation_tint"):
            self.screen_fx(datum, name, args)
        elif name == "player_effect_set_max_rumble":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_set",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_start":
            self.set_expression(RUMBLE_TEMP_LOW,args[0]); self.set_expression(RUMBLE_TEMP_HIGH,args[1])
            self.event("rumble_start",RUMBLE_TEMP_LOW,RUMBLE_TEMP_HIGH)
        elif name == "player_effect_stop":
            self.set_expression(RUMBLE_TEMP_LOW,args[0])
            self.event("rumble_stop",RUMBLE_TEMP_LOW)
        elif name in ("activate_team_nav_point_flag", "deactivate_team_nav_point_flag"):
            # hs.c:14803-14821. activate [navpoint (hudg arrow index), team, cutscene flag, real z offset]; deactivate [team, flag]. The
            # player is the only team the port draws for, and flags are exported in scenario order (campaign points 0..n-1).
            if name.startswith("activate"):
                arrow=self.nodes[args[0]]["data"] & 0xffff; flag=self.nodes[args[2]]["data"] & 0xffff
                self.event("nav_on",flag,arrow,self.constant(args[3]))
            else:
                self.event("nav_off",self.nodes[args[1]]["data"] & 0xffff)
        elif name in ("activate_team_nav_point_object", "deactivate_team_nav_point_object"):
            # hs.c:14815 hud_activate_team_nav_point_with_object_evaluate [navpoint (hudg arrow index), team, object, real z offset] and the deactivate
            # [team, object] -> hud_nav_points.c:506 / :565 -> hud_activate_team_nav_point :317: only the players whose team_index equals the script's
            # team get the point; the one player's team_index is 1 (players.c:1264 = _game_team_player, game.h:38). The object is a scenario object name
            # (hs object_name datum, a leaf): its index is resolved when the script runs (NONE when nothing of that name exists: hud_activate_nav_point
            # :276 then adds nothing), the port resolves it each frame in the level (vehicle table, then campaign/objects.bin). The event reference is
            # CAMP_NAV_OBJECT | name, the type half of OpenCE's (type, reference_index) identity (:286).
            activate = name.startswith("activate")
            team_node, object_node = self.nodes[args[1 if activate else 0]], self.nodes[args[2 if activate else 1]]
            actor_nav = self.nav_actor_reference(args[2 if activate else 1])
            if actor_nav is not None:   # a50 gun_runner: (unit (list_get (ai_actors ref) 0)), resolved when the level draws it
                if team_node["data"] & 0xffff != PLAYER_TEAM:
                    self.note(datum, f"{name} of team {team_node['data'] & 0xffff}: the only player is on team {PLAYER_TEAM}, so no player gets or loses the nav point")
                elif activate:
                    self.event("nav_on", actor_nav, self.nodes[args[0]]["data"] & 0xffff, self.constant(args[3]))
                else:
                    self.event("nav_off", actor_nav)
                return
            index = object_node["data"] & 0xffff
            rows = self.inv.get("object names", [])
            if not object_node["flags"] & 1 or object_node["flags"] & 4 or index >= len(rows):
                raise ValueError(f"{self.owner}: {name} of something other than a scenario object name at {datum}")
            if index >= MAX_OBJECTS: raise ValueError(f"{self.owner}: object name {index} beyond the object table at {datum}")
            if team_node["data"] & 0xffff != PLAYER_TEAM:
                self.note(datum, f"{name} of team {team_node['data'] & 0xffff}: the only player is on team {PLAYER_TEAM}, so no player gets or loses the nav point")
            elif activate:
                self.event("nav_on", NAV_OBJECT | index, self.nodes[args[0]]["data"] & 0xffff, self.constant(args[3]))
            else:
                self.event("nav_off", NAV_OBJECT | index)
        elif name == "players_unzoom_all":
            self.event("player", 0, PLAYER_AUX["unzoom"])   # hs.c:4791, player_control.c:933: zoom_level NONE
        elif name == "cinematic_show_letterbox":
            self.event("screen", int(self.constant(args[0]) != 0), 0)
        elif name == "show_hud":
            self.event("screen", int(self.constant(args[0]) != 0), 1)
        elif name == "cinematic_set_title":
            # scenario cutscene_chapter_titles: the string of the title in the help text. cutscene/cinematics.c:395-483 cinematic_render: the title is drawn in its bounds (top 425, right 597 for
            # every campaign title; the bottom edge only differs 444..450), plain, white clamped to 0.8, fade in over fade_in_time, full until up_time, fade out over fade_out_time, gone at
            # up_time + fade_out_time; the shadow alpha is the title's shadow colour alpha (0: no shadow, a30's two titles). The HUD draws that layout: arg = the string, value = up_time | no_shadow << 12 (campaign.c validate: arg <= 65535, value < 8192).
            index = self.nodes[args[0]]["data"] & 0xffff
            title = self.inv["cutscene titles"][index]
            b = title["text bounds"]
            if not (b[0] == 425 and b[1] == 0 and b[3] == 597 and b[2] > b[0]) or (title["justification"], title["text style"], title["fade in time"], title["fade out time"]) != ("right", "plain", 30.0, 30.0)                     or not 0 < title["up time"] < 600 or title["text color"][:3] != [255, 255, 255]:
                raise ValueError(f"{self.owner}: chapter title {index} does not have the layout the HUD draws")
            self.event("screen", title["string index"], 2, float(int(round(title["up time"])) | (4096 if title["shadow color"][3] == 0 else 0)))
        elif name in ("fade_in", "fade_out"):
            rgb = [int(round(max(0.0, min(1.0, self.constant(a))) * 255)) for a in args[:3]]
            self.event("screen", int(self.constant(args[3])), 3 if name == "fade_in" else 4, rgb[0] << 16 | rgb[1] << 8 | rgb[2])
        elif name == "ai_conversation_stop":
            self.event("dialogue", NONE, 2)   # ai_communication.c:3000: the voices stop and their queue is dropped
            if args and (self.nodes[args[0]]["data"] & 0xffff) in self.nonblocking_conversations():
                self.event("conversation", self.nodes[args[0]]["data"] & 0xffff, 1)   # :2744 finished (status 6): its track leaves before its next line
        elif name == "ai_erase_all":
            # ai_script.c:2957 ai_erase(NONE, NONE, NONE, FALSE): every actor of every encounter, a scripted erase (spawn_original_count stays)
            for encounter in range(len(self.inv["encounters"])):
                self.event("erase", encounter)
        elif name in ("ai_disregard", "ai_free_units"):
            # ai_script.c:4044 / :3802 over an object list. An (ai_actors <ai reference>) list is an ai reference; (vehicle_riders <vehicle>) is the
            # riders of a vehicle, and no vehicle exists before phase P-B (the list is empty, so there is nothing to free)
            target, target_args, _ = self.parse(args[0])
            if target == "vehicle_riders" and name == "ai_free_units":
                # unit_scripting_unit_riders lists the units seated in the vehicle; ai_scripting_free_units frees the actors among them (the player is no actor)
                vname = self.sim_vehicle(target_args[0])
                if vname is None: raise MapSkip(f"{self.owner}: ai_free_units of the riders of a vehicle the runtime does not simulate at {datum}")
                self.veh_event("free_riders", vname)
            elif target == "ai_actors":
                self.event("ai", self.nodes[target_args[0]]["data"], 0 if name == "ai_free_units" else int(self.constant(args[1]) != 0), AI_OPS["ai_free" if name == "ai_free_units" else name])
            elif name == "ai_disregard" and target == "players":
                # ai_script.c:4044 ai_scripting_ignore over the players: _unit_ignored_by_actors_bit on every player unit; the port has the one player (CAMP_PLAYER_IGNORED, gameplay_t.player_ignored)
                self.event("player", int(self.constant(args[1]) != 0), PLAYER_AUX["ignored"])
            elif name == "ai_disregard" and target is None and self.owner in getattr(self.map, "PLACED_DEAD_SCRIPTS", ()) and (self.nodes[args[0]]["data"] & 0xffff) in self.dead_names:
                # setup_dead: _unit_ignored_by_actors_bit (ai_script.c:4044) on a body that unit_place made dead. The port's bodies are corpse-pool
                # entries, not perceivable props, so no actor ever notices one: nothing to ignore
                self.note(datum, f"ai_disregard of the placed-dead body {self.inv['object names'][self.nodes[args[0]]['data'] & 0xffff]['name']}: a body is never perceived by the port's AI")
            else:
                raise ValueError(f"{self.owner}: {name} of an object list other than ai_actors at {datum}")
        elif name == "volume_teleport_players_not_inside":
            # hs_library_external.c:1081: every player unit that is NOT inside the trigger volume is oriented to the cutscene flag (a teleport)
            start = len(self.pred); self.token("volume", self.nodes[args[0]]["data"] & 0xffff); self.token("not")
            outside = self.emit("branch", start, 2)   # a false condition (the player is inside) jumps past the teleport
            self.event("teleport", self.nodes[args[1]]["data"] & 0xffff)
            self.code[outside][3] = len(self.code)
            self.note(datum, "Single player: the one player unit; a dead player (no unit) is outside every volume here and is teleported, OpenCE skips a player with no unit")
        elif name in ("ai_allegiance", "ai_allegiance_remove"):
            self.allegiance(name, args, datum)
        elif name == "ai_migrate_by_unit" and self.named_biped(args[0]) is not None:
            # ai_script.c:2637 ai_scripting_migrate_by_unit: the unit of the object (a scenario biped the module turns into a squad unit, its spawn row) becomes an actor of the target reference
            named = self.named_biped(args[0])
            self.event("ai", CAMP_AI_NAMED | named, self.nodes[args[1]]["data"], AI_OPS["ai_migrate"])
            self.note(datum, f"ai_migrate_by_unit of the named biped {self.named_bipeds[named]['object']}: its spawn row migrates to the target")
        elif name == "ai_detach" and self.parse(args[0])[0] == "player0":
            # ai_script.c:1925 ai_scripting_detach_unit: actor_delete of the unit's actor, if it has one. The player's unit has none (units.c:2539 NONE; only
            # actor_create_for_unit, for AI squads, makes one), so OpenCE detaches nothing
            self.note(datum, "ai_detach of the player: the player's unit has no actor, so there is nothing to detach (ai_script.c:1925)")
        elif name in AI_OPS and not (name == "ai_berserk" and self.strict):   # a10 (strict) keeps its four ai_berserk false calls omitted: they clear an emotion the playfight actors never had, the package stays frozen
            # hs ai_script.c: the references are type 17 nodes (campaign.h ai reference encoding)
            if name == "ai_command_list_by_unit":   # (unit (list_get (ai_actors ref) n)) list, or a named biped (the module's NAMED_BIPEDS) list
                named = self.named_biped(args[0])
                if named is not None:
                    # ai_script.c ai_scripting_command_list_by_unit on the unit of a scenario biped: that one actor. The named biped is a spawn row of its squad (CAMP_AI_NAMED | object
                    # name matches only it, campaign_spawn_matches), so the first unit of that reference is the biped; a biped nobody created has no row alive and nothing happens (OpenCE: no unit)
                    self.event("ai", CAMP_AI_NAMED | named, (self.nodes[args[1]]["data"] & 0xffff) | 1 << 16, AI_OPS[name])
                    self.note(datum, f"ai_command_list_by_unit of the named biped {self.named_bipeds[named]['object']}: its spawn row of the squad")
                    return
                unit, unit_args, _ = self.parse(args[0])
                target, target_args, _ = self.parse(unit_args[0]) if unit == "unit" else (None, [], None)
                if target != "list_get": raise ValueError(f"{self.owner}: unsupported unit expression in {name} at {datum}")
                index = int(self.constant(target_args[1]))
                owner, owner_args, _ = self.parse(target_args[0])
                if owner != "ai_actors" or not 0 <= index < 255: raise ValueError(f"{self.owner}: unsupported unit list in {name} at {datum}")
                ref = self.nodes[owner_args[0]]["data"]
                self.event("ai", ref, (self.nodes[args[1]]["data"] & 0xffff) | (index + 1) << 16, AI_OPS[name])
            else:
                ref = self.nodes[args[0]]["data"]
                if name in AI_REF_ARG2: extra = self.nodes[args[1]]["data"]
                elif name in AI_FLAG_ARG2: extra = int(self.constant(args[1]) != 0)
                elif name == "ai_command_list": extra = self.nodes[args[1]]["data"] & 0xffff
                elif name == "ai_follow_target_players": extra = 1
                elif name == "ai_teleport_to_starting_location_if_unsupported": extra = 1
                elif name == "ai_follow_distance": extra = struct.unpack("<I", struct.pack("<f", float(self.constant(args[1]))))[0]   # ai_script.c:1521 follow_target_distance: the float bits in aux (the same encoding as the player damage event above)
                else: extra = 0
                self.event("ai", ref, extra, AI_OPS[name])
                if name == "ai_command_list": self.banshee_command(ref, extra, datum)
        elif name == "object_destroy_containing":
            # hs_library_external.c hs_object_destroy_containing: hs_object_iterate_names_containing (:549) then hs_object_destroy (:474) of every match. On a FREE_ACTORS map
            # (c10, d40) a named biped match; every map compiles the op now (b40's dump sets: equipment, weapons, placed-dead bodies); a named biped match is the ACTOR_DESTROY of its row (object_delete: no death, no body), any other match the CAMP_OBJECT destroy of object_destroy
            text = self.nodes[args[0]].get("text")
            if not text: raise ValueError(f"{self.owner}: {name} without a name string at {datum}")
            names = self.inv.get("object names", [])
            hits = [i for i, row in enumerate(names) if text in row["name"]]
            for i in hits:
                if i in self.named_bipeds and names[i].get("object type") == "biped": self.event("actor", CAMP_AI_NAMED | i, ACTOR_DESTROY, 0.0)
                elif i in self.dead_names and i < MAX_OBJECTS: self.event("object", i, 1)   # a scenario biped placed dead (PLACED_DEAD_OBJECTS): its body is an object of campaign/bodies.bin, destroyed as object_destroy
                elif names[i].get("object type") == "biped" or i >= MAX_OBJECTS: raise ValueError(f"{self.owner}: {name} {text} matches {names[i]['name']}, which cannot be destroyed here at {datum}")
                else: self.event("object", i, 1)
            self.note(datum, f"{name} {text}: {len(hits)} scenario object names contain it, each destroyed as object_destroy")
        elif name in ("object_create_containing", "object_create_anew_containing"):
            # hs_library_external.c:585 / :933 hs_object_iterate_names_containing (:549): strstr over every scenario object name in order, then hs_object_create (:446) /
            # hs_object_create_anew (:916). Each match is the same CAMP_OBJECT create event as object_create on that name; a biped match is not supported (a named biped is a squad row)
            text = self.nodes[args[0]].get("text")
            if not text: raise ValueError(f"{self.owner}: {name} without a name string at {datum}")
            names = self.inv.get("object names", [])
            hits = [i for i, row in enumerate(names) if text in row["name"]]
            for i in hits:
                if i in self.named_bipeds and names[i].get("object type") == "biped":   # a named biped (a free actor of FREE_ACTORS): the CAMP_SPAWN of its row, as object_create
                    self.event("spawn", CAMP_AI_NAMED | i)
                    continue
                if i in self.dead_names and i < MAX_OBJECTS:   # a scenario biped placed dead (PLACED_DEAD_OBJECTS, c10's bsp0_biped_1..25): object_create makes its body (campaign/bodies.bin), as object_create of the name
                    self.event("object", i, 0)
                    continue
                if names[i].get("object type") == "biped" or i >= MAX_OBJECTS: raise ValueError(f"{self.owner}: {name} {text} matches {names[i]['name']}, which cannot be created here (biped or beyond the object table) at {datum}")
                self.event("object", i, 0)
            self.note(datum, f"{name} {text}: {len(hits)} scenario object names contain it, each created as object_create")
        elif name in ("object_create", "object_create_anew", "object_destroy"):
            # hs_library_external.c:451 / :916 / :474 on a named scenario object; campaign/objects.bin says what the name is
            target, target_args, _ = self.parse(args[0])
            if name == "object_destroy" and target == "list_get":
                # (object_destroy (list_get (ai_actors <ref>) n)): hs_object_destroy (:474) -> object_delete of the nth unit of the reference's object
                # list (hs_object_list_get_element :596, ai_script.c object_list_from_ai_reference). a30 cont_*_kill: n 0, the first living unit.
                owner, owner_args, _ = self.parse(target_args[0])
                element = int(self.constant(target_args[1]))
                if owner != "ai_actors" or not 0 <= element < 256: raise ValueError(f"{self.owner}: unsupported object list in object_destroy at {datum}")
                self.event("actor", self.nodes[owner_args[0]]["data"], ACTOR_DESTROY, float(element))
            elif self.named_biped(args[0]) is not None:
                # a named biped (work item E, a30 gunner): its spawn row is made by the object_create (the CAMP_SPAWN of its named reference), erased silently by the object_destroy
                index = self.named_biped(args[0])
                ref = CAMP_AI_NAMED | index
                if name == "object_destroy": self.event("actor", ref, ACTOR_DESTROY, 0.0)
                else: self.event("spawn", ref)
                self.note(datum, f"{name} of the named biped {self.named_bipeds[index]['object']}: a campaign spawn row of its squad (the port has no unit outside the AI actors)")
            else:
                index = self.nodes[args[0]]["data"] & 0xffff
                if index >= MAX_OBJECTS: raise ValueError(f"{self.owner}: object name {index} beyond the object table at {datum}")
                if (name != "object_destroy" and index in self.dead_names and self.inv["bipeds"][self.dead_names[index]]["not placed"] & 1
                        and self.owner not in getattr(self.map, "PLACED_DEAD_SCRIPTS", ())):
                    # a30 cutscene_intro (inlined into mission_a30) creates pilot_intro to ride the flying entry pod. Its objects_attach is not ported,
                    # so the body would stand in the crashed pod (bodies.bin) for the whole opening: only setup_dead's create makes it
                    self.note(datum, f"{name} of the placed-dead body {self.inv['object names'][index]['name']}: not made here, its attach to the flying pod is not ported (setup_dead makes it)")
                else:
                    self.event("object", index, int(name == "object_destroy"))
        elif name in ("show_hud_help_text", "enable_hud_help_flash"):
            self.event("help", int(self.constant(args[0]) != 0), HELP_AUX[name])
        elif name in ("hud_set_help_text", "display_scenario_help"):
            index = self.nodes[args[0]]["data"] & 0xffff if name == "hud_set_help_text" else int(self.constant(args[0]))
            self.event("help", index, HELP_AUX[name])
        elif name == "player_action_test_reset":
            self.event("help", 0, HELP_AUX[name])
        elif name in ACTOR_AUX:
            # damage.c:764, units.c:2277, unit_scripting_commands.c:103 on (ai_actors <ai reference>). Only ai references are used by a10;
            # any other object list would be a silent miss, so it is rejected. Health is absolute, shield must be zero.
            if name in ("object_cannot_take_damage", "object_can_take_damage") and self.damage_target(args[0]) is not None:
                self.event("target", self.damage_target(args[0]), int(name == "object_can_take_damage"))   # a d40 damage detector (src/dmgtarget.h)
                return
            target,target_args,_=self.parse(args[0])
            if self.sim_vehicle(args[0]) is not None and name in ("object_cannot_take_damage", "object_can_take_damage"):
                self.veh_event("no_damage", self.sim_vehicle(args[0]), int(name == "object_cannot_take_damage"))   # damage.c:780 / :758 on a simulated vehicle
                return
            if target == "players" and name in ("object_cannot_take_damage", "object_can_take_damage"):
                self.event("player", int(name == "object_cannot_take_damage"), PLAYER_AUX["no_damage"])   # damage.c:780 / :758 on the player units (the port has the one player)
                return
            if target!="ai_actors": raise ValueError(f"{self.owner}: {name} on a non-ai object list at {datum}")
            value=0.0
            if name=="units_set_current_vitality":
                if self.constant(args[2])!=0.0: raise ValueError(f"{self.owner}: nonzero shield vitality at {datum}")
                value=self.constant(args[1])
            if name=="units_set_desired_flashlight_state": value=float(self.constant(args[1])!=0)   # units.c:1564
            self.event("actor",self.nodes[target_args[0]]["data"],ACTOR_AUX[name],value)
        elif name == "wake":
            # A script already running as a track (a THREADS entry waits on its own conditions) needs nothing; any other becomes a dormant
            # track that this CAMP_WAKE starts, or whose sleep (`delay`, `wait`, `sleep -1`) it ends (spec D2).
            script = self.inv["scripts"][self.nodes[args[0]]["data"] & 0xffff]["name"]
            if script in self.thread_names:
                if self.thread_parks(script) or script in self.park_targets():
                    # A thread that parks itself with (sleep -1) (b40 general_save: the script every save volume wakes), or that another script parks (park_targets: PARK_THREADS maps), is only ever run again by this wake.
                    # hs_runtime.c hs_wake (:1468): sleep_until = 0 ends that sleep, never queued; the track is already there, so no dormant track is made.
                    self.wake_patches.append((self.event("wake", NONE), script))
                    self.note(datum, "Woken script is a running track parked by (sleep -1): the wake is a CAMP_WAKE event")
                else:
                    self.note(datum, "Woken script is already a running track")
            elif script in getattr(self.map, "INLINE_DORMANT", ()) and script not in self.inline_stack:
                # Track table relief (b40, 170 tracks against 160): a dormant script that never sleeps runs to its end in the tick it is woken, so its body is compiled at the wake site
                # instead of getting a track. Departure: OpenCE (hs_runtime.c hs_wake) runs it on the next script update, here it runs in the waker's tick.
                self.inline_static(script, datum)
                self.note(datum, f"Dormant script {script} never sleeps: its body is compiled at the wake site (no track)")
            else:
                self.wake_script(script)
                self.note(datum, f"Dormant script {script} compiled as a dormant track; the wake is a CAMP_WAKE event")
        elif name == "effect_new":
            # hs_library_external.c:722 effect_new_unattached_from_markers at a cutscene flag. The effect's own sound and its damaging
            # jpt! cutoff radius (the fireball size) are resolved here; the port draws one explosion and plays the sound.
            flag=self.nodes[args[1]]["data"] & 0xffff
            node = self.nodes[args[0]]
            gindex = node["data"] & 0xffff
            row = self.inv["globals"][gindex] if node["flags"] & 4 and gindex < len(self.inv.get("globals", [])) else None
            if row is not None and row["type"] == "effect" and gindex in self.set_globals() and gindex in self.gslot_map:
                # an effect global a script sets (d40 $current_explosion, enc5_1_explosions): the effect is the global's value at run time, one of the constants it is set to. A branch
                # per candidate compares the global with the tag index (effect globals hold the tag index as their value) and makes that effect at the flag
                tags = self.effect_global_values(gindex, datum)
                jumps = []
                for k, tag in enumerate(tags):
                    sound, radius = self.effect_info(tag)
                    if k < len(tags) - 1:
                        start = len(self.pred); self.token("global", self.gslot_map[gindex]); self.token("const", value=float(tag)); self.token("=")
                        branch = self.emit("branch", start, 3)
                        self.event("effect", flag, sound, radius)
                        jumps.append(self.emit("jump"))
                        self.code[branch][3] = len(self.code)
                    else:
                        self.event("effect", flag, sound, radius)
                for jump in jumps: self.code[jump][1] = len(self.code)
                return
            tag=self.effect_tag(args[0], datum)
            sound,radius=self.effect_info(tag)
            self.event("effect",flag,sound,radius)
        elif name == "begin_random":
            self.begin_random(datum, args)
        elif name in ("objects_attach", "custom_animation") and self.placed_body_call(name, args, datum):
            pass
        elif name in ("custom_animation", "custom_animation_list", "unit_stop_custom_animation") and self.custom_anim(name, args, datum):
            pass
        elif name == "object_set_permutation" and self.set_permutation(args, datum):
            pass
        elif name == "sound_class_set_gain" and self.sound_class_gain(args, datum):
            pass
        elif name == "unit_set_seat" and self.seat_note(args, datum):
            pass
        elif name == "ai_braindead_by_unit" and (self.vehicle_arg(args[0]) or (0, ""))[1] == "c_dropship":
            # ai_script.c:3404 ai_scripting_braindead_by_unit: actor_braindead of the unit's own actor and of every unit attached to it (the dropship's pilot and the troops it carries) while the
            # script loads or flies them. In the port the c_dropship has no pilot actor (its flight is the recorded path) and its cd-passenger seats are unarmed in every rider graph
            # (anim_rider_t armed 0, tests/test_rider_seats.py), so a carried unit neither senses a target for nor fires from its seat: no observable difference, noted rather than skipped
            self.note(datum, "ai_braindead_by_unit of a c_dropship: no pilot actor and unarmed passenger seats in the port, so braindead changes nothing visible")
        elif name in getattr(self.map, "UNPORTED_STAGING", {}):
            raise MapSkip(f"{self.owner}: {name}: {self.map.UNPORTED_STAGING[name]} at {datum}")   # A2: a staging op the module explains (not a generic 'unsupported')
        elif name in INLINE_STATIC:
            self.inline_static(name, datum)   # a static script is a procedure: its body runs in the caller's thread (test_looking_tech)
        elif name == "game_won": self.event("win")
        elif name == "cinematic_skip_stop" and getattr(self.map, "SKIPPABLE_BODIES", ()):
            self.event("camera", 0, CAMERA_AUX["skip"])   # cinematic_skip_stop_internal (cinematics.c:171): the window closes
        elif name in ("object_pvs_set_object", "object_pvs_activate", "object_pvs_clear"):
            # F103a: objects.c:550 object_pvs_set_object / :575 object_pvs_clear keep ONE activating object; players.c:1797-1847 ORs its cluster's PVS into the combined PVS that
            # gates AI dormancy (encounters.c:4023-4126). hs.c:4655 object_pvs_activate is the same set. A NONE object (data 0xFFFFFFFF, b40) clears. Nothing extra is drawn.
            data = self.nodes[args[0]]["data"] if name != "object_pvs_clear" and args else 0xFFFFFFFF
            index = data & 0xffff
            if name == "object_pvs_clear" or data == 0xFFFFFFFF or index >= MAX_OBJECTS: self.event("object", 0, OBJECT_PVS_CLEAR)
            else: self.event("object", index, OBJECT_PVS_SET)
        elif name == "switch_bsp":
            # hs.c:15105 scenario_switch_structure_bsp_evaluate -> scenario.c:1056 scenario_switch_structure_bsp(index): loads the structure BSP `index`, and does nothing for the
            # BSP that is loaded (:1060 `index != global_structure_bsp_index`). The runtime acks a CAMP_BSP of the loaded BSP at once (campaign.c CAMP_OP_EVENT). a50 only
            # (mission_area5 switch_bsp 1, ini_prison_cleanup / ini_post_rescue switch_bsp 3); a10 and a30 have no call.
            self.event("bsp", self.constant(args[0]))
        else:
            # Explicitly enumerated substitutions. New gameplay operations fail closed.
            optional = {
                        "sound_impulse_start", "sound_looping_start", "sound_looping_stop",
                        "objects_predict",
                        "cinematic_skip_stop", "print", "vehicle_load_magic",
                        # J1 (a50), console and loading hints with no gameplay effect: hs.c "cls" (terminal_clear_evaluate, clears console text), "inspect" (hs_evaluate_inspect,
                        # prints a value for debugging), "object_type_predict" (object_definition_predict_evaluate, loads the textures of an object about to come on screen)
                        "cls", "inspect", "object_type_predict",
                        # d40 (mission, cutscene_insertion, x70_bridge): hs.c:14292 / :14283 breakable_surfaces_reset / _enable -> physics/breakable_surfaces.c:153-168 (globals->enabled; reset = initialize_for_new_map).
                        # d40 mission calls reset then enable false: no glass breaks in the level. The port has no break at all (bipmove.c breakable_flags is never set, every breakable surface stays solid), so
                        # the level state is the same as OpenCE's with nothing to compile; x70_bridge enable true runs in a baked scene (no damage). cinematic_table.py already ruled both DEPARTURE.
                        "breakable_surfaces_reset", "breakable_surfaces_enable"}
            if name in optional or (name == "ai_berserk" and self.strict):
                self.note(datum, "Omitted staging/presentation; simplified combat AI and preplaced world used")
            elif name in self.statics and name in self.roots:
                self.inline_static(name, datum)   # any other static script (spec D1): its body runs in the caller's thread
            else:
                raise ValueError(f"{self.owner}: unsupported REQUIRED action {name} at {datum}")

    def conversation_body(self, conversation_index, conversation, datum, begun=False):
        """ai_conversation's lines (ai_communication.c), inline at the call site or (F103b, datum None) as a polled conversation's own track; begun: a non-blocking one, its call site began it."""
        if conversation_index >= MAX_CONVERSATIONS: raise ValueError(f"{self.owner}: conversation {conversation_index} beyond the status table")
        if not begun: self.event("conversation",conversation_index,0)   # begin: the level says whether its participants exist (status 1 or 5)
        stopped=[]
        start=len(self.pred);self.token("conv_status",conversation_index);self.token("const",value=5);self.token("!=")
        unable=self.emit("branch",start,3)
        # ai_communication.c:4155-4172: with `keep trying to play` and a trigger distance the conversation cannot begin while the nearest participant is farther from the player (it
        # keeps trying: no line is spoken meanwhile). The level holds the conversation (CAMP_P_CONV_HOLD); the wait never hangs (CONVERSATION_BEGIN_TIMEOUT).
        if int(conversation.get("flags", 0)) & CONVERSATION_KEEP_TRYING and float(conversation.get("trigger distance", 0.0)) > 0.0:
            start=len(self.pred);self.token("conv_hold",conversation_index);self.token("not")
            self.emit("wait",start,2+self.conv_stop_tokens(conversation_index,begun),CONVERSATION_WAIT_PERIOD,value=CONVERSATION_BEGIN_TIMEOUT)
        line_slot = self.conv_lines.get(conversation_index)
        for line_number, line in enumerate(conversation["lines"]):
            if begun and self.conv_stoppable(conversation_index):   # ai_conversation_stop (status 6) ends it before this line
                start=len(self.pred);self.token("conv_status",conversation_index);self.token("const",value=1);self.token("=")
                stopped.append(self.emit("branch",start,3))
            if line_slot is not None: self.set_constant(line_slot, float(line_number))
            participant=int(line.get("participant", -1))
            # ai_communication.c:5337-5375: a line flagged wait_until_speaker_nearby (bit 4) / wait_until_everyone_nearby (bit 5) waits while a participant is still running to the player
            # (action_converse) and not in range; the level reports it through CAMP_P_CONV_HOLD, the wait has a hard timeout (CONVERSATION_LINE_TIMEOUT)
            gate=2 if int(line.get("flags", 0)) & 32 else 1 if int(line.get("flags", 0)) & 16 else 0
            if gate and float(conversation.get("run to player dist", 0.0)) > 0.0:
                self.emit("event",EVENT["conversation"],conversation_index,2,float(gate+16*max(participant,0)))
                start=len(self.pred);self.token("conv_hold",conversation_index+MAX_CONVERSATIONS);self.token("not")   # the line bits are the second half of the hold table
                self.emit("wait",start,2+self.conv_stop_tokens(conversation_index,begun),CONVERSATION_WAIT_PERIOD,value=CONVERSATION_LINE_TIMEOUT)
            for sound, branch in self.line_variants(conversation, conversation_index, line, participant):
                duration=self.script_sound_ticks(sound, f"{self.owner}: missing source duration for conversation sound {sound}")
                # the speaker (ai_communication.c ~5360-5445, unit_dialogue.c:1032): the line comes from the head of a unit of its participant's encounter, class scripted_dialog_other
                # (3 .. 20 wu); aux 0x10000 | conversation << 8 | participant tells the level (a line with no participant stays unspatialized)
                speaker=(0x10000 | conversation_index << 8 | participant) if 0 <= participant < 256 and conversation_index < 256 else 0
                self.event("dialogue",sound,speaker,1.0)
                # OpenCE advances after the sound finishes, then counts the
                # line delay. The port has no actor speech state, so use the
                # snd! longest-permutation script timer already tracked by
                # campaign_ack for this tag.
                start=len(self.pred)
                self.token("sound_time",sound,duration)
                self.token("not")
                self.emit("wait",start,2+self.conv_stop_tokens(conversation_index,begun),value=-1)
                if branch is not None:
                    self.code[branch][3]=len(self.code)   # the other variants skip this one
            delay=line["line delay time"]
            if delay>0 and begun and self.conv_stoppable(conversation_index):   # the delay, a stop ends it (a wake of a restart must not find this track asleep in the old conversation)
                start=len(self.pred);self.token("conv_status",conversation_index);self.token("const",value=1);self.token("!=")
                self.emit("wait",start,3,2,value=delay)
            elif delay>0:
                start=len(self.pred);self.token("const",value=delay*30)
                self.emit("delay",start,1)
            if int(line.get("flags", 0)) & CONVERSATION_LINE_TOLD and not getattr(self.map, "INLINE_CONVERSATIONS", False):
                # #362: ai_communication.c:5488-5505, after the delay the line holds until the conversation is told to advance (no timeout: with no advance it holds for good, as OpenCE);
                # the hold clears the flag as it begins. a10 (INLINE_CONVERSATIONS, DEPARTURE) keeps its lines running on: a hold there would stop the thread that started it.
                slot = self.conv_told_slot(conversation_index)
                if slot is not None: self.set_constant(slot, 0.0)
                start=len(self.pred)
                if slot is not None: self.token("global", slot)
                else: self.token("const", value=0.0)
                self.emit("wait",start,1+self.conv_stop_tokens(conversation_index,begun),value=-1)
        self.code[unable][3]=len(self.code)
        for at in stopped: self.code[at][3]=len(self.code)
        if line_slot is not None: self.set_constant(line_slot, 999.0)
        self.event("conversation",conversation_index,1)
        if datum is not None: self.note(datum,"Conversation lines pick the participant's variant (line_variants) and use source sound timers and post-line delay; it is unable to begin without its required participants; actor speech interrupts and the run to the player are omitted")

    def polled_conversations(self):
        """F103b: the conversations some statement reads with ai_conversation_line (their lines run in their own track, non-blocking)."""
        if self._polled is None:
            self._polled = set()
            for node in self.nodes.values():   # the function name node; its next is the conversation argument
                if node.get("text") == "ai_conversation_line" and node.get("next") in self.nodes: self._polled.add(self.nodes[node["next"]]["data"] & 0xffff)
        return self._polled

    def nonblocking_conversations(self):
        """Item 7: a conversation with a call site some statement runs after in the same thread gets its own dormant track, all its sites non-blocking. A next statement that is only a wait on
        the conversation's own status or line (waits_only_on) times the same either way, as does the last statement of a thread: those stay inline. A map with INLINE_CONVERSATIONS keeps all inline (a10: approved timing, DEPARTURE row)."""
        if self._nonblocking is None:
            self._nonblocking = set()
            if not getattr(self.map, "INLINE_CONVERSATIONS", False):
                parents = {}
                for datum, node in self.nodes.items():
                    if node["flags"] & 1 or node.get("child") not in self.nodes: continue
                    arg = self.nodes[node["child"]]["next"]
                    while arg in self.nodes:
                        parents[arg] = datum
                        arg = self.nodes[arg]["next"]
                tops = {e["root"]: e["name"] for e in self.roots.values()}
                kinds = {s["name"]: s["script type"] for s in self.inv["scripts"]}
                for datum, node in self.nodes.items():
                    if node["flags"] & 1 or node.get("child") not in self.nodes or self.nodes[node["child"]].get("text") != "ai_conversation": continue
                    k = self.nodes[self.nodes[node["child"]]["next"]]["data"] & 0xffff
                    if k in self.polled_conversations(): continue
                    after, at, shuffled = None, datum, False
                    while after is None and at in parents:   # up through begin and if: the then and else of an if do not follow each other
                        name, siblings, _ = self.parse(parents[at])
                        if name == "begin_random" and len(siblings) > 1: shuffled = True; break   # run in random order: any of them can follow
                        if name == "begin" and self.nodes[at]["next"] in self.nodes: after = self.nodes[at]["next"]
                        elif name in ("begin", "begin_random", "if", "cond"): at = parents[at]
                        else: break
                    if shuffled: self._nonblocking.add(k)
                    elif after is None:
                        if at in parents or at not in tops: continue
                        if kinds.get(tops[at]) not in ("static", "continuous", "stub"): continue   # the last statement of its thread (a static returns to its caller; a continuous runs again)
                        self._nonblocking.add(k)
                    elif not self.waits_only_on(after, k): self._nonblocking.add(k)
        return self._nonblocking

    def waits_only_on(self, datum, k):
        """Whether the statement is a sleep_until with no timeout whose whole condition is one compare of conversation k's status or line against a constant: any other exit of a wait
        (an `or`, a timeout) must stay live while the conversation plays, as OpenCE's."""
        name, args, _ = self.parse(datum)
        if name != "sleep_until" or not args or len(args) > 2: return False
        test, operands, _ = self.parse(args[0])
        if test not in ("<", "<=", ">", ">=", "=", "!=") or len(operands) != 2: return False
        kinds = [self.parse(x) for x in operands]
        reads = [x for x in kinds if x[0] in ("ai_conversation_status", "ai_conversation_line") and x[1] and self.nodes[x[1][0]]["data"] & 0xffff == k]
        return len(reads) == 1 and any(x[0] is None for x in kinds)

    def conv_stoppable(self, k):
        """Whether some ai_conversation_stop names conversation k: only those pay for the status tests."""
        if self._stoppable is None:
            self._stoppable = {self.nodes[node["next"]]["data"] & 0xffff for node in self.nodes.values() if node.get("text") == "ai_conversation_stop" and node.get("next") in self.nodes}
        return k in self._stoppable

    def script_sfx_loop(self, lsnd):
        """#363: the sfx_loops row of an lsnd the map module keeps resident for its scripts (SCRIPT_SFX_LOOPS, lower case names), else None."""
        row = self.sfx_loop_rows.get(lsnd)
        names = {n.lower() for n in getattr(self.map, "SCRIPT_SFX_LOOPS", ())}
        return row if row is not None and row[0] in names else None

    def conv_advanced(self, k):
        """#362: whether some ai_conversation_advance names conversation k."""
        if self._advanced is None:
            self._advanced = {self.nodes[node["next"]]["data"] & 0xffff for node in self.nodes.values() if node.get("text") == "ai_conversation_advance" and node.get("next") in self.nodes}
        return k in self._advanced

    def conv_told_slot(self, k):
        """#362: the scratch global of conversation k's told-to-advance, None when nothing advances it or none of its lines waits (or a10's inline conversations)."""
        conversations = self.inv.get("ai conversations", [])
        if getattr(self.map, "INLINE_CONVERSATIONS", False) or not self.conv_advanced(k) or k >= len(conversations): return None
        if not any(int(line.get("flags", 0)) & CONVERSATION_LINE_TOLD for line in conversations[k]["lines"]): return None
        if k not in self.conv_told:
            if self.conv_told or self.global_count > TOLD_TEMP: raise ValueError(f"{self.owner}: no scratch global left for the told-to-advance of conversation {k}")
            self.conv_told[k] = TOLD_TEMP
        return self.conv_told[k]

    def conv_stop_tokens(self, k, begun):
        """A non-blocking conversation's wait also ends on ai_conversation_stop (status 6): the tokens added to the wait being built."""
        if not begun or not self.conv_stoppable(k): return 0
        self.token("conv_status",k);self.token("const",value=1);self.token("!=");self.token("or")
        return 4

    def conversation_compiles(self, k):
        """Raises what the conversation's track would raise, at the call site that can still roll back. Emits nothing."""
        code_len, pred_len, audit_len = len(self.code), len(self.pred), len(self.audit)
        try: self.conversation_body(k, self.inv["ai conversations"][k], None, begun=True)
        finally:
            del self.code[code_len:]
            del self.pred[pred_len:]
            del self.audit[audit_len:]

    def conv_line_slot(self, k):
        if k not in self.conv_lines:
            if len(self.conv_lines) >= 4 or self.global_count > CONV_LINE_TEMP: raise ValueError(f"{self.owner}: no scratch global left for the line of conversation {k}")
            self.conv_lines[k] = CONV_LINE_TEMP + len(self.conv_lines)
        return self.conv_lines[k]

    def conversation_track(self, k):
        """F103b: the body of a polled conversation, compiled as the ai_conversation statement always was, in its own dormant track. A non-blocking one (item 7) sleeps again at its end and
        starts over at its next wake: OpenCE starts a finished conversation again, and a wake finds a track past its END finished (hs_wake, campaign.c CAMP_WAKE)."""
        begun = k in self.nonblocking_conversations()
        self.conversation_body(k, self.inv["ai conversations"][k], None, begun=begun)
        if begun:
            # a call site between the finish and the park sees 6, begins it again and its wake finds this track awake (lost, hs_wake): status 1 here means start over. The test and the park's
            # event are one step of this track, nothing runs between them.
            start=len(self.pred);self.token("conv_status",k);self.token("const",value=1);self.token("!=")
            self.emit("branch",start,3,self.track_start)
            self.park_patches.append((self.event("wake", NONE, 1), f"conversation:{k}"))
            self.emit("jump", self.track_start)

    def track(self, name, gate, body, loop=None):
        self.owner = name
        start = len(self.code)
        self.track_start = start
        body()
        if loop is None:   # a continuous script runs again as soon as it ends (hs_runtime.c), one tick later at the earliest
            loop = any(s["name"] == name and s["script type"] == "continuous" for s in self.inv["scripts"])
        if loop:
            pred = len(self.pred); self.token("const", value=1)
            self.emit("delay", pred, 1)
            self.emit("jump", start)
        self.emit("end")
        self.tracks.append((start, len(self.code)-start, gate, name))

    def set_constant(self, global_id, value):
        start = len(self.pred); self.token("const", value=value)
        self.emit("set", global_id, start, 1)

    def set_expression(self, global_id, datum):
        start, length = self.expr_range(datum)
        self.emit("set", global_id, start, length)

    def wait_volume(self, name):
        start = len(self.pred); self.token("volume", self.volumes[name])
        self.emit("wait", start, 1, value=-1)

    def build(self, start_point):
        """The map's hand-built tracks (a10: opening and bridge), then its threads, then the dormant scripts they wake."""
        startup = getattr(self.map, "startup_tracks", None)
        if startup:
            startup(self, sys.modules[__name__], start_point)
        for name, gate in self.threads:
            self.track(name, gate, lambda name=name: self.statement(self.roots[name]["root"]))
        done = 0
        while done < len(self.dormant_names):   # woken scripts may wake more
            name = self.dormant_names[done]
            done += 1
            if name.startswith("conversation:"):   # F103b: a polled conversation's own track (conversation_track)
                self.track(name, TRACK_DORMANT, lambda name=name: self.conversation_track(int(name.split(":")[1])), loop=False)
            else:
                self.track(name, TRACK_DORMANT, lambda name=name: self.statement(self.roots[name]["root"]), loop=False)
        index = {track[3]: i for i, track in enumerate(self.tracks)}
        for at, script in self.wake_patches:
            self.code[at][2] = index[script]
        for at, script in self.park_patches:   # a target with no track (a dormant script nothing wakes) is not running: the park is a no-op jump
            if script in index: self.code[at][2] = index[script]
            else: self.code[at] = [OPS["jump"], at + 1, 0, 0, 0.0]
        if len(self.tracks) > MAX_TRACKS:
            if self.strict:
                raise ValueError("too many campaign tracks")
            self.track_overflow = len(self.tracks) - MAX_TRACKS   # dry runs report it
    def shared_tables(self):
        """The code and predicate rows the package holds. The offset of the conversation tracks: an expression whose tokens another one already holds points at those (12 B a token; an
        expression is only ever read start .. start + count). a10 keeps its tables as they are (frozen output)."""
        if getattr(self.map, "INLINE_CONVERSATIONS", False): return self.code, self.pred
        fields = {OPS["wait"]: (1, 2), OPS["delay"]: (1, 2), OPS["branch"]: (1, 2), OPS["switch"]: (1, 2), OPS["set"]: (2, 3)}
        row = lambda t: (t[0], t[1], isinstance(t[2], Dur), float(t[2]))
        code = [list(i) for i in self.code]
        spans = [(code[i][f[1]], code[i][f[0]], i, f) for i in range(len(code)) for f in [fields.get(code[i][0])] if f]
        spans += [((int(self.pred[code[i][1]][2]) + 2) // 2, code[i][3], i, (3,)) for i in range(len(code)) if code[i][0] == OPS["switch"]]   # a switch's table (#359)
        spans.sort(key=lambda s: (-s[0], s[1]))
        pool, slices = [], {}
        for count, start, i, f in spans:
            key = tuple(row(t) for t in self.pred[start:start + count])
            if key not in slices:
                at = len(pool)
                pool.extend(self.pred[start:start + count])
                for x in range(count):
                    for y in range(x + 1, count + 1): slices.setdefault(key[x:y], at + x)
            code[i][f[0]] = slices[key]
        return code, pool


SPAWN_FLAG_DISABLED = 1   # src/campaign.h CAMPAIGN_SPAWN_DISABLED
SPAWN_LOD_SHIFT = 1       # src/campaign.h CAMPAIGN_SPAWN_LOD_SHIFT: flags bits 1-2 the editor's LOD (0 auto, 1 high, 2 low)
SPAWN_SKIP_SHIFT = 3      # src/campaign.h CAMPAIGN_SPAWN_SKIP_SHIFT: flags bits 3-6, bit 3 + d: the row is not placed on difficulty d (squad_difficulty_counts)
SPAWN_ROW = "<9I4fI24fI"  # the spawn row the converter builds and read_package returns (DCAM 2-6 on disc): ... waypoint count, 8 x 3 waypoint floats, flags u32 last
SPAWN_PACKED = "<9I4fHHI"  # DCAM 7 on disc (src/campaign.h campaign_spawn_t, 60 bytes): ... u16 waypoint_first, u16 waypoint_count into the waypoint table, flags
WAYPOINT_ROW = "<3f"       # DCAM 7: the waypoint table after the groups (header reserved[1] = its point count), the rows' waypoints in row order
HEADER = "<4s15I"
VERSION = 7   # 3: header word 13 = flags (FLAG_A10_STAGES), BSP indices up to 15; 4: machine rows (DOOR_ROW), group table (reserved[0] = count);
              # 5: CAMP_WAKE and dormant tracks (TRACK_DORMANT in the track gate), 160 tracks, 64 conversations (same row layouts as 4)
              # 6: 192 tracks, spawn faction 5 (GP_UNUSED6), AI_OP_SET_BLIND / AI_OP_SET_DEAF (same row layouts as 5)
              # 7: the spawn row without its 8 x 3 waypoint block (156 -> 60 bytes): first / count into a waypoint table after the groups (reserved[1] = points);
              #    nearly every row has none (c40 758 of 781), so the package and the heap lose ~96 bytes per row
CONVERSATION_KEEP_TRYING = 64      # _ai_conversation_keep_trying_to_play_bit 6 (ai_communication.c:596)
CONVERSATION_BEGIN_TIMEOUT = 45.0  # seconds: a begin held by the trigger distance proceeds after this (OpenCE keeps trying for ever; a thread must never hang)
CONVERSATION_LINE_TIMEOUT = 20.0   # seconds: a line held by a participant still running to the player speaks after this
CONVERSATION_WAIT_PERIOD = 10      # ticks between the evaluations of those waits
MAX_OBJECTS = 640    # src/campaign.h CAMPAIGN_MAX_OBJECTS
MAX_GROUPS = 32      # src/campaign.h CAMPAIGN_MAX_GROUPS
# src/campaign.h campaign_door_t, 128 bytes. Field order:
#   object_name, model_tag, bsp, flags, pos[3], yaw, radius, height, position, power        (4I8f, the v1-3 row, 48 B)
#   type, machine_flags, device_flags, tag_flags, power_group, position_group               (6I)
#   v_pow, a_pow, v_pos, a_pos, v_dep, a_dep, delay_ticks                                   (7f)
#   door_open_ticks                                                                         (I)
#   bound_offset[3], bound_radius, activation_radius                                        (5f)
#   graph_tag                                                                               (I)
DOOR_ROW = "<4I8f6I7fI5fI"
GROUP_ROW = "<32sfI"    # src/campaign.h campaign_group_t, 40 bytes: name, initial value, flags (bit0 can change only once)
MACHINE_TYPES = {"door": 0, "platform": 1, "gear": 2}
CONTROL_TYPE = 3   # a control placement's row in the machine table (src/devices.c: a device with groups, no machine behaviour)
CONTROL_ROW = "<IIHHfIii3f"   # campaign/controls.bin 'DCCT' rows, 40 bytes (src/devices.h device_control_t): object name, model tag, type, triggers_when,
                               # call value, placement control flags, custom name index (-1 none), icon text index, position
CONTROL_TYPES = ("toggle switch", "on button", "off button", "call button")   # OpenCE _control_definition.type
CONTROL_TRIGGERS = ("touched by player", "destroyed")                         # OpenCE _control_definition.triggers_when
FLAG_A10_STAGES = 1   # src/campaign.h CAMPAIGN_FLAG_A10_STAGES
MAX_BSPS = 16
SECTION_ROWS = ("<32s15f", "<3I", "<32s5fI", SPAWN_ROW, DOOR_ROW, "<3I32s", "<4If", "<2If", "<f")
SECTION_ROWS_V7 = ("<32s15f", "<3I", "<32s5fI", SPAWN_PACKED, DOOR_ROW, "<3I32s", "<4If", "<2If", "<f")   # what a written package holds (read_package's v7 rows)
SECTION_NAMES = ("volumes", "switches", "points", "spawns", "doors", "tracks", "instructions", "predicates", "globals")


def pack_spawns(rows):
    """SPAWN_ROW rows (bytes) -> (SPAWN_PACKED rows, the waypoint table bytes, its point count): each row's waypoints go to the table in row order."""
    packed, table = [], []
    for row in rows:
        r = struct.unpack(SPAWN_ROW, row)
        count = r[13]
        if not 0 <= count <= 8:
            raise ValueError(f"spawn {r[0]}: {count} waypoints (8 at most)")
        if len(table) + count > 65535:
            raise ValueError("the waypoint table is past 65535 points")
        packed.append(struct.pack(SPAWN_PACKED, *r[:13], len(table) if count else 0, count, r[38]))
        table += [r[14 + 3 * k: 17 + 3 * k] for k in range(count)]
    return packed, b"".join(struct.pack(WAYPOINT_ROW, *point) for point in table), len(table)


def pack_package(parts, groups, flags, layout=None):
    """DCAM VERSION file bytes: the nine sections (parts[3] in SPAWN_ROW, packed here), the groups, the waypoint table; the header counts and hash."""
    parts = list(parts)
    parts[3], waypoints, points = pack_spawns(parts[3])
    body = b"".join(row for section in parts for row in section) + b"".join(groups) + waypoints
    package = struct.pack(HEADER, b"DCAM", VERSION, 64 + len(body), fnv1a(body), *[len(section) for section in parts], flags, len(groups), points) + body
    if layout is None:
        return package
    return package + layout_trailer(package, layout)


def neutral_rows(fmt, rows):
    """Rows of a section packed with every Dur (a sound's length) as 0."""
    return [struct.pack(fmt, *[0.0 if isinstance(x, Dur) else x for x in row]) for row in rows]


def layout_trailer(package, neutral):
    """The four bytes after a package (src/campaign.c campaign_load reads them as the save's key, campaign_t.package_id): the hash of the package with the sections in `neutral`
    ({section index: packed rows}) swapped for their duration-free packing. Everything else is in it: the counts, the flags, every volume, point, spawn (faction, variant, vehicle,
    position), door, track, instruction opcode and operand, predicate, global, group and waypoint. A save indexes spawns, tracks, thread positions, doors, objects, globals and
    conversations, so a change to any of those changes the key and an old save is refused; a re-encoded sound only changes a Dur, which the key does not see."""
    magic, version, size, digest, *rest = struct.unpack_from(HEADER, package, 0)
    counts = rest[:9]
    offset, sections = 64, []
    for fmt, count in zip(SECTION_ROWS_V7, counts):
        width = struct.calcsize(fmt)
        sections.append(package[offset:offset + count * width])
        offset += count * width
    for index, rows in neutral.items():
        sections[index] = b"".join(rows)
    key = struct.pack("<12I", *rest[:12]) + b"".join(sections) + package[offset:]
    return struct.pack("<I", fnv1a(key))


def read_package(path):
    """Parse a DCAM package back into dicts of tuples (the editor's gameplay view reads the Dreamcast file, not a second
    interpretation). Versions 1-7 load (5 and 6 change no row, only the meaning of a track's gate bit 8, the event enum, the track cap and the faction range): a v1 spawn gets flags 0; a door row before v4 is the 12 leading fields only; `groups`
    (v4: reserved[0] rows after the globals) is empty before v4. A v7 spawn row (SPAWN_PACKED) comes back as the SPAWN_ROW tuple, its waypoints read from the table."""
    data = Path(path).read_bytes()
    magic, version, size, digest, *rest = struct.unpack_from(HEADER, data, 0)
    if magic != b"DCAM" or version not in (1, 2, 3, 4, 5, 6, 7):
        raise ValueError(f"not a DCAM v1-v7 package: {path}")
    if len(data) == size + 4:   # the layout trailer (layout_trailer)
        data = data[:size]
    if size != len(data) or fnv1a(data[64:]) != digest:
        raise ValueError(f"DCAM package size/hash mismatch: {path}")
    counts = rest[:9]
    rows = list(SECTION_ROWS)
    if version == 1:
        rows[3] = "<9I4fI24f"
    if version < 4:
        rows[4] = "<4I8f"
    if version >= 7:
        rows[3] = SPAWN_PACKED
    out, offset = {}, 64
    for name, fmt, count in zip(SECTION_NAMES, rows, counts):
        s = struct.Struct(fmt)
        out[name] = [s.unpack_from(data, offset + i * s.size) for i in range(count)]
        offset += count * s.size
    group_count = rest[10] if version >= 4 else 0
    s = struct.Struct(GROUP_ROW)
    out["groups"] = [s.unpack_from(data, offset + i * s.size) for i in range(group_count)]
    if version >= 7:
        offset += group_count * s.size
        w = struct.Struct(WAYPOINT_ROW)
        table = [w.unpack_from(data, offset + i * w.size) for i in range(rest[11])]
        out["spawns"] = [(*r[:13], r[14], *[x for k in range(r[14]) for x in table[r[13] + k]], *([0.0] * (24 - 3 * r[14])), r[15]) for r in out["spawns"]]
    out["version"] = version
    out["flags"] = rest[9] if version >= 3 else FLAG_A10_STAGES
    return out


def disabled_spawn_ids(profile):
    """Spawn ids a dce-map-editor profile marks disabled (schema 3 `spawns` rows)."""
    if not profile:
        return set()
    return {int(r["id"]) for r in profile.get("spawns", []) if isinstance(r, dict) and r.get("disabled") and isinstance(r.get("id"), int)}


def spawn_lod_overrides(profile):
    """{spawn id: LOD code (1 high, 2 low)} the dce-map-editor profile pins (schema 3 `spawns` rows with `lod`)."""
    if not profile:
        return {}
    import cutscene_profiles as cp   # main() imports it the same way (no module-level dependency)
    out = {}
    for r in profile.get("spawns", []):
        if isinstance(r, dict) and isinstance(r.get("id"), int):
            code = cp.lod_code(r)
            if code:
                out[int(r["id"])] = code
    return out


def spawn_model_overrides(profile):
    """{spawn id: model tag} the dce-map-editor profile draws with another model (schema 3 `spawns` rows)."""
    if not profile:
        return {}
    return {int(r["id"]): int(r["model_tag"]) for r in profile.get("spawns", [])
            if isinstance(r, dict) and isinstance(r.get("id"), int) and r.get("model_tag") is not None}


def spawn_offsets(profile):
    """{spawn id: (dx, dy, dz) wu} the dce-map-editor profile moves an AI spawn by (schema 3 `spawns` rows with `offset`, #320 D2; cutscene_profiles.row_offset, at most OFFSET_MAX per axis)."""
    if not profile:
        return {}
    import cutscene_profiles as cp
    out = {}
    for r in profile.get("spawns", []):
        if isinstance(r, dict) and isinstance(r.get("id"), int):
            off = cp.row_offset(r)[0]
            if any(off):
                out[int(r["id"])] = tuple(float(v) for v in off)
    return out


def apply_spawn_offsets(spawns, manifest, offsets):
    """Move the spawn rows (SPAWN_ROW bytes, in id order) by `offsets` {id: (dx, dy, dz)}: ONLY the starting position gets the shift. The waypoints stay: the row's 8 waypoints and the starting
    location's command list (ai.bin, shared by other spawns, started by ai.c) are the same go-to points and the list keeps the scenario's, so the moved actor starts elsewhere and walks the
    ORIGINAL route (Senior, src check). The facing, BSP, flags and every other field stay. The manifest entry records {"offset": [...]} so the editor can recover the scenario position from the baked package. An id past the rows is ignored
    (the editor's staleness check names it). Returns the number of rows moved. DEPARTURE (authoring tool): OpenCE places the actor at the scenario's starting location
    (ai/encounters.c encounter_get_actor_starting_location); the row is the port's copy of that location, so the shift is a bake-time edit and the runtime reads the row as it always did."""
    moved = 0
    for sid, off in offsets.items():
        if not 0 <= sid < len(spawns):
            continue
        r = list(struct.unpack(SPAWN_ROW, spawns[sid]))
        for k in range(3):
            r[9 + k] += off[k]
        spawns[sid] = struct.pack(SPAWN_ROW, *r)
        manifest[sid]["offset"] = [round(v, 3) for v in off]
        moved += 1
    return moved


def group_rows(inv):
    """Scenario device groups, index = scenario index (runtime group i == scenario group i, devices.c create_initial_device_groups)."""
    groups = inv["device groups"]
    if len(groups) > MAX_GROUPS:
        raise ValueError(f"{len(groups)} device groups (max {MAX_GROUPS})")
    return [struct.pack(GROUP_ROW, name32(g["name"]), min(max(g["initial value"], 0.0), 1.0), g["flags"] & 1) for g in groups]


def machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats):
    """One DCAM v4 machine row. Initial state follows OpenCE device_add_scenario_information: a grouped device takes its
    group's initial value, the placement flags (bit0 initially open, bit1 initially off) only decide an ungrouped device."""
    groups = inv["device groups"]
    node = pack.node(obj)
    model = pack.dep(node, "model")
    kind = node["machine type"]
    if kind not in MACHINE_TYPES:
        raise ValueError(f"{pack.tags[obj].path}: unknown machine type {kind!r}")
    pg, ng = placement["power group"], placement["position group"]
    pg = pg if 0 <= pg < len(groups) else NONE
    ng = ng if 0 <= ng < len(groups) else NONE
    dflags, mflags = placement["device flags"] & 0xff, placement["machine flags"] & 0xff
    position = groups[ng]["initial value"] if ng != NONE else (1.0 if dflags & 1 else 0.0)
    power = groups[pg]["initial value"] if pg != NONE else (0.0 if dflags & 2 else 1.0)
    position, power = min(max(position, 0.0), 1.0), min(max(power, 0.0), 1.0)
    graph = pack.dep(node, "animation graph")
    radius = node["bounding radius"]
    if not radius > 0:
        raise ValueError(f"{pack.tags[obj].path}: bounding radius {radius}")
    off = node["bounding offset"]
    flags = int(is_door) | (0 if mflags & 1 else 2) | dflags << 8 | mflags << 16
    stats["types"][kind] = stats["types"].get(kind, 0) + 1
    row = device_fx_row(pack, node, name_index, DEVFX_KEYS, obj)
    stats["devfx"].append(row)
    if row: stats.setdefault("devfx_bsp", []).append((name_index, 0xFFFFFFFF if bsp == NONE or not 0 <= bsp < 32 else 1 << bsp))
    if graph == NONE:
        stats["no_graph"] += 1
    if bsp == NONE:
        stats["no_bsp"] += 1
    return struct.pack(DOOR_ROW, name_index, model, bsp, flags, *placement["position"], placement["rotation"][0],
                       0.6, 1.8, position, power,
                       MACHINE_TYPES[kind], mflags, dflags, (int(node["device flags"]) & 0xff) | (int(node.get("machine flags", 0)) & 0xff) << 8, pg, ng,   # tag_flags: the tag's device flags, then its machine flags (bit 2 = is elevator)
                       node["inverse power transition time"], node["inverse power acceleration time"],
                       node["inverse position transition time"], node["inverse position acceleration time"],
                       node["inverse depowered position transition time"], node["inverse depowered position acceleration time"],
                       node["delay time ticks"], int(node["door open time ticks"]),
                       *off, radius, node["automatic activation radius"], graph)


def machine_collides(module, path):
    """A machine whose OpenCE collision model (coll tag) is baked into doorcoll.pak and added as boxes: every `\\doors\\` machine (a10's blast doors, gates), every machine whose
    tag name contains "door" (a50's small and prison doors, b40's outer doors: before 2026-10-29 only the folder counted and those maps had NO door collision), every machine
    whose tag name contains "lift" or "elevator" (hardware boot report 2026-10-29: she fell through every lift/elevator platform on every map she rode one on, because a lift is
    not a door and had no collider at all: b40/c40's b40_lift1600 / b40_lift4800, c10's lift / falling lift, d40's elevator), plus the ones a map module lists in
    COLLIDING_MACHINES (a30's torpedo_bridge). OpenCE collides every machine; the rest of a10's (lights, displays, the lifepod device) stay without collision on purpose
    (docs/archive/campaign/CAMPAIGN_RUNTIME.md Devices item 8), which keeps a10's package unchanged."""
    path = path.lower()
    if path in tuple(p.lower() for p in getattr(module, "NOT_COLLIDING_MACHINES", ())): return False   # a map module's Dreamcast departure (c20's door_mainshaft)
    last = path.rsplit("\\", 1)[-1]   # a50, d20, b40, c10 ... keep their doors outside a \\doors\\ folder (small door, prison door, b40_outerdoor, door_small_bashed): a door by its tag name collides too
    return ("\\doors\\" in path or "door" in last or "lift" in last or "elevator" in last or
            path in tuple(p.lower() for p in getattr(module, "COLLIDING_MACHINES", ())))


def machine_tag_collides(pack, module, machine_tag):
    """machine_collides over the machine TAG's data. OpenCE collides every machine that has a collision model (objects.c collision_model, bipeds.c biped_fix_position): the nodes of the coll
    tag are posed by the device animation, so a door, a lift, the c10 energy bridge (its deck slabs slide together as the position goes to 1: the walkway) and c20's platforms are all the
    same thing. The name rules of machine_collides stay (a10, whose module is STRICT, and the Alpha maps, `module` None, keep exactly them: their packages are frozen); for every other map a machine whose tag has a
    model and a collision model gets a collider unless the map module lists it in NOT_COLLIDING_MACHINES (a Dreamcast departure, c20's door_mainshaft) or it is a cinematic effect
    (cinematics\\effects: a light or a flash, not an object). The tag audit of 2026-10-30: docs/archive/campaign/CAMPAIGN_RUNTIME.md "Machine collision audit"."""
    path = pack.tags[machine_tag].path
    if machine_collides(module, path):
        return True
    if module is None or getattr(module, "STRICT", False):   # an Alpha map, or a10 (STRICT): frozen packages
        return False
    low = path.lower()
    if low.startswith("cinematics\\") or low in tuple(p.lower() for p in getattr(module, "NOT_COLLIDING_MACHINES", ())):
        return False
    node = pack.node(machine_tag)
    return pack.dep(node, "collision model") != NONE and pack.dep(node, "model") != NONE


PROFILE_ROW = "<IhhIhhBBH"   # primary weapon tag, loaded, reserved, secondary weapon tag, loaded, reserved, frag, plasma, pad: 20 bytes
MAX_PROFILES = 8


def profile_blob(inv):
    """campaign/profiles.bin ('DCPF' | count u32 | count x PROFILE_ROW): the scenario's starting profiles, so a script's player_add_equipment (players.c:4694) gives the profile it names
    (c20 easy_start: shotgun 12/48, pistol 12/60, 4 frags; a10 bridge0_profile) and not a fixed pistol. The health / shield modifiers are not carried: 1.0 in the player profiles; a10's bridge profiles are 0.0 (a no-reset call adds 0, so nothing changes), c20 easy_start resets with 1.0."""
    rows = []
    for p in inv.get("player starting profile", [])[:MAX_PROFILES]:
        tag = lambda w: w["tag_index"] if w and w.get("tag_index") not in (None, NONE) else NONE
        rows.append(struct.pack(PROFILE_ROW, tag(p["primary weapon"]), p["primary rounds loaded"], p["primary rounds reserved"],
                                tag(p["secondary weapon"]), p["secondary rounds loaded"], p["secondary rounds reserved"],
                                min(p["starting fragmentation grenade count"], 255), min(p["starting plasma grenade count"], 255), 0))
    return b"DCPF" + struct.pack("<I", len(rows)) + b"".join(rows)


def write_profiles(source, blob):
    (source / "profiles.bin").write_bytes(blob)


def write_devfx(source, blob):
    """devfx.bin beside the package (the sounds of the devices, DCDX); a map without any keeps no (stale) file."""
    target = source / "devfx.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def write_blips(source, blob):
    """blips.bin beside the package (the unit blip sizes, DCBL); a map whose units are all medium keeps no (stale) file."""
    target = source / "blips.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def write_controls(source, blob):
    """controls.bin beside the package; a map without controls keeps no (stale) file."""
    target = source / "controls.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def control_rows(pack, inv, scn, next_object_id, bsp_of, stats):
    """(machine table rows, DCCT rows, next spare object id) for the scenario's control placements (OpenCE device_controls.c control_place,
    devices.c device_add_scenario_information). The device half is an ordinary machine row of type CONTROL_TYPE, so the groups are built the way every
    machine's are; the control tag's behaviour (type, triggers_when, call value) and the placement's flags and custom name go to controls.bin.
    Rows are appended after every machine row so no machine's runtime group index moves."""
    groups = inv["device groups"]
    named = {n["object index"]: i for i, n in enumerate(inv["object names"]) if n["object type"] == "device control"}
    doors, table = [], []
    for placement_index, placement in enumerate(inv.get("controls") or []):
        obj = pack.dep(scn["control palette"][placement["type"]], "name")
        node = pack.node(obj)
        model = pack.dep(node, "model")
        if node["type"] not in CONTROL_TYPES or node["triggers when"] not in CONTROL_TRIGGERS:
            raise ValueError(f"{pack.tags[obj].path}: control type {node['type']!r} / triggers when {node['triggers when']!r}")
        name_index = named.get(placement_index)
        if name_index is None:
            name_index = next_object_id
            next_object_id += 1
        if name_index >= MAX_OBJECTS:
            break
        pg, ng = placement["power group"], placement["position group"]
        pg = pg if 0 <= pg < len(groups) else NONE
        ng = ng if 0 <= ng < len(groups) else NONE
        dflags = placement["device flags"] & 0xff
        position = groups[ng]["initial value"] if ng != NONE else (1.0 if dflags & 1 else 0.0)
        power = groups[pg]["initial value"] if pg != NONE else (0.0 if dflags & 2 else 1.0)
        position, power = min(max(position, 0.0), 1.0), min(max(power, 0.0), 1.0)
        radius = node["bounding radius"]
        if not radius > 0:
            raise ValueError(f"{pack.tags[obj].path}: bounding radius {radius}")
        stats["types"]["control"] = stats["types"].get("control", 0) + 1
        bsp = bsp_of(placement["position"])
        row = device_fx_row(pack, node, name_index, DEVFX_KEYS + CONTROL_FX_KEYS, obj)
        stats["devfx"].append(row)
        if row: stats.setdefault("devfx_bsp", []).append((name_index, getattr(bsp_of, "mask", lambda p: 0xFFFFFFFF if bsp == NONE or not 0 <= bsp < 32 else 1 << bsp)(placement["position"])))
        doors.append(struct.pack(DOOR_ROW, name_index, model, bsp, 2 | dflags << 8, *placement["position"], placement["rotation"][0],
                                 0.6, 1.8, position, power,
                                 CONTROL_TYPE, 0, dflags, int(node["device flags"]) & 0xff, pg, ng,
                                 node["inverse power transition time"], node["inverse power acceleration time"],
                                 node["inverse position transition time"], node["inverse position acceleration time"],
                                 node["inverse depowered position transition time"], node["inverse depowered position acceleration time"],
                                 node["delay time ticks"], 0,
                                 *node["bounding offset"], radius, node["automatic activation radius"], NONE))
        custom = placement["custom control name"] - 1   # control_place: custom_name_index = scenario value - 1; 0 is NONE
        table.append(struct.pack(CONTROL_ROW, name_index, model, CONTROL_TYPES.index(node["type"]), CONTROL_TRIGGERS.index(node["triggers when"]),
                                 node["call value"], placement["control flags"] & 1, custom if custom >= 0 else -1,
                                 node["hud text message index"], *placement["position"]))
    return doors, table, next_object_id


def write_bodies(source, blob, owned):
    """bodies.bin beside the package; only a map with PLACED_DEAD_OBJECTS owns one (a10 and the Alpha maps keep no file, and a stale one is removed)."""
    target = source / "bodies.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def build_targets(pack, scn, inv, module):
    """campaign/targets.bin bytes (src/dmgtarget.h) for a map module with DAMAGE_TARGETS (object names of scenario bipeds), else None. One row per name: the biped placement's position, the
    radius of the biped tag's bounding sphere (OpenCE keeps one around the origin offset), the collision model's maximum body vitality (objects/damage.c: the object's body)."""
    names = getattr(module, "DAMAGE_TARGETS", ())
    if not names: return None
    index_of = {row["name"]: i for i, row in enumerate(inv["object names"])}
    rows = []
    for name in names:
        index = index_of[name]
        placement = next(b for b in inv["bipeds"] if b["name"] == index)
        entry = scn["biped palette"][placement["type"]]["name"]
        biped = pack.node(entry.id)
        collision = pack.node(pack.dep(biped, "collision model"))
        offset = biped["bounding offset"]
        pos = [placement["position"][k] + float(offset[k]) for k in range(3)]
        if index >= MAX_OBJECTS: raise ValueError(f"{module.NAME}: damage target {name} beyond the object table")
        rows.append(struct.pack("<I3fffII", index, *pos, float(biped["bounding radius"]), float(collision["maximum body vitality"]), 0, 0))
    if len(rows) > 16: raise ValueError(f"{module.NAME}: {len(rows)} damage targets, the runtime holds 16 (src/dmgtarget.h DMGT_MAX)")
    return b"DCDT" + struct.pack("<II", 1, len(rows)) + b"".join(rows)


def build_custom_names(module):
    """campaign/customanim.bin ('DCCN' | count | count x 32 clip names, the module's CUSTOM_CLIPS) or None: level.c custom_anim_load; the clips themselves are convert_anims.py's CUSTOM_KEY blocks."""
    names = tuple(getattr(module, "CUSTOM_CLIPS", ())) + tuple(f"{r}|{p}" for r, p in getattr(module, "PERMUTATIONS", ())) + tuple(getattr(module, "SOUND_CLASS_ARGS", ()))   # clips, the region|permutation pairs of object_set_permutation, the sound class strings of sound_class_set_gain
    if not names: return None
    if len(names) > 16 or any(len(n.encode("latin-1")) >= 32 for n in names): raise ValueError(f"{module.NAME}: CUSTOM_CLIPS holds at most 16 names under 32 bytes (level.c CUSTOM_NAMES_MAX)")
    return b"DCCN" + struct.pack("<I", len(names)) + b"".join(n.encode("latin-1").ljust(32, b"\0") for n in names)


def write_custom_names(source, blob):
    """customanim.bin beside the package; only a map with CUSTOM_CLIPS owns one (a stale one is removed)."""
    target = source / "customanim.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def write_targets(source, blob):
    """targets.bin beside the package; only a map with DAMAGE_TARGETS owns one (a stale one is removed)."""
    target = source / "targets.bin"
    if blob: target.write_bytes(blob)
    elif target.exists(): target.unlink()


def build_bodies(directory, pack, scn, inv, bsp_files, compiler, dry_run=False):
    """(bodies.bin bytes or None, audit lines) for a map with PLACED_DEAD_OBJECTS: every scenario biped placed dead (placed_bodies.py).
    A body belongs to the BSP that holds its position under the rule convert_placements.build_pl uses for the .pl (a render cluster's box, and
    a leaf of the BSP's collision tree when some BSP has one there). The attach markers come from the retail map (halotags); a dry run without it
    (a machine that has assets_build but no retail image) keeps the placement's own position and says so, a real build refuses."""
    import convert_placements as cpl
    biped_models = []
    for entry in scn["biped palette"]:
        dep = entry["name"]
        biped_models.append(pack.dep(pack.node(dep.id), "model") if dep else NONE)
    boxes = [chunk_bounds(directory / "bsp" / f"{b}.dcb") if (directory / "bsp" / f"{b}.dcb").exists() else [] for b in bsp_files]
    trees = {i: cpl.load_collision_tree(directory / "bsp" / f"{b}.dcc") for i, b in enumerate(bsp_files) if (directory / "bsp" / f"{b}.dcc").is_file()}

    def bsp_of(pos):
        inside = [b for b, bounds in enumerate(boxes) if any(all(box[j] - .5 <= pos[j] <= box[j + 3] + .5 for j in range(3)) for box in bounds)]
        leaf = [b for b in inside if b in trees and cpl.on_bsp(trees[b], pos)]
        pick = leaf or inside
        return pick[0] if pick else None
    world_of, attach = None, compiler.body_attach
    if attach:
        try:
            import cinematic_markers
            markers = cinematic_markers.Markers(inv, directory.name)
            scn_source = markers.map.find("scnr")[0].node
            world_of = lambda parent, marker: placed_bodies.marker_world(markers, scn_source, inv, parent, marker)
        except (OSError, KeyError, ValueError) as error:
            if not dry_run: raise
            attach = {}   # dry run only: no retail map here, the bodies keep their placement positions
            print(f"  note: attach markers unavailable ({error}); dry run keeps the placement positions", file=sys.stderr)
    import cutscene_profiles as cp   # not a module-level import (see the other call sites)
    hidden = cp.hidden_bodies(cp.map_pin(directory.name, directory))   # her editor pin: a30's dead_marine_1..3 (cp.HIDDEN_BODY_NAMES) get no body
    rows, notes = placed_bodies.body_table(inv, biped_models, attach, compiler.body_custom, bsp_of, world_of, hidden)
    return placed_bodies.body_blob(rows), notes


def control_blob(table):
    """campaign/controls.bin: 'DCCT' | count u32 | count x CONTROL_ROW; None when the map has no control (a10: no file, its package is unchanged)."""
    return b"DCCT" + struct.pack("<I", len(table)) + b"".join(table) if table else None


# .pl kind ids (convert_placements.py): 0 scenery, 3 equipment, 4 weapon, 5 machine, 6 control. Bipeds and vehicles have no .pl row in
# campaign mode (level.c skips them), except a10 cryotubes, drawn as render-only machines for the opening choreography. A map with
# PLACED_DEAD_OBJECTS (a30) also lists its named placed-dead bipeds (kind 1, flags bit 1): their object_create is a body of campaign/bodies.bin.
OBJECT_TABLES = (("scenery", "scenery palette", 0), ("equipment", "equipment palette", 3), ("weapons", "weapon palette", 4),
                 ("machines", "machine palette", 5), ("controls", "control palette", 6))
OBJECT_ROW = "<IIIfffI"   # object name, .pl kind, model tag, position, flags (bit 0: not automatic - a script's object_create makes it; bit 1: a biped placed dead, a body)


def object_table(pack, inv, scn, placed_dead=False, start_placed_names=()):
    """campaign/objects.bin 'DCOB' count rows: every named scenario placement the .pl can draw, for object_create / object_destroy.
    start_placed_names (a map module's departure, e.g. d40's elevator_blocker): named scenario objects to WRITE as placed (flags bit 0
    clear) even though the scenario's own 'not placed' bit says a script creates them -- see src/campaign.c campaign_object_alive and
    level.c apply_scripted_objects: an object a script never touches (object_touched never set) reads its `initially` parameter, which
    is !script_manual, so writing the bit clear here makes it alive/solid from the first frame, same as any ordinary placement, while a
    later object_destroy of the same name (none exist for elevator_blocker, checked: d40's only reference to it is enc5_3's
    object_create) still works exactly as it does for any other object."""
    start_placed = set()
    if start_placed_names:
        names_by_string = {row.get("name"): i for i, row in enumerate(inv.get("object names", []))}
        for text in start_placed_names:
            if text in names_by_string: start_placed.add(names_by_string[text])
    rows = []
    for table, palette_key, kind in OBJECT_TABLES:
        palette = []
        for entry in scn[palette_key]:
            dep = entry["name"]
            model = pack.dep(pack.node(dep.id), "model") if dep else NONE
            palette.append(model)
        for placement in inv[table] or []:
            name, index = placement["name"], placement["type"]
            if name < 0 or not 0 <= index < len(palette) or palette[index] == NONE: continue
            if name >= MAX_OBJECTS: raise ValueError(f"object name {name} beyond the object table")
            not_placed = 0 if name in start_placed else placement["not placed"] & 1
            rows.append(struct.pack(OBJECT_ROW, name, kind, palette[index], *placement["position"], not_placed))
    if placed_dead:   # OpenCE units.c unit_place: a named biped with the dead flag; object_create_anew / object_create make the body (bodies.bin has its position)
        palette = []
        for entry in scn["biped palette"]:
            dep = entry["name"]
            palette.append(pack.dep(pack.node(dep.id), "model") if dep else NONE)
        for placement in inv["bipeds"] or []:
            name, index = placement["name"], placement["type"]
            if name < 0 or not placement["flags"] & 1 or not 0 <= index < len(palette) or palette[index] == NONE: continue
            if name >= MAX_OBJECTS: raise ValueError(f"object name {name} beyond the object table")
            rows.append(struct.pack(OBJECT_ROW, name, 1, palette[index], *placement["position"], (placement["not placed"] & 1) | 2))
    # The source cryotubes are stationary unit objects. Draw them through the campaign machine-placement path so
    # unit_open can play their unit-seat animation without enabling vehicle physics for the a10 map.
    cryotube_tag = next((i for i, tag in pack.tags.items()
                         if tag.cls == "vehi" and tag.path == "levels\\a10\\devices\\cryotube\\cryotube"), None)
    cryotube_model = pack.dep(pack.node(cryotube_tag), "model") if cryotube_tag is not None else NONE
    if cryotube_model != NONE:
        for placement in inv["vehicles"] or []:
            name, index = placement["name"], placement["type"]
            if name < 0 or not 0 <= index < len(scn["vehicle palette"]): continue
            dep = scn["vehicle palette"][index]["name"]
            model = pack.dep(pack.node(dep.id), "model") if dep else NONE
            if model != cryotube_model: continue
            if name >= MAX_OBJECTS: raise ValueError(f"object name {name} beyond the object table")
            rows.append(struct.pack(OBJECT_ROW, name, 5, model, *placement["position"], placement["not placed"] & 1))
    return b"DCOB" + struct.pack("<I", len(rows)) + b"".join(rows)


CAMERA_ROW = "<32s7f"   # name, position, yaw, pitch, roll (radians), horizontal field of view (radians)


def camera_table(inv):
    """campaign/cameras.bin 'DCCM' count rows: the scenario's cutscene camera points, for camera_set (camera_scripting.c:277)."""
    rows = []
    for point in inv["cutscene camera points"]:
        yaw, pitch, roll = point["orientation"]
        fov = point["field of view"] or 1.22173047   # camera_scripting.c:309: 70 degrees when the point has none
        values = [*point["position"], yaw, pitch, roll, fov]
        if not all(math.isfinite(v) for v in values) or not 0.05 < fov < 3.0: raise ValueError(f"invalid camera point {point['name']}")
        rows.append(struct.pack(CAMERA_ROW, name32(point["name"]), *values))
    return b"DCCM" + struct.pack("<I", len(rows)) + b"".join(rows)


def new_stats():
    return {"types": {}, "no_graph": 0, "no_bsp": 0, "devfx": [], "devfx_bsp": []}


def stats_line(stats, rows):
    kinds = ", ".join(f"{n} {k}" for k, n in sorted(stats["types"].items()))
    return f"machine rows {rows}: {kinds}; {stats['no_graph']} without an animation graph; {stats['no_bsp']} with no single BSP (no .pl row)"


def section_start(inv, volume_name, flag_name):
    """(x, y, z, yaw, pitch) of a level-select start: the middle of the trigger volume the section's thread waits on first, feet on the
    volume's floor (its starting corner), facing as the section's developer teleport flag. The eye (feet + COLL_EYE_STAND) stays inside it."""
    v = next(v for v in inv["trigger volumes"] if v["name"] == volume_name)
    flag = next(p for p in inv["cutscene flags"] if p["name"] == flag_name)
    f, u = v["rotation vector forward"], v["rotation vector up"]
    left = (u[1]*f[2]-u[2]*f[1], u[2]*f[0]-u[0]*f[2], u[0]*f[1]-u[1]*f[0])
    mid = [v["starting corner"][j] + sum(axis[j]*size*0.5 for axis, size in zip((f, left), v["ending corner offset"][:2])) for j in range(3)]
    height = v["ending corner offset"][2]
    return (mid[0], mid[1], v["starting corner"][2] + min(0.05, height * 0.1), flag["facing"][0], flag["facing"][1])


def package(directory, profile=None, module=None, dry_run=False, report=None):
    """Compile a campaign map through its campaign_maps module (default a10). `dry_run` writes nothing; `report`, a dict, receives the
    compiler and the audit so a caller can print the skipped operations."""
    module = module or A10
    source = directory / "campaign"
    inv = json.loads((source / "inventory.json").read_text())
    disabled = disabled_spawn_ids(profile)
    swapped = spawn_model_overrides(profile)
    lods = spawn_lod_overrides(profile)
    known_models = None
    if swapped:
        models_path = directory / "models.json"
        if not models_path.is_file():
            raise ValueError("a profile swaps spawn models but models.json is absent; rebuild models")
        known_models = {int(m["tag"]) for m in json.loads(models_path.read_text())}
        missing = sorted(t for t in swapped.values() if t not in known_models)
        if missing:
            raise ValueError(f"profile swaps spawns to models not in models.pak: {missing[:8]}")
    scripts = json.loads((source / "scripts.json").read_text())
    pack = Pack(directory)
    audio_path=ht.audio_dir(directory.name) / "audio_manifest.json"   # a10 keeps assets_build/audio, every other map its own folder (P-A4)
    durations={}
    audio_manifest={}
    if audio_path.exists():
        audio_manifest=json.loads(audio_path.read_text())
        if dry_run and audio_manifest.get("map") != directory.name:
            # a manifest of another map: a dry run only wants the call shapes, so every sound lasts 30 ticks and the package is never written
            durations, audio_manifest = DryRunDurations(), {}
        else:
            durations=scripted_sound_durations(audio_manifest, directory.name)
    compiler = Compiler(inv, scripts, durations, {i:t.cls for i,t in pack.tags.items()}, lambda tag: effect_info(pack, tag), lambda tag: damage_info(pack, tag), sfx_loops(audio_manifest),
                        strict=module.STRICT, module=module, tag_paths={i:t.path for i,t in pack.tags.items()},
                        sound_distances=None if dry_run else script_sound_distances(directory.name))
    if getattr(module, "SILENT_CONVERSATIONS", False): compiler.silent_durations = silent_conversation_durations(audio_manifest)
    scenario_tag = next(i for i,t in pack.tags.items() if t.cls == "scnr")
    scn = pack.node(scenario_tag)
    palette = [pack.dep(a, "reference") for a in scn["actor palette"]]
    bsp_files = module.bsp_names(pack, scn)
    spawns, spawn_manifest, spawn_lists, unresolved = [], [], [], []
    spawn_keys = []   # (encounter, squad, platoon) per spawn id: what an ai reference of the audit's dropship rows matches
    for ei, encounter in enumerate(inv["encounters"]):
        bsp = encounter["precomputed bsp index"]
        if bsp >= len(bsp_files): continue
        placed, leaders = 0, 0   # encounter->original_count / unique_leader_count while encounter_create walks the squads (ai/encounters.c:2233)
        for si, squad in enumerate(encounter["squads"]):
            # encounters.c:1552 encounter_get_actor_starting_location takes the squad's REQUIRED locations first (flag bit 0 of the starting location, squad->required_locations from
            # encounters.c:2456), then the unused ones: the required ones come first here, in the first cycle only (squad_location_row; their order among themselves, like the others, is the tag's: OpenCE picks at random)
            locations = squad["starting locations"]
            # OpenCE ai/encounters.c:2205 encounter_create: the squad places min_count actors on easy and normal ("normal diff count"), (min_count + max_count) / 2 on hard
            # and max_count on impossible ("insane diff count"), one encounter_place_actor each, so a 0/0 squad places nothing (a30 wave_2_grunt). Each actor takes a starting
            # location (encounters.c:1552 encounter_get_actor_starting_location: a random unused one, the set refilled when every location was used). Here: one row per actor of
            # the largest count, row k at location k mod the location count, and SPAWN_SKIP_SHIFT bit d set when row k is not placed on difficulty d (k >= that difficulty's
            # count): src/campaign.c skips it like an editor-disabled row. DEPARTURE: the locations in order, not OpenCE's random pick (no random number parity).
            counts = squad_difficulty_counts(squad)
            emitted = 0
            # A 0/0 squad a script spawns into (module SPAWNER_SQUADS): ai_script.c:3013 -> encounters.c:1846 encounter_spawn_actor places at a starting location and never reads the count.
            # One row per location, the skip bit on every difficulty: the encounter's ai_place makes none, campaign_dynamic_spawn_actor has its rows to pick from.
            rows = max(counts) or (len(locations) if (encounter["name"], squad["name"]) in getattr(module, "SPAWNER_SQUADS", ()) else 0)
            for k, location in enumerate([squad_location_row(squad, k) for k in range(rows)] if locations else []):
                actor_type = location["actor type"]
                if actor_type < 0: actor_type = squad["actor type"]
                if not 0 <= actor_type < len(palette):
                    if module.STRICT:
                        raise ValueError(f"unresolved actor: {encounter['name']}/{squad['name']}")
                    # skip-and-log: a squad with no actor type (a30 the_last_stand/wolf, all 6 locations -1) cannot be placed by ai_place either
                    row = {"encounter": encounter["name"], "squad": squad["name"], "actor_type": actor_type}
                    if getattr(module, "NOTE_UNRESOLVED", False):   # J2b (a50): why this is OpenCE's own result, not a hole in the port
                        row["opence"] = ("encounters.c:2158 encounter_create places min_count actors (:2209, the squad's normal count " + str(squad["normal diff count"]) + ", insane " + str(squad["insane diff count"]) +
                                         "); encounter_place_actor :3235 refuses a NONE or invalid actor palette entry (squad " + str(squad["actor type"]) + ") with a silent warning: nothing is placed")
                    if row not in unresolved: unresolved.append(row)
                    continue
                variant = palette[actor_type]
                variant_node = pack.node(variant)
                unit = pack.dep(variant_node, "unit")
                model = pack.dep(pack.node(unit), "model")
                path = pack.tags[unit].path.lower()
                kind, faction = actor_kinds.spawn_kind_faction(path, pack.node(unit)["default team"], encounter["team index"])   # tools/assets/actor_kinds.py (Flood, sentinel, monitor kinds)
                sid = len(spawns)
                waypoints=[]
                command_index=location["command list"]
                if command_index>=0:
                    commands=inv["command lists"][command_index]
                    for command in commands["commands"]:
                        point=command["point 1"]
                        if command["atom type"] in ("go to", "go to and face", "move immediate") and 0<=point<len(commands["points"]):
                            waypoints.append(commands["points"][point]["position"])
                    waypoints=waypoints[:8]
                flags = (SPAWN_FLAG_DISABLED if sid in disabled else 0) | lods.get(sid, 0) << SPAWN_LOD_SHIFT | sum(1 << (SPAWN_SKIP_SHIFT + d) for d in range(4) if k >= counts[d])
                if k == 0 and counts[1] > 0:   # the first actor placed on Normal: a squad that places none there (normal 0, insane 2) makes no leader and counts none
                    # ai/encounters.c:2220-2264 encounter_create: a marine squad of unique leader type `normal` makes the first leader when the encounter's actors so far plus this squad's count reach 4 and
                    # the second at 10; `random` always; sgt johnson / sgt lehto are variant 100 / 101. The variant goes to the first actor placed. The count is the Normal one (a harder difficulty
                    # can change the decision: DEPARTURE, one row flag).
                    leader = 0
                    if kind == actor_kinds.GP_MARINE:
                        lt = squad.get("unique leader type")
                        if lt == "normal":
                            if (leaders == 0 and placed + counts[1] >= 4) or (leaders == 1 and placed + counts[1] >= 10): leader = 3
                        elif lt == "random": leader = 3
                        elif lt == "sgt johnson": leader = 1
                        elif lt == "sgt lehto": leader = 2
                    flags |= leader << SPAWN_LEADER_SHIFT
                    leaders += 1 if leader else 0
                if k < counts[1]: emitted += 1   # an actor OpenCE really places on Normal (a squad with no starting location or an unresolved type places none)
                original_model = model
                model = swapped.get(sid, model)
                spawn_lists.append(command_index)
                spawn_keys.append((ei, si, squad["platoon"] & NONE))
                spawns.append(struct.pack(SPAWN_ROW, sid, ei, si, squad["platoon"] & NONE, model, variant,
                                          bsp, kind, faction, *location["position"], location["facing"],len(waypoints),
                                          *[x for point in waypoints+[[0,0,0]]*(8-len(waypoints)) for x in point], flags))
                spawn_manifest.append({"id":sid, "encounter":encounter["name"], "squad":squad["name"], "leader":(flags >> SPAWN_LEADER_SHIFT) & 3,
                                       "unit":pack.tags[unit].path, "model":model, "bsp":bsp, "disabled":bool(flags & SPAWN_FLAG_DISABLED),
                                       "model_original":original_model})
            placed += emitted   # encounter_place_actor (encounters.c:2138): encounter->original_count++ for each actor really placed
    for index, nb in compiler.named_bipeds.items():
        # work item E: a scenario biped the scripts attach to a squad (a30 gunner) is one more spawn row of that squad, after every encounter row (a10 and every other row keep their ids),
        # placed by its object_create only (campaign.h CAMPAIGN_SPAWN_NAMED_SHIFT)
        if nb.get("free"):   # FREE_ACTORS: the variant of the ai_attach_free call, the BSP that holds the biped's placement, its unit's own team (no encounter team)
            encounter, squad = {"team index": None, "name": "(free)"}, {"name": "(free)", "platoon": NONE}
            variant = nb["variant"]
            bsp = free_bsp(directory, bsp_files, nb["row"]["position"], getattr(module, "EMPTY_BSPS", ()))
            for flag in nb["flags"]:   # placed outside every BSP (c10's jenkins_infection_*): the BSP of the flag a script teleports it to
                if bsp is None and flag < len(inv["cutscene flags"]): bsp = free_bsp(directory, bsp_files, inv["cutscene flags"][flag]["position"], getattr(module, "EMPTY_BSPS", ()))
            if bsp is None or variant not in pack.tags: raise ValueError(f"{module.NAME}: free biped {nb['object']}: no single BSP holds it or its actor variant is not in the tags")
        else:
            encounter = inv["encounters"][nb["encounter"]]
            squad = encounter["squads"][nb["squad"]]
            bsp, actor_type = encounter["precomputed bsp index"], squad["actor type"]
            if bsp >= len(bsp_files) or not 0 <= actor_type < len(palette): raise ValueError(f"{module.NAME}: named biped {nb['object']}: squad {squad['name']} has no BSP or actor type")
            variant = palette[actor_type]
        unit = pack.dep(pack.node(variant), "unit")
        if nb.get("free"):   # actor_create_for_unit (actors.c) keeps the biped's OWN unit: the placement's biped palette type is the model and the kind; the variant only drives the AI
            unit = inv["biped palette"][nb["row"]["type"]]["name"]["tag_index"]
        model = pack.dep(pack.node(unit), "model")
        path = pack.tags[unit].path.lower()
        kind, faction = actor_kinds.spawn_kind_faction(path, pack.node(unit)["default team"], encounter["team index"])
        sid = len(spawns)
        spawn_lists.append(-1)
        spawn_keys.append((nb["encounter"], nb["squad"], squad["platoon"] & NONE))
        spawns.append(struct.pack(SPAWN_ROW, sid, nb["encounter"], nb["squad"], squad["platoon"] & NONE, model, variant, bsp, kind, faction,
                                  *nb["row"]["position"], nb["row"]["rotation"][0], 0, *([0.0] * 24), (index + 1) << SPAWN_NAMED_SHIFT))
        spawn_manifest.append({"id": sid, "encounter": encounter["name"], "squad": squad["name"], "unit": pack.tags[unit].path, "model": model, "bsp": bsp, "disabled": False,
                               "model_original": model, "named": nb["object"]})
    apply_spawn_offsets(spawns, spawn_manifest, spawn_offsets(profile))   # #320 D2: the editor's "Move actor here" on an AI spawn
    if len(spawns) > MAX_SPAWNS: raise ValueError(f"too many spawn records ({len(spawns)} > {MAX_SPAWNS}, src/campaign.h CAMPAIGN_MAX_SPAWNS)")
    if directory.name in DISC1_MAPS and len(spawns) + 24 > DISC1_SPAWNS:   # campaign.h CAMPAIGN_DYNAMIC_SPAWNS runtime rows included: a disc 1 save holds 768 rows
        raise ValueError(f"too many spawn records for a disc 1 map ({len(spawns)} + 24 runtime rows > {DISC1_SPAWNS}, src/campaign.h CAMPAIGN_DISC1_SPAWNS)")
    if spawn_keys and max(k[0] for k in spawn_keys) >= MAX_ENCOUNTERS:
        raise ValueError(f"a spawn row of encounter {max(k[0] for k in spawn_keys)} (>= {MAX_ENCOUNTERS}, src/campaign.h CAMPAIGN_MAX_ENCOUNTERS): campaign_load would refuse the package")
    # Preserve script object-name IDs; unnamed machines take spare ids above the object names. Every machine placement
    # gets a row (OpenCE ticks every machine, not only doors): a gear or light is not a collider but still has a position.
    doors = []
    stats = new_stats()
    named_machines={n["object index"]:i for i,n in enumerate(inv["object names"]) if n["object type"]=="device machine"}
    next_object_id=len(inv["object names"])
    # a BSP the converter never builds (d40_space: no surfaces, the final cutscene's set; campaign_maps EMPTY_BSPS) owns no device
    boxes=[[] if name in getattr(module, "EMPTY_BSPS", ()) else chunk_bounds(directory / "bsp" / f"{name}.dcb") for name in bsp_files]
    for placement_index, placement in enumerate(inv["machines"]):
        obj = pack.dep(scn["machine palette"][placement["type"]], "name")
        is_door=machine_tag_collides(pack, module, obj)
        name_index=named_machines.get(placement_index)
        if name_index is None:
            name_index=next_object_id; next_object_id+=1
        if name_index>=MAX_OBJECTS: raise ValueError("device namespace exhausted")
        containing=[bsp for bsp,bounds in enumerate(boxes) if any(all(box[j]-.5<=placement["position"][j]<=box[j+3]+.5 for j in range(3)) for box in bounds)]
        bsp=containing[0] if len(containing)==1 else NONE
        doors.append(machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats))
        if stats["devfx_bsp"] and stats["devfx_bsp"][-1][0]==name_index: stats["devfx_bsp"][-1]=(name_index, bsp_mask(containing))   # every BSP whose bounds hold it, all ones when none
    def containing_bsp(position):
        hit=[bsp for bsp,bounds in enumerate(boxes) if any(all(box[j]-.5<=position[j]<=box[j+3]+.5 for j in range(3)) for box in bounds)]
        return hit[0] if len(hit)==1 else NONE
    containing_bsp.mask=lambda position: bsp_mask([bsp for bsp,bounds in enumerate(boxes) if any(all(box[j]-.5<=position[j]<=box[j+3]+.5 for j in range(3)) for box in bounds)])
    control_doors, control_table, next_object_id = control_rows(pack, inv, scn, next_object_id, containing_bsp, stats)
    doors += control_doors
    groups = group_rows(inv)
    print(stats_line(stats, len(doors)))
    points = []
    for p in inv["cutscene flags"]:
        # The scenario's own developer teleports ("cheat_*" cutscene flags) are the mid-mission entry points of the level select.
        # Several overlap two BSPs by bounds; the BSP of the mission's encounters (airlock_1 2, lifepod_1 4, tunnel 5) decides.
        bsp = module.point_bsp(p["name"])
        if bsp is None: bsp = NONE
        points.append(struct.pack("<32s5fI", name32(p["name"]), *p["position"], *p["facing"], bsp))
    start_point = len(points)
    for bsp in range(len(bsp_files)):
        starts = [p for p in inv["player starting locations"] if p["bsp index"] == bsp]
        if starts:
            p = starts[0]; pos, yaw = p["position"], p["facing"]
            if hasattr(module, "start_override"): pos, yaw = module.start_override(inv, bsp, list(pos), yaw)
        else:
            switch = next((s for s in inv["bsp switch trigger volumes"] if s["destination"]==bsp), None)
            if switch is None:
                if module.strict_starts: raise ValueError(f"{module.NAME}: BSP {bsp} has no start location and no switch volume")
                continue
            v = inv["trigger volumes"][switch["trigger volume"]]
            f,u = v["rotation vector forward"],v["rotation vector up"]
            left=(u[1]*f[2]-u[2]*f[1],u[2]*f[0]-u[0]*f[2],u[0]*f[1]-u[1]*f[0])
            pos=[v["starting corner"][j]+sum(axis[j]*size*0.5 for axis,size in zip((f,left,u),v["ending corner offset"])) for j in range(3)]
            yaw=math.atan2(f[1],f[0])
        points.append(struct.pack("<32s5fI", name32(f"__start_{bsp}"), *pos, yaw, 0.0, bsp))
        if starts and len(starts) > 1 and module.NAME != "a10":   # players.c:1281: the single player starts at one of the scenario's locations at random; the level draws between this and __start_<bsp>
            points.append(struct.pack("<32s5fI", name32(f"__startalt_{bsp}"), *starts[1]["position"], starts[1]["facing"], 0.0, bsp))
    for number, (volume_name, flag_name, bsp) in sorted(getattr(module, "SECTION_TRIGGERS", {}).items()):
        points.append(struct.pack("<32s5fI", name32(f"__section_{number}"), *section_start(inv, volume_name, flag_name), bsp))
    compiler.build(start_point)
    if directory.name in DISC1_MAPS:   # the save of a map before c10 holds 64 encounters of blind / deaf bits (savegame.c save_encounter_words); b40's encounters 64..74 are empty
        senses = [i[2] & 0xffff for i in compiler.code if i[0] == OPS["event"] and i[1] == EVENT["ai"] and i[-1] in (AI_OPS["ai_set_blind"], AI_OPS["ai_set_deaf"]) and i[2] >> 30 != 3]
        if senses and max(senses) >= DISC1_ENCOUNTERS: raise ValueError(f"ai_set_blind / ai_set_deaf of encounter {max(senses)} on a disc 1 map (>= {DISC1_ENCOUNTERS}): its save would lose the bit")
    shared_code, shared_pred = compiler.shared_tables()
    parts = [
        [volume_record(v) for v in inv["trigger volumes"]],
        [struct.pack("<3I", s["trigger volume"], s["source"], s["destination"]) for s in inv["bsp switch trigger volumes"]],
        points, spawns, doors,
        [struct.pack("<3I32s", s,n,g,name32(name)) for s,n,g,name in compiler.tracks],
        [struct.pack("<4If", *i) for i in shared_code],
        [struct.pack("<2If", *p) for p in shared_pred],
        [struct.pack("<f", v) for v in compiler.initial],
    ]
    unknown = (disabled | set(swapped)) - {i for i in range(len(spawns))}
    if unknown:
        raise ValueError(f"profile names spawn ids the package does not have: {sorted(unknown)[:8]}")
    package = pack_package(parts, groups, module.FLAGS, layout={6: neutral_rows("<4If", shared_code), 7: neutral_rows("<2If", shared_pred)})
    target = source / f"{module.NAME}.dccp"
    if compiler.track_overflow and not dry_run:
        raise ValueError(f"{module.NAME}: {compiler.track_overflow} tracks past the runtime table of {MAX_TRACKS}")
    if not dry_run: target.write_bytes(package)
    if report is not None: report["package"] = package
    targets = build_targets(pack, scn, inv, module)
    bodies, body_notes = build_bodies(directory, pack, scn, inv, bsp_files, compiler, dry_run) if getattr(module, "PLACED_DEAD_OBJECTS", False) else (None, [])
    audit = {
        "format": 1, "scope": module.SCOPE,
        "source_sha256": hashlib.sha256((source/"scripts.json").read_bytes()).hexdigest(),
        "threads": [dict(name=n,gate=g&~TRACK_DORMANT,instructions=c,**({"dormant":True} if g&TRACK_DORMANT else {})) for s,c,g,n in compiler.tracks],
        "spawns": spawn_manifest,
        "sound_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["dialogue"] and i[3]!=2} - compiler.silent_sounds),   # aux 2: ai_conversation_stop
        **({"silent_sound_tags": sorted(compiler.silent_sounds)} if compiler.silent_sounds else {}),   # conversation lines timed from the source duration with no clip on the console (SILENT_CONVERSATIONS): the voice is missing, the timing is not
        "music_tags": sorted({i[2] for i in compiler.code if i[0]==OPS["event"] and i[1]==EVENT["music"] and (i[3] & 0xff) != SFX_LOOP_START}),   # #363: an sfx loop is no music stream
        "approximations": compiler.audit,
        "disabled_spawns": sorted(disabled),
        "swapped_spawns": {str(k): v for k, v in sorted(swapped.items())},
        "profile": {"id": profile.get("id"), "name": profile.get("name")} if profile else None,
        "limitations": module.LIMITATIONS,
    }
    if not module.STRICT:   # skip-and-log maps (spec D1) list what they dropped; a10 fails the conversion instead, so its audit has no such keys
        audit["skipped"] = compiler.skipped_rows()
        audit["gated_waits"] = compiler.gated
        audit["tracks_past_the_table"] = compiler.track_overflow
        audit["unresolved_spawns"] = unresolved
        if compiler.pruned_globals: audit["pruned_globals"] = compiler.pruned_globals   # J1: the scenario globals no script reads or writes (PRUNE_UNUSED_GLOBALS), left out of the table
        audit["dropship_squads"] = dropship_audit(inv, compiler, spawn_keys, bool(getattr(module, "DROPSHIP_INTERIM", False)))
        audit["banshee_flights"] = compiler.flights   # P-C4: recorded_paths.py bakes these into vehpaths.bin (the recording index is BANSHEE_RECORDING_BASE + the list)
        if compiler.aim_tracks: audit["aim_tracks"] = compiler.aim_tracks   # A2: recorded_paths.py bakes these into vehpaths.bin (the aim of a camera unit, keyed by its vehicle)
        if getattr(module, "PLACED_DEAD_OBJECTS", False):
            audit["placed_bodies"] = body_notes   # campaign/bodies.bin: one line per scenario biped placed dead (placed_bodies.py)
        if hasattr(module, "initial_encounters"):
            audit["initial_encounters"] = module.initial_encounters(inv)   # the encounters the module's startup track places on the first tick (OpenCE encounters_create_for_new_map)
    objects, ai_rows, camera_rows = object_table(pack, inv, scn, bool(getattr(module, "PLACED_DEAD_OBJECTS", False)), getattr(module, "START_PLACED_OBJECTS", ())), convert_ai.ai_table(inv, spawn_lists, bombard_row(directory.name)), camera_table(inv)
    controls = control_blob(control_table)
    devfx = devfx_blob(stats["devfx"], ht.load_map(directory.name), stats.get("devfx_bsp"))
    blips = blips_blob(ht.load_map(directory.name))
    profiles = profile_blob(inv)
    if report is not None:   # the bytes that a real run writes, for the golden compare of tests/test_campaign_split.py (no file is touched)
        report.update(compiler=compiler, audit=audit, counts=[len(s) for s in parts],
                      files={f"{module.NAME}.dccp": package, "objects.bin": objects, "ai.bin": ai_rows, "cameras.bin": camera_rows,
                             "runtime_audit.json": (json.dumps(audit, indent=2)+"\n").encode("ascii"),
                             **({"controls.bin": controls} if controls else {}), **({"devfx.bin": devfx} if devfx else {}), **({"blips.bin": blips} if blips else {}), **({"bodies.bin": bodies} if bodies else {}), "profiles.bin": profiles})
    if not dry_run:
        (source / "runtime_audit.json").write_text(json.dumps(audit, indent=2)+"\n")
        (source / "objects.bin").write_bytes(objects)
        (source / "ai.bin").write_bytes(ai_rows)
        (source / "cameras.bin").write_bytes(camera_rows)
        write_controls(source, controls)
        write_devfx(source, devfx)
        write_blips(source, blips)
        write_profiles(source, profiles)
        write_bodies(source, bodies, getattr(module, "PLACED_DEAD_OBJECTS", False))
        write_targets(source, targets)
        write_custom_names(source, build_custom_names(module))
    pack.stream.close()
    return target, [len(s) for s in parts], len(compiler.audit)


def dropship_audit(inv, compiler, spawn_keys, interim):
    """runtime_audit.json `dropship_squads` (vehicles spec P-A5): every squad a script loads into a c_dropship (vehicle_load_magic of ai_actors), the units that is, the
    flag the dropship lands at and what the port does with it. Default: the squad stays at its ai_place start; interim: it is put at the landing flag at its first unload."""
    rows = []
    names = inv.get("object names", [])
    for r in compiler.dropship_rows:
        ref = r["ref"]; kind, child, enc = ref >> 30, (ref >> 16) & 255, ref & 0xffff
        units = sum(1 for e, q, p in spawn_keys if e == enc and (kind == 0 or (kind == 1 and p == child) or (kind == 2 and q == child)))
        encounter = inv["encounters"][enc]
        squad = encounter["squads"][child]["name"] if kind == 2 and child < len(encounter["squads"]) else None
        flag = inv["cutscene flags"][r["flag"]]["name"] if r["flag"] is not None else None
        landed = interim and r["landed"]
        rows.append({"script": r["script"], "dropship": names[r["vehicle"]]["name"] if r["vehicle"] < len(names) else r["vehicle"], "encounter": encounter["name"],
                     "squad": squad, "platoon": child if kind == 1 else None, "units": units, "seat": r["label"], "unloads": r["unloads"], "landing_flag": flag,
                     "behaviour": ("rides the c_dropship: seated by vehicle_load_magic, leaves by vehicle_unload (P-C3)" if r.get("rides") else
                                   f"put on a ring around flag {flag} at its first unload (interim, hypothesis)" if landed else "stays at its ai_place start (no carrier before phase C)")})
    return rows


def bsp_names(pack, scn):
    """The scenario's structure bsps in order: the BSP index every table uses."""
    return [pack.tags[pack.dep(e, "structure bsp")].path.split("\\")[-1] for e in scn["structure bsps"]]


def alpha_package(directory, name):
    """A scriptless map's package (docs/archive/campaign/MAPS.md, Alpha maps): its trigger and BSP switch volumes (players.c:5202 switches BSP on
    its own), its doors from the scenario device groups, one start point per BSP and a single track that ends at once. No
    spawns, no scripts. Flags 0: BSP switches are not held by a10's stages."""
    source = directory / "campaign"
    inv = json.loads((source / "inventory.json").read_text())
    pack = Pack(directory)
    scenario_tag = next(i for i, t in pack.tags.items() if t.cls == "scnr")
    scn = pack.node(scenario_tag)
    names = bsp_names(pack, scn)
    if len(names) > MAX_BSPS:
        raise ValueError(f"{name}: {len(names)} BSPs (max {MAX_BSPS})")
    boxes = [chunk_bounds(directory / "bsp" / f"{b}.dcb") if (directory / "bsp" / f"{b}.dcb").exists() else [] for b in names]   # an empty BSP (d40_space) is not converted

    def bsp_of(pos):
        hit = [b for b, bounds in enumerate(boxes) if any(all(box[j] - .5 <= pos[j] <= box[j + 3] + .5 for j in range(3)) for box in bounds)]
        return hit
    doors = []
    stats = new_stats()
    named_machines = {n["object index"]: i for i, n in enumerate(inv["object names"]) if n["object type"] == "device machine"}
    next_object_id = len(inv["object names"])
    for placement_index, placement in enumerate(inv["machines"]):
        obj = pack.dep(scn["machine palette"][placement["type"]], "name")
        is_door = machine_tag_collides(pack, campaign_maps.load(name), obj)   # the same collider rule as package() (None for an Alpha map: no COLLIDING_MACHINES)
        name_index = named_machines.get(placement_index)
        if name_index is None:
            name_index = next_object_id
            next_object_id += 1
        if name_index >= MAX_OBJECTS:
            break   # CAMPAIGN_MAX_OBJECTS: the rest keep their placement only
        containing = bsp_of(placement["position"])
        bsp = containing[0] if len(containing) == 1 else NONE
        doors.append(machine_row(pack, inv, scn, placement, obj, name_index, bsp, is_door, stats))
        if stats["devfx_bsp"] and stats["devfx_bsp"][-1][0] == name_index:
            stats["devfx_bsp"][-1] = (name_index, bsp_mask(containing))
    def single_bsp(pos):
        hit = bsp_of(pos)
        return hit[0] if len(hit) == 1 else NONE
    single_bsp.mask = lambda pos: bsp_mask(bsp_of(pos))
    control_doors, control_table, next_object_id = control_rows(pack, inv, scn, next_object_id, single_bsp, stats)
    doors += control_doors
    groups = group_rows(inv)
    print(f"{name}: {stats_line(stats, len(doors))}")
    points = []
    switches = inv["bsp switch trigger volumes"]
    for bsp in range(len(names)):
        starts = [p for p in inv["player starting locations"] if p["bsp index"] == bsp]
        if starts:
            pos, yaw = starts[0]["position"], starts[0]["facing"]
        else:   # the middle of a switch volume into this BSP (spawn_points.py snaps it to the floor at build time)
            switch = next((s for s in switches if s["destination"] == bsp), None)
            if switch is None:
                continue
            v = inv["trigger volumes"][switch["trigger volume"]]
            f, u = v["rotation vector forward"], v["rotation vector up"]
            left = (u[1]*f[2]-u[2]*f[1], u[2]*f[0]-u[0]*f[2], u[0]*f[1]-u[1]*f[0])
            pos = [v["starting corner"][j] + sum(axis[j]*size*0.5 for axis, size in zip((f, left, u), v["ending corner offset"])) for j in range(3)]
            yaw = math.atan2(f[1], f[0])
        points.append(struct.pack("<32s5fI", name32(f"__start_{bsp}"), *pos, yaw, 0.0, bsp))
    parts = [
        [volume_record(v) for v in inv["trigger volumes"]],
        [struct.pack("<3I", s["trigger volume"], s["source"], s["destination"]) for s in switches
         if s["source"] < len(names) and s["destination"] < len(names)],
        points, [], doors,
        [struct.pack("<3I32s", 0, 1, 0, name32("dc_alpha"))],
        [struct.pack("<4If", OPS["end"], 0, 0, 0, 0.0)],
        [],
        [struct.pack("<f", 0.0) for _ in range(128)],
    ]
    target = source / f"{name}.dccp"
    target.write_bytes(pack_package(parts, groups, 0))
    write_controls(source, control_blob(control_table))
    write_devfx(source, devfx_blob(stats["devfx"], ht.load_map(directory.name), stats.get("devfx_bsp")))
    write_blips(source, blips_blob(ht.load_map(directory.name)))
    pack.stream.close()
    return target, [len(s) for s in parts]


def skip_summary(compiler):
    """The per-op totals of the skipped operations, most frequent first (printed by --dry-run)."""
    totals = {}
    for k in compiler.skips:
        totals[(k["op"], k["kind"])] = totals.get((k["op"], k["kind"]), 0) + 1
    lines = [f"{n:>4}  {op}  ({kind})" for (op, kind), n in sorted(totals.items(), key=lambda kv: (-kv[1], kv[0]))]
    return lines


def bombard_row(map_name):
    """#272 (Lead 2026-11-10, was b40 only): every map whose firing variant has a bombardment range (a50, b40, c40: the wraith pilot) gets (firing actv tag, range,
    super ballistic range), ai.bin version 4. actor_combat.c:1350-1376 bombardment, :1881-1886 current_fire_target_superballistic -> weapon_aim lob. A map without one: None,
    ai.bin unchanged (version 2)."""
    rows = [(t.index, float(t.node["bombardment range"]), float(t.node["super ballistic range"])) for t in ht.load_map(map_name).find("actv")
            if float(t.node["bombardment range"]) > 0.0]
    if not rows:
        return None
    if len(rows) != 1:
        raise ValueError(f"{map_name}: {len(rows)} bombarding variants, ai.bin holds one")
    return rows[0]


def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10")
    parser.add_argument("--alpha", action="store_true", help="a scriptless map: volumes, switches, doors, start points only")
    parser.add_argument("--dry-run", action="store_true", help="compile the map through its campaign_maps module and print the skipped operations; write nothing")
    parser.add_argument("--profile", type=Path, help="frozen dce-map-editor profile snapshot (default: the pinned build version); its `spawns` rows disable spawns")
    args=parser.parse_args(argv)
    import cutscene_profiles as cp
    root = ht.ROOT / "assets_build" / args.map
    module = campaign_maps.load(args.map)
    if args.dry_run:
        if module is None: parser.error(f"{args.map} has no campaign module (campaign_maps)")
        report = {}
        package(root, None, module, dry_run=True, report=report)
        comp = report["compiler"]
        print(f"{args.map}: dry run, nothing written: {len(comp.tracks)} tracks, {len(comp.code)} instructions, {len(comp.skips)} skipped nodes, "
              f"{len(comp.gated)} waits made only of skipped predicates ({sum(g['deadlock_risk'] for g in comp.gated)} deadlock risks), "
              f"{len(comp.dormant_names)} dormant scripts woken, {comp.track_overflow} tracks past {MAX_TRACKS}")
        print("\n".join(skip_summary(comp)))
        return
    if args.alpha or module is None or not module.PLAYABLE:   # a30 stays the Alpha package until phase P-A4 makes its module PLAYABLE
        target, counts = alpha_package(root, args.map)
        print(f"{target}: {target.stat().st_size:,} bytes (alpha), {counts[0]} volumes, {counts[1]} switches, "
              f"{counts[2]} start points, {counts[4]} devices")
        return
    if module.NAME != "a10":
        pin = cp.map_pin(module.NAME, root)   # the map's OWN editor pin (her chosen state): only its spawn rows (disabled, LOD, model) reach the package; an id the package lacks raises
        profile = {"id": pin.get("id"), "name": pin.get("name"), "spawns": pin.get("spawns", [])} if pin and pin.get("spawns") else None
    elif args.profile:
        profile = cp.upgrade_profile(json.loads(args.profile.read_text(encoding="utf-8")))
    else:
        profile = cp.load_selected_build_profile(root)   # read-only: never writes the editor project
    target, counts, approximations = package(root, profile, module)
    print(f"{target}: {target.stat().st_size:,} bytes, {counts[5]} tracks, {counts[3]} spawns, {counts[4]} devices, "
          f"{len(disabled_spawn_ids(profile))} spawns disabled, {len(spawn_model_overrides(profile))} re-modelled, "
          f"{len(spawn_lod_overrides(profile))} LOD-pinned, {len(spawn_offsets(profile))} moved by the editor profile")
    print(f"{approximations} explicit approximations in campaign/runtime_audit.json")


if __name__ == "__main__": main()
