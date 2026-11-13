#!/usr/bin/env python3
"""Compile the reduced in-engine scenes of a map (a10: x10/x20/x30) from inspected owned assets.

  python tools/assets/build_cinematics.py [--map a10]

The scenes are the map module's CINEMATIC_SCENES (tools/assets/campaign_maps/__init__.py cinematic_scenes): scene index = the row, its
static script, options bsp (the first camera's BSP before any switch_bsp), skippable, difficulty (game_difficulty_get_real folded to that
value), tail (only the statements after that call: a10's x20 handover), player_camera (a tail scene's shot: the unit camera at that flag).

Camera keys, BSP changes, object creates/flags and dialogue use original source.
Selected actor animations use original compressed clips, decoded offline.
Recorded paths and screen effects are not reproduced. Every approximation is
counted in cinematics_report.json; no video captures or fabricated dialogue.

DCCI v1: <4s5I header, 3 x <4I scenes(first,count,duration_ticks,initial_bsp),
then <4I8f events(tick,opcode,arg,aux,values[8]). All source ticks are 30 Hz.
VARIANT follows a CREATE whose placement has a nonzero desired permutation: arg object, aux variant (u16 of the s16).
Editor REPRESENTATION (op 18) follows CREATE and is emitted ONLY when the editor's choice differs from the model's
default: aux 2 requests a Dreamcast card. Every model, vehicles included, is a mesh by default (OpenCE's only
behaviour; Halo-64 draws vehicles as models too), so Model emits nothing. `--emit-redundant-representation` restores
the older "emit for every non-source choice" stream (used to reproduce a pack built before this rule). The DCCI
format is unchanged.
Editor LOD (op 21) follows CREATE when the actor's profile row has a `lod`: arg object, aux 1 high (never lowered) or
2 low (always the low version) for the src/level.c character LOD rule; Auto emits nothing (CREATE resets it).
Editor HIDE (op 25) follows CREATE when the actor's profile row has `cutscene_hidden: true`: arg object, aux 1. The actor still
lives, moves, speaks and carries what is attached to it, but is never drawn, and a model whose every actor is hidden loads no
texture or card (src/level.c cinema_invisible). OpenCE draws every object (render_objects.c render_object_list): a Dreamcast
VRAM / fill departure the user picks per actor. A hidden actor emits no REPRESENTATION (nothing is drawn to choose for).
Editor HERO (op 36) follows CREATE when the actor's profile row has `hero: on|off`: arg object, aux 1 force the hero shadow volume on,
2 force it off (src/shadow.c shadow_character_class override); Auto emits nothing (CREATE resets it).
Editor LIGHTS (op 45, #318) follows CREATE when the actor's profile row has `dynamic_lights: off`: arg object, aux 1. The actor keeps the baked lamp fold and
takes no dynamic point light (src/level.c placement_t.no_dynlight); absent or Automatic emits nothing (CREATE resets it). OpenCE lights every object: a Dreamcast
frame time departure the user picks per actor.
Editor OFFSET (op 26) follows CREATE when the actor's profile row has `offset` and/or `yaw_offset`: arg object, aux 1, value[0..2] wu,
value[3] yaw in radians. src/level.c cinematic_models adds it to the drawn pose after the floor snap (children mounted on the
actor follow); the actor's own position, its PATH origin and the static-prop match are untouched. OpenCE places the object where the
scenario and the recording say: a Dreamcast departure the user picks per actor. The DCCI format is unchanged (the op range grows).
RECORDING marks the source control recording on an actor. PATH (op 19) follows it for a biped: the unit's root motion under the recording, simulated
by recorded_paths.py and baked into campaign/cinematic_paths.bin (DCRP); value[0..3] the start pose, value[4] the floor track + 1 (#288, 0 none: a walk that keeps
within ZTRACK_MIN of its start height; DCRP v2 when any track is baked, else v1 as before). VPATH (op 22) follows it for a vehicle: arg object, aux the path number in
campaign/cinematic_vpaths.bin (DCCV, a list of DCVP v1 paths whose positions are model origins), baked by cinematic_vehicles.py from the recorded controls
and the vehicle's own physics (planes: recorded_paths.py plane solver; Warthog and Scorpion: the runtime mass point solver); the actor follows the six degree
of freedom pose (src/cinematic.c). A vehicle teleported while its recording is still running (object_teleport on a live recording keeps the thread) gets a
second VPATH baked from the controls that remain. Without the baker (no host compiler) vehicles hold their pose as before.
Conditional DESTROY has a recording token in aux, so a stale completion cannot
delete an actor that was re-created or started a different recording.
NEAR (op 23): cinematic_set_near_clip_distance, value[0] the distance (0 = the rasterizer default); cinematic_stop compiles to NEAR 0
(OpenCE cinematics.c:257). FADE (op 24): fade_in (arg 0) / fade_out (arg 1), aux the ticks, value[0..2] the colour. Both have arg/aux
checks in src/cinematic.c validate_event. Screen effects (convolution blur, filters) stay omitted (counted).
"""
import argparse
from collections import Counter
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht
import recorded_paths as rp
from convert_campaign import scripted_sound_durations, DEVFX_KEYS, silent_conversation_durations
from cutscene_profiles import normalize_representation, lod_code, hero_code, row_offset
import camera_overrides   # #319: the profile's camera edits, applied to the compiled events


def dynlight_off(row) -> bool:
    """#318: the profile row's `dynamic_lights` is Off (OP_LIGHTS); absent, Automatic or anything else is lit (the editor validates the value)."""
    return str((row or {}).get("dynamic_lights", "")).strip().lower() == "off"


NONE = 0xFFFFFFFF
BSP, CAMERA, CREATE, DESTROY, MOVE, SCALE, SOUND, MUSIC, MUSIC_STOP, CLEAR = range(1, 11)
SOUND_STOP = 20
SFX = 11
ANIMATION = 12
ATTACH, DETACH = 13, 14
VARIANT = 15
RECORDING = 16
BEAUTIFY = 17  # OpenCE object_beautify: per-object movie-star LOD flag
REPRESENTATION = 18  # editor override: Dreamcast card for a model that would otherwise be a mesh
LOD = 21  # editor override: the actor's character LOD, aux 1 high / 2 low (src/level.c placement_t.lod)
ANIMATION_TURN_MIN = math.radians(30.0)   # #144: a custom animation's net body turn committed at its end (cinematic.h animation_turn); a smaller one is a stance shift
PATH = 19  # a biped under a recorded unit control: the root motion of its clips along the recording (recorded_paths.py)
VPATH = 22  # a vehicle under a recorded unit control: the 6-DoF pose along the baked DCVP path (cinematic_vehicles.py), campaign/cinematic_vpaths.bin
COUNTDOWN = 42   # hs numeric_countdown_timer_set (aux 0, value[0] ms, value[1] auto start) / _stop (aux 1) / _restart (aux 2): src/cinematic.c OP_COUNTDOWN -> cinematic_frame_t.countdown_ms
FIRE_SOUND = 44   # #58: a recorded unit holds its primary trigger (control flag bit 11): arg the held weapon's fire sound, aux the shooter, value[0] the run's ticks, value[1] the shot period in ticks (src/cinematic.c OP_FIRE_SOUND -> CINEMATIC_FIRE_SOUND)
FIRE_SOUND_TICKS = 3600   # the longest run one FIRE_SOUND row carries (src/cinematic.c validate_event)
TRIGGER_BIT = 1 << 11   # units.h:116 _unit_control_weapon_primary_trigger_bit, replayed by recorded_animation_playback.c:570 apply_control_flags
FIRE = 41   # an actor's weapon fired at a point (command list shoot atom): arg the actor, aux the ticks, value[0..2] the target point, value[3] the muzzle node, value[4..6] the `primary trigger` marker in it (src/cinematic.c OP_FIRE -> CINEMATIC_FIRE)
MODEL_TINT = 40   # hs rasterizer_model_ambient_reflection_tint alpha red green blue: value[0..3] (src/cinematic.c OP_MODEL_TINT -> cinematic_frame_t.model_tint); cinematic_stop zeroes it (cinematics.c:250)
SCREEN_FX = 43   # hs cinematic_screen_effect_start (arg 0, aux the clear flag) / _stop (arg 1) / _set_filter (arg 2: value light lo hi, desaturation lo hi, additive, seconds) / _set_filter_desaturation_tint (arg 3: value[0..2]) / _set_video (arg 4: aux the overbright 0..2, value[0] the noise 0..1): src/cinematic.c OP_SCREEN_FX; convolution is not compiled (DEPARTURE)
NEAR = 23   # hs cinematic_set_near_clip_distance: value[0] the distance (0 = the default); cinematic_stop resets it (OpenCE cinematics.c:257)
FADE = 24   # hs fade_in (arg 0) / fade_out (arg 1): aux ticks, value[0..2] the colour (OpenCE player_effects.c:432-460)
HIDE = 25   # editor override 'Hide in cutscene': aux 1, the actor is never drawn (src/cinematic.c actor->hidden)
TITLE = 37  # hs cinematic_set_title: arg the title's string index (the help text), aux up_time ticks | 4096 when the title has no shadow (OpenCE cinematics.c:395-483; the HUD layout of convert_campaign's screen title)
EMOTION = 39   # hs unit_set_emotion <unit> <emotion>: arg the actor, aux the emotion index (src/cinematic.c OP_EMOTION -> the stand seat's emotions overlay clip at that frame)
SOUND_CLASS = 38   # hs sound_class_set_gain "<class substring>" <gain> <ticks>: arg the index in SCENE_SOUND_CLASSES, aux the ticks, value[0] the gain (src/cinematic.c OP_SOUND_CLASS -> level.c sndclass_set_gain)
SCENE_SOUND_CLASSES = ("", "ambient", "ambient_nature", "ambient_machinery", "unit_dialog", "unit_footsteps", "weapon_fire", "vehicle_engine", "projectile_impact",
                       "projectile_detonation", "device_door", "device_machinery", "music", "vehicle")   # the class strings the scenes of every map use (src/cinematic.c scene_sound_class)
LIGHTS = 45   # #318 editor override 'Dynamic lights' Off: aux 1, the actor takes no dynamic point light (src/cinematic.c actor->no_dynlight)
HERO = 36   # editor override 'Hero shadow': aux 1 force the hero shadow volume on, 2 force it off (src/cinematic.c actor->shadow_hero)
OFFSET = 26   # editor override 'Offset': aux 1, value[0..2] wu and value[3] yaw radians added to the drawn pose (src/cinematic.c actor->offset)
# hs camera_set_relative: emitted just before its CAMERA, same tick. arg = the object, value[0..2] = the object tag's "bounding offset". OpenCE
# camera_scripting.c:380-433 scripted_camera_update: every tick the camera point is placed relative to the object's bounding sphere centre
# (objects.c:3085: node 0's matrix applied to the bounding offset), world axes, the point's own orientation (the director undoes its offset rotation).
FOCUS = 27
# hs effect_new <effect> <cutscene flag> (effects.c effect_new_from_point_vector at the flag): arg the effe tag index, value[0..2] the flag position,
# value[3..4] its facing (yaw, pitch). src/cinematic.c hands it to level.c, which starts the effect's scripted instance of the BSP's .att (fx.c:
# events, particle blocks, and its parts: particle systems and sounds). The effect's sounds are also emitted as SFX rows of volume 0 at the same
# tick: never played by them (the effect plays them), they put the samples in the scene's preload list (src/cinematic.c cinematic_scene_sfx_tags).
EFFECT = 28
# An object an effect part makes (effects.c effect_generate_parts :1662-1704 object_new; x30's "space beam large" fires the covenant blast bolt projectile):
# CREATE of a synthetic object (PART_OBJECT_BASE + n) with its model at the event's location, then VELOCITY (arg the object, value[0..2] wu per SECOND)
# that src/cinematic.c integrates every tick: the part's velocity along the location's forward (effect_random_translational_velocity :2512-2560, the
# lower bound: no random here) plus a projectile's initial velocity (projectiles.c :584-592; initial = final: no deceleration :824). DESTROY when it has
# flown the projectile's maximum range. value[3..5] of the VELOCITY row: the detonation effe tags of the struck metals (DETONATION_MATERIALS, 0 none).
VELOCITY = 29
# hs player_effect_* (OpenCE effects/player_effects.c): the scripted camera shake and rumble the scenes drive. SHAKE: aux 0 player_effect_set_max_translation
# (value[0..2] horizontal, vertical, depth in wu: scripted_player_effect_set_translation :672), aux 1 player_effect_set_max_rotation (value[0..2] yaw, pitch, roll in
# DEGREES: :397 stores DEGREES_TO_RADIANS). RUMBLE: aux 0 player_effect_set_max_rumble (value[0..1] the two motors, rumble_player_set_scripted_values), aux 1
# player_effect_start (value[0] maximum intensity, value[1] attack time in SECONDS as the script gives it: :687 ticks = attack_time * 30), aux 2 player_effect_stop (value[0]
# duration, :711). src/cinematic.c hands them to level.c as CINEMATIC_PLAYER_EFFECT, where the same code as the in-level scripted effect runs (shake in set_camera, rumble.c).
SHAKE, RUMBLE = 30, 31
# hs device_set_position <machine> <value> (aux 0; OpenCE hs.c:7574 device_set_desired_position_evaluate -> devices.c) and device_set_power (aux 1; devices.c device_set_power): arg the machine's
# scenario object name index, value[0] the target position / the power, 0..1.
# src/cinematic.c hands it to level.c as CINEMATIC_DEVICE, which sets the campaign device's desired position and runs devices_update on the scene clock, so a machine that moves in
# the shot (a30's torpedo bridge in cutscene_bridge) is posed by the same code as in play. Only on a map that is not a10 (a10's movies draw machines at their bind pose).
DEVICE = 32
# hs effect_new_on_object_marker <effect> <object> <marker> (OpenCE hs_library_external.c:753 hs_effect_new_from_object_marker -> objects.c object_get_marker_by_name, effects.c
# effect_new_attached_from_markers): arg the effe tag index, aux the object, value[0..7] the marker in its node as Markers.attachment_models gives it (local xyz, quaternion xyzw, node
# index; a missing marker is node 0, objects.c:2123). src/cinematic.c hands it to level.c as CINEMATIC_EFFECT_MARKER, which resolves the marker on the posed actor and starts the effect
# there (att_effect_start). The effect's sounds ride along as the volume 0 preload rows of effect_new.
MARKER_EFFECT = 33
# hs camera_set_first_person <unit> (OpenCE camera_scripting.c:225 scripted_camera_set_first_person; each update :488 first_person_camera_fake ->
# first_person_camera.c:159 first_person_camera_for_unit_and_vector): the camera is at the unit's camera position (units.c:7413 unit_get_camera_position: a biped's
# sight position, its origin raised by the standing camera height, bipeds.c:992; a seated unit's parent seat camera marker, or the vehicle origin when the seat names
# none), looking along the unit's aiming vector, up from forward, 70 degrees; render_objects.c:497 draws neither the unit nor its children. arg the unit, aux the look
# track (a DCVP path in cinematic_vpaths.bin whose quaternion is the aiming vector, origin zero) or NONE (the unit's facing), value[0] the camera height, value[1..3]
# the camera marker in its node and value[4] the node (-1: the parent's origin), value[5] 1 when seated. A later CAMERA ends it (scripted_camera_set sets the mode).
FIRST_PERSON = 35
# a10's in-level handover after x20 (docs/CUTSCENE_CENSUS.md C2) is its own scene (campaign_maps/a10.py row "x20_handover", option tail), so that the skip window of x20
# ends before it; its shot is the unit's camera at the row's player_camera flag
HANDOVER_EYE_HEIGHT = 0.62   # characters\cyborg\cyborg 'standing camera height'
HANDOVER_FOV = 1.2217304706573486   # the same tag's 'camera field of view' (70 degrees)
# cinematic_x20 statements the baked scene does not run: wake (title_escape: the dc_bridge track wakes it), ai_place / vehicle_load_magic / ai_attach_free (AI actors: the pilot crewman,
# Keyes after the scene), the players' input and camera (campaign events), object_teleport of the players is -1 in eval already.
HANDOVER_NOT_COMPILED = ("wake", "ai_place", "ai_erase", "vehicle_load_magic", "ai_attach_free", "player_enable_input", "player_camera_control")
PART_OBJECT_BASE = 0x7000
SCENE_NAMES = ("x10", "x20", "x30", "x20_handover")   # a10's (campaign_maps/a10.py CINEMATIC_SCENES); a Compiler reads its map's table
SCENE_LOCKED = 0x100   # src/cinematic.h CINEMATIC_SCENE_LOCKED: the scene's bsp word, a scene START does not skip
SCENE_NO_BSP_OBJECTS = 0x200   # src/cinematic.h CINEMATIC_SCENE_NO_BSP_OBJECTS: the scene's `cinematic_suppress_bsp_object_creation true` (option "suppress_bsp_objects")
# DEPARTURE (user ruling 2026-10-28, OpenCE data clips; docs/CUTSCENE_CENSUS.md "x30 look-out nudge"). x30's look_out_hatch (custom animation of
# the Chief, graph 1911, model 1386) plays at chief_autumn_look_base: the Chief faces the pod's rear (teleport facing +pi/2, pod yaw -pi/2). The
# clip carries root motion (pelvis +0.24 wu toward the rear) and the head and hands then pass the rear interior panel (x -1.02) and the rear glass
# (x -1.004) by 0.04 to 0.09 wu. OpenCE keeps the same root translation (objects.c object_compute_node_matrices: node 0 from the animation unless
# the clip is world relative; this clip is not), so OpenCE clips the same way. Dreamcast departure: the drawn Chief moves 0.12 wu toward the pod's
# front (world -y at pod yaw -pi/2) for this clip only: OP_OFFSET starts with the clip and resets after its last frame. Margins after the nudge:
# 0.036 to the glass, 0.051 to the panel (pinned by tests/test_cutscene_lookout_nudge.py).
LOOKOUT_NUDGE_KEY = ("x30", "look_out_hatch", 1386)   # (scene, animation, model tag): 1386 = characters\cyborg\cyborg
LOOKOUT_NUDGE = (0.0, -0.12, 0.0)                    # world wu added to the drawn position (cinematic_models); 0.12 along the pod's forward


def lookout_nudge(scene, animation, model):
    """The drawn-pose offset of a custom animation under the look-out departure, None for every other clip."""
    return LOOKOUT_NUDGE if (scene, animation, model) == LOOKOUT_NUDGE_KEY else None
# hs function -> (opcode, aux, argument count)
PLAYER_EFFECTS = {"player_effect_set_max_translation": (SHAKE, 0, 3), "player_effect_set_max_rotation": (SHAKE, 1, 3), "player_effect_set_max_rumble": (RUMBLE, 0, 2),
                  "player_effect_start": (RUMBLE, 1, 2), "player_effect_stop": (RUMBLE, 2, 1)}
_effect_sound_cache = {}
_effect_object_cache = {}
MAP = "a10"   # the map whose tags the helpers below read (main --map)
# #96: object tag path -> its place among the tags with emitters that share its model (export_attachments.py report["cinematic_templates"], 0 / absent: the only one);
# main reads it from the map's attachments.json (the attachments stage runs first)
TEMPLATE_ORDS = {}
TEMPLATE_SHIFT = 6   # CREATE value[7] bits 6-9 (src/cinematic.h CINEMATIC_TEMPLATE_SHIFT)
# #96: OpenCE object types whose drawn nodes interpolate (object_types.h:50 _object_mask_cannot_interpolate is projectile, scenery, machine, control, light fixture,
# placeholder, sound scenery): object_set_scale's frame count ramps the drawn scale for these only (objects.c:1910 -> :1490); the others snap
SCALE_INTERPOLATES = ("biped", "vehicle", "weapon", "equipment", "garbage")


# The projectile stops where it hits the structure (projectiles.c projectile_collision :1501-1640): the material response of the struck material type
# (projectile.material_responses[material_type]) is `detonate` for every material of the covenant blast bolt, with a detonation effect for the three
# metals (material types 5 metal hollow, 6 metal thin, 7 metal thick: the Autumn's hull). The runtime (level.c cinematic_projectiles) traces the
# bolt against the scene BSP's collision, hides it at the hit and starts the detonation effect there.
DETONATION_MATERIALS = (5, 6, 7)


def effect_object_parts(tag_index):
    """[(start seconds, model tag, speed wu/tick, range wu, detonation effe tags of DETONATION_MATERIALS (0 none))] of the object (proj) parts of an effe tag's events, events timed by their lower bounds."""
    sync_map_caches()
    if tag_index not in _effect_object_cache:
        if not getattr(effect_sound_tags, "tags", None):
            effect_sound_tags.tags = ht.load_map(MAP).tags
        tags = effect_sound_tags.tags
        out, at = [], 0.0
        if 0 <= tag_index < len(tags) and tags[tag_index].cls == "effe":
            for ev in tags[tag_index].node["events"]:
                at += float(ev["delay bounds"][0])
                for part in ev["parts"]:
                    dep = part["type"]
                    if not dep or dep.cls != "proj":
                        continue
                    proj = dep.tag.node
                    model = proj["model"]
                    if not model:
                        continue
                    speed = float(part["velocity bounds"][0]) + float(proj["initial velocity"])
                    responses = list(proj["projectile material response"])
                    detonation = tuple(
                        responses[m]["detonation effect"].tag.index if m < len(responses) and responses[m]["detonation effect"] else 0
                        for m in DETONATION_MATERIALS)
                    out.append((at, model.tag.index, speed, float(proj["maximum range"]), detonation))
                at += float(ev["duration bounds"][0])
        _effect_object_cache[tag_index] = out
    return _effect_object_cache[tag_index]


def effect_sound_tags(tag_index):
    """snd! tag indices of every event part of an effe tag (the map's tags)."""
    sync_map_caches()
    if tag_index not in _effect_sound_cache:
        if not getattr(effect_sound_tags, "tags", None):
            effect_sound_tags.tags = ht.load_map(MAP).tags
        tags = effect_sound_tags.tags
        out = []
        if 0 <= tag_index < len(tags) and tags[tag_index].cls == "effe":
            for ev in tags[tag_index].node["events"]:
                for part in ev["parts"]:
                    dep = part["type"]
                    if dep and dep.cls == "snd!" and dep.tag.index not in out:
                        out.append(dep.tag.index)
        _effect_sound_cache[tag_index] = out
    return _effect_sound_cache[tag_index]


def device_effect_sound(node, key):
    """convert_campaign.device_effect_sound over a halotags node (its references are Tag objects, not the DCTG pack's dense indices): the snd! a device effect plays
    (devices.c device_effect_new :929-970), the dependency itself, else the first snd! part of the effe; NONE without."""
    try:
        ref = node[key]
    except KeyError:
        return NONE
    if not ref:
        return NONE
    if ref.cls == "snd!":
        return ref.tag.index
    sounds = effect_sound_tags(ref.tag.index) if ref.cls == "effe" else ()
    return sounds[0] if sounds else NONE


PATH_SAMPLE = struct.Struct("<3h2B")   # x and y from the start in 1/1024 wu, yaw in pi / 32768, clip number, frame
PATH_NAME = 48
MAX_PATHS = 64
MAX_PATH_TICKS = 1024   # src/cinematic.c CINE_PATH_TICKS: the hangar marines' walks are 613 and 637 ticks
ZTRACK_MIN = 0.75       # wu (#288): a walk whose floor stays this near its start height bakes no track: level.c's floor snap (1 wu up and down round the
                        # held height) already stands it on the floor (a10's walks reach 0.74 wu: a10 stays DCRP v1, byte-identical)
ZTRACK_STEP = 0.5       # wu in one tick: a walk does not climb or drop this much; a track that does found another surface (c10 x50's Flood: 0.9..1.1) and is not baked
ZTRACK_SCALE = 256      # i16 per wu: +-128 wu from the start
MAX_ZTRACKS = 64        # src/cinematic.c CINE_ZTRACK_COUNT
MAX_VPATHS = 48         # src/cinematic.c CINE_VPATH_COUNT
MAX_VPATH_TICKS = 2048  # src/cinematic.c CINE_VPATH_TICKS
# Scripts `wake`d in parallel with the cutscene thread that the compiler plays inline from their wake tick (the woken thread never advances the camera thread); a10's,
# another map lists its own in its module's CINEMATIC_WAKE_INLINE:
# the bridge crew, the hangar's Warthog / Scorpion / Pelican runs and the marines running past (hangar_1, hangar_2: OpenCE hs_wake starts a thread beside the caller)
# x30 (2026-10-21): the Autumn's pyro and the Covenant fire (autumn_ext wakes heavy_fire_1 / _2 and pass_pyro, minimum_safe_distance safe_pyro, buck_up
# approach_setup): their effect_new calls are the explosions and the space beams the scene shows
SPEAKER_SUFFIX_MODELS = {"chief": "characters" + chr(92) + "cyborg" + chr(92) + "cyborg", "monitor": "characters" + chr(92) + "monitor" + chr(92) + "monitor"}   # F-CINE-MOUTH-SPEAKER: the tag suffix -> the speaker's model
WAKE_INLINE = ("x10_crew_", "x10_hog_", "x10_tankpel", "tank_run_", "heavy_fire_", "pass_pyro", "safe_pyro", "approach_setup")
EVENT = struct.Struct("<4I8f")
KINDS = {"scenery": ("scenery", "scenery palette", 0), "biped": ("bipeds", "biped palette", 1),
         "vehicle": ("vehicles", "vehicle palette", 2), "equipment": ("equipment", "equipment palette", 3),
         "weapon": ("weapons", "weapon palette", 4),
         # the inventory's "object type" of a device is "device machine" / "device control" (OpenCE object type names); the keys "machine" and
         # "control" never matched, so no machine was ever created (x10 space_display at 690, x10_light_1-4, x10_hangar_light_1/2). The inventory
         # has no light fixture table, so "device light fixture" (.pl kind 7) is not listed.
         "device machine": ("machines", "machine palette", 5), "device control": ("controls", "control palette", 6)}


_motion_cache = {}
BASE_SEATS = ("asleep", "alert", "stand", "crouch", "flee", "flaming")   # OpenCE units.c:7811 base_seat_labels; any other label makes magic_seat_index NONE (:7779 seat_label_to_base_seat_index)
NO_EMITTER = 32   # CREATE value[7] bit (src/cinematic.h CINEMATIC_NO_EMITTER): the actor's OWN object tag has no pctl / effe attachment
HELD_BASE = 0x8000   # src/cinematic.h CINEMATIC_HELD_BASE: object index of the weapon a biped holds = this + the biped's (cinematic.c destroys it with the holder)
_held_cache = {}
_cache_map = []   # the MAP the per-tag caches above were filled for (sync_map_caches)


def sync_map_caches():
    """The caches are keyed by tag index only, so a map switch (campaign_cutscene_audio.build sets MAP to a30) must drop them and the loaded tags;
    otherwise the next map (a10) reads the other map's tags: no held weapons, no seat idles, no footsteps (test order dependence, 2026-10-28)."""
    if _cache_map[:1] == [MAP]:
        return
    _cache_map[:] = [MAP]
    for cache in (_effect_sound_cache, _effect_object_cache, _motion_cache, _held_cache):
        cache.clear()
    for fn in (biped_motion, effect_sound_tags):
        fn.__dict__.pop("tags", None)


def map_tags():
    sync_map_caches()
    if not hasattr(biped_motion, "tags"):
        biped_motion.tags = {t.index: t for t in ht.load_map(MAP).tags}
    return biped_motion.tags


def own_emitters(tag):
    """True when an object tag has a pctl / effe attachment (OpenCE objects.c:3416-3514 attachments_new makes every attachment from the object's OWN tag; export_attachments.py
    emits the owner_kind 4 templates by MODEL tag, so objects of other tags on that model (a weapon, a shotgun on the scenery rifle's model) must not run them)."""
    return any(a["type"] is not None and a["type"].cls in ("pctl", "effe") for a in tag.node["attachments"])


def held_weapon(tag, weapon_tag=None):
    """-> (weapon model tag object, weapon class name, hand marker) of the first initial weapon of a bipd tag that its stand seat can
    hold, else None (unarmed). OpenCE units.c:2642 unit_new -> unit_add_initial_weapons (:2457) puts the bipd's `initial weapons` in the
    inventory; unit_add_weapon_to_inventory (:8414) refuses one the stand seat has no weapon class for (unit_set_or_test_seat_and_weapon_label
    :8151, the last matching class wins); units.c:7675 attaches the ready weapon to the class's hand marker. The class name is also the
    clip family ("stand rifle idle"): the weapon label of unit_get_current_weapon_label (:10163), "unarmed" without one.
    weapon_tag (#148): an actor's unit holds its actor variant's weapon instead (OpenCE ai/actors.c:2440-2455: the variant's ranged combat weapon, added with
    _unit_add_weapon_replace), the same seat rule."""
    sync_map_caches()
    key = tag if weapon_tag is None else (tag, weapon_tag)
    if key in _held_cache:
        return _held_cache[key]
    result = None
    try:
        node = map_tags()[tag].node
        graph = node["animation graph"]
        weapons = [entry["weapon"].tag for entry in node["weapons"] if entry["weapon"]] if weapon_tag is None else [map_tags()[weapon_tag]]
        for weapon_node in weapons:
            label = (weapon_node.node["label"] or "").lower()
            found = None
            for seat in graph.tag.node["units"]:
                if seat["label"].lower() != "stand":
                    continue
                for cls in seat["weapons"]:
                    if any((wt["label"] or "unarmed").lower() == label for wt in cls["weapon types"]):
                        found = cls
            model = weapon_node.node["model"]
            if found is not None and (found["hand marker"] or "") and model:
                result = (model.tag, found["name"].lower(), found["hand marker"], label, weapon_node)   # label: weapon_get_label (weapons.c:772), for seat_class_idle
                break
    except (KeyError, ValueError, AttributeError):
        result = None
    _held_cache[key] = result
    return result


def weapon_fire_sound(weapon):
    """-> (snd! tag index, shot period in ticks) of a weap tag's primary trigger, (None, 0.0) without: the first firing effect's sound (export_weapons.effect_sound: the snd! itself,
    else the effe's first snd! part) and TICKS_PER_SECOND / the final `maximum rate of fire` (weapons.c:1970-1972)."""
    try:
        trigger = weapon.node["triggers"][0]
        rate = float(trigger["maximum rate of fire"][1])
        dep = trigger["firing effects"][0]["firing effect"] if trigger["firing effects"] else None
    except (KeyError, IndexError, TypeError, AttributeError):
        return None, 0.0
    sound = None
    if dep and dep.cls == "snd!":
        sound = dep.tag.index
    elif dep and dep.cls == "effe":
        sound = next((p["type"].tag.index for ev in dep.tag.node["events"] for p in ev["parts"] if p["type"] and p["type"].cls == "snd!"), None)
    if sound is None or rate <= 0.0001:
        return None, 0.0
    return sound, min(30.0 / rate, 60.0)


def seat_class_idle(tag, seat_label):
    """-> the antr animation name a unit idles with in a vehicle seat, else None. OpenCE unit_enter_seat (units.c:3130-3139) -> unit_set_or_test_seat_and_weapon_label
    (:8151): in the unit's graph the seat of that label (_stricmp) and the weapon class one of whose weapon types has the weapon's label ("unarmed": an empty type
    label); none: again with no label (any class with a type); the last match wins. The idle is that class's animation slot 0 BY INDEX, so a seat may idle on
    another seat's clip: c10's marine P-riderRB / LB / RM rifle class points at "P-riderLM rifle idle"."""
    try:
        node = map_tags()[tag].node
        graph = node["animation graph"].tag.node
        held = held_weapon(tag)
        weapon_label = held[3] if held else "unarmed"
        for want in (weapon_label, None):
            found = None
            for seat in graph["units"]:
                if (seat["label"] or "").lower() != seat_label.lower():
                    continue
                for cls in seat["weapons"]:
                    for wt in cls["weapon types"]:
                        label = (wt["label"] or "").lower()
                        if want is None or (want == "unarmed" and not label) or label == want.lower():
                            found = cls
                            break
            if found is not None:
                slots = found["animations"]
                idle = slots[0]["animation"] if len(slots) else None
                animations = graph["animations"]
                return animations[idle]["name"] if idle is not None and 0 <= idle < len(animations) else None
    except (KeyError, ValueError, AttributeError, TypeError):
        pass
    return None


def seat_name_idle(motion, seat_label):
    """The pre-2026-11-05 seat clip rule, kept for a10 only (frozen): the first "<seat> <unarmed / rifle / pistol / fixed> idle" the graph has by name."""
    return next((f"{seat_label} {suffix}" for suffix in ("unarmed idle", "rifle idle", "pistol idle", "fixed idle")
                 if motion and f"{seat_label} {suffix}" in motion[0]), None)


def camera_transition_ticks(value):
    """The ticks a camera_set transition really takes: (short)ticks / 30 whole seconds, times 30 (camera_scripting.c:283, :297, :370)."""
    ticks = int(round(value))
    ticks = ((ticks + 0x8000) & 0xFFFF) - 0x8000   # the (short) cast of the hs word
    return max(0, int(ticks / 30)) * 30           # C division truncates toward zero; a negative timer is no transition


def biped_motion(tag, catalog):
    """(clips, weapon label, moving turning speed, cosine stationary turning threshold) of a bipd tag, or None."""
    sync_map_caches()
    if tag in _motion_cache: return _motion_cache[tag]
    result = None
    try:
        if not hasattr(biped_motion, "tags"):
            biped_motion.tags = {t.index: t for t in ht.load_map(MAP).tags}
        node = biped_motion.tags[tag].node
        graph = node["animation graph"]
        _, animations = catalog.graph(graph.id & 0xFFFF)
        clips = rp.clips_of(animations)
        # permutation aware (src/anim.c find_name_or_permutation): the captain's graph has 'stand unarmed idle%1' only
        held = held_weapon(tag)
        real = held[1] if held else "unarmed"   # the unit's real weapon label (unit_get_current_weapon_label); the others stay as fallbacks
        label = next((l for l in (real, "pistol", "rifle", "unarmed")
                      if rp.find_clip(clips, f"stand {l} idle") or rp.find_clip(clips, f"alert {l} idle")), None)
        if label:   # an idle of either base seat: recorded_paths.simulate_biped clip_for falls back stand -> alert (cyborg_unarmed has "alert unarmed idle" only)
            result = clips, label, float(node["moving turning speed"]), float(node["cosine stationary turning threshold"])
    except (KeyError, ValueError, AttributeError):
        result = None
    _motion_cache[tag] = result
    return result


def object_bounding_offsets(root):
    """{object tag index: (x, y, z)} the obje "bounding offset" of every object tag in tags.pak (OpenCE objects.c:3085 bounding_sphere_center)."""
    blob = (root / "tags.pak").read_bytes()
    if blob[:4] != b"DCTG":
        raise ValueError("missing DCTG object pack")
    offset = ht.schema().fields("Object")["bounding offset"][0] + 12
    result = {}
    for i in range(struct.unpack_from("<I", blob, 4)[0]):
        tag, cls, start, size = struct.unpack_from("<I4sII", blob, 8 + i * 16)
        if cls[::-1] not in (b"scen", b"bipd", b"vehi", b"eqip", b"weap", b"mach", b"ctrl"):
            continue
        if size >= offset + 12 and start + size <= len(blob):
            result[tag & 0xFFFF] = struct.unpack_from("<3f", blob, start + offset)
    return result


def object_models(root):
    """Generic object model dependency, using its schema offset in packed tags."""
    blob = (root / "tags.pak").read_bytes()
    if blob[:4] != b"DCTG":
        raise ValueError("missing DCTG object pack")
    models = {x["tag"] for x in json.loads((root / "models.json").read_text())}
    offset = ht.schema().fields("Object")["model"][0] + 12
    result = {}
    for i in range(struct.unpack_from("<I", blob, 4)[0]):
        tag, cls, start, size = struct.unpack_from("<I4sII", blob, 8 + i * 16)
        if cls[::-1] not in (b"scen", b"bipd", b"vehi", b"eqip", b"weap", b"mach", b"ctrl"):
            continue
        if size < offset + 4 or start + size > len(blob):
            raise ValueError("truncated object tag")
        model = struct.unpack_from("<I", blob, start + offset)[0] & 0xFFFF
        if model in models:
            result[tag] = model
    return result


class Compiler:
    # a10's scene table and woken scripts until __init__ reads the map's (a Compiler made with __new__ in the tests is a10's)
    scene_names = SCENE_NAMES
    wake_inline = WAKE_INLINE
    scene_options, difficulty = {}, 1

    def __init__(self, inventory, scripts, audio, models, animations=None, recordings=None, profile=None,
                 model_names=None, emit_redundant_representation=False, baker=None, bounding_offsets=None, scenes=None, map_name="a10"):
        import campaign_maps
        self.inventory = inventory
        # the map module's CINEMATIC_WAKE_INLINE (script name prefixes), else a10's WAKE_INLINE
        self.map_name = map_name
        self.wake_inline = tuple(getattr(campaign_maps.load(map_name), "CINEMATIC_WAKE_INLINE", WAKE_INLINE))
        self.baked_places = getattr(campaign_maps.load(map_name), "CINEMATIC_BAKED_PLACES", {})   # F-C10-X50: scene name -> ai_place rows baked as actors
        self.scenes = scenes if scenes is not None else campaign_maps.cinematic_scenes(campaign_maps.load(map_name))
        self.scene_names = [row[0] for row in self.scenes]
        self.scene_options, self.difficulty = {}, 1
        self.bounding_offsets = bounding_offsets or {}   # object_bounding_offsets: camera_set_relative's focus
        self.part_objects = 0                             # effect part objects made so far (PART_OBJECT_BASE + n)
        self.baker = baker   # cinematic_vehicles.Baker, or None: vehicle recordings are not replayed
        self.vpaths, self.vpath_keys, self.vpath_report, self.bake_errors, self.unreplayed = [], {}, [], [], []
        self.teleported, self.live_vehicle = {}, {}
        self.vehicle_kinds = {m["vehi_tag"] & 0xFFFF: m["path"] for m in baker.model["types"]} if baker else {}
        self.model_tags = set(models)
        self.object_model = dict(models)   # object tag -> its model tag (baked_place's actor variant units, #148)
        self.held_variant = {}             # scene object -> its actor variant's weapon tag (#148: attach_held_weapons holds it, not the unit's initial weapons)
        self.model_names = model_names or {}
        self.emit_redundant_representation = emit_redundant_representation
        self.representation_events = self.representation_suppressed = 0
        self.lod_events = 0
        self.hero_events = 0
        self.lights_events = 0
        self.hide_events = 0
        self.offset_events = 0
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.scripts = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}
        # OpenCE game_sound.c scripted_sound_new uses snd!'s longest permutation
        # milliseconds, truncated to 30 Hz ticks. Playback samples can be
        # shorter (or one of several permutations), so do not time HSC waits
        # from converted AICA sample counts.
        # a sound the console has no clip for (a map whose dialogue stream is not built yet: d40) keeps its source length: the scene's timing is OpenCE's, only the voice is missing
        self.durations = {**silent_conversation_durations(audio), **scripted_sound_durations(audio, map_name)}
        self.streamed = set()
        self.dialogue_tags = set()
        self.dialogue_paths = {}   # tag -> sound path, for the speaker named by the tag's suffix (none_speaker)
        for e in audio["entries"]:
            if e["pak"] in ("dialog", "music", "cutscene"):
                self.streamed.add(e["tag"])
            if e["sound"].startswith("sound\\dialog\\"):
                self.dialogue_tags.add(e["tag"])
                self.dialogue_paths[e["tag"]] = e["sound"]
        self.templates = {}
        self.animation_end, self.animation_name = {}, {}   # per scene (compile_scene resets them); here for callers that create without a scene
        self.seats, self.seat_loop = {}, {}
        self.game_skips, self.stop_origin = [], {}
        self.profile = profile or {"schema": 2, "id": "", "name": "Source", "actors": [], "placements": []}
        self.animations = animations
        self.recordings = recordings or []
        self.paths, self.path_keys, self.object_tags = [], {}, {}
        self.path_users = set()   # (path number, the unit's object tag) of every PATH event: the unit that walks the path must hold its clips (main's check)
        self.ztracks, self.ztrack_keys, self.path_floor_end, self.floor_colls = [], {}, {}, {}   # #288: the recorded paths' floor tracks (floor_track)
        self.floor_dir = None   # main: assets_build/<map>/bsp (the BSPs' .dcc collision); None bakes no track
        self.path_segments = {}   # simulate_recording: key -> the segments of a long walk [(tick offset, path number, x, y, yaw)]
        self.active_models = {}
        self.markers = None
        for index, row in enumerate(inventory["object names"]):
            kind = KINDS.get(row["object type"])
            if not kind or row["object index"] < 0:
                continue
            placements, palettes, kind_id = kind
            placement = inventory[placements][row["object index"]]
            palette = placement["type"]
            if palette < 0:
                continue
            tag = inventory[palettes][palette]["name"]["tag_index"] & 0xFFFF
            self.object_tags[index] = tag
            if tag in models:
                self.templates[index] = (models[tag], [*placement["position"], *placement["rotation"], 1.0, float(kind_id)],
                                         placement.get("desired permutation", 0))

    def none_speaker(self, tag):
        """F-CINE-MOUTH-SPEAKER (ADDITION, not OpenCE): a dialogue line whose script source is `none` (sound_impulse_start ... none: scripted_sound_new game_sound.c:525-583 plays it unspatialized,
        sound_manager.c:3701-3710 moves no mouth) gets the speaker its tag names (`..._030_chief`, `..._310_monitor`) when exactly one object of that character exists in the scene, else -1 (no mouth).
        a10 too (her order 2026-11-05)."""
        match = re.search(r"_\d+_([a-z]+)$", self.dialogue_paths.get(tag, ""))
        model = SPEAKER_SUFFIX_MODELS.get(match.group(1)) if match else None
        if not model:
            return -1
        found = [i for i in sorted(self.exists) if i in self.templates and self.model_names.get(self.active_models.get(i, self.templates[i][0])) == model]
        return found[0] if len(found) == 1 else -1

    def music_path(self, tag):
        return ht.load_map(MAP).tags[tag].path

    def music_carry(self, tag):
        """F-CINE-MUSIC-WAKE (Lead 2026-11-05): the music loops the map module's CINEMATIC_MUSIC_CARRY names (the sound's last path part) go on into the level when the scene ends, as OpenCE (the
        music script is its own thread, game_sound.c:748-794). MUSIC value[0] = 1; the runtime reads it once Senior adds the carry (cinematic.c / level.c teardown). Unmarked music ends with the scene."""
        import campaign_maps
        names = getattr(campaign_maps.load(self.map_name), "CINEMATIC_MUSIC_CARRY", ())
        return bool(names) and self.music_path(tag).rsplit(chr(92), 1)[-1] in names

    def permutation_variant(self, model, region, permutation):
        """The variant number of the model's permutation named `permutation` in the region named `region` (model_region_permutation.variant_number), None when the model has none."""
        cache = self.__dict__.setdefault("_permutation_variants", {})
        if model not in cache:
            rows = {}
            try:
                node = ht.load_map(MAP).tags[model].node
                for r in node["regions"]:
                    rd = dict(r)
                    for p in rd["permutations"]:
                        pd = dict(p)
                        rows[(str(rd.get("name", "")).lower(), str(pd.get("name", "")).lower())] = int(pd.get("permutation number", 0))
            except (KeyError, IndexError, TypeError, AttributeError):
                rows = {}
            cache[model] = rows
        rows = cache[model]
        if (region, permutation) in rows:
            return rows[(region, permutation)]
        return next((v for (r, p), v in rows.items() if p == permutation), None)

    def sound_distances(self, tag):
        """(minimum, maximum) distance in wu of a snd!: its own value, else its sound class's (sound/sound_definitions.c sound_definition_get_minimum_distance :71-81 and
        _maximum_distance :59-69). A scripted sound with a source object is heard from the camera with these (level.c, dialogue.c dialogue_play_at)."""
        import ambient_bank as ab
        cache = self.__dict__.setdefault("_sound_distances", {})
        if tag not in cache:
            node = ht.load_map(MAP).tags[tag].node
            cache[tag] = tuple(float(v) for v in ab.snd_distances(node["minimum distance"], node["maximum distance"], str(node["sound class"]).replace("_", " ")))
        return cache[tag]

    def floor_track(self, arg, number, tick, values):
        """#288: the floor under a PATH use -> its track + 1 (0 none). OpenCE walks the biped under the recording through its physics, on the floor;
        the DCRP sample has no height, so a walk up a ramp (d20 captain: the Chief climbs 1.4 wu to Keyes) sank into it, past level.c's 1 wu floor snap.
        Traced down through the shot BSP's collision (arena_bake.Coll, the .dcc beside the BSP) under every sample, each from the one before (a ramp, a
        step); a path that follows another on the same unit starts where the runtime has it: that path's end height (src/cinematic.c update_paths)."""
        x0, y0, z0 = (float(v) for v in values[:3])
        end = self.path_floor_end.get(arg)
        if end and abs(end[0] - x0) < 0.1 and abs(end[1] - y0) < 0.1 and abs(end[2] - z0) < 1e-3:
            z0 = end[3]   # its height was held by the bake (end[2]), the runtime stands it on the last track's floor
        names, rows = self.paths[number]
        dz, track = [0] * len(rows), 0
        try:
            if self.floor_dir is not None:
                name = self.bsp_name()
                coll = self.floor_colls.get(name)
                if coll is None and (self.floor_dir / (name + ".dcc")).exists():
                    import arena_bake
                    coll = self.floor_colls[name] = arena_bake.Coll(self.floor_dir / (name + ".dcc"))
                if coll is not None:
                    z = z0
                    for k, r in enumerate(rows):
                        f = coll.floor(x0 + r[0] / 1024.0, y0 + r[1] / 1024.0, z, below=1.0, above=0.5)
                        z = f if f is not None else z
                        dz[k] = max(-32767, min(32767, int(round((z - z0) * ZTRACK_SCALE))))
        except (KeyError, IndexError, OSError, AssertionError):
            dz = [0] * len(rows)
        if any(abs(b - a) > ZTRACK_STEP * ZTRACK_SCALE for a, b in zip(dz, dz[1:])):
            self.approximations["recorded_path_floor_jump_not_baked"] += 1   # held height, as before (level.c's 1 wu snap)
            dz = [0] * len(rows)
        if max(abs(v) for v in dz) > ZTRACK_MIN * ZTRACK_SCALE:
            key = tuple(dz)
            if key not in self.ztrack_keys:
                if len(self.ztracks) >= MAX_ZTRACKS:
                    raise ValueError(f"more than {MAX_ZTRACKS} recorded path floor tracks")
                self.ztrack_keys[key] = len(self.ztracks)
                self.ztracks.append(dz)
            track = self.ztrack_keys[key] + 1
        self.path_floor_end[arg] = (x0 + rows[-1][0] / 1024.0, y0 + rows[-1][1] / 1024.0, float(values[2]), z0 + dz[-1] / ZTRACK_SCALE)
        return track

    def emit_at(self, tick, op, arg=0, aux=0, values=()):
        if len(self.events) >= 8192:
            raise ValueError("cinematic event bound exceeded")
        if op == PATH and arg != -1 and self.object_tags.get(arg) is not None:
            self.path_users.add((aux & NONE, self.object_tags[arg]))
        if op == PATH and arg != -1 and len(values) >= 3 and 0 <= aux < len(self.paths):
            values = (*values[:4], float(self.floor_track(arg, aux, tick, values)))
        self.events.append((round(tick), op, arg & NONE, aux & NONE, *values, *([0.0] * (8 - len(values)))))

    def emit(self, op, arg=0, aux=0, values=()):
        self.emit_at(self.tick, op, arg, aux, values)

    def create(self, index, anew=False):
        if index == -1:
            return
        if index in self.exists:
            if not anew:
                return  # OpenCE hs_object_create warns and keeps the old object.
            if index in self.active:
                self.emit(DESTROY, index)
                self.active.pop(index)
            self.recording_end.pop(index, None)
        self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
        self.exists.add(index)
        for table in (getattr(self, "animation_end", {}), getattr(self, "animation_name", {})):
            table.pop(index, None)   # a new object plays no user animation
        for table in (getattr(self, "seats", {}), getattr(self, "seat_loop", {}), getattr(self, "seated", {}), getattr(self, "aim", {}), getattr(self, "recording_live", {})):
            table.pop(index, None)   # nor has it a magic seat (units.c:2563 unit_new: magic_seat_index NONE), a seat in a vehicle or an aim of its own
        template = self.templates.get(index)
        if template:
            model, values, variant = template
            slot = camera_overrides.profile_scene(self.scene_names, self.scene_index)   # #319: the editor's slot (d20's captain = x20), not the table name
            override = next((row for row in self.profile.get("actors", [])
                             if row.get("scene") == slot and row.get("object_index") == index), {})
            model = int(override.get("model_tag", model))
            variant = int(override.get("variant", variant))
            representation = normalize_representation(override.get("representation"))
            hidden = override.get("cutscene_hidden") is True
            if model not in self.model_tags:
                raise ValueError(f"cutscene profile model tag {model} missing for object {index}")
            own = getattr(self, "object_tags", {}).get(index)
            if own is not None and own in map_tags() and not own_emitters(map_tags()[own]):
                values = [*values[:7], float(int(values[7]) | NO_EMITTER)]   # its own tag has no emitter: att_cinematic runs no template of the shared model
            elif MAP != "a10" and own is not None and own in map_tags() and TEMPLATE_ORDS.get(map_tags()[own].path):
                values = [*values[:7], float(int(values[7]) | TEMPLATE_ORDS[map_tags()[own].path] << TEMPLATE_SHIFT)]   # #96: only its own tag's templates of the shared model
            self.emit(CREATE, index, model, values)
            if hidden:   # first, so src/cinematic.c cinematic_model_uses never counts the actor's model as drawn
                self.emit(HIDE, index, 1)
                self.hide_events += 1
                representation = None
            # OpenCE objects.c: placement variant_number = scenario desired permutation, used by
            # object_choose_random_region_permutations (johnson: variant 100, the sgt_johnson permutations).
            if variant:
                self.emit(VARIANT, index, variant & 0xFFFF)
            # Emitted only when the choice differs from the model's default (the mesh, for every model): Card.
            if representation and (self.emit_redundant_representation or representation == "card"):
                self.emit(REPRESENTATION, index, 2 if representation == "card" else 1)
                self.representation_events += 1
            elif representation:
                self.representation_suppressed += 1   # equals the runtime default for this model
            lod = lod_code(override)
            if lod:
                self.emit(LOD, index, lod)
                self.lod_events += 1
            force = hero_code(override)
            if force:
                self.emit(HERO, index, force)
                self.hero_events += 1
            if dynlight_off(override):
                self.emit(LIGHTS, index, 1)
                self.lights_events += 1
            move, turn = row_offset(override)
            if any(move) or turn:   # a drawn-pose nudge only: the actor's own position (and its PATH origin) is untouched
                self.emit(OFFSET, index, 1, (*move, math.radians(turn)))
                self.offset_events += 1
            self.active[index] = list(values)
            self.active_models[index] = model
            self.peak = max(self.peak, len(self.active))
            if self.peak > 128:
                raise ValueError("cinematic exceeds 128 active actor bound")
        elif index != -1:
            self.approximations["object_without_renderable_model"] += 1

    def simulate_recording(self, index, recording, skip=0):
        """-> (path number, (x, y, z, yaw)) when the unit is a biped whose own clips can be walked along the recording, else None.
        The simulation is recorded_paths.simulate_biped from the unit's pose at this tick, assuming it stands in its seat's idle.
        skip: ticks the recording had already run when the unit was teleported (object_teleport keeps the recording thread, OpenCE
        recorded_animations_update does not know about the teleport): the controls that remain walk on from the flag."""
        template = self.templates.get(index)
        row = self.recordings[recording] if recording < len(self.recordings) else ()
        if not template or template[1][7] != 1.0 or len(row) < 5 or self.animations is None:
            return None
        motion = biped_motion(self.object_tags.get(index), self.animations)
        pose = self.active.get(index) or template[1]
        start = (pose[0], pose[1], pose[2], pose[3])
        if not motion: return None
        clips, label, turn_speed, cosine = motion
        try:
            controls, _ = rp.decode(row[4], row[3], row[0])
        except ValueError:
            return None
        controls = controls[skip:]
        if len(controls) < 2:
            return None
        # a custom animation still playing (x10_crew_salute_1/_2: stand_salute, then recording_play at once) holds the unit until its last
        # frame (units.c:8054, :10445): the controls of those ticks change nothing but the clock (recorded_paths.simulate_biped `held`)
        held = max(0, min(len(controls), self.animation_end.get(index, self.tick) - self.tick))
        user = user_frame = None
        if held:
            clip_name, clip_start = self.animation_name.get(index, ("", self.tick))
            user = rp.find_clip(clips, clip_name) if clip_name else None
            user_frame = self.tick - clip_start
            self.approximations["recorded_biped_held_by_custom_animation"] += 1
            if user is None:
                self.approximations["recorded_biped_custom_animation_without_root_motion"] += 1
        seat = self.seats.get(index)   # unit_set_seat: the base seat of the clip family the controls play in (units.c:10316)
        key = (recording, self.object_tags[index], round(pose[3], 3), skip, held, user.name if user else None, user_frame, seat)
        if key not in self.path_keys:
            if len(self.paths) >= MAX_PATHS: return None
            samples = rp.simulate_biped(controls, 0.0, 0.0, pose[3], clips, label, turn_speed, cosine,
                                        held=held, user=user, user_frame=user_frame or 0, magic_seat=seat)
            if not samples: return None
            # a walk longer than a DCRP path holds (MAX_PATH_TICKS ticks within 32 wu of its start: c10 x50's marines walk up to 117 s) is cut into consecutive paths,
            # each a PATH event at its tick from where the one before ended; a walk that fits is one path, its cache key as before
            segments, first = [], 0
            while first < len(samples):
                ox, oy = samples[first][0], samples[first][1]
                last = first + 1
                while last < len(samples) and last - first < MAX_PATH_TICKS and abs(samples[last][0] - ox) < 31 and abs(samples[last][1] - oy) < 31:
                    last += 1
                segments.append((first, samples[first:last]))
                first = last
            numbers = []
            for n, (offset, segment) in enumerate(segments):
                if len(self.paths) >= MAX_PATHS: return None
                ox, oy = segment[0][0], segment[0][1]
                names = []
                for _, _, _, clip, _ in segment:
                    if clip not in names: names.append(clip)
                if len(names) > 12 or any(len(c.encode()) >= PATH_NAME for c in names): return None
                q = lambda v, s: max(-32767, min(32767, int(round(v * s))))   # noqa: E731
                rows = [(q(x - ox, 1024), q(y - oy, 1024), q(rp._wrap_angle(yaw) / math.pi, 32768), names.index(clip), min(frame, 255))
                        for x, y, yaw, clip, frame in (segment if len(segment) > 1 else segment * 2)]
                numbers.append((offset, len(self.paths), ox, oy, segment[0][2]))
                self.path_keys[key if n == 0 else key + ("segment", n)] = len(self.paths)
                self.paths.append((names, rows))
            self.path_segments[key] = numbers
        # the unit ends where the recording ends: the next recording on it (a walk in two parts) starts from there
        numbers = self.path_segments.get(key) or [(0, self.path_keys[key], 0.0, 0.0, pose[3])]
        offset, number, ox, oy, _ = numbers[-1]
        names, rows = self.paths[number]
        end = self.active.setdefault(index, list(template[1]))
        end[0] = start[0] + ox + rows[-1][0] / 1024.0
        end[1] = start[1] + oy + rows[-1][1] / 1024.0
        end[3] = rows[-1][2] * math.pi / 32768.0
        # the later segments: (tick offset, path number, start pose); the caller emits them after the first
        self.path_later = [(o, n, (start[0] + x, start[1] + y, start[2], yaw)) for o, n, x, y, yaw in numbers[1:]]
        return numbers[0][1], start

    def command_list_fly(self, index, number):
        """hs ai_command_list_by_unit on a FLYING biped of the scene (c40's monitor: bipd flags bit _biped_flying_bit, units/biped_definitions.h:27) -> (VPATH number,
        ticks) or None. OpenCE units/bipeds.c:3879 gives a flying biped the desired velocity flying_velocity x throttle / 30 per tick along its facing and changes its
        velocity by at most flying_acceleration / 30 per tick (bipeds.c:2368, the flying branch of biped_physics_update; flying_deceleration while it slows). Baked
        here: full throttle toward each "go to" point, facing it, slowing so as to stop on it (the AI's own throttle easing is not reproduced: an approximation,
        counted), then each "wait" of a time standing still; the poses go into cinematic_vpaths.bin (a 6 degree of freedom path: the flight has height)."""
        lists = self.inventory.get("command lists") or []
        template = self.templates.get(index)
        tag = self.object_tags.get(index)
        if not 0 <= number < len(lists) or not template or template[1][7] != 1.0 or tag is None:
            return None
        try:
            node = map_tags()[tag].node
            if not int(node["biped flags"]) >> 2 & 1:
                return None
            vmax, accel, decel = float(node["max velocity"]) / 30.0, float(node["acceleration"]) / 30.0, float(node["deceleration"]) / 30.0
        except (KeyError, ValueError, AttributeError):
            return None
        if vmax <= 0 or accel <= 0:
            return None
        decel = decel if decel > 0 else accel
        pose = self.active.get(index) or template[1]
        pos = [float(pose[0]), float(pose[1]), float(pose[2])]
        yaw, pitch = float(pose[3]), 0.0
        vel = [0.0, 0.0, 0.0]
        points = lists[number].get("points", [])
        poses = []

        def frame():
            cy, sy, cp, sp = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch)
            forward = (cp * cy, cp * sy, sp)
            left = (-sy, cy, 0.0)
            up = (-sp * cy, -sp * sy, cp)
            w, i, j, k = rp._matrix_to_quaternion([forward, left, up], float)
            import numpy as np
            return np.array(pos, dtype=np.float64), np.array([w, i, j, k], dtype=np.float64)
        poses.append(frame())
        for atom in lists[number].get("commands", []):
            kind, point = atom.get("atom type"), atom.get("point 1", -1)
            if kind == "go to" and 0 <= point < len(points):
                target = [float(v) for v in points[point]["position"]]
                for _ in range(MAX_VPATH_TICKS):
                    d = [target[k] - pos[k] for k in range(3)]
                    dist = math.sqrt(sum(v * v for v in d))
                    speed = math.sqrt(sum(v * v for v in vel))
                    if dist < 0.05 and speed < 0.01:
                        break
                    if dist > 1e-4:
                        yaw = math.atan2(d[1], d[0]); pitch = math.atan2(d[2], math.hypot(d[0], d[1]))
                    braking = speed * speed / (2 * decel) >= dist
                    desired = [0.0, 0.0, 0.0] if braking or dist < 1e-4 else [v / dist * min(vmax, dist) for v in d]
                    change = [desired[k] - vel[k] for k in range(3)]
                    size = math.sqrt(sum(v * v for v in change))
                    limit = decel if braking else accel
                    if size > limit:
                        change = [v * limit / size for v in change]
                    vel = [vel[k] + change[k] for k in range(3)]
                    pos = [pos[k] + vel[k] for k in range(3)]
                    poses.append(frame())
                vel = [0.0, 0.0, 0.0]
            elif kind == "wait" and atom.get("parameter1", 0) > 0:
                poses += [frame()] * round(atom["parameter1"] * 30)
            elif kind in ("animation mode", "set radius", "crouch", "look", "look object", "look player"):
                continue
            else:
                break
        if len(poses) < 2 or len(poses) > MAX_VPATH_TICKS or len(self.vpaths) >= MAX_VPATHS:
            return None
        import cinematic_vehicles as cv
        try:
            blob, _ = cv.encode_origin_path(poses)
        except ValueError:
            return None
        self.vpaths.append(blob)
        self.vpath_report.append(dict(object=self.inventory["object names"][index]["name"], kind="flying biped command list", recording=number, skip=0,
                                      ticks=len(poses), stride=0, bytes=len(blob), bsp=self.bsp_name(), flag_position=[round(v, 3) for v in poses[0][0]],
                                      end_origin=[round(float(v), 3) for v in poses[-1][0]]))
        end = self.active.setdefault(index, list(template[1]))
        end[0], end[1], end[2], end[3] = pos[0], pos[1], pos[2], yaw
        return len(self.vpaths) - 1, len(poses)

    def command_list_look_ticks(self, number):
        """The ticks a list of look atoms takes to reach `ai_command_list_status` 2 (a look-only list the baked scene does not simulate), or None for a list this does not describe.
        OpenCE ai/action_obey.c:1759-1901: a look / look object / look player / look random atom with a valid target and a duration > 0 sets simple_control->pause_timer = duration
        seconds x 30 and the list stays on that atom until it runs out; crouch / set radius and the like take no time; ai_script.c:4354 ai_scripting_command_list_status_internal
        answers 2 while the list waits at a `loop until told to advance` atom (or any atom waiting for the advance notification) and 1 once it has run out of atoms. Atoms that
        move the unit (go to ...) are not described (None): their time comes from the flight or walk simulator or stays 0 as before."""
        lists = self.inventory.get("command lists") or []
        if not 0 <= number < len(lists):
            return None
        points, total = lists[number].get("points", []), 0
        for atom in lists[number].get("commands", []):
            kind, modifier = atom.get("atom type"), atom.get("atom modifier")
            if kind in ("look", "look object", "look player", "look random"):
                duration = float(atom.get("parameter1", 0.0))
                if kind == "look" and not 0 <= atom.get("point 1", -1) < len(points):
                    duration = 0.0
                if kind == "look object" and atom.get("object name", -1) not in self.exists:
                    duration = 0.0
                if kind in ("look player", "look random"):
                    return None
                total += round(duration * 30) if duration > 0 else 0
            elif kind == "loop":
                return total if modifier == 1 else None   # until told to advance: status 2 from here on; any other loop never reaches 2
            elif kind in ("crouch", "set radius", "wait") and (kind != "wait" or modifier != 2):
                continue
            elif kind == "wait" and modifier == 2:
                return total   # waits for the advance notification
            else:
                return None
        return total

    def command_list_fire(self, index, number):
        """hs ai_command_list_by_unit on a unit of the scene whose list is only `shoot` and `wait` atoms (d40 sentinels_fire) -> [(tick offset, ticks, point)], or None.
        OpenCE ai/action_obey.c:2139-2152: the shoot atom sets shoot_at_target, shoot_target = the list point's position and shoot_burst_length = parameter1 (seconds);
        the wait atom (parameter1 seconds) holds the list. The unit's weapon fires at its own rate (the sentinel weapon tag: 30 / s) from the
        weapon's `primary trigger` marker; the baked scene has no AI, so each shoot becomes one OP_FIRE for its burst length, then waits as the list does."""
        lists = self.inventory.get("command lists") or []
        if not 0 <= number < len(lists) or index not in self.templates:
            return None
        commands, points = lists[number].get("commands", []), lists[number].get("points", [])
        if not commands or any(c.get("atom type") not in ("shoot", "wait") for c in commands) or not any(c.get("atom type") == "shoot" for c in commands):
            return None
        out, offset = [], 0
        for atom in commands:
            if atom.get("atom type") == "shoot":
                p = atom.get("point 1", -1)
                if not 0 <= p < len(points):
                    return None
                out.append((offset, max(1, round(float(atom.get("parameter1", 0.0)) * 30)), tuple(float(v) for v in points[p]["position"])))
            else:
                offset += max(0, round(float(atom.get("parameter1", 0.0)) * 30))
        # action_obey.c:2139-2152: a later shoot atom overwrites shoot_target and shoot_burst_length, so a burst ends where the next shoot starts (a shoot with nothing between is replaced)
        out = [(o, min(t, out[i + 1][0] - o) if i + 1 < len(out) else t, p) for i, (o, t, p) in enumerate(out)]
        out = [r for r in out if r[1] > 0]
        self.fire_length = max([o + t for o, t, _ in out] + [offset])
        return out

    def baked_place(self, options):
        """F-C10-X50: the next ai_place of this scene as options["waves"] says: scene actors of the template's model at the squad's own starting locations, each walking its location's command list.
        #148 (d20 outro_cov): without options["template"] each actor is its actor palette row's unit (the location's actor type, else the squad's: encounters.c:3219), as OpenCE
        encounter_place_actor -> actor_create makes it (ai/actors.c), holding the variant's weapon (actors.c:2440-2455); a location with no command list stands (guarding)."""
        place, squad_name, wave = self.baked_place_count, options["squad"], ()
        if place < len(options["waves"]):
            wave = options["waves"][place]
        elif place - len(options["waves"]) < len(options.get("back", ())):   # the places after the waves: other squads of the encounter, (name, starts) in script order (c10 x50: back_r, back_l)
            squad_name, wave = options["back"][place - len(options["waves"])]
        self.baked_place_count += 1
        squad = next(s for e in self.inventory["encounters"] if e["name"] == options["encounter"] for s in e["squads"] if s["name"] == squad_name)
        template = next(i for i, row in enumerate(self.inventory["object names"]) if row["name"] == options["template"]) if "template" in options else None
        for start in wave:
            location = squad["starting locations"][start]
            if template is None:
                unit, weapon = self.actor_unit(location["actor type"] if location["actor type"] >= 0 else squad["actor type"])
                if unit is None or unit not in self.object_model:
                    self.approximations["baked_actor_unresolved"] += 1
                    continue
                model, object_tag = self.object_model[unit], unit
            else:
                model, object_tag, weapon = self.templates[template][0], self.object_tags[template], None
            index = PART_OBJECT_BASE + self.part_objects
            self.part_objects = (self.part_objects + 1) % 0x1000
            self.templates[index] = (model, [*location["position"], location["facing"], 0.0, 0.0, 1.0, 1.0], 0)
            self.object_tags[index] = object_tag
            if weapon is not None:
                self.held_variant[index] = weapon
            self.exists.discard(index)
            self.create(index)
            self.baked_forms.append(index)
            number = location["command list"]
            # a list that is only a run (no point) goes where the form faces: one walk per list and facing; any other list is one walk
            walk_key = (number, round(location["facing"], 3)) if self.command_list_run_only(number) else number
            if walk_key not in self.baked_walks:   # the first form of the list bakes it; the others take the same path from their own start
                self.baked_walks[walk_key] = self.command_list_walk(index, number, moves=True)
            for offset, path, _ in self.baked_walks[walk_key] or ():
                self.emit_at(self.tick + offset, PATH, index, path, (*location["position"], location["facing"]))
            if not self.baked_walks[walk_key]:
                self.approximations["baked_form_stands"] += 1

    def actor_unit(self, actor_type):
        """#148: -> (unit tag, ranged combat weapon tag or None) of the scenario's actor palette row (an actv), (None, None) for a NONE or unknown row
        (encounters.c:3235 encounter_place_actor places nothing then)."""
        try:
            scenario = next(t for t in map_tags().values() if t.cls == "scnr").node
            variant = scenario["actor palette"][actor_type]["reference"]
            node = variant.tag.node
            unit = node["unit"].tag.index
            weapon = node["weapon"]
            return unit, (weapon.tag.index if weapon else None)
        except (KeyError, IndexError, ValueError, AttributeError, StopIteration):
            return None, None

    def command_list_run_only(self, number):
        """True for a command list whose atoms are all move immediate (c10 x50 forward_3s, list 75): no point, the form runs where it faces."""
        lists = self.inventory.get("command lists") or []
        commands = lists[number].get("commands", []) if 0 <= number < len(lists) else []
        return bool(commands) and all(a.get("atom type") == "move immediate" for a in commands)

    def command_list_walk(self, index, number, moves=False):
        """hs ai_command_list_by_unit on a biped of the scene (an ai_attach_free actor: d40 x70's marching and running Flood) -> [(tick offset, path number, start pose)]
        (a long walk is cut into consecutive paths: a DCRP path holds at most MAX_PATH_TICKS ticks within 32 wu of its start), or None.
        OpenCE (ai/ai_script.c ai_command_list_by_unit -> actor command list, ai/actions.c command list atoms) has the actor walk to each "go to" point, then
        "wait". The baked scene has no AI: each go to becomes forward throttle facing the point for the ticks the unit's own move-front clip needs to cover the
        distance (its root motion per frame), "wait" with a time stands that long; a wait without one, a loop, or any other atom ends the walk. The ticks are
        then walked by recorded_paths.simulate_biped, as a recording is (turning at the biped's own turn speed). Approximation (counted): no pathfinding, the
        set radius is not honoured, the AI's speed is the clip's."""
        lists = self.inventory.get("command lists") or []
        template = self.templates.get(index)
        if not 0 <= number < len(lists) or not template or template[1][7] != 1.0 or self.animations is None:
            return None
        motion = biped_motion(self.object_tags.get(index), self.animations)
        if not motion:
            return None
        clips, label, turn_speed, cosine = motion
        walk = rp.find_clip(clips, f"stand {label} move-front") or rp.find_clip(clips, f"alert {label} move-front")
        if walk is None:   # floodcombat_human has no unarmed move clip: the first weapon class that walks (pistol), an approximation (counted)
            label = next((l for l in ("pistol", "rifle") if rp.find_clip(clips, f"stand {l} move-front") and rp.find_clip(clips, f"stand {l} idle")), label)
            walk = rp.find_clip(clips, f"stand {label} move-front")
            if walk is not None: self.approximations["command_list_walk_clip_of_another_weapon"] += 1
        step = sum(r[0] for r in walk.rows) / max(1, len(walk.rows)) if walk and walk.rows else 0.0
        if step <= 1e-4:
            return None
        pose = self.active.get(index) or template[1]
        points = lists[number].get("points", [])
        x, y, controls = pose[0], pose[1], []

        def control(throttle, facing):
            c = rp.Controls()
            c.state = c.aiming_speed = c.flags = c.weapon = 0
            c.throttle, c.facing = throttle, facing
            c.aiming = c.looking = facing
            return c
        for atom in lists[number].get("commands", []):
            kind, p = atom.get("atom type"), atom.get("point 1", -1)
            if (kind == "go to" or (moves and kind == "move in direction")) and 0 <= p < len(points):
                tx, ty = points[p]["position"][0], points[p]["position"][1]
                distance = math.hypot(tx - x, ty - y)
                if distance > 1e-3:
                    facing = ((tx - x) / distance, (ty - y) / distance, 0.0)
                    controls += [control((1.0, 0.0), facing)] * max(1, math.ceil(distance / step))
                    x, y = tx, ty
            elif kind == "wait" and atom.get("parameter1", 0) > 0 and controls:
                controls += [control((0.0, 0.0), controls[-1].facing)] * round(atom["parameter1"] * 30)
            elif moves and kind == "move immediate":
                # OpenCE ai/action_obey.c:1959 starts a direct movement for parameter1 seconds (pause_timer, done at :2527), its vector the actor's facing
                # (:1619 action_obey_directmovement_update_facing, atom modifier forwards), followed through actor_moving.c:3040 override_movement_direction_vector.
                # A list that is only this atom is the whole walk (back_r, back_l); the run before and after a route (the other lists) is not baked.
                if self.command_list_run_only(number) and atom.get("atom modifier", 0) == 0 and atom.get("parameter1", 0) > 0:
                    controls += [control((1.0, 0.0), (math.cos(pose[3]), math.sin(pose[3]), 0.0))] * round(atom["parameter1"] * 30)
                continue
            elif kind in ("animation mode", "set radius", "crouch", "look", "look object", "look player"):
                continue   # posture and gaze: not baked
            else:
                break
        if len(controls) < 2:
            return None
        controls.append(control((0.0, 0.0), controls[-1].facing))
        samples = rp.simulate_biped(controls, 0.0, 0.0, pose[3], clips, label, turn_speed, cosine)
        if not samples:
            return None
        out, first = [], 0
        while first < len(samples):   # segments: at most MAX_PATH_TICKS ticks, every sample within 31 wu of the segment's first
            ox, oy = samples[first][0], samples[first][1]
            last = first + 1
            while last < len(samples) and last - first < MAX_PATH_TICKS and abs(samples[last][0] - ox) < 31 and abs(samples[last][1] - oy) < 31:
                last += 1
            segment = samples[first:last]
            key = ("command list", number, self.object_tags[index], round(pose[0], 3), round(pose[1], 3), round(pose[3], 3), first)
            if key not in self.path_keys:
                if len(self.paths) >= MAX_PATHS: return out or None
                names = []
                for *_, clip, _ in segment:
                    if clip not in names: names.append(clip)
                if len(names) > 12 or any(len(n.encode()) >= PATH_NAME for n in names): return out or None
                q = lambda v, s: max(-32767, min(32767, int(round(v * s))))   # noqa: E731
                rows = [(q(sx - ox, 1024), q(sy - oy, 1024), q(rp._wrap_angle(yaw) / math.pi, 32768), names.index(clip), min(frame, 255))
                        for sx, sy, yaw, clip, frame in (segment if len(segment) > 1 else segment * 2)]
                self.path_keys[key] = len(self.paths)
                self.paths.append((names, rows))
            out.append((first, self.path_keys[key], (pose[0] + ox, pose[1] + oy, pose[2], samples[first][2])))
            first = last
        end = self.active.setdefault(index, list(template[1]))
        end[0], end[1], end[3] = pose[0] + samples[-1][0], pose[1] + samples[-1][1], samples[-1][2]
        return out

    def aim_simulation(self, index, recording, aim):
        """-> the unit's aiming vector each tick of the recording from `aim`: recorded_animations.c:333 unit_control sets the desired aiming vector, units.c:5905 the
        update turns the aiming vector toward it with real_math.c angular_accelerate_to_position at the unit's aiming velocity / acceleration maximum (x casual aiming
        modifier at aiming speed casual, :5825), per tick. HYPOTHESIS: a unit whose animation has an aiming screen runs unit_euler_aiming_update (:5848) instead, the same
        limits on yaw and pitch, its screen bounds not clipped here."""
        import numpy as np
        unit = self.markers.object_tag(index).node
        velocity_max, acceleration_max, casual = unit["aiming velocity maximum"] / 30.0, unit["aiming acceleration maximum"] / 900.0, unit["casual aiming modifier"]
        row = self.recordings[recording]
        controls, _ = rp.decode(row[4], row[3], row[0])
        position, velocity, out = np.array(aim, dtype=np.float64), np.zeros(3), []
        for c in controls:
            desired = np.array(c.aiming, dtype=np.float64)
            if np.linalg.norm(desired) < 1e-6:
                out.append(tuple(position)); continue
            desired /= np.linalg.norm(desired)
            scale = casual if c.aiming_speed == 1 else 1.0
            vmax, amax = velocity_max * scale, acceleration_max * scale
            if vmax <= 0 and amax <= 0:
                position, velocity = desired, np.zeros(3)
            else:
                angle = math.acos(max(-1.0, min(1.0, float(position @ desired))))
                speed_squared = 2.0 * angle * amax
                speed = vmax if speed_squared >= vmax * vmax else math.sqrt(speed_squared)
                axis = np.cross(position, desired)
                length = np.linalg.norm(axis)
                axis = axis / length * speed if length > 1e-12 else np.zeros(3)
                delta = axis - velocity
                if delta @ delta < amax * amax:
                    if speed < 1.0000001e-6:
                        velocity, position = np.zeros(3), desired
                        out.append(tuple(position)); continue
                    velocity = axis
                else:
                    velocity = velocity + delta * (amax / math.sqrt(delta @ delta))
                angle = np.linalg.norm(velocity)
                if angle != 0.0:   # rotate_vector_about_axis
                    k = velocity / angle
                    position = position * math.cos(angle) + np.cross(k, position) * math.sin(angle) + k * (k @ position) * (1 - math.cos(angle))
                    position /= np.linalg.norm(position)
            out.append(tuple(position))
        return out

    def first_person_look(self, index):
        """-> the DCVP path number of the first person unit's aiming vector from this tick (the live recording's aim, else the aim it was left with), or None (its facing)."""
        import numpy as np
        live = self.recording_live.get(index)
        if live and self.recording_end.get(index, (0, 0, False))[0] > self.tick:
            key = (index, *live[:2])
            if key not in self.aim_tracks:
                self.aim_tracks[key] = self.aim_simulation(index, live[0], live[2])
            track = self.aim_tracks[key][self.tick - live[1]:][:MAX_VPATH_TICKS]
            self.aim[index] = self.aim_tracks[key][-1]
        elif index in self.aim:
            key, track = None, [self.aim[index]]
        else:
            return None
        cache = (key, self.tick) if key else ("hold", tuple(track[0]))   # emitted again on the same tick (a seat, the recording after the call): the same track
        if cache in self.vpath_keys:
            return self.vpath_keys[cache]
        if len(track) < 2: track = track * 2
        if len(self.vpaths) >= MAX_VPATHS:
            return None
        import cinematic_vehicles as cv
        poses = []
        for forward in track:
            f = np.array(forward, dtype=np.float64)
            up = np.array((0.0, 0.0, 1.0)) - f[2] * f   # observer_up_from_forward
            up = up / np.linalg.norm(up) if np.linalg.norm(up) > 1e-6 else np.array((-1.0, 0.0, 0.0))
            poses.append((np.zeros(3), np.array(rp._matrix_to_quaternion(rp._rotation_rows(f, up), np.float64), dtype=np.float64)))
        try:
            blob, _ = cv.encode_origin_path(poses)
        except ValueError:
            return None
        self.vpath_keys[cache] = len(self.vpaths)
        self.vpaths.append(blob)
        self.vpath_report.append(dict(object=self.inventory["object names"][index]["name"], kind="first person aim", recording=live[0] if live else None, skip=0,
                                      ticks=len(poses), stride=0, bytes=len(blob), bsp=self.bsp_name(), flag_position=[0.0, 0.0, 0.0], end_origin=[0.0, 0.0, 0.0]))
        return len(self.vpaths) - 1

    def emit_first_person(self):
        """FIRST_PERSON for self.first_person at this tick: the camera position rule and the look track (a new recording, a seat: emitted again)."""
        index = self.first_person
        if self.markers is None:
            from cinematic_markers import Markers
            self.markers = Markers(self.inventory, MAP)
        unit = self.markers.object_tag(index).node
        height = float(unit["standing camera height"]) if "standing camera height" in unit.keys() else 0.0
        marker, seated = (0.0, 0.0, 0.0, -1.0), 0.0
        if index in self.seated:
            parent, seat = self.seated[index]
            seated = 1.0
            values = self.markers.attachment(parent, seat["camera marker name"], index, "", absent_ok=True)   # units.c:7451: no camera marker name is the vehicle origin (node -1)
            marker = (values[0], values[1], values[2], values[7])
        look = self.first_person_look(index)
        self.emit(FIRST_PERSON, index, NONE if look is None else look, (height, *marker, seated))
        self.approximations["first_person_camera"] += 1

    def seat_pose(self, child, seat_label):
        """vehicle_load_magic -> unit_enter_seat (units.c :3050): a seated biped plays the seat's idle clip of its own graph ("W-driver unarmed idle", "W-passenger
        rifle idle", "W-gunner fixed idle"), not the stand idle. The port draws it as a constant 2 sample DCRP path (the clip at frame 0): src/cinematic.c hands the
        clip name to level.c, and cinematic_mount puts the unit on the seat marker whatever the path says about the position. The clip is the seat's weapon class
        idle by index (seat_class_idle, units.c:8192), not a name built from the seat label: c10 x50's riders in P-riderRB / LB / RM idle on "P-riderLM rifle idle"."""
        template = self.templates.get(child)
        if not template or template[1][7] != 1.0 or self.animations is None:
            return
        motion = biped_motion(self.object_tags.get(child), self.animations)
        if MAP == "a10":   # a10 frozen: the old name rule, byte for byte (its chair crews keep the stand idle; tests/test_cine_seat_class.py)
            clip = seat_name_idle(motion, seat_label)
        else:
            clip = seat_class_idle(self.object_tags.get(child), seat_label) if motion else None
            clip = clip if clip is not None and clip in motion[0] else None
        if clip is None or len(clip.encode()) >= PATH_NAME:
            self.approximations["seated_unit_without_seat_clip"] += 1
            return
        key = ("seat", clip)
        if key not in self.path_keys:
            if len(self.paths) >= MAX_PATHS:
                return
            self.path_keys[key] = len(self.paths)
            self.paths.append(([clip], [(0, 0, 0, 0, 0)] * 2))
        pose = self.active.get(child) or template[1]
        self.emit(PATH, child, self.path_keys[key], (pose[0], pose[1], pose[2], pose[3]))
        self.approximations["seated_unit_seat_clip"] += 1

    def is_card_weapon(self, child, parent):
        """User ruling 2026-10-22: a weapon model in a non-hero's hand is the impostor card at the hand marker (src/level.c cine_held_card_test: a weapon model of weapons.bin on a
        parent that is neither Cortana nor the captain), as for an armed gameplay actor. Counted so that the tables label it; the draw is the runtime's."""
        names = self.model_names
        weapon = names.get(self.active_models.get(child, self.templates[child][0]), "") if child in self.templates else ""
        holder = names.get(self.active_models.get(parent, self.templates[parent][0]), "") if parent in self.templates else ""
        return weapon.startswith("weapons\\") and "\\fp\\" not in weapon and holder not in ("characters\\captain\\captain", "characters\\cortana\\cortana", "characters\\cortana\\halo_enhanced\\halo_enhanced")

    def seat_idle(self, index):
        """-> the ANIMATION loop row's clip and frame count for a unit whose magic seat (unit_set_seat) is not the default, else None.
        OpenCE units.c:10316 unit_update_animation: magic_seat_index replaces the desired base seat, units.c:8192 unit_set_or_test_seat_and_weapon_label then
        plays '<seat> <weapon> idle' (the weapon label is unit_get_current_weapon_label, :10163) and the idle state loops (:8038 unit_animation_state_loops).
        The weapon falls back as biped_motion does (the unit's real class, pistol, rifle, unarmed); a permutation of the name is the first one (the port has
        no random permutation choice here: the captain's 'alert unarmed idle%1' / '%2' are both an alert stance)."""
        seat = self.seats.get(index)
        template = self.templates.get(index)
        if seat in (None, "stand") or not template or template[1][7] != 1.0 or self.animations is None or self.object_tags.get(index) is None:
            return None
        motion = biped_motion(self.object_tags.get(index), self.animations)
        if not motion:
            return None
        clips = motion[0]
        held = held_weapon(self.object_tags[index])
        for label in dict.fromkeys((held[1] if held else "unarmed", "pistol", "rifle", "unarmed")):
            clip = rp.find_clip(clips, f"{seat} {label} idle")
            if clip is not None:
                break
        else:
            return None
        if self.markers is None:
            from cinematic_markers import Markers
            self.markers = Markers(self.inventory, MAP)
        try:
            graph = self.markers.object_tag(index).node["animation graph"].tag.index
            model = self.active_models.get(index, template[0])
            return self.animations.request(self.scene_index, model, graph, clip.name)
        except (KeyError, AttributeError, ValueError):
            return None

    def world_values(self, graph, animation, values):
        """#105: ANIMATION value[4] = 1 for a world relative clip (OpenCE objects.c:2677 / :2785: node 0 in world space, the object's position and facing not applied;
        src/cinematic.h animation_world). Every other clip keeps its row as before."""
        if not self.animations.world_relative(graph, animation):
            return values
        return tuple(values) + (0.0,) * (4 - len(values)) + (1.0,)

    def busy_with_clip(self, index):
        """A custom animation or a recording owns the unit's pose now (units.c:8054 unit_animation_state_interruptable refuses a state change out of a user animation)."""
        return self.animation_end.get(index, -1) > self.tick or self.recording_end.get(index, (0, 0, False))[0] > self.tick

    def apply_seat(self, index):
        """Start (or end) the looping idle of the unit's magic seat on the scene clock: ANIMATION value[2] = 1 loops the clip (src/cinematic.c OP_ANIMATION)."""
        found = self.seat_idle(index)
        if found:
            clip, frames = found
            self.emit(ANIMATION, index, clip, (float(frames), 0.0, 1.0))
            self.seat_loop[index] = self.seats[index]
            self.approximations["unit_set_seat_idle_loop"] += 1
        elif index in self.seat_loop:
            self.emit(ANIMATION, index, NONE)   # the default idle again
            self.seat_loop.pop(index)
            self.approximations["unit_set_seat_default_idle"] += 1
        elif self.seats.get(index) not in (None, "stand"):
            self.approximations["unit_set_seat_without_clip"] += 1
        else:
            self.approximations["unit_set_seat_default_idle"] += 1

    def bsp_name(self):
        """The collision BSP of the shot: structure bsps[self.bsp], e.g. levels\\a10\\x10hangar -> x10hangar."""
        return self.inventory["structure bsps"][self.bsp]["structure bsp"]["path"].replace("\\", "/").split("/")[-1]

    def simulate_vehicle(self, index, recording, mode, skip=0):
        """-> VPATH number when the object is a vehicle the baker can run under this recording from the flag it was teleported to, else None.

        skip: ticks the recording had already run when the vehicle was teleported (the thread goes on, OpenCE recorded_animations_update does not know about
        the teleport): the controls that remain play from the flag, vehicle_reset having zeroed speed, hover and thrust (object_reset, objects.c :1192)."""
        template = self.templates.get(index)
        kind = self.vehicle_kinds.get(self.object_tags.get(index))
        flag = self.teleported.get(index)
        if self.baker is None or not template or template[1][7] != 2.0 or kind is None:
            return None
        if flag is None:
            self.approximations["recorded_vehicle_without_teleport_flag"] += 1   # a vehicle on its scenario placement settles on its own; not baked
            return None
        row = self.recordings[recording] if recording < len(self.recordings) else ()
        if len(row) < 5:
            return None
        try:
            controls, _ = rp.decode(row[4], row[3], row[0])
        except ValueError:
            return None
        if skip >= len(controls) or len(controls) - skip < 2:
            return None
        if all(c.throttle == (0.0, 0.0) for c in controls[skip:]) and \
                self.baker.vehicle_type(kind) in (0, 1):
            self.approximations["recorded_ground_vehicle_idle_not_baked"] += 1   # scorpion_idle: zero controls, the vehicle stands where it settled
            return None
        bsp = self.bsp_name()
        key = (kind, tuple(round(v, 4) for v in flag[0]), tuple(round(v, 4) for v in flag[1]), recording, skip, bsp)
        if key not in self.vpath_keys:
            if len(self.vpaths) >= MAX_VPATHS or len(controls) - skip > MAX_VPATH_TICKS:
                return None
            try:
                blob, poses, end = self.baker.bake(kind, controls, flag[0], flag[1], bsp, mode, skip)
            except (RuntimeError, ValueError, OSError) as error:   # no collision BSP, no host compiler, a path that breaks the codec bound: the vehicle holds its pose
                self.approximations["recorded_vehicle_bake_failed"] += 1
                self.bake_errors.append(f"{self.inventory['object names'][index]['name']} recording {recording}: {error}")
                return None
            self.vpath_keys[key] = len(self.vpaths)
            self.vpaths.append(blob)
            self.vpath_report.append(dict(object=self.inventory["object names"][index]["name"], kind=kind.split("\\")[-1], recording=recording, skip=skip,
                                          ticks=len(poses), stride=end["stride"], bytes=len(blob), bsp=bsp, flag_position=[round(float(v), 3) for v in flag[0]],
                                          end_origin=[round(float(v), 3) for v in poses[-1][0]]))
        return self.vpath_keys[key]

    def call_script(self, name, depth):
        if depth > 48:
            raise ValueError(f"recursive cinematic script: {name}")
        script = self.scripts.get(name)
        if script is None:
            raise ValueError(f"missing cinematic script {name}")
        self.visited.add(name)
        return self.eval(script["root"], depth + 1)

    def eval(self, datum, depth=0):
        if depth > 96:
            raise ValueError("cinematic expression depth exceeded")
        r = self.nodes[datum]
        if r["flags"] & 1:
            value, kind = r["data"], r["type_id"]
            if r["flags"] & 4:
                return self.globals.get(value & 0xFFFF, 0)
            if kind == 5:
                return bool(value & 0xFF)
            if kind == 6:
                return struct.unpack("<f", struct.pack("<I", value))[0]
            if kind == 7:
                return struct.unpack("<h", struct.pack("<H", value & 0xFFFF))[0]
            if kind == 8:
                return struct.unpack("<i", struct.pack("<I", value))[0]
            if kind == 9:
                return r.get("text", "")
            return -1 if value == NONE else value & 0xFFFF
        child = self.nodes[r["child"]]
        name = self.inventory["scripts"][r["index_union"]]["name"] if r["flags"] & 2 else child.get("text", "")
        if r["flags"] & 2:
            if name in ("player0", "player1"):
                return -1
            return self.call_script(name, depth)
        args, next_ = [], child["next"]
        while next_ != NONE:
            args.append(next_)
            next_ = self.nodes[next_]["next"]
        val = lambda i: self.eval(args[i], depth + 1)
        if name in ("begin", "begin_random"):
            for arg in args:
                self.eval(arg, depth + 1)
            return 0
        if name == "if":
            index = 1 if val(0) else 2
            return val(index) if index < len(args) else 0
        if name == "set":
            value = val(1)
            self.globals[self.nodes[args[0]]["data"] & 0xFFFF] = value
            return value
        if name == "game_difficulty_get_real":
            return self.difficulty  # the scene's row option "difficulty" (its first value), else 1: the normal speech branch
        if name in ("=", "!=", ">", "<", ">=", "<="):
            a, b = val(0), val(1)
            return {"=": a == b, "!=": a != b, ">": a > b, "<": a < b, ">=": a >= b, "<=": a <= b}[name]
        if name in ("+", "-", "*", "/"):
            values = [val(i) for i in range(len(args))]
            result = values[0]
            for other in values[1:]:
                result = {"+": lambda: result + other, "-": lambda: result - other,
                          "*": lambda: result * other, "/": lambda: result / other}[name]()
            return result
        if name == "unit":   # hs `unit` converts an object to its unit: the same object index here (a scene object is one thing; before this the op fell to the unsupported default and returned 0 = the first object name)
            return val(0)
        if name == "vehicle_test_seat_list":
            # units.c unit_scripting_vehicle_test_seat_list over (players): true when the single player's unit sits in this vehicle (vehicle_load_magic of (player0) remembers it); d20 cinematic_outro picks
            # the Banshee of the player's ride by this test
            vehicle = val(0)
            return int(vehicle != -1 and vehicle == self.player_vehicle)
        if name == "sleep":
            self.tick += max(0, round(val(0)))
            for index, (end, _, delete) in list(self.recording_end.items()):
                if delete and self.tick >= end + 1:
                    self.recording_end.pop(index)
                    self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
                    self.exists.discard(index)
                    self.active.pop(index, None)
                    self.active_models.pop(index, None)
            return 0
        if name == "sleep_until":   # hs_evaluate_sleep_until: polled every tick (a script may name a poll interval as arg 1; the scene clock is in whole ticks anyway)
            for _ in range(108000):
                if val(0):
                    break
                self.tick += 1
            return 0
        if name == "camera_time":
            return max(0, self.camera_end - self.tick)
        if name == "ai_command_list_status":
            # ai_script.c ai_command_list_status: 2 when the unit's command list has run to its end (its baked walk or flight is over), 1 while it runs, 0 without one
            unit = val(0)
            end = self.command_list_end.get(unit)
            return 0 if end is None else 2 if self.tick >= end else 1
        if name == "sound_impulse_time":
            return max(0, self.sound_end.get(val(0), self.tick) - self.tick)
        if name == "unit_get_custom_animation_time" and self.animations:
            return max(0, self.animation_end.get(val(0), self.tick) - self.tick)
        if name == "recording_time":
            return max(0, self.recording_end.get(val(0), (self.tick, 0, False))[0] - self.tick)
        if name == "unit_get_custom_animation_time":
            self.approximations[name + "_30_tick_fallback"] += 1
            return 30
        if name == "switch_bsp":
            self.bsp = val(0)
            self.emit(BSP, self.bsp)
        elif name in ("camera_set", "camera_set_relative"):
            # OpenCE camera_scripting.c:283 scripted_camera_set: camera_time = (short)transition_time / TICKS_PER_SECOND (an integer enum,
            # cseries.h:34), the timer in whole seconds (:297); scripted_camera_time returns timer * 30 (:370). A transition of 200 ticks takes 180.
            index, ticks = val(0), camera_transition_ticks(val(1))
            camera = self.inventory["cutscene camera points"][index]
            position, orientation = list(camera["position"]), list(camera["orientation"])
            if name == "camera_set_relative":
                # The runtime follows the object every tick (src/cinematic.c OP_FOCUS, level.c cinematic_focus): the position stays the
                # point's own offset, the orientation the point's (no yaw rotation: the old static bake rotated both by the actor yaw at
                # the call and never moved, so x30's shots of the flying lifepod and the Autumn showed the planet)
                target = val(2)
                bounding = self.bounding_offsets.get(self.object_tags.get(target, -1), (0.0, 0.0, 0.0))
                self.emit(FOCUS, target, 0, tuple(float(v) for v in bounding))
            self.emit(CAMERA, index, self.bsp, (*position, *orientation, camera["field of view"], float(ticks)))
            self.camera_end = self.tick + ticks
            self.first_person = None   # scripted_camera_set: the camera point mode
        elif name == "camera_set_first_person":
            index = val(0)
            if index in self.templates and index in self.exists:
                self.first_person = index
                self.emit_first_person()
        elif name in ("object_create", "object_create_anew"):
            self.create(val(0), anew=name == "object_create_anew")
        elif name in ("object_create_containing", "object_create_anew_containing", "object_destroy_containing"):
            substring = val(0)
            for i, row in enumerate(self.inventory["object names"]):
                if substring in row["name"]:
                    if name == "object_destroy_containing":
                        self.emit(DESTROY, i); self.active.pop(i, None)
                        self.teleported.pop(i, None); self.live_vehicle.pop(i, None)
                        self.active_models.pop(i, None)
                        self.recording_end.pop(i, None); self.exists.discard(i)
                    else:
                        self.create(i, anew=name == "object_create_anew_containing")
        elif name == "object_destroy":
            index = val(0)
            if index != -1:
                self.emit(DESTROY, index); self.active.pop(index, None)
                self.teleported.pop(index, None); self.live_vehicle.pop(index, None)
                self.active_models.pop(index, None)
                self.recording_end.pop(index, None); self.exists.discard(index)
        elif name == "object_destroy_all":
            self.emit(CLEAR); self.active.clear(); self.active_models.clear(); self.recording_end.clear(); self.exists.clear()
            self.teleported.clear(); self.live_vehicle.clear()
        elif name == "effect_new":
            effect, flag_index = val(0) & 0xFFFF, val(1)
            if 0 <= flag_index < len(self.inventory["cutscene flags"]):
                flag = self.inventory["cutscene flags"][flag_index]
                self.emit(EFFECT, effect, 0, (*map(float, flag["position"]), *map(float, flag["facing"])))
                self.effect_sounds(effect)
                yaw, pitch = map(float, flag["facing"])
                forward = (math.cos(pitch) * math.cos(yaw), math.cos(pitch) * math.sin(yaw), math.sin(pitch))
                for start, model, speed, max_range, detonation in effect_object_parts(effect):
                    if model not in self.model_tags:
                        self.approximations["effect_object_model_missing"] += 1
                        continue
                    index = PART_OBJECT_BASE + self.part_objects
                    self.part_objects = (self.part_objects + 1) % 0x1000
                    tick = self.tick + round(start * 30)
                    self.emit_at(tick, CREATE, index, model, (*map(float, flag["position"]), yaw, pitch, 0.0, 1.0, 0.0))
                    self.emit_at(tick, VELOCITY, index, 0, (*(v * speed * 30.0 for v in forward), *map(float, detonation)))
                    for effect_tag in dict.fromkeys(detonation):   # the detonation effect's sounds go into the scene preload too (volume 0 rows, as effect_new's)
                        for sound in effect_sound_tags(effect_tag) if effect_tag else ():
                            self.emit_at(tick, SFX, sound, 0)
                    if speed > 0 and max_range > 0:
                        self.emit_at(tick + max(1, round(max_range / speed)), DESTROY, index)
        elif name == "effect_new_on_object_marker":
            effect, index, marker = val(0) & 0xFFFF, val(1), val(2)
            if index in self.templates and index in self.exists:
                if self.markers is None:
                    from cinematic_markers import Markers
                    self.markers = Markers(self.inventory, MAP)
                model = self.markers.object_tag(index).node["model"].tag
                self.emit(MARKER_EFFECT, effect, index, tuple(float(v) for v in self.markers.attachment_models(model, marker, model, "", absent_ok=True)))
                self.effect_sounds(effect)
                self.approximations["effect_on_marker_not_followed"] += 1
                if effect_object_parts(effect):
                    self.approximations["effect_on_marker_object_parts_not_made"] += 1
        elif name == "object_teleport":
            index = val(0)
            if index != -1:
                flag = self.inventory["cutscene flags"][val(1)]
                values = [*flag["position"], *flag["facing"], 0.0]
                self.emit(MOVE, index, values=values)
                if index in self.active:
                    self.active[index][:6] = values
                self.teleported[index] = (tuple(flag["position"]), tuple(flag["facing"]))
                live = self.live_vehicle.get(index)
                if live and self.recording_end.get(index, (0, 0, False))[0] > self.tick and live[2] == "biped":
                    # the same for a biped (x10 keyes_walk_2, teleported 35 ticks before its end): src/cinematic.c OP_MOVE ends the path,
                    # the walk on from the flag follows. Its clip state restarts at the idle (an approximation, counted)
                    path = self.simulate_recording(index, live[0], skip=self.tick - live[1])
                    if path is not None:
                        self.emit(PATH, index, path[0], path[1])
                        for offset, number, segment_start in self.path_later:
                            self.emit_at(self.tick + offset, PATH, index, number, segment_start)
                        self.approximations["recorded_biped_teleported_mid_recording"] += 1
                elif live and self.recording_end.get(index, (0, 0, False))[0] > self.tick:
                    # the recording thread outlives the teleport: its remaining controls drive the vehicle from the flag (OpenCE keeps the thread)
                    number = self.simulate_vehicle(index, live[0], live[2], skip=self.tick - live[1])
                    if number is not None:
                        self.emit(VPATH, index, number)
                        self.approximations["recorded_vehicle_teleported_mid_recording"] += 1
        elif name in ("objects_attach", "vehicle_load_magic", "unit_enter_vehicle"):
            # unit_enter_vehicle <unit> <vehicle> <seat> (units.c:4837 unit_scripting_enter_vehicle -> unit_enter_seat, at once, as vehicle_load_magic <vehicle> <seat> <unit>)
            enter = name == "unit_enter_vehicle"
            parent = val(1) if enter else val(0)
            child = val(0) if enter else val(2)
            if child == -1 and parent in self.templates and not enter:
                # vehicle_load_magic <vehicle> <seat> (player0): the single player's unit has no cast object, so only his ride is remembered (vehicle_test_seat_list); player1 is not there in a
                # single player game. The vehicle exists in the scene from here on (the game made it earlier: d20 enc7_2).
                who = self.nodes[args[2]]
                if (who["flags"] & 2) and self.inventory["scripts"][who["index_union"]]["name"] == "player0":
                    self.player_vehicle = parent
                    self.create(parent)
                    self.approximations["player_seated_in_cast_vehicle"] += 1
            if parent in self.templates and child in self.templates:
                if self.markers is None:
                    from cinematic_markers import Markers
                    self.markers = Markers(self.inventory, MAP)
                parent_marker = val(2) if enter else val(1)
                child_marker = val(3) if name == "objects_attach" else ""
                seat_label = None
                if name != "objects_attach":
                    seat = self.markers.seat_row(parent, parent_marker)
                    seat_label, parent_marker = seat['label'] or '', seat['marker name']
                self.emit(ATTACH, child, parent, self.markers.attachment(parent, parent_marker, child, child_marker, absent_ok=name == "objects_attach"))   # objects.c:2123: an absent marker is node 0, in every scene
                if seat_label is not None:
                    self.seat_pose(child, seat_label)
                    if enter:
                        # a seated biped no longer walks: the later segments of a walk baked before the seat are dropped (its recording runs on: aim only)
                        self.seated[child] = (parent, seat)
                        self.live_vehicle.pop(child, None)
                        for n, e in enumerate(self.events):   # op 0: dropped at the scene's end (the event list keeps its length for cinematic_table's rows)
                            if e[1] == PATH and e[2] == child and e[0] > self.tick:
                                self.events[n] = (e[0], 0, *e[2:])
                        if child == self.first_person:
                            self.emit_first_person()
                if name == "objects_attach" and self.is_card_weapon(child, parent):
                    self.approximations["weapon_in_non_hero_hand_is_a_card"] += 1
        elif name == "objects_detach":
            self.emit(DETACH, val(1), val(0))
        elif name == "object_set_scale":
            index, scale = val(0), val(1)
            if index != -1:
                names = self.inventory.get("object names", [])
                ticks = int(val(2)) if MAP != "a10" and 0 <= index < len(names) and names[index]["object type"] in SCALE_INTERPOLATES else 0
                self.emit(SCALE, index, values=[scale, float(max(0, min(32767, ticks)))] if ticks > 0 else [scale])   # #96: the drawn scale ramps over the frame count
                if index in self.active:
                    self.active[index][6] = scale
        elif name == "sound_class_set_gain":   # a10 too (her order 2026-11-05: a10 gets the fixes; F-SCENE-SOUND-CLASS)
            # sound/sound_classes.c sound_class_set_gain: every class whose name contains the string gets the desired gain over `ticks` (sndclass.c); the scenes mute the game's own sounds
            # (footsteps, weapon fire, ambient loops ...) and restore them. A string the table does not know is counted, not guessed.
            klass = str(val(0))
            if klass in SCENE_SOUND_CLASSES:
                # clamped to what src/cinematic.c validate_event accepts: one bad argument must not void the whole cinematics.bin
                self.emit(SOUND_CLASS, SCENE_SOUND_CLASSES.index(klass), min(32767, max(0, int(val(2)))), (min(1.0, max(0.0, float(val(1)))),))
            else:
                self.approximations["sound_class_unknown"] += 1
        elif name == "object_set_permutation" and self.animations and MAP != "a10":   # (a10 frozen, as above)
            # hs object_set_permutation <object> "<region>" "<permutation>" (objects.c object_permute_region): the scenes use it for the monitor's lightning (`unamed` lightning-100 / monitor) and Keyes'
            # punched head. The permutation names end in their variant number; src/cinematic.c OP_VARIANT sets the actor's variant, which picks that variant's permutation in EVERY region (level.c
            # region_permutation) and variant 0 puts every region back to its ordinary permutation. DEPARTURE counted as permutation_is_object_variant: a region-only switch is not modelled.
            index, region, permutation = val(0), str(val(1)).lower(), str(val(2)).lower()
            if index in self.templates:
                model = self.active_models.get(index, self.templates[index][0])
                number = self.permutation_variant(model, region, permutation)
                if number is None:
                    self.approximations["permutation_not_in_model"] += 1
                else:
                    self.emit(VARIANT, index, number & 0xFFFF)
                    self.approximations["permutation_is_object_variant"] += 1
        elif name == "unit_set_emotion":   # a10 too (F155: Keyes / Cortana faces, her order 2026-11-05)
            # units.c:4089 unit_set_emotion: unit.animation.emotion_index; units.c:11437-11467 overlays frame `emotion` of the stand seat's emotions clip (Cortana, the captain)
            index, emotion = val(0), int(val(1))
            if index in self.templates and 0 <= emotion < 4096:
                self.emit(EMOTION, index, emotion)
        elif name in ("numeric_countdown_timer_set", "numeric_countdown_timer_stop", "numeric_countdown_timer_restart") and MAP == "d40":   # (the d40 countdown display only; a10 frozen)
            # shaders.c:735-840: set stores the milliseconds and the running flag, stop / restart change the flag, update (game.c:977) subtracts the game time while it runs
            if name == "numeric_countdown_timer_set":
                self.emit(COUNTDOWN, 0, 0, (float(val(0)), 1.0 if val(1) else 0.0))
            else:
                self.emit(COUNTDOWN, 0, 1 if name.endswith("stop") else 2, (0.0, 0.0))
        elif name == "object_beautify":
            index, beautiful = val(0), bool(val(1))
            if index != -1:
                self.emit(BEAUTIFY, index, int(beautiful))
        elif name in ("custom_animation", "unit_custom_animation_at_frame") and self.animations:
            index, graph, animation = val(0), val(1), val(2)
            if index in self.templates:
                model = self.active_models.get(index, self.templates[index][0])
                clip, frames = self.animations.request(self.scene_index, model, graph, animation)
                # units.c:2361-2371 unit_scripting_custom_animation_at_frame: unit_start_user_animation, then frame_index = frame when 0 <= frame < frame_count (else the clip starts at 0);
                # ANIMATION value[1] is the start frame (as scenery_animation_start_at_frame below)
                start = int(val(4)) if name == "unit_custom_animation_at_frame" else 0
                if not 0 <= start < frames:
                    start = 0
                # val(3) = interpolate (units.c:4184: object_start_interpolation(unit, 6) before the clip; F-CINE-ANIM-BLEND): ANIMATION value[3] = 1, the engine blends the replaced pose in over 6 ticks
                interpolate = 1.0 if len(args) > 3 and val(3) else 0.0
                values = self.world_values(graph, animation, (float(frames), float(start), 0.0, interpolate) if interpolate else (float(frames), float(start)) if start else (float(frames),))
                # #144 DEPARTURE (Lead call 2026-11-08, the Xbox c40 footage; OpenCE units.c:10491 commits no facing): value[5] the clip's net body turn when it is
                # ANIMATION_TURN_MIN or more; src/cinematic.c end_custom_animations commits it to the idle of a finished path. A smaller turn writes nothing (the row as before)
                turn = self.animations.net_turn(graph, animation, start)
                if turn is not None and abs(turn) >= ANIMATION_TURN_MIN:
                    values = tuple(values) + (0.0,) * (5 - len(values)) + (round(turn, 6),)
                self.emit(ANIMATION, index, clip, values)
                self.animation_end[index] = self.tick + frames - start - 1
                nudge = lookout_nudge(self.scene_names[self.scene_index], animation, model)   # DEPARTURE, see LOOKOUT_NUDGE_KEY
                if nudge:
                    self.emit(OFFSET, index, 1, (*nudge, 0.0))
                    self.emit_at(self.tick + frames - start, OFFSET, index, 1, (0.0, 0.0, 0.0, 0.0))   # the tick after the clip's last frame
                self.animation_name[index] = (animation, self.tick - start)   # a recording started under it waits for its end (simulate_recording)
                self.seat_loop.pop(index, None)
        elif name in ("unit_open", "unit_close") and self.animations:
            # units.c:5472 unit_open / :5448 unit_close: unit_animation_set_state(_unit_state_opening / _closing), the clip "<unit label> opening" / "closing" of the unit's own graph
            # (a10 x30's lifepod_docked graph: stand opening, stand closing, stand fixed idle); it plays once and holds its last frame like any user animation
            index = val(0)
            found = self.unit_state_clip(index, "opening" if name == "unit_open" else "closing") if index in self.templates else None
            if found:
                graph, animation = found
                model = self.active_models.get(index, self.templates[index][0])
                clip, frames = self.animations.request(self.scene_index, model, graph, animation)
                self.emit(ANIMATION, index, clip, self.world_values(graph, animation, (float(frames),)))
                self.animation_end[index] = self.tick + frames - 1
                self.animation_name[index] = (animation, self.tick)
                self.seat_loop.pop(index, None)
            else:
                self.approximations[name + "_without_clip"] += 1
        elif name == "unit_set_seat":
            # units.c:3677 unit_scripting_set_seat: magic_seat_index = the base seat of the label (any label that is none of asleep, alert, stand, crouch, flee, flaming
            # clears it, :7779). A recording or custom animation in progress decides the pose until it ends: the recording's walk is simulated in the seat's clip family
            # (simulate_recording), a custom animation holds its last frame as before.
            index, label = val(0), str(val(1)).lower()
            if index in self.templates and index in self.exists:
                if label in BASE_SEATS:
                    self.seats[index] = label
                else:
                    self.seats.pop(index, None)
                if self.busy_with_clip(index):
                    self.approximations["unit_set_seat_while_clip_plays"] += 1
                else:
                    self.apply_seat(index)
        elif name == "game_skip_ticks":
            # main.c:1650 main_skip -> :2045 main_skip_private: game_time_update runs `ticks` more times at the end of this tick, so game time (every script's sleep) is `ticks`
            # ahead of the world (animations, recordings, camera moves); main_skip refuses more than 15. compile_scene maps the events after this tick earlier by it.
            ticks = int(val(0))
            if 0 < ticks <= 15:
                self.game_skips.append((self.tick, ticks))
        elif name in ("scenery_animation_start", "scenery_animation_start_at_frame") and self.animations:
            # OpenCE objects/scenery.c:215 scenery_animation_start_private: the named animation of the graph from frame_index (clamped to 0 .. frame_count - 1), played
            # once (scenery_update :143 holds the last frame); an animation the graph does not have is a console warning and changes nothing. ANIMATION value[1]: the start frame
            index, graph, animation = val(0), val(1), val(2)
            start = max(0, int(val(3))) if name == "scenery_animation_start_at_frame" else 0
            if index in self.templates and graph != -1:
                model = self.active_models.get(index, self.templates[index][0])
                try:
                    clip, frames = self.animations.request(self.scene_index, model, graph, animation)
                except ValueError:
                    self.approximations["scenery_animation_missing_in_graph"] += 1
                    return 0
                start = min(start, frames - 1)
                self.emit(ANIMATION, index, clip, self.world_values(graph, animation, (float(frames), float(start))))
                self.animation_end[index] = self.tick + frames - start - 1
                self.animation_name[index] = (animation, self.tick - start)
        elif name == "scenery_get_animation_time":
            # scenery.c:166: frame_count - frame_index - 2, at least 0
            return max(0, self.animation_end.get(val(0), self.tick) - self.tick - 1)
        elif name == "unit_stop_custom_animation" and self.animations:
            index = val(0)
            if index != -1:
                self.emit(ANIMATION, index, NONE)
                self.animation_end.pop(index, None)
                self.animation_name.pop(index, None)
                self.seat_loop.pop(index, None)
                if self.seat_idle(index) and not self.busy_with_clip(index):
                    self.apply_seat(index)   # the unit is back in its desired state: the magic seat's idle
        elif name in ("recording_play", "recording_play_and_delete", "recording_play_and_hover"):
            index, recording = val(0), val(1)
            if index == -1:
                return False
            if not 0 <= recording < len(self.recordings):
                raise ValueError(f"missing source cinematic recording {recording}")
            length, version, size = self.recordings[recording][:3]
            if not 1 <= version <= 4 or not 0 < length <= 108000 or size <= 0:
                raise ValueError(f"unplayable source cinematic recording {recording}")
            # OpenCE recorded_animation_play_internal refuses a second live
            # recording on the same unit; get_time_left reads its tick counter.
            if self.recording_end.get(index, (0, 0, False))[0] > self.tick:
                return False
            self.next_recording_token += 1
            token = self.next_recording_token
            self.recording_end[index] = (self.tick + length, token,
                                         name == "recording_play_and_delete")
            if self.seat_loop.pop(index, None) is not None:
                self.emit(ANIMATION, index, NONE)   # the recording's clips (path) take the pose over from the seat's idle loop
            self.emit(RECORDING, index, token, (float(recording),))
            self.live_vehicle.pop(index, None)
            pose = self.active.get(index) or (self.templates[index][1] if index in self.templates else (0.0, 0.0, 0.0, 0.0))
            self.recording_live[index] = (recording, self.tick, self.aim.get(index, (math.cos(pose[3]), math.sin(pose[3]), 0.0)))   # the aim starts where the unit looks
            if index == self.first_person:
                self.emit_first_person()
            if index in self.seated:
                # a seated unit's recording turns its aim (the first person look track above); its throttle moves no seated biped (units.c unit_update: the seat holds it)
                self.approximations["recorded_seated_unit_aim_only"] += 1
                return True
            path = self.simulate_recording(index, recording)
            if path is not None:
                self.emit(PATH, index, path[0], path[1])
                for offset, number, segment_start in self.path_later:   # a long walk's later segments
                    self.emit_at(self.tick + offset, PATH, index, number, segment_start)
                self.live_vehicle[index] = (recording, self.tick, "biped")   # a live recording a teleport walks on from (object_teleport)
                self.approximations["recorded_biped_root_motion_replayed"] += 1
            else:
                number = self.simulate_vehicle(index, recording, "hover" if name == "recording_play_and_hover" else "play")
                if number is not None:
                    self.emit(VPATH, index, number)
                    self.live_vehicle[index] = (recording, self.tick, "hover" if name == "recording_play_and_hover" else "play")
                    self.approximations["recorded_vehicle_path_replayed"] += 1
                    path = number
            if name == "recording_play_and_delete":
                # recorded_animations_update destroys the unit on the update
                # after playback finishes. The token guards later re-creates.
                self.emit_at(self.tick + length + 1, DESTROY, index, token)
            if name == "recording_play_and_hover" and path is None:
                self.approximations["recording_vehicle_hover_completion_omitted"] += 1
            if path is None:
                self.approximations["recorded_unit_controls_not_replayed"] += 1
                row = self.recordings[recording]
                self.unreplayed.append(f"{self.inventory['object names'][index]['name']}: {row[5] if len(row) > 5 else recording} (tick {self.tick})")
            return True
        elif name == "ai_place" and self.scene_names[self.scene_index] in self.baked_places:
            self.baked_place(self.baked_places[self.scene_names[self.scene_index]])
            self.approximations["ai_place_baked"] += 1
        elif name == "ai_erase" and self.baked_forms:   # (the_horror's free forms go with the script's object_destroy_containing)
            for index in self.baked_forms:
                self.emit(DESTROY, index)
                self.active.pop(index, None); self.active_models.pop(index, None); self.exists.discard(index)
            self.baked_forms = []
            self.approximations[name] += 1
        elif name == "ai_command_list_by_unit" and self.animations:
            index, number = val(0), val(1)
            fly = self.command_list_fly(index, number) if index != -1 else None
            walk = self.command_list_walk(index, number) if index != -1 and fly is None else None
            fire = self.command_list_fire(index, number) if index != -1 and fly is None and not walk and MAP != "a10" else None   # (a10 frozen)
            if fire:
                if self.markers is None:
                    from cinematic_markers import Markers
                    self.markers = Markers(self.inventory, MAP)
                model = self.markers.object_tag(index).node["model"].tag
                try:
                    marker = self.markers.attachment_models(model, "primary trigger", model, "")   # (local xyz, quaternion xyzw, node)
                except ValueError:   # no `primary trigger` marker: the beam would start at the unit's root
                    marker, fire = None, []
                    self.approximations["command_list_fire_no_muzzle_marker"] += 1
                for offset, ticks, point in fire:
                    self.emit_at(self.tick + offset, FIRE, index, ticks, (*point, float(marker[7]), float(marker[0]), float(marker[1]), float(marker[2])))
                self.command_list_end[index] = self.tick + self.fire_length
                self.approximations["command_list_fired_without_ai"] += 1
            elif fly:
                self.emit(VPATH, index, fly[0])
                self.command_list_end[index] = self.tick + fly[1]
                self.approximations["command_list_flown_without_ai"] += 1
            elif walk:
                for offset, path, start in walk:
                    self.emit_at(self.tick + offset, PATH, index, path, start)
                self.command_list_end[index] = self.tick + sum(len(self.paths[path][1]) for _, path, _ in walk)
                self.approximations["command_list_walked_without_ai"] += 1
            else:
                look = self.command_list_look_ticks(number) if index != -1 and MAP != "a10" else None   # (a10 frozen)
                self.command_list_end[index] = self.tick + (look or 0)
                if look:
                    self.approximations["command_list_look_time_without_ai"] += 1
                self.approximations[name] += 1
        elif name == "recording_kill":
            index = val(0)
            self.recording_end.pop(index, None)
            self.live_vehicle.pop(index, None)
            if index != -1:
                self.emit(RECORDING, index)
        elif name == "wake" and self.animations:
            script = self.inventory["scripts"][val(0)]["name"]
            # Original bridge crew salutes and panic gestures run concurrently.
            # Keep their source start times without advancing the camera thread.
            if script.startswith(self.wake_inline):
                saved = (self.tick, self.camera_end, self.bsp, self.active, self.active_models, self.exists,
                         self.sound_end, self.animation_end, self.recording_end, self.globals, self.teleported, self.live_vehicle,
                         self.animation_name)
                self.active = {key: list(value) for key, value in self.active.items()}
                self.active_models = self.active_models.copy()
                self.exists = self.exists.copy()
                self.sound_end, self.animation_end = self.sound_end.copy(), self.animation_end.copy()
                self.animation_name = self.animation_name.copy()
                self.recording_end, self.globals = self.recording_end.copy(), self.globals.copy()
                self.teleported, self.live_vehicle = self.teleported.copy(), self.live_vehicle.copy()
                self.call_script(script, depth + 1)
                (self.tick, self.camera_end, self.bsp, self.active, self.active_models, self.exists,
                 self.sound_end, self.animation_end, self.recording_end, self.globals, self.teleported, self.live_vehicle,
                 self.animation_name) = saved
            else:
                self.approximations[name] += 1
        elif name in ("sound_impulse_start", "sound_looping_start"):
            tag = val(0)
            opcode = (SOUND if tag in self.streamed else SFX) if name == "sound_impulse_start" else MUSIC
            source = -1
            mouth_only = False
            if name == "sound_impulse_start" and tag in self.dialogue_tags:
                source = val(1)
                mouth_only = source < 0
                if mouth_only:
                    source = self.none_speaker(tag)
                if source >= 0:
                    self.speakers.add(source)
            # OpenCE sound_manager.c routes speech mouth data to the impulse
            # sound's emitting object. Keep it on x10/x20/x30's cue.
            self.emit(opcode, tag, max(0, min(255, round(val(2) * 255))),
                      ((float(source), *((0.0, 0.0) if mouth_only else self.sound_distances(tag))) if source >= 0 else (float(source),)) if opcode == SOUND else ((1.0,) if opcode == MUSIC and self.music_carry(tag) else ()))   # mouth_only: none_speaker's actor moves the mouth, the line stays unspatialized (maximum distance 0: dialogue_play_at), as OpenCE's none
            if name == "sound_impulse_start":
                if tag not in self.durations:
                    raise ValueError(f"required cinematic audio missing: tag {tag}")
                end_tick = self.tick + self.durations[tag]
                self.sound_end[tag] = end_tick
                self.stop_origin[len(self.events)] = self.tick   # apply_game_skips: the stop follows the start, not the script clock
                self.emit_at(end_tick, SOUND_STOP, tag)
        elif name == "sound_looping_stop":
            self.emit(MUSIC_STOP, val(0))
        elif name == "cinematic_set_title":
            # scenario cutscene_chapter_titles (her ask 2026-10-30: c10's x50 had no titles): the same title the campaign VM draws (convert_campaign.py cinematic_set_title,
            # level.c hud_game_screen kind 2): white, right justified in 425..597, fade in 30, up for up_time, fade out 30
            title = self.inventory["cutscene titles"][int(val(0)) & 0xffff]
            up = max(0, min(4095, int(round(title["up time"]))))
            b = title["text bounds"]   # [top, left, bottom, right]; cinematics.c:395-499 draws the title in its own bounds, justification, colour and fades
            standard = (b[0] == 425 and b[1] == 0 and b[3] == 597 and b[2] > b[0] and title["justification"] == "right" and title["text style"] == "plain"
                        and title["fade in time"] == 30.0 and title["fade out time"] == 30.0 and list(title["text color"][:3]) == [255, 255, 255])
            if standard:
                layout = ()
            else:
                if title["justification"] not in ("left", "right") or title["text style"] != "plain":
                    raise ValueError(f"chapter title {title.get('name')}: justification {title['justification']} / style {title['text style']} are not drawn")
                r, g, bl = (int(c) for c in title["text color"][:3])
                layout = (float(b[1]), float(b[0]), float(title["justification"] == "right"), float(title["fade in time"]), float(title["fade out time"]), float(r << 16 | g << 8 | bl), 1.0)
            self.emit(TITLE, int(title["string index"]), up | (4096 if title["shadow color"][3] == 0 else 0), layout)
        elif name == "cinematic_set_near_clip_distance":
            # rasterizer_cinematics.c:474 rasterizer_set_near_clip_distance; :485-497 a distance <= 0 reads as the default 0.0625
            distance = float(val(0))
            self.emit(NEAR, values=(min(1.0, distance) if distance > 0 else 0.0,))
        elif name == "rasterizer_model_ambient_reflection_tint" and MAP != "a10":   # a10 frozen
            # rasterizer_xbox_models.c:543-557 stores alpha, red, green, blue; :2155-2175 the model pass uses them while any is > 0
            self.emit(MODEL_TINT, values=tuple(min(8.0, max(0.0, float(val(i)))) for i in range(4)))
        elif name in ("fade_in", "fade_out"):
            # player_effect_screen_fade_in / _out (player_effects.c:432-460): colour, short ticks, from now
            rgb = [min(1.0, max(0.0, float(val(i)))) for i in range(3)]
            self.emit(FADE, int(name == "fade_out"), max(0, min(32767, round(val(3)))), rgb)
        elif name in ("cinematic_screen_effect_start", "cinematic_screen_effect_stop", "cinematic_screen_effect_set_filter_desaturation_tint"):   # a10 too (her order 2026-11-05)
            # rasterizer_cinematics.c:193 start (clear), :463 stop, :402 tint (a direct store); nothing else needed from the script
            if name.endswith("start"):
                self.emit(SCREEN_FX, 0, 1 if val(0) else 0)
            elif name.endswith("stop"):
                self.emit(SCREEN_FX, 1)
            else:
                self.emit(SCREEN_FX, 3, 0, tuple(min(1.0, max(0.0, float(val(i)))) for i in range(3)))
        elif name == "cinematic_screen_effect_set_video":
            # rasterizer_cinematics.c:409-461 (hs.c:11451: short overbright 0 none / 1 2x / 2 4x, real noise; the code order, not the help text's): noise pinned 0..1 (the c10 x50 scripts pass 2.0)
            self.emit(SCREEN_FX, 4, max(0, min(2, int(val(0)))), (min(1.0, max(0.0, float(val(1)))),))
        elif name == "cinematic_screen_effect_set_filter":
            # rasterizer_cinematics.c:246: light lo / hi, desaturation lo / hi, additive, seconds. Every scripted call is additive; a non-additive one is not compiled
            if val(4):
                self.emit(SCREEN_FX, 2, 0, (*(min(1.0, max(0.0, float(val(i)))) for i in range(4)), 1.0, max(0.0, min(600.0, float(val(5))))))
            else:
                self.approximations[name] += 1
        elif name in ("device_set_position", "device_set_power") or (name == "device_set_position_immediate" and MAP != "a10"):   # (a10 frozen, as above)
            index = val(0)
            # aux 2: device_set_position_immediate (hs.c:7605 device_set_actual_position -> devices.c: the machine is at the value at once, no travel)
            self.emit(DEVICE, index, 1 if name == "device_set_power" else 2 if name == "device_set_position_immediate" else 0, (min(1.0, max(0.0, float(val(1)))),))
            for sound in self.device_sounds(index):   # the machine's effect sounds (devices.c device_effect_new) play from the scene: volume 0 rows put their samples in the scene's preload list
                self.emit(SFX, sound, 0)
            if name != "device_set_power" and float(val(1)) > 0.0 and MAP != "a10":
                for effect in self.machine_attachment_effects(index):   # #96: its effe attachments come on with the position (c10's teleport machines, `teleport on`); their sounds
                    self.effect_sounds(effect)                          # go in the preload list, or stream from the cutscene pak at this tick (effect_sounds)
                    self.machine_effect_objects(index, effect)
        elif name in PLAYER_EFFECTS:
            # player_effects.c scripted_player_effect_*: the arguments are constants of the script (val); level.c runs them on the scene clock like the in-level ones
            op, aux, count = PLAYER_EFFECTS[name]
            self.emit(op, 0, aux, tuple(float(val(i)) for i in range(count)))
        elif name == "cinematic_stop":
            # cinematics.c:257: cinematic_stop resets the near clip distance; its letterbox / input / screen effect resets are not compiled
            self.emit(NEAR, values=(0.0,))
            if MAP != "a10":
                self.emit(MODEL_TINT, values=(0.0, 0.0, 0.0, 0.0))   # cinematics.c:250 zeroes the global tint
            self.approximations[name] += 1
        else:
            self.approximations[name] += 1
        return 0

    def attach_held_weapons(self, events):
        """OpenCE unit_new gives every biped its tag's initial weapons (units.c:2642 unit_add_initial_weapons) and units.c:7675 holds the
        ready one at the stand weapon class's hand marker, so a cutscene marine carries his rifle. The weapon is an actor of its own, made
        right after its holder (object index HELD_BASE + holder), mounted on the holder's hand node like objects_attach and destroyed by
        src/cinematic.c with him. Only a biped made from its own placement and model; a profile model override is the author's choice."""
        out, holders = [], set()
        for event in events:
            out.append(event)
            tick, op, arg, aux = event[:4]
            if op == HIDE and arg in holders:
                out.append((tick, HIDE, HELD_BASE + arg, 1, *([0.0] * 8)))
                continue
            template = self.templates.get(arg) if op == CREATE else None
            if template is None or aux != template[0] or int(event[11]) & 15 != 1:
                continue
            held = held_weapon(self.object_tags.get(arg), self.held_variant.get(arg))
            if held is None or int(held[0].index) not in self.model_tags:
                continue
            if self.markers is None:
                from cinematic_markers import Markers
                self.markers = Markers(self.inventory, MAP)
            try:
                attachment = self.markers.attachment_models(map_tags()[self.object_tags[arg]].node["model"].tag, held[2], held[0], "")
            except (KeyError, ValueError, AttributeError):
                self.approximations["held_weapon_marker_missing"] += 1
                continue
            holders.add(arg)
            out.append((tick, CREATE, HELD_BASE + arg, int(held[0].index), *event[4:10], 1.0, float(4 | 16 | (0 if own_emitters(held[4]) else NO_EMITTER))))
            out.append((tick, ATTACH, HELD_BASE + arg, arg, *(float(v) for v in attachment)))
            self.approximations["held_weapon"] += 1
        return out

    def recorded_fire_sounds(self, events):
        """#58: a recording that holds the primary trigger (control flag bit 11, recorded_animation_playback.c:570 apply_control_flags) fires the unit's weapon: weapons.c:1967-1982
        weapon_trigger_can_fire waits TICKS_PER_SECOND / rate between shots, the rate going from the trigger's initial to its final `maximum rate of fire` (the final one here, no spin-up),
        and each shot plays the trigger's firing effect (weapons.c:2648), whose sound is its first snd! part (export_weapons.effect_sound, the gameplay AI shot's fire_sound). One FIRE_SOUND
        row a held run, cut where the recording stops (its length, the unit's next recording, its destroy, the scene end), plus one volume 0 SFX row a sound that puts it in the scene's
        preload list. Only a holder of a baked weapon (attach_held_weapons). DEPARTURE: no projectile, tracer, impact or damage (a baked scene has no AI and no world), no muzzle flash yet;
        the final rate of fire from the first shot (OpenCE ramps initial -> final with the trigger's rate fraction); only the first firing effect (a trigger with several repeats that one)."""
        held = {e[2] - HELD_BASE for e in events if e[1] == CREATE and e[2] >= HELD_BASE}
        stops = {}
        for e in events:
            if e[1] in (RECORDING, DESTROY) and e[2] in held:
                stops.setdefault(e[2], []).append(e[0])
        out, preloaded = list(events), {e[2] for e in events if e[1] == SFX}
        for e in events:
            if e[1] != RECORDING or e[2] not in held:
                continue
            tick, index, recording = e[0], e[2], int(e[4])
            weapon = held_weapon(self.object_tags.get(index))
            sound, period = weapon_fire_sound(weapon[4]) if weapon else (None, 0.0)
            if sound is None or sound in self.streamed:
                continue
            length, _, _, control_version, stream = self.recordings[recording][:5]
            end = min([tick + length, self.tick + 1] + [t for t in stops[index] if t > tick])
            controls, _ = rp.decode(stream, control_version, length)
            runs, start = [], None
            for k, c in enumerate(controls + [None]):
                on = c is not None and c.flags & TRIGGER_BIT
                if on and start is None:
                    start = k
                elif not on and start is not None:
                    runs.append((start, k - start))
                    start = None
            for start, ticks in runs:
                ticks = min(ticks, end - (tick + start))
                if ticks <= 0:
                    continue
                if sound not in preloaded:   # once a scene: cinematic_scene_sfx_tags reads the whole scene
                    preloaded.add(sound)
                    out.append((tick + start, SFX, sound, 0, *([0.0] * 8)))
                while ticks > 0:   # src/cinematic.c validate_event takes a run of 3600 ticks at most: a longer one goes on in the next row (the shot clock restarts there)
                    part = min(ticks, FIRE_SOUND_TICKS)
                    out.append((tick + start, FIRE_SOUND, sound, index, float(part), period, *([0.0] * 6)))
                    start, ticks = start + part, ticks - part
                    self.approximations["recorded_trigger_run_fire_sound"] += 1
        return sorted(out, key=lambda event: event[0])

    def unit_state_clip(self, index, state):
        """(antr tag index, clip name) of an animation state of a unit object ("opening" / "closing"): the clip named "<first unit label> <state>" of its animation graph, None without."""
        if self.markers is None:
            from cinematic_markers import Markers
            self.markers = Markers(self.inventory, MAP)
        try:
            graph = self.markers.object_tag(index).node["animation graph"].tag
            label = graph.node["units"][0]["label"]
            wanted = f"{label} {state}".lower()
            return (graph.index, next(a["name"] for a in graph.node["animations"] if a["name"].lower() == wanted))
        except (KeyError, IndexError, AttributeError, StopIteration):
            return None

    def apply_game_skips(self):
        """game_skip_ticks: an event the scripts make after a skip happens that many world ticks earlier than the script clock says (see the hs handler). Sound stops keep the
        sound's own length (the audio runs on world time): their start moves, the end follows it."""
        if not self.game_skips:
            return
        events = []
        for i, e in enumerate(self.events):
            events.append((self.skipped_tick(e[0], self.stop_origin.get(i)), *e[1:]))
        self.events = events
        self.tick = self.skipped_tick(self.tick)

    def skipped_tick(self, tick, origin=None):
        """The scene tick of a row emitted at script `tick` after the game_skip_ticks calls; origin: a sound stop's start tick (it keeps its distance from the start)."""
        shift = lambda t: t - sum(n for at, n in self.game_skips if at < t)   # noqa: E731
        return (shift(origin) + tick - origin) if origin is not None else shift(tick)

    def effect_sounds(self, effect):
        """The sounds of an effect the scene starts (effect_new, effect_new_on_object_marker). att_effect_start plays an effect's sounds from the sfx pak, so a sound in the sfx pak
        is a volume 0 SFX preload row (its samples go into the scene's list). A sound of the streamed paks (the cutscene pak's sinomatixx_foley chief_insert_chip of x20's chip
        insertion) is not in the sfx index (build_map.audio_dependencies refuses an SFX row for it) and could not play: the scene streams it as sound_impulse_start does,
        a SOUND row without a source at the effect's tick and its SOUND_STOP at the sound's length (counted: effect_sound_streamed)."""
        for sound in effect_sound_tags(effect):
            if sound not in self.streamed:
                self.emit(SFX, sound, 0)
                continue
            if sound not in self.durations:
                raise ValueError(f"required cinematic audio missing: tag {sound}")
            self.emit(SOUND, sound, 255, (-1.0,))
            end_tick = self.tick + self.durations[sound]
            running = self.sound_end.get(sound, -1)
            self.sound_end[sound] = end_tick
            stop = next((k for k in range(len(self.events) - 1, -1, -1) if self.events[k][1] == SOUND_STOP and self.events[k][2] == sound and self.events[k][0] == running), None)                 if running > self.tick else None
            if stop is not None:   # #96: a 2nd start while the 1st streams (c10's chief and monitor teleports, 60 ticks apart): level.c's SOUND_STOP stops every channel of the tag
                self.events[stop] = (round(end_tick), *self.events[stop][1:])   # (dialogue_stop_tag), so the 1st stop moves to the 2nd's end instead of cutting it
                self.stop_origin[stop] = self.tick
            else:
                self.stop_origin[len(self.events)] = self.tick   # apply_game_skips: the stop follows the start
                self.emit_at(end_tick, SOUND_STOP, sound)
            self.approximations["effect_sound_streamed"] += 1

    def machine_attachment_effects(self, index):
        """#96: the effe tag indices of a scene machine's own attachments (objects.c attachments_new), none for anything else."""
        names = self.inventory.get("object names", [])
        if not 0 <= index < len(names) or names[index]["object type"] != "device machine":
            return ()
        own = getattr(self, "object_tags", {}).get(index)
        if own is None or own not in map_tags():
            return ()
        return tuple(dict.fromkeys(a["type"].tag.index for a in map_tags()[own].node["attachments"] if a["type"] is not None and a["type"].cls == "effe"))

    def machine_effect_objects(self, index, effect):
        """#96: the object (proj) parts of a scene machine's attachment effect, as effect_new's (scene actors that fly at their speed and are destroyed
        at their maximum range): c10 / c20's teleport rings rise 2 wu from the device's `smoker` marker (effects.c effect_generate_parts creates the
        projectile at the effect location, along the marker's forward). A machine the scene did not create (no CREATE row here) makes none."""
        parts = effect_object_parts(effect)
        if not parts:
            return
        if index not in self.active:
            self.approximations["machine_effect_objects_not_made"] += 1
            return
        if self.markers is None:
            from cinematic_markers import Markers
            self.markers = Markers(self.inventory, MAP)
        import numpy as np
        from cinematic_markers import matrix
        tag = map_tags()[effect]
        location = tag.node["locations"][0]["marker name"] if tag.node["locations"] else ""
        model = self.markers.object_tag(index).node["model"].tag
        node, local = self.markers.marker(model, location, absent_ok=True)
        world = []
        for n in model.node["nodes"]:
            m = matrix(n["default rotation"], n["default translation"])
            world.append(world[n["parent node index"]] @ m if n["parent node index"] >= 0 else m)
        at = (world[node] if 0 <= node < len(world) else np.eye(4)) @ local
        x, y, z, yaw, pitch, roll = self.active[index][:6]
        cy, sy, cp, sp, cr, sr = math.cos(yaw), math.sin(yaw), math.cos(pitch), math.sin(pitch), math.cos(roll), math.sin(roll)
        forward = np.array((cp * cy, cp * sy, sp))
        left0 = np.array((-sy, cy, 0.0))
        up0 = np.cross(forward, left0)
        left, up = cr * left0 + sr * up0, cr * up0 - sr * left0
        basis = np.column_stack((forward, left, up))   # the object's facing (yaw, pitch, roll), Halo's forward / left / up
        pos = np.array((x, y, z)) + basis @ at[:3, 3]
        aim = basis @ at[:3, 0]
        aim /= max(1e-6, float(np.linalg.norm(aim)))
        aim_yaw, aim_pitch = math.atan2(aim[1], aim[0]), math.asin(max(-1.0, min(1.0, aim[2])))
        for start, part_model, speed, max_range, detonation in parts:
            if part_model not in self.model_tags:
                self.approximations["effect_object_model_missing"] += 1
                continue
            part = PART_OBJECT_BASE + self.part_objects
            self.part_objects = (self.part_objects + 1) % 0x1000
            tick = self.tick + round(start * 30)
            self.emit_at(tick, CREATE, part, part_model, (*map(float, pos), aim_yaw, aim_pitch, 0.0, 1.0, 0.0))
            self.emit_at(tick, VELOCITY, part, 0, (*(float(v) * speed * 30.0 for v in aim), *map(float, detonation)))
            if speed > 0 and max_range > 0:
                self.emit_at(tick + max(1, round(max_range / speed)), DESTROY, part)

    def device_sounds(self, index):
        """The snd! tags of a machine's device effects (open, close, opened, closed, depowered, repowered, delay: the same rows as campaign/devfx.bin), none for anything else."""
        names = self.inventory.get("object names", [])
        if not 0 <= index < len(names) or names[index]["object type"] != "device machine":
            return ()
        if self.markers is None:
            from cinematic_markers import Markers
            self.markers = Markers(self.inventory, MAP)
        placement = self.inventory["machines"][names[index]["object index"]]
        tag = self.markers.tags[self.inventory["machine palette"][placement["type"]]["name"]["tag_index"] & 0xFFFF]
        sounds = (device_effect_sound(tag.node, key) for key in DEVFX_KEYS)
        return tuple(dict.fromkeys(s for s in sounds if s != NONE))

    def statement_name(self, datum):
        """The function a statement calls: its call node's text, or the script it runs."""
        r = self.nodes[datum]
        if r["flags"] & 1:
            return ""
        return self.inventory["scripts"][r["index_union"]]["name"] if r["flags"] & 2 else self.nodes[r["child"]].get("text", "")

    def handover(self, script, tail_after, camera_flag):
        """A tail scene (row option "tail"): a10's in-level scene after the x20 movie (cinematic_x20, the statements after `(cinematic_skip_stop)`): Keyes hands the Chief the pistol. OpenCE disables the
        player's input and camera (player_enable_input / player_camera_control false), so the player's view is a still shot from the unit's camera at chief_basea10 (option player_camera)
        (standing camera height 0.62 wu above the unit's origin, the cyborg's camera field of view 1.2217 rad, units.c / bipeds.c camera). Compiled as a scene of its own
        (it is outside the skip window: cinematic_skip_start covers only `(x20)`), from the script's own statements. What a baked scene cannot be is left out and counted:
        the AI actors (ai_place of the pilot, ai_attach_free of Keyes), the wake of title_escape (the campaign track wakes it), the players' teleport and input (campaign events)."""
        root = self.nodes[self.scripts[script]["root"]]
        statements, next_ = [], self.nodes[root["child"]]["next"]
        while next_ != NONE:
            statements.append(next_)
            next_ = self.nodes[next_]["next"]
        names = [self.statement_name(s) for s in statements]
        if tail_after not in names:   # a scene row or cutscene patch (tools/assets/cs_patch) naming a call the script does not make
            raise ValueError(f"scene option tail {tail_after!r}: {script} has no such top-level call (its calls: {', '.join(n for n in names if n)})")
        tail = statements[names.index(tail_after) + 1:]
        flags = {f["name"]: f for f in self.inventory["cutscene flags"]}
        if camera_flag not in flags:
            raise ValueError(f"scene option player_camera {camera_flag!r}: the scenario has no such cutscene flag")
        flag = flags[camera_flag]
        eye = (*(float(v) for v in flag["position"][:2]), float(flag["position"][2]) + HANDOVER_EYE_HEIGHT)
        self.emit(CAMERA, 0xFFFF, self.bsp, (*eye, float(flag["facing"][0]), float(flag["facing"][1]), 0.0, HANDOVER_FOV, 0.0))
        for datum in tail:
            name = self.statement_name(datum)
            if name in HANDOVER_NOT_COMPILED:
                self.approximations["handover_" + name] += 1
                continue
            self.eval(datum)

    def compile_scene(self, name):
        self.scene_index = self.scene_names.index(name)
        _, script, options = self.scenes[self.scene_index]
        self.scene_options = options
        self.difficulty = tuple(options.get("difficulty", (1,)))[0]
        self.events, self.tick, self.camera_end, self.bsp = [], 0, 0, int(options.get("bsp", 0))
        self.sound_end, self.active, self.active_models, self.globals = {}, {}, {}, {}
        self.speakers = set()
        self.exists = set()
        self.animation_end, self.animation_name = {}, {}
        self.seats, self.seat_loop = {}, {}
        self.recording_end, self.next_recording_token = {}, 0
        self.teleported, self.live_vehicle = {}, {}
        self.baked_place_count, self.baked_forms, self.baked_walks = 0, [], {}
        self.command_list_end = {}   # unit -> the scene tick its command list's baked walk / flight ends (ai_command_list_status)
        self.path_later = []         # simulate_recording: the later segments of the walk it just baked
        self.first_person = None     # camera_set_first_person's unit until the next camera_set
        self.player_vehicle = None   # the vehicle vehicle_load_magic seated (player0) in: vehicle_test_seat_list answers by it
        self.seated = {}             # unit -> (vehicle, seat row): unit_enter_vehicle / vehicle_load_magic (units.c:3059 unit_enter_seat)
        self.aim, self.recording_live, self.aim_tracks = {}, {}, {}   # aiming vector at the end of the last baked track; unit -> (recording, start tick, start aim)
        self.approximations, self.visited, self.peak = Counter(), set(), 0
        self.game_skips, self.stop_origin = [], {}
        for object_name, flag_index in options.get("precreated", {}).items():
            # DEPARTURE-FREE seeding: an object the campaign VM made and teleported BEFORE the skippable body starts (b30 obj_shafta_goal: object_create, object_teleport 12:10 and the hover
            # recording of extraction_pelican, then `(if (cinematic_skip_start) (cutscene_extraction_exit))`). The scene replays it from the same flag, as the body would find it.
            index = next(i for i, row in enumerate(self.inventory["object names"]) if row["name"] == object_name)
            flag = self.inventory["cutscene flags"][flag_index]
            self.create(index)
            self.emit(MOVE, index, values=[*flag["position"], *flag["facing"], 0.0])
            if index in self.active:
                self.active[index][:6] = [*flag["position"], *flag["facing"], 0.0]
            self.teleported[index] = (tuple(flag["position"]), tuple(flag["facing"]))
        if "tail" in options:
            self.handover(script, options["tail"], options["player_camera"])
        else:
            self.call_script(script, 0)
        self.lock_tick = 0
        if "merge" in options:
            # DEPARTURE (Dreamcast loading cost): the tail scene named by the option is baked onto the end of this timeline, so the player sees one scene and the
            # bridge BSP and the actors are not loaded a second time. From lock_tick on START does nothing (OpenCE: the handover is outside cinematic_skip_start).
            merged = self.scene_names.index(options["merge"])
            _, merged_script, merged_options = self.scenes[merged]
            self.lock_tick = round(self.tick)
            if self.lock_tick > 0xFFFF:   # src/cinematic.h: the lock tick is bits 16..31 of the scene's bsp word
                raise ValueError(f"scene {name} merges {options['merge']} at tick {self.lock_tick}: past the 16-bit lock tick of the DCCI scene row")
            self.handover(merged_script, merged_options["tail"], merged_options["player_camera"])
        self.apply_game_skips()
        cameras = [e for e in self.events if e[1] == CAMERA]
        if not cameras:
            raise ValueError(f"scene {name} has no source camera")
        # Seed a valid view before original pre-roll sleeps. Subsequent keys keep
        # original times and their BSP. This avoids rendering an uninitialized eye.
        first_camera = cameras[0]
        events = [(0, BSP, first_camera[3], 0, *([0.0] * 8)),
                  (0, CAMERA, first_camera[2], first_camera[3], *first_camera[4:11], 0.0), *self.events]
        events = sorted((event for event in events if event[0] <= self.tick and event[1]), key=lambda event: event[0])
        events, camera_edits = camera_overrides.apply(events, self.profile, camera_overrides.profile_scene(self.scene_names, self.scene_index), round(self.tick), map_name=self.map_name)   # #319: no runtime change, the bin just holds the edited keys; rows by the editor's slot
        # x10's glory_halo keeps its source lifetime (CE fidelity plan Phase E, 2026-10-21): autumn_glory_1 creates it at tick 60 and
        # destroys it at 440 (hs_runtime.c hs_evaluate_sleep: sleeps 180 + 100 + 100 after the create), as the camera starts its 375 tick
        # move to autumn_glory_1f. The 2026-10-14 Dreamcast shift that kept it to 680 (the pre-roll counted from the first moving camera)
        # is removed; tests/test_cinematic_x10_shots.py pins the source timeline.
        events = self.attach_held_weapons(events)
        events = self.recorded_fire_sounds(events)
        if len(events) > 8192:
            raise ValueError("cinematic event bound exceeded by the held weapons")
        # Source sound_impulse_start names its emitting object. Encode one bit
        # on CREATE's kind for actors never attached to any dialogue in this
        # scene. Runtime still preserves fixed heroes and source movie stars
        # that actually speak; other characters use cards even when close.
        events = [(*event[:11], float(int(event[11]) | 16))
                  if event[1] == CREATE and event[2] not in self.speakers else event
                  for event in events]
        report = dict(name=name, slot=camera_overrides.profile_scene(self.scene_names, self.scene_index), duration_seconds=self.tick / 30, events=len(events), cameras=len(cameras),
                      peak_static_actors=self.peak, scripts=sorted(self.visited),
                      approximations=dict(sorted(self.approximations.items())),
                      attached_dialogue_actors=len(self.speakers), source_cameras=camera_edits["source_cameras"],
                      camera_edits={k: camera_edits[k] for k in ("applied", "refused", "ignored", "inserted", "deleted")})
        active, recording_tokens, by_bsp, bsp = {}, {}, {}, first_camera[3]
        for event in events:
            _, op, arg, aux, *_ = event
            if op == BSP: bsp = arg
            elif op == CAMERA: bsp = aux
            elif op == CREATE:
                active[arg] = aux
                recording_tokens[arg] = 0
            elif op == RECORDING:
                recording_tokens[arg] = aux
            elif op == DESTROY:
                if not aux or recording_tokens.get(arg) == aux:
                    active.pop(arg, None)
                    recording_tokens.pop(arg, None)
            elif op == CLEAR:
                active.clear(); recording_tokens.clear()
            by_bsp.setdefault(str(bsp), set()).update(active.values())
        report["models_by_bsp"] = {key: sorted(value) for key, value in by_bsp.items()}
        report["lock_tick"] = self.lock_tick
        report["merged_scene"] = self.scene_names.index(options["merge"]) if "merge" in options else None
        return events, round(self.tick), first_camera[3], report



def scene_word(bsp, options, report):
    """The scene row's bsp word (src/cinematic.h): the first BSP, CINEMATIC_SCENE_LOCKED when OpenCE has no skip window around it, CINEMATIC_SCENE_NO_BSP_OBJECTS (bit 9) for the option
    suppress_bsp_objects (the scene's `cinematic_suppress_bsp_object_creation true`), bits 12..15 the index + 1 of the scene baked onto this one (option merge), bits 16..31 the tick
    from which START does nothing."""
    merged = 0 if report["merged_scene"] is None else report["merged_scene"] + 1
    return bsp | (0 if options.get("skippable") else SCENE_LOCKED) | (SCENE_NO_BSP_OBJECTS if options.get("suppress_bsp_objects") else 0) | merged << 12 | report["lock_tick"] << 16


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--map", default="a10", help="the campaign map whose CINEMATIC_SCENES are compiled")
    parser.add_argument("--assets", type=Path, help="default assets_build/<map>")
    parser.add_argument("--audio", type=Path, help="default: a10 assets_build/audio/audio_manifest.json, else assets_build/<map>/audio/audio_manifest.json")
    parser.add_argument("--profile", type=Path, help="frozen cutscene editor profile snapshot")
    parser.add_argument("--emit-redundant-representation", action="store_true",
                        help="emit REPRESENTATION for every non-default choice, even ones equal to the runtime default")
    parser.add_argument("--no-vehicle-paths", action="store_true",
                        help="do not bake the recorded vehicle paths (cinematic_vpaths.bin); the vehicles hold their pose")
    args = parser.parse_args(argv)
    global MAP
    import campaign_maps
    module = campaign_maps.load(args.map)
    scene_rows = campaign_maps.cinematic_scenes(module) if module else ()
    if not scene_rows:
        raise SystemExit(f"build_cinematics: {args.map} has no CINEMATIC_SCENES")
    MAP = args.map
    args.assets = args.assets or ROOT / "assets_build" / args.map
    att_report = args.assets / "attachments.json"
    if att_report.is_file():
        TEMPLATE_ORDS.update({path: int(row["ord"]) for path, row in json.loads(att_report.read_text(encoding="utf-8")).get("cinematic_templates", {}).items()})
    args.audio = args.audio or (ROOT / "assets_build/audio/audio_manifest.json" if args.map == "a10" else args.assets / "audio" / "audio_manifest.json")
    campaign = args.assets / "campaign"
    profile = None
    if args.profile:
        profile = json.loads(args.profile.read_text(encoding="utf-8"))
    elif args.assets.resolve() == (ROOT / "assets_build/a10").resolve():
        from cutscene_profiles import load_selected_build_profile
        profile = load_selected_build_profile(args.assets)
    elif args.map != "a10" and args.assets.resolve() == (ROOT / "assets_build" / args.map).resolve():
        from cutscene_profiles import map_pin
        pin = map_pin(args.map, args.assets)   # the map's own editor pin: only its cutscene ACTOR rows (hidden, LOD, representation, offset) reach the scenes; placements and spawns are baked elsewhere
        profile = dict(pin, placements=[], spawns=[]) if pin and (pin.get("actors") or pin.get("cameras") or pin.get("camera_inserts")) else None   # #319: camera rows alone reach the scenes too
    inventory = json.loads((campaign / "inventory.json").read_text(encoding="utf-8"))
    model_rows = json.loads((args.assets / "models.json").read_text(encoding="utf-8"))
    import cutscene_profiles as cp
    if profile:
        profile = cp.upgrade_profile(profile)
        ctx = cp.ProfileContext.from_assets(args.assets, object_models=object_models(args.assets))
        try:
            issues = cp.validate_profile(profile, ctx=ctx)   # raises only for ERROR issues
        except cp.ProfileError as error:
            raise SystemExit(f"build_cinematics: {error}")
        # Card availability/budget depend on the scripted bake that runs AFTER this step; the previous build's packs
        # are not evidence. build_map.py --map a10 / `cutscene_baking.py check` report them once everything is baked.
        later = ("card_needs_static_bake", "card_needs_scripted_bake", "card_hero_unbaked", "card_stale",
                 "card_budget_cap", "card_budget_tight", "mixed_representation")
        issues = [i for i in issues if i.code not in later]
        for issue in issues:
            if issue.severity != cp.INFO:
                print(f"  {issue}", flush=True)
    else:
        issues = []
    from cinematic_anims import Catalog
    from inspect_campaign import load_scenario
    animation_catalog = Catalog(args.assets, args.map)
    scenario, _, _ = load_scenario(args.assets)
    recordings = [(row["length of animation"], row["version"], row["recorded animation event stream"].size,
                   row["unit control data version"], row["recorded animation event stream"].bytes(), row["name"])
                  for row in scenario["recorded animations"]]
    baker = None
    if not args.no_vehicle_paths:
        try:
            import cinematic_vehicles as cv
            baker = cv.Baker(args.assets, args.map)
        except (ImportError, OSError, RuntimeError, KeyError, ValueError) as error:
            print(f"  WARNING: vehicle recordings are not baked ({error}); the cutscene vehicles hold their pose", flush=True)
    compiler = Compiler(inventory,
                        json.loads((campaign / "scripts.json").read_text()),
                        json.loads(args.audio.read_text()), object_models(args.assets), animation_catalog, recordings,
                        profile, model_names={int(row["tag"]): row["name"] for row in model_rows},
                        emit_redundant_representation=args.emit_redundant_representation, baker=baker,
                        bounding_offsets=object_bounding_offsets(args.assets), scenes=scene_rows, map_name=args.map)
    compiler.model_tags = {int(row["tag"]) for row in model_rows}
    compiler.floor_dir = args.assets / "bsp" if (args.assets / "bsp").is_dir() else None   # #288: the recorded paths' floor (the bsp step runs before this one)
    events, scenes, reports = [], [], []
    for name, _, options in scene_rows:
        rows, duration, bsp, report = compiler.compile_scene(name)
        # src/cinematic.h: the scene's first BSP, CINEMATIC_SCENE_LOCKED when OpenCE has no skip window around it
        # bits 12..15: the index + 1 of the scene baked onto this one (options "merge"), bits 16..31: the tick from which START does nothing
        scenes.append((len(events), len(rows), duration, scene_word(bsp, options, report)))
        events.extend(rows); reports.append(report)
    blob = struct.pack("<4s5I", b"DCCI", 1, len(scenes), len(events), EVENT.size, 0)
    blob += b"".join(struct.pack("<4I", *scene) for scene in scenes)
    blob += b"".join(EVENT.pack(*event) for event in events)
    # campaign/cinematic_paths.bin 'DCRP': version, path count; per path the samples, the clip count, the clip names, one record per tick
    paths = struct.pack("<4sII", b"DCRP", 2 if compiler.ztracks else 1, len(compiler.paths))
    for names, rows in compiler.paths:
        paths += struct.pack("<2I", len(rows), len(names))
        paths += b"".join(n.encode().ljust(PATH_NAME, bytes(1)) for n in names)
        paths += b"".join(PATH_SAMPLE.pack(*r) for r in rows)
    if compiler.ztracks:   # #288 v2: the floor tracks (src/cinematic.c load_paths), each padded to 4 bytes
        paths += struct.pack("<I", len(compiler.ztracks))
        for dz in compiler.ztracks:
            paths += struct.pack("<I%dh" % len(dz), len(dz), *dz) + bytes(2 * (len(dz) & 1))
    (campaign / "cinematic_paths.bin").write_bytes(paths)
    import convert_anims as ca   # heap diet: on DIET_MAPS a path's clip must be in the lean pak and in READER_NAMES, or the Chief stands still in the scene
    if args.map in ca.DIET_MAPS and compiler.paths:
        named = {n for graph in ca.READER_NAMES[args.map].values() for n in graph}
        baked = ca.pak_clip_names(ROOT / "assets_build" / args.map / "anims.pak")
        missing = sorted(n for names, _ in compiler.paths for n in names if n not in named or n not in baked)
        if missing:
            raise ValueError(f"{args.map}: recorded path clips {missing} are not in convert_anims.READER_NAMES or anims.pak: add them there and bake anims again")
    # every map (2026-11-05, her boot: the Chief's cutscene walk did not play): a path's clips must be in the animation graph of the unit that walks it, not in some graph of the pak
    # (a50 / b30 / b40 / c10 / d20: the lean Chief graph had none of his move and turn clips while the captain's graph had them; convert_anims.CINE_BODY_CLIPS keeps them).
    # Every path of every kind (recording, command list, seat idle) is checked against each unit that gets a PATH event for it (Compiler.path_users).
    pak_file = ROOT / "assets_build" / args.map / "anims.pak"
    if compiler.paths and not pak_file.exists():
        print(f"  WARNING: {pak_file.name} is not built for {args.map}: the path clip check is skipped; bake anims first", flush=True)
    elif compiler.paths:
        graph_clips = ca.pak_graph_clips(pak_file)
        tag_of = {t.index: t for t in ht.load_map(args.map).tags}   # t.node is parsed on use: not every tag of the map parses
        lacking = []
        for number, unit_tag in sorted(compiler.path_users):
            tag = tag_of.get(unit_tag)
            if tag is None or tag.cls != "bipd": continue
            have = graph_clips.get(tag.node["animation graph"].tag.index, set())
            lacking += [(args.map, number, tag.path.split(chr(92))[-1], n) for n in compiler.paths[number][0] if n not in have]
        if lacking:
            raise ValueError(f"{args.map}: recorded path clips are not in their unit's graph in anims.pak (convert_anims.CINE_BODY_CLIPS names the Chief's walk clips; bake anims again): {lacking}")
        print(f"  path clip check: {len(compiler.path_users)} (path, unit) pairs, every clip is in its unit's graph", flush=True)
    vpath_file = campaign / "cinematic_vpaths.bin"
    if compiler.vpaths:
        import cinematic_vehicles as cv
        vpath_bytes = cv.pack_vpaths(compiler.vpaths)
        vpath_file.write_bytes(vpath_bytes)
    else:
        vpath_bytes = b""
        vpath_file.unlink(missing_ok=True)   # no stale sidecar of an older build
    (campaign / "cinematics.bin").write_bytes(blob)
    animation_catalog.write(campaign / "cinematic_anims.pak")
    profile_hash = (hashlib.sha256(json.dumps(profile, sort_keys=True, separators=(",", ":"))
                                   .encode("utf-8")).hexdigest() if profile else None)
    profile_report = ({"id": profile.get("id"), "name": profile.get("name"),
                       "source_fingerprint": profile.get("source_fingerprint"),
                       "profile_fingerprint": profile_hash,
                       "actor_overrides": profile.get("actors", []),
                       "placement_overrides": len(profile.get("placements", [])),
                       "representation_events": compiler.representation_events,
                       "representation_events_suppressed_as_default": compiler.representation_suppressed,
                       "lod_events": compiler.lod_events,
                       "hero_events": compiler.hero_events, "lights_events": compiler.lights_events,
                       "hide_events": compiler.hide_events,
                       "offset_events": compiler.offset_events,
                       "warnings": [i.as_dict() for i in issues if i.severity == cp.WARNING]}
                      if profile else {"id": None, "name": "Source"})
    (campaign / "cinematics_report.json").write_text(json.dumps(dict(mode="reduced_in_engine",
        limitation="Source custom animations decoded; recorded biped root motion simulated; recorded vehicle controls run through the vehicle physics offline "
                   "(baked paths, vehicles without a baked path hold a pose); remaining async cosmetic threads and post effects omitted.",
        source="inspected original Xbox scenario; normal difficulty speech branch",
        vehicle_paths=dict(count=len(compiler.vpaths), bytes=len(vpath_bytes), errors=compiler.bake_errors, paths=compiler.vpath_report),
        recordings_not_replayed=compiler.unreplayed,
        cutscene_profile=profile_report, scenes=reports), indent=2), encoding="utf-8")
    for error in compiler.bake_errors:
        print(f"  WARNING: vehicle path not baked, the vehicle holds its pose: {error}", flush=True)
    for report in reports:
        print(f"{report['name']}: {report['events']} events, {report['cameras']} camera keys, "
              f"{report['duration_seconds']:.1f}s, peak {report['peak_static_actors']} static actors")
        for what, lines in (("CAMERA EDIT", report["camera_edits"]["applied"]), ("CAMERA EDIT REFUSED", report["camera_edits"]["refused"]), ("CAMERA EDIT IGNORED", report["camera_edits"]["ignored"])):
            for line in lines:
                print(f"  {what}: {line}", flush=True)
    print(f"{len(blob)} bytes -> {campaign / 'cinematics.bin'}; {len(paths)} bytes of biped paths; "
          f"{len(compiler.vpaths)} vehicle paths, {len(vpath_bytes)} bytes")


if __name__ == "__main__":
    main()
