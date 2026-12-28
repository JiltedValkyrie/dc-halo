#!/usr/bin/env python3
"""Bake the antr animation graphs used by the bipeds, first-person weapons and device machines for the engine's own scheme.

  python tools/assets/convert_anims.py [--map a10] [--vehicles]   (--vehicles: only a map whose campaign module declares VEHICLES, build_map.py passes it)

The engine animates a *graph* (OpenCE models/model_animations.c): every animation gives each graph node a local orientation,
the graph's own node tree turns those into matrices, and a model node takes the matrix of the graph node with the same name
(interface/first_person_weapons.c model_build_remapping_table_for_animation_graph).  So the first-person gun (7 nodes) and the
Chief's hands (37 nodes) are both just models over the weapon's graph (42 nodes): no hierarchy is baked into a model.

The player's body graph (the cyborg, src/level.c player_body_load: the death body and the seated driver) is baked LEAN on every map of BODY_TRIM_MAPS (a10 keeps the whole graph):
body_keep names the clips the port plays (the map's vehicle-seat clips, the unit damage table's death / ping clips, the idles, the cryo tube's CT-driver) and bake_graph /
usable_index take them as `keep`, so every table of that graph (DCDA, DCWC, DCMA, DCFA, DCMC, DCVS) is indexed through the lean graph.  760 KB -> 215-390 KB a map, same clips byte for
byte (tests/test_body_graph_trim.py).  --body-trim-safe also keeps what an actor on that graph would play (walk, airborne, crouch, fire, melee: about 100 KB more);
--no-body-trim bakes the whole graph as before.

Output: assets_build/<map>/anims.pak   'DCAP' | count | count x {key u32, offset u32, size u32} | blobs (32 byte aligned)
  key 0x80000000 | antr tag index          'DCN2' graph blob
  key model tag index                      'DCAR' model map of a biped / first-person weapon  (its graph: antr tag in the blob)
  key 0x40000000 | fp weapon model tag     'DCAR' map of the first-person hands over that weapon's graph
  key 0xC0000000 | antr tag index          'DCWC' the biped graph's `stand` seat weapon classes (stance clips)
  key 0x60000000 | antr tag index          'DCMA' the biped graph's `stand` seat mouth-aperture overlay clip
  key 0x20000000 | antr tag index          'DCDV' a machine's device animations: 'DCDV' | int16 position_anim | int16 power_anim,
                                           DCN2 animation indices of antr devices[0].animations[0] / [1] (-1 none)
  key 0x20000000 | antr tag index          'DCVS' (--vehicles only, vehicles spec D5; the same prefix as DCDV, told apart by the magic, and
                                           main()'s add() refuses a duplicate key): kind 0 a vehicle graph's steering / ground-speed / suspension
                                           clips, kind 1 a rider (biped) graph's seat clips for the vehicle seat labels, see below
  key 0xA0000000 | antr tag index          'DCDA' a biped graph's unit damage animations (ping / kill), see below
  key 0xE0000000 | antr tag index          'DCFA' a biped graph's AI weapon overlays (fire / charged / chamber), see below
  key 0x30000000 | antr tag index          'DCMC' a biped graph's melee attack clip per weapon label (--melee, or a map in MELEE_MAPS only), see below
'DCN2' (little endian):
  0 'DCN2', 4 node_count u16, 6 anim_count u16, 8 slots int16[28] (first person weapon animation slot -> animation, -1),
  64 parents int16[node_count] (root -1, parent < node; padded to 4), then anim_count x 48:
  name[32], frames u16, loop_frame u16, next s16, type u16 (0 base, 1 overlay, 2 replacement), data_offset u32,
  left_foot u8, right_foot u8, spare u16 (bit 14 0x4000: the clip is world relative, antr flags bit 1 (#288); MP's mp_anims.py writes its keys below it).
  The foot frames are the antr animation's `left/right foot frame index`
  (OpenCE units/bipeds.c biped_try_to_make_footsteps: a footstep when the clip frame equals one of them and the clip has
  either non-zero); a graph baked before this field existed decodes as 0 0, which is "no footstep" (src/anim.c anim_foot_frames)
  animation data: node flags (1 byte per node, padded to 4; bit0 rotation, bit1 translation animated),
                  defaults per node {int16 quat xyzw /32767 x4, f32 pos x3}, then per frame the animated nodes' {rot 8 B, pos 12 B}
'DCAR': 'DCAR', antr_tag u32, count u16, pad u16, map u8[count] (graph node index, 255 none), padded to 4.
'DCWC': 'DCWC', count u16, pad u16, count x {weapon type label char[16] (NUL padded, "" = unarmed), idle s16, move s16}: for each
        weapon type label of the `stand` seat's weapon classes, the class's idle (slot 0) and move-front (slot 8, units.h) clip as
        DCN2 animation indices (-1 none). The pad word 1 (a map that ports the airborne state, the MELEE_MAPS set: a10 stays as it was)
        makes each row 22 B with a third clip, airborne (slot 16, units.c:10646: bipeds.c:2142 biped_update_airborne). A label in several classes keeps the last class (units.c:8192
        unit_set_or_test_seat_and_weapon_label). The runtime picks an actor's stance from its weapon's label (src/anim.c
        anim_stance_find).
'DCDA' (little endian; M4 death / ping; reader src/anim.c anim_damage_init): the biped graph's `unit damage` block and what a
        ping or a death needs around it.  Every animation index is a DCN2 index (-1 none), i.e. already through usable_index.
  0 'DCDA', 4 table_count u16 (176, OpenCE models/model_animations.c NUMBER_OF_ANIMATION_DAMAGE_TYPES 4 x DIRECTIONS 4 x
  DAMAGE_PARTS 11), 6 clip_count u16 (the DCN2 anim_count this was baked against), 8 airborne_dead s16, 10 landing_dead s16
  (the `stand` seat's animations[0] / [1], units.c unit_animation_set_state), 12 variant_count u16 (>= 1), 14 flags u16 (bit 0:
  every variant row is identical, bit 1: the move speed trailer ends the blob), 16 table_off, 20 clips_off, 24 variants_off, 28 info_off (u32, from the blob start)
  table:    table_count x s16: raw OpenCE index ((type * 4 + direction) * 11 + part) -> the head of the permutation chain.
            type 0 s-ping 1 h-ping 2 s-kill 3 h-kill; direction 0 front 1 left 2 right 3 back; part 0 gut 1 chest 2 head 3.. limbs
  clips:    clip_count x 16: weight f32 (runtime_normalized_weight, cumulative: the walk of animation_choose_random_permutation_
            internal takes the first clip whose weight is >= r), next s16 (next_animation_index), main s16
            (runtime_parent_animation_index = the chain head), info_type u8 (0 none, 1 dx dy, 2 dx dy dyaw, 3 dx dy dz dyaw),
            flags u8 (bit 0 damage clip: in the table, a chain, or a stand seat death clip), info_frames u16, info_off u32
            (0 none).  Weight / next / main are filled for every clip; frame info only for the damage clips.
  variants: variant_count x 24: biped tag u32, soft_ping_threshold f32, hard_ping_threshold f32, hard_death_threshold f32,
            soft ping interrupt ticks u16, hard ping interrupt ticks u16 (the cache's own tick fields), flags u32 (bit 0 resists pings, bit 1 does not reorient during pings, bit 2 biped has no dying airborne).
            One row per `bipd` tag using the graph, ascending tag; row 0 is the graph's default.  Bipeds sharing a graph do
            NOT always agree (jackal / jackal major, marine / captain_fatigues, grunt / grunt specops on other maps).
  info:     frame_info of the damage clips, raw float32 as authored: info_frames x 2 / 3 / 4 floats for info_type 1 / 2 / 3.  Units CONFIRMED in
            OpenCE units/bipeds.c biped_update_moving: per tick, in the unit's own frame (dx forward i, dy left j, dz up k).
  moves:    (flag bit 1, F-AI-SPEED step 2) row_count x 4 {clip s16, speed u16}, ascending clip, then row_count u16 and 'MV' (0x564D u16) as the blob's last 4 bytes:
            the root motion speed of every move-front / back / left / right clip of an AI actor's graph, milli world units a second (the frame info's
            |dx, dy| summed over the clip's frames, x 30 / frames: bipeds.c:3633-3702 makes the playing clip's dx / dy the unit's velocity every tick).
            A clip with no frame info or none of it horizontal has no row (the runtime keeps the kind's speed for it).
'DCFA' (little endian; M4 fire overlay; reader src/anim.c anim_fire_find / anim_fire_pick): what units.c unit_animation_start_overlay_action
        looks up when a unit's weapon changes state, per weapon type label of the `stand` seat.  Every animation index is a DCN2 index.
  0 'DCFA', 4 label_count u16, 6 chain_count u16, then label_count x 28 {label char[16] (lower case, NUL padded, "" = unarmed), clips s16[6]}
  then chain_count x 8 {clip s16, next s16, weight f32}.
  clips[k] is the weapon type animation of overlay_action k + 1 (units.c:721 _unit_weapon_overlay_*): [0] primary recoil = slot 4 fire-1,
        [1] secondary recoil = slot 5 fire-2, [2] primary charged = slot 6 charged-1, [3] secondary charged = slot 7 charged-2,
        [4] primary chamber = slot 2 chamber-1, [5] secondary chamber = slot 3 chamber-2.  The slot is the code's own mapping (the
        overlay_action switch picks _unit_weapon_class_animation_diving_front.. turning_right, whose values 4 5 6 7 2 3 index the weapon
        TYPE animations, models/model_animation_definitions.c weapon_type_animation_list); -1 none.  The entry is the head of a
        permutation chain (animation_choose_random_permutation_internal(TRUE, ..)).
  chains: every clip reachable from a head through next, once each: next (DCN2 index, -1 end) and runtime_normalized_weight (cumulative,
        'relative weight').  The walk is the one of DCDA: the first clip whose weight is >= r.
  A label that several weapon classes of the stand seat share keeps the LAST class (units.c:8192 unit_set_or_test_seat_and_weapon_label
  continues over the classes) and the FIRST type of one class (it breaks out of that class's type loop on a match); DCWC keeps the last
  of a class's duplicates, which retail data never has (tests/test_anim_fire.py pins that).
'DCMC' (little endian; AI melee, MELEE_MAPS or --melee only, so a10's anims.pak keeps its bytes; readers src/anim.c anim_melee_find / anim_melee_next):
        the clip OpenCE plays for a unit's melee swing.  units/units.c unit_melee_attack_begin (:4334) -> unit_animation_set_state(_unit_state_melee_attack)
        (:10501): the clip is the WEAPON CLASS animation _unit_weapon_class_animation_melee_attack (units.h: slot 39, not a weapon type slot) of the stand
        seat's class that unit_set_or_test_seat_and_weapon_label (:8151) chose for the unit's weapon label, then a permutation
        (animation_choose_random_permutation_internal).  unit_get_melee_range_and_ticks (:1342) reads the same slot, WITHOUT the permutation pick.
        The runtime plays the permutation gameplay.c drew (src/gameplay.c melee_try_strike, GP_EVENT_ACTOR_MELEE target[2]): the head, or the link its chain
        row names (the elite sword class 'stand sword melee%0' 28 frames key 15 -> '%1' 35 frames key 13, the flood elite form 'stand pistol melee%0' 51 frames
        key 16 -> '%1' 37 frames key 16, both with a 0.5 head weight), gameplay.c's melee_def_t numbers being the baked ones (tests/test_anim_melee.py).
  0 'DCMC', 4 label_count u16, 6 chain_count u16, then label_count x 20 {label char[16] (lower case, NUL padded, "" = unarmed), attack s16 (the DCN2
  index of the slot's head clip, -1 none), 2 spare bytes (0)} then chain_count x 12 {clip s16, next s16, weight f32 (cumulative), key_frame u16 (the antr
  `key frame index`: the tick the blow lands, units.c:10373), 2 spare bytes (0)}: every clip reachable from a head through next, once each.
  A label that several classes share keeps the LAST class and the FIRST type of one class, as DCFA does.  Only the attack slot (the airborne and the
  continuous melee, the leap melee are not ported).
'DCVS' (little endian; --vehicles, a map whose campaign module declares VEHICLES; vehicles spec D5; src/vehicle.c reads it in phase P-B3):
  0 'DCVS', 4 version u16 (1), 6 kind u16
  kind 0, the vehicle's own graph (the scenario's vehicle palette; the antr node list is empty for the Warthog, so the graph nodes are the model's
         like a machine's): 8 steering s16, 10 ground_speed s16 (DCN2 clip indices of antr vehicles[0].animations[0] / [5], OpenCE units/vehicles.c
         vehicle_update_animation; -1 none), 12 suspension_count u16 (<= 8, as update_suspension keeps), 14 pad, 16 steering_frames u16, 18
         ground_speed_frames u16, 20 yaw_bound f32 (the steering overlay is a grid, models/model_animations.c aiming_screen_apply: yaw / yaw_bound
         is the frame offset from the middle one; asserted symmetric, no pitch rows), then suspension_count x {mass point s16, DCN2 clip s16}.
  kind 1, a biped graph that can sit in the palette vehicles' seats: 8 count u16, 10 ext u16 (0: none; 9c P2: RIDER_EXT.size, the size of one
         extension row), then count x 48 {label[32] (the antr seat label, case kept;
         units.c unit_get_seat_entrance_point matches it with _stricmp), enter s16, exit s16, idle s16, acc_front_back s16, acc_left_right s16,
         acc_up_down s16, look s16, flags u16 (bit 0 the seat has an enter clip)}.  The values are the antr seat's animations[7], [8], the first
         weapon class' animations[0], [2], [3], [4] and [9] (units/units.h _unit_seat_animation_*); every one is a DCN2 index of the SAME biped graph
         key 0x80000000 | antr, whose clips the graph already carries (the seat clips are no new clip data, only an index).
         9c P2: then count x 72 extension rows, in the same order (a v1 reader that ignores the ext word reads the 48 B rows as before):
         {armed_idle s16, aim s16 (DCN2 indices, -1 none), flags u16 (bit 0: the seat has an armed weapon class), type_count u8, pad u8,
         x0 x1 y0 y1 f32 (radians), types[12][4]}.  The armed class is the LAST weapon class of the seat with a non-empty weapon type label
         (units.c:8192 unit_set_or_test_seat_and_weapon_label walks every class and, with change_flag, the last match sets the animation); its
         animations[0] (idle) and [25] (_unit_weapon_class_animation_aiming_still: units.c:10098 the idle state's aiming screen) and its aiming screen
         bounds (units.c:11586-11596: x0 = -(negative yaw frames * delta) = -(right frame count * right yaw per frame), x1 = left, y0 = -down, y1 = up).
         #4: ext word bit 15 (0x8000) set: then count x 16 sound rows {enter_snd u32, exit_snd u32 (the `snd!` tag index, 0xFFFFFFFF none), enter_frame s16,
         exit_frame s16, 4 pad}: the antr animation's `sound` reference and `sound frame index` of the seat's enter / exit clip (units.c
         unit_animation_update plays it with object_impulse_sound_new at that frame).
         types = the lower case weapon type labels of every armed class of the seat (the weapon tag `label` a unit can use there: unit_can_use_weapon,
         units.c:2399; a seat with only the unarmed '' type has none, so a unit seated there puts its weapon away).
Compressed animations (the cinematic graphs) are skipped.
Machine graphs (every `scnr` machine palette entry with a model and an animation graph: doors, platforms, lights, cryotubes): a
door's antr has no node list of its own, OpenCE poses the model's own nodes (devices.c device_preprocess_node_orientations: the
model's default node orientations, then the position/power overlay), so for an empty antr node list the graph nodes are the model's
(anim_lib.load_antr model_nodes) and the DCAR map is the identity.  A clip is baked only when its node count equals the graph's;
the report lists dropped clips and whether each baked clip starts at the identity (an overlay's frame 0 is "closed"; the DCN2 bake
keeps per-frame data only for nodes that change, so a constant non-identity offset would be lost).  DCN2 layout unchanged.
"""
import json
import math
import struct
import sys
from pathlib import Path

import numpy as np

sys.path.insert(0, str(Path(__file__).resolve().parent))
import anim_lib as al  # noqa: E402
import halotags as ht  # noqa: E402
from convert_collision import read_pak  # noqa: E402

GRAPH_KEY, ARMS_KEY, STANCE_KEY, DEVICE_KEY = 0x80000000, 0x40000000, 0xC0000000, 0x20000000
# The four keys above use the top three bits 100 / 010 / 110 / 001, DAMAGE_KEY 101, FIRE_KEY 111 and MOUTH_KEY 011.  A key must stay >= 0x20000000, the lower bound of
# the rows custom_models.apply keeps (it drops rows k in [first custom tag, 0x20000000): the rig records, plain tag indices), and
# every reader looks anim keys up exactly (tests/test_fp_rigs.py picks the hands maps by "top bits 01 and bit 29 clear", which 101
# does not match).  tests/test_anim_damage.py pins both.
DAMAGE_KEY = 0xA0000000
# DCVS shares the DCDV prefix: a tag index is either a machine's graph or a vehicle's / biped's, never both (add() raises on a duplicate key),
# and every reader looks a key up exactly and checks the magic.  tests/test_export_vehicles.py pins it.
VEHICLE_KEY = DEVICE_KEY
# DCFA: 111 (011 went to DCMA below, which a hands-map predicate must exclude); same >= 0x20000000 rule.
FIRE_KEY = 0xE0000000
# DCMC: 001 with bit 28 set (>= 0x20000000, so custom_models keeps it; export_vehicles.py tells DCVS from it by the magic; tests/test_anim_melee.py
# pins that no antr tag index reaches bit 28).  Written only for MELEE_MAPS / --melee: a10's anims.pak stays byte-identical.
MELEE_KEY = 0x30000000
CUSTOM_KEY = 0x90000000   # 'DCN2' of scripted custom animation clips (hs custom_animation), appended to the base graph's clips at load (src/level.c custom_clips_merge)
# Every map but a10 (whose package and anims.pak are frozen): a30 (elites, jackals), a50 (elites, hunters), b30 (elites, hunters) and b40 (elites, hunters) carry
# the sword and hunter clips; c10, c20, c40, d20 and d40 the flood forms' (the floodcombat elite's 51 / 37 frame chain, the floodcombat_human, the carrier and
# the infection form).  An Alpha map's row is a few hundred bytes of index over clips the graph bakes anyway, unused until the map gets a campaign module.
MELEE_MAPS = frozenset({"a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"})
MELEE_SLOT = 39   # units/units.h _unit_weapon_class_animation_melee_attack (idle is 0; the list in units.h counts to it)
MELEE_HEAD = struct.Struct("<4sHH")     # 8 bytes
MELEE_ROW = struct.Struct("<16shH")     # 20 bytes
MELEE_CHAIN = struct.Struct("<hhfHH")   # 12 bytes
# DCMA: 011, the last free prefix (>= 0x20000000; bit 29 is set, so test_fp_rigs's hands-map predicate 'top bits 01 and bit 29 clear' skips it).
WORLD_RELATIVE_BIT = 1          # antr animation flags (OpenCE models/model_animation_definitions.h:34 _animation_world_relative_bit)
WORLD_RELATIVE_SPARE = 0x4000   # #288: the DCN2 entry's spare word bit for it (src/anim.c anim_world_relative); MP keys stay below (key + 1 <= 256, 0x8000 | throw index + 1)
MOUTH_KEY = 0x60000000
# DCAI: 0111, the 011 prefix of MOUTH_KEY with bit 28 set as MELEE_KEY does 001 (>= 0x20000000; bit 29 is set, so the hands-map predicate skips it; no antr tag index reaches bit 28).
# Written only for FIREFIGHT_BODY_MAPS: every other map's anims.pak stays byte-identical.
AIM_KEY = 0x70000000
AIM_HEAD = struct.Struct("<4sHH")        # 'DCAI', version u16 (1), count u16
AIM_ROW = struct.Struct("<h2x4B4f")      # 24 B: idle clip s16 (the class' idle, DCN2 index), 2 pad, yaw_neg yaw_pos pitch_neg pitch_pos frame counts u8, the four deltas f32 (radians per frame)
SEAT_CLASS_AIMING_MOVING = 26            # units/units.h _unit_weapon_class_animation_aiming_moving
STANCE_IDLE, STANCE_MOVE, STANCE_AIRBORNE = 0, 8, 16   # weapon class animation slots: idle, move-front, airborne (units/units.h unit weapon animations; units.c:10646 state airborne -> slot 16)
DAMAGE_TYPES, DAMAGE_DIRECTIONS, DAMAGE_PARTS = 4, 4, 11   # models/model_animations.c; the table is 176 shorts
DAMAGE_TABLE = DAMAGE_TYPES * DAMAGE_DIRECTIONS * DAMAGE_PARTS
SEAT_AIRBORNE_DEAD, SEAT_LANDING_DEAD = 0, 1   # units/units.h _unit_seat_animation_*
INFO_FLOATS = {0: 0, 1: 2, 2: 3, 3: 4}   # frame_info_type -> floats per frame (dx dy [dyaw] / dx dy dz dyaw)
DIVE_SLOTS = (4, 5, 6, 7, 30, 31)   # units/units.h _unit_weapon_class_animation_diving_front / back / left / right, evade_left / right (units.c:8578-8594 impulses 8, 9, 10, 11, 6, 7)
DAMAGE_HEAD = struct.Struct("<4sHHhhHHIIII")   # 32 bytes
DAMAGE_CLIP = struct.Struct("<fhhBBHI")        # 16 bytes
DAMAGE_VARIANT = struct.Struct("<IfffHHI")     # 24 bytes
DAMAGE_MOVE = struct.Struct("<hH")             # 4 bytes: DCN2 clip, milli-wu a second (F-AI-SPEED step 2)
DAMAGE_MOVE_TAIL = struct.Struct("<HH")        # row count, 'MV'
DAMAGE_MOVE_MAGIC, DAMAGE_FLAG_MOVES = 0x564D, 2
MOVE_SUFFIXES = ("move-front", "move-back", "move-left", "move-right")   # units/units.h _unit_weapon_class_animation_move_* (the clip names of every seat / class)
# OpenCE units.c unit_animation_start_overlay_action: overlay_action 1..6 (units.c:721 _unit_weapon_overlay_primary_recoil, secondary_recoil,
# primary_charged, secondary_charged, primary_chamber, secondary_chamber) -> the weapon type animation slot (weapon_type_animation_list:
# 0 reload-1, 1 reload-2, 2 chamber-1, 3 chamber-2, 4 fire-1, 5 fire-2, 6 charged-1, 7 charged-2, 8 melee, 9 overheat)
OVERLAY_SLOTS = (4, 5, 6, 7, 2, 3)
FIRE_HEAD = struct.Struct("<4sHH")   # 8 bytes
FIRE_ROW = struct.Struct("<16s6h")   # 28 bytes
FIRE_CHAIN = struct.Struct("<hhf")   # 8 bytes
SLOTS = 28
VEHICLE_HEAD = struct.Struct("<4sHHhhHHHHf")   # 24 bytes (DCVS kind 0)
VEHICLE_SUSPENSION = struct.Struct("<hh")      # 4 bytes
RIDER_HEAD = struct.Struct("<4sHHHH")          # 12 bytes (DCVS kind 1)
RIDER_ROW = struct.Struct("<32s7hH")           # 48 bytes
RIDER_EXT = struct.Struct("<hhHBB4f48s")       # 72 bytes (9c P2): armed idle, aim, flags, type count, pad, aiming screen x0 x1 y0 y1, 12 weapon type labels of 4 (the cyborg W-passenger has 11)
RIDER_TYPES_MAX, RIDER_TYPE_LEN = 12, 4
RIDER_SOUND = struct.Struct("<IIhh4x")         # 16 bytes (#4 Pelican troop sounds): enter sound tag u32, exit sound tag u32, enter frame s16, exit frame s16, pad
RIDER_SOUND_FLAG, RIDER_NO_SOUND = 0x8000, 0xFFFFFFFF   # the ext word's bit 15: a count x 16 sound trailer follows the ext rows
SEAT_CLASS_IDLE, SEAT_CLASS_AIMING_STILL = 0, 25   # units/units.h _unit_weapon_class_animation_idle / _aiming_still
DCVS_VERSION = 1
VEHICLE_ANIMATION_STEERING, VEHICLE_ANIMATION_GROUND_SPEED = 0, 5   # models/model_animation_definitions.c vehicle_animation_list_entries
SUSPENSION_MAX = 8                                                  # units/vehicles.c: only the first 8 suspensions move
SEAT_ENTER, SEAT_EXIT, SEAT_ACC_FB, SEAT_ACC_LR, SEAT_ACC_UD, SEAT_LOOK = 7, 8, 2, 3, 4, 9   # units/units.h _unit_seat_animation_*
SEAT_OPENING, SEAT_CLOSING = 27, 28   # units/units.h _unit_seat_animation_opening / _closing: what unit_open / unit_close play (units.c :10656-:10661)
ARMS = "characters\\cyborg\\fp\\fp"   # the first-person hands, over every weapon's graph
# every player weapon kind (export_weapons.py ORDER); a map without one has no such weap tag, so the `t.path in WEAPONS` filter skips it
WEAPONS = ("weapons\\pistol\\pistol", "weapons\\assault rifle\\assault rifle", "weapons\\plasma pistol\\plasma pistol",
           "weapons\\plasma rifle\\plasma rifle", "weapons\\sniper rifle\\sniper rifle", "weapons\\shotgun\\shotgun",
           "weapons\\rocket launcher\\rocket launcher", "weapons\\needler\\needler",
           "weapons\\flamethrower\\flamethrower", "weapons\\plasma_cannon\\plasma_cannon")
BIPEDS = ("characters\\grunt\\grunt", "characters\\elite\\elite", "characters\\marine\\marine")   # spawned by encounters, not placed
PLAYER_BIPEDS = ("characters\\cyborg\\cyborg",)   # the player's body: its graph is baked for the death clips even when another biped owns its model


def q16(q):
    return np.clip(np.round(np.asarray(q, np.float32) * 32767.0), -32767, 32767).astype("<i2")


def slots_of(blob):
    """first person weapon animations: slot -> animation index"""
    out = [-1] * SLOTS
    count, off, _ = struct.unpack_from("<III", blob, al.RF["first person weapons"][0])
    if count:
        n, o, _ = struct.unpack_from("<III", blob, off + 16)   # element: 16 pad bytes, then the animations reflexive
        for i in range(min(n, SLOTS)):
            out[i] = struct.unpack_from("<h", blob, o + 2 * i)[0]
    return out


def bake_graph(blob, model_nodes=None, tag_flags=False, tag_flag_clips=(), keep=None):
    """antr blob -> ('DCN2' bytes, animation count, node names).  tag_flags: a vehicle graph, its overlay clips keep exactly the tag's animated nodes.
    tag_flag_clips: antr animation indices of single overlay clips that keep the tag's flags (the biped mouth, see bake_values).
    keep: antr animation indices to bake, None every clip (the player's body graph, body_keep)."""
    nodes, anims = al.load_antr(blob, model_nodes=model_nodes)
    return bake_values(nodes, anims, slots_of(blob), overlay_offsets=model_nodes is not None and not tag_flags, tag_flags=tag_flags,
                       tag_flag_clips=tag_flag_clips, keep=keep)


def bake_values(nodes, anims, source_slots=None, overlay_offsets=False, tag_flags=False, tag_flag_clips=(), keep=None):
    """Bake already decoded clips, including offline cinematic retargeting.

    overlay_offsets (machine graphs only): an overlay clip adds its values to the node's orientation, so a node whose value is
    constant but not the identity must still be kept (the usual rule keeps only nodes that change between frames).
    tag_flags (vehicle graphs): an overlay clip keeps exactly the nodes the antr flags as animated.  OpenCE overlay_animation_apply reads frame data
    for flagged nodes only and never the default data, but a vehicle clip's default data is the node's whole rest pose (not the identity), so
    overlay_offsets would turn every node into an offset equal to its own bind pose: children flung out to twice their distance (the Warthog's
    wheels and turret drawn away from the body).
    tag_flag_clips (biped graphs): antr animation indices of overlay clips that get the tag_flags rule alone.  The `stand` seat's mouth clip
    (stand talk, OpenCE units.c:11471-11489 overlay_animation_apply_scaled at frame 0) has ONE frame, so the change-between-frames rule
    above sees no animated node in it and the bake was an empty overlay: no mouth ever moved.  Only that clip: the other biped overlays
    (aim-still, look, ping, fire) keep the rule they were tuned and booted with.
    keep: antr animation indices to bake (None: every usable clip).  A clip's `next` must be kept with it (body_keep closes the set), a dropped one reads -1."""
    nn = len(nodes)
    parents = [(-1 if p == i or p < 0 else p) for i, (_, p) in enumerate(nodes)]
    assert all(p < i for i, p in enumerate(parents)), "graph nodes are not parent-first"
    usable = [a for i, a in enumerate(anims) if a.data is not None and a.frames > 0 and (keep is None or i in keep)]
    new_index = {anims.index(a): i for i, a in enumerate(usable)}
    old_of = {id(a): i for i, a in enumerate(anims)}   # clip -> its antr animation index (tag_flag_clips)
    slots = [new_index.get(i, -1) if i >= 0 else -1 for i in (source_slots or [-1] * SLOTS)]
    table_off = 64 + ((nn * 2 + 3) & ~3)
    base = table_off + 48 * len(usable)
    table, data = [], bytearray()
    for a in usable:
        while (base + len(data)) % 4:
            data.append(0)
        off = base + len(data)
        flags = bytearray(-(-nn // 4) * 4)
        defaults = bytearray()
        from_tag = (tag_flags or old_of[id(a)] in tag_flag_clips) and a.type == 1
        for n in range(nn):
            if np.ptp(a.rot[:, n], axis=0).max() > 1e-4:
                flags[n] |= 1
            if np.ptp(a.pos[:, n], axis=0).max() > 1e-5:
                flags[n] |= 2
            if from_tag:
                flags[n] = (1 if a.rot_flags[n] else 0) | (2 if a.pos_flags[n] else 0)
            if overlay_offsets and a.type == 1:
                # A constant rotation is an offset only when the tag flags the node's rotation (overlay_animation_apply_scaled: TEST_FLAG(rotation_flags)). The
                # a30 torpedo_bridge clip flags no rotation at all and carries (0, 0, -1, 0) as unused default data on its west nodes: applied, it turned the
                # west half of the bridge round (its bind pose already carries that 180 degrees).
                rot_tag_flags = getattr(a, "rot_flags", None)
                if np.abs(np.abs(a.rot[:, n, 3]) - 1.0).max() > 1e-4 and (rot_tag_flags is None or rot_tag_flags[n]):
                    flags[n] |= 1
                # The same for a translation: overlay_animation_apply_scaled adds it only when the tag flags the node's translation. a10's `shield charge`
                # gizmo flags none and carries its rest offset (0.464, 0, 0.95) as unused default data: applied, the tester's arm was lifted away from
                # the machine (the tutorial's shield tester rose above the Chief and was not seen where it belongs).
                pos_tag_flags = getattr(a, "pos_flags", None)
                if np.abs(a.pos[:, n]).max() > 1e-5 and (pos_tag_flags is None or pos_tag_flags[n]):
                    flags[n] |= 2
            defaults += q16(a.rot[0, n]).tobytes() + np.asarray(a.pos[0, n], "<f4").tobytes()
        data += flags + defaults
        for f in range(a.frames):
            for n in range(nn):
                if flags[n] & 1:
                    data += q16(a.rot[f, n]).tobytes()
                if flags[n] & 2:
                    data += np.asarray(a.pos[f, n], "<f4").tobytes()
        table.append(struct.pack("<32sHHhHIBBH", a.name.encode("latin-1")[:31], a.frames, a.loop, new_index.get(a.next, -1), a.type, off,
                                 getattr(a, "left_foot", 0) & 255, getattr(a, "right_foot", 0) & 255,   # clips without foot frames: 0 0
                                 WORLD_RELATIVE_SPARE if getattr(a, "flags", 0) >> WORLD_RELATIVE_BIT & 1 else 0))   # #288: d20 flood_captain, c20 index platform idles
    head = b"DCN2" + struct.pack("<HH", nn, len(usable)) + struct.pack("<28h", *slots)
    head += struct.pack("<%dh" % nn, *parents) + b"\0" * (table_off - 64 - nn * 2)
    return head + b"".join(table) + bytes(data), len(usable), [n for n, _ in nodes]


def usable_index(anims, keep=None):
    """antr animation index -> DCN2 animation index (bake_values keeps only the clips with data, in order; `keep` narrows it the way bake_values does)."""
    usable = [i for i, a in enumerate(anims) if a.data is not None and a.frames > 0 and (keep is None or i in keep)]
    return {old: new for new, old in enumerate(usable)}


def bake_aim(antr, index):
    """antr node (units -> `stand` and `crouch` seats -> weapon classes) + usable_index -> 'DCAI' blob + rows [(seat, class label, idle, still, moving)].

    OpenCE units.c unit_preprocess_node_orientations (:11481-11556): an armed biped's idle / move pose gets the AIMING SCREEN on top (aiming_screen_apply, models/model_animations.c:1756):
    the weapon class' aiming_still (idle states) or aiming_moving (move states) overlay (class animation slots 25 / 26, units.c:10819-10847), a grid of (negative + positive yaw frames + 1) x
    (negative + positive pitch frames + 1) frames blended at the aiming vector relative to the body, with the class' animation_aiming_screen_bounds (model_animation_definitions.h:115: the
    frame counts and the radians per frame; negative = right yaw / down pitch).  The runtime finds the CLIPS by name from the class idle (anim_find_related "aim-still" / "aim-move": they may
    live in ffbody.bin, appended after this table was made), so a row is just the class' idle clip and its bounds.  A class with no idle in `index`, or with no aiming clip at all, has no row."""
    rows = []
    blob = b""
    for seat in antr["units"]:
        label = (seat["label"] or "").lower()
        if label not in ("stand", "crouch"):
            continue
        for ci, cls in enumerate(seat["weapons"]):
            slots = [x["animation"] for x in cls["animations"]]
            get = lambda k: slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1
            idle, still, moving = get(SEAT_CLASS_IDLE), get(SEAT_CLASS_AIMING_STILL), get(SEAT_CLASS_AIMING_MOVING)
            if idle < 0 or idle not in index or (still < 0 and moving < 0):
                continue
            counts = [int(cls["right frame count"]), int(cls["left frame count"]), int(cls["down pitch frame count"]), int(cls["up pitch frame count"])]
            if max(counts) > 255 or min(counts) < 0:
                continue
            deltas = [float(cls["right yaw per frame"]), float(cls["left yaw per frame"]), float(cls["down pitch per frame"]), float(cls["up pitch per frame"])]
            blob += AIM_ROW.pack(index[idle], *counts, *deltas)
            rows.append((label, ci, index[idle], still, moving))
    return AIM_HEAD.pack(b"DCAI", 1, len(rows)) + blob, rows


DCWC_THROW = 2   # DCWC pad word: 24 B rows (idle, move, airborne, throw-grenade)
THROW_SUFFIX = " throw-grenade"


def throw_of(antr, slots, index):
    """The weapon class's throw-grenade clip (OpenCE units.c:3496, the class slot whose clip the
    unit plays in _unit_state_throw_grenade), found by its name among the class's slots; -1 none."""
    for s in slots:
        if s is None or s < 0:
            continue
        name = antr["animations"][s]["name"] or ""
        if name.lower().endswith(THROW_SUFFIX):
            return index.get(s, -1)
    return -1


def bake_stances(antr, index, airborne=False):
    """antr node (units -> stand seat -> weapon classes) + usable_index -> 'DCWC' blob, rows {label: (idle, move)}; airborne=True: rows {label: (idle, move, airborne)}
    and the header's pad word is 1 (22 B rows)."""
    rows = {}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            slots = [x["animation"] for x in cls["animations"]]
            pick = lambda k: index.get(slots[k], -1) if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1
            for wt in cls["weapon types"]:
                label = (wt["label"] or "").lower()
                if len(label) >= 16:
                    raise ValueError(f"weapon type label too long: {label!r}")
                extra = (pick(STANCE_AIRBORNE), throw_of(antr, slots, index)) if airborne else ()
                rows[label] = (pick(STANCE_IDLE), pick(STANCE_MOVE)) + extra
    blob = b"DCWC" + struct.pack("<HH", len(rows), DCWC_THROW if airborne else 0)
    for label, clips in rows.items():
        blob += label.encode("latin-1").ljust(16, b"\0") + struct.pack("<%dh" % len(clips), *clips)
    return blob, rows


MOUTH_SLOT = 10   # OpenCE units.h _unit_seat_animation_mouth_aperture
EMOTION_SLOT = 11   # units.h _unit_seat_animation_emotions: an overlay clip whose FRAME is the emotion (units.c:11437-11467 unit_preprocess_node_orientations; hs unit_set_emotion)


def mouth_source_clip(antr):
    """antr node -> the antr animation index of the `stand` seat's mouth-aperture overlay (units.h _unit_seat_animation_mouth_aperture), -1 none."""
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        slots = [x["animation"] for x in seat["animations"]]
        old = slots[MOUTH_SLOT] if len(slots) > MOUTH_SLOT and slots[MOUTH_SLOT] is not None else -1
        return old if old >= 0 else -1
    return -1


def emotion_source_clip(antr):
    """antr node -> the antr animation index of the `stand` seat's emotion overlay (units.h _unit_seat_animation_emotions), -1 none (only Cortana's and the captain's graphs have one)."""
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        slots = [x["animation"] for x in seat["animations"]]
        old = slots[EMOTION_SLOT] if len(slots) > EMOTION_SLOT and slots[EMOTION_SLOT] is not None else -1
        return old if old >= 0 else -1
    return -1


def bake_mouth(antr, index, emotion=False):
    """OpenCE units.h _unit_seat_animation_mouth_aperture, stand seat -> 'DCMA' | int16 DCN2 clip (-1 none) | u16 the emotion overlay's DCN2 clip + 1 (0 none; written only with
    `emotion`, i.e. for every map: a10 too since 2026-11-05, the default trimmed bake; only a `--no-a10-trim` a10 keeps the word 0)."""
    old = mouth_source_clip(antr)
    emo = emotion_source_clip(antr) if emotion else -1
    return b"DCMA" + struct.pack("<hH", index.get(old, -1) if old >= 0 else -1, index.get(emo, -1) + 1 if emo >= 0 and index.get(emo, -1) >= 0 else 0)


def fire_labels(antr):
    """antr node (units -> stand seat -> weapon classes -> weapon types) -> {weapon type label (lower case): the antr animation index of
    each OVERLAY_SLOTS slot, -1 none}.  Resolved as units.c:8192 unit_set_or_test_seat_and_weapon_label does (its change_flag branch stores
    the indices): every seat labelled `stand` (case-insensitive), every weapon class, the FIRST weapon type of a class whose label matches
    (the type loop breaks), a later class with the same label replaces an earlier one."""
    rows = {}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            first = {}
            for wt in cls["weapon types"]:
                label = (wt["label"] or "").lower()
                if len(label) >= 16:
                    raise ValueError(f"weapon type label too long: {label!r}")
                if label in first:
                    continue
                slots = [x["animation"] for x in wt["animations"]]
                first[label] = [slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1 for k in OVERLAY_SLOTS]
            rows.update(first)
    return rows


def bake_fire(antr, anims, fields, index):
    """'DCFA' blob.  antr: the antr node; anims: anim_lib.load_antr clips; fields: clip_fields; index: usable_index.  -> (blob, report).
    A clip that is not baked (no data) is -1, and a chain is cut where its next is not baked; both are reported."""
    n = len(anims)
    baked = lambda i: index.get(i, -1) if i is not None and 0 <= i < n else -1   # noqa: E731
    labels = fire_labels(antr)
    used, order = set(), []
    for heads in labels.values():
        for head in heads:
            c = head
            while c is not None and 0 <= c < n and c not in used:   # the permutation chain, once each (a loop ends here, as the port's guard)
                used.add(c)
                order.append(c)
                if c not in index:
                    break   # a clip without data ends the chain: its own next is not reachable at run time
                c = anims[c].next
    dropped = sorted({anims[c].name for c in used if c not in index})
    not_overlay = sorted({anims[c].name for c in used if c in index and anims[c].type != 1})   # overlay_animation_apply ignores a non-overlay clip
    chains = sorted((index[c], baked(anims[c].next), fields[c][0]) for c in order if c in index)
    rows = {label: [baked(h) for h in heads] for label, heads in labels.items()}
    blob = FIRE_HEAD.pack(b"DCFA", len(rows), len(chains))
    for label, clips in rows.items():
        blob += FIRE_ROW.pack(label.encode("latin-1"), *clips)
    for clip, nxt, weight in chains:
        blob += FIRE_CHAIN.pack(clip, nxt, weight)
    report = {"labels": {label or "unarmed": clips for label, clips in rows.items()}, "chains": len(chains),
              "with_clips": sum(1 for c in rows.values() if any(x >= 0 for x in c)), "dropped": dropped, "not_overlay": not_overlay,
              "bytes": len(blob)}
    return blob, report


def read_fire(blob):
    """'DCFA' blob -> dict(labels {label: [6 clips]}, chains {clip: (next, weight)}).  The Python mirror of src/anim.c anim_fire_find / anim_fire_pick."""
    magic, count, chain_count = FIRE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCFA", magic
    labels = {}
    for i in range(count):
        label, *clips = FIRE_ROW.unpack_from(blob, FIRE_HEAD.size + FIRE_ROW.size * i)
        labels[label.rstrip(b"\0").decode("latin-1")] = clips
    at = FIRE_HEAD.size + FIRE_ROW.size * count
    chains = {}
    for i in range(chain_count):
        clip, nxt, weight = FIRE_CHAIN.unpack_from(blob, at + FIRE_CHAIN.size * i)
        chains[clip] = (nxt, weight)
    return {"labels": labels, "chains": chains}


def melee_labels(antr):
    """antr node (units -> stand seat -> weapon classes -> weapon types) -> {weapon type label (lower case): the antr animation index of the class's
    melee attack animation (weapon class animation slot MELEE_SLOT), -1 none}.  The label resolution is fire_labels' (units.c:8192): the FIRST type of
    a class whose label matches, a later class with the same label replaces an earlier one.  Unlike the fire clips this slot belongs to the class,
    not to the weapon type (unit_animation_set_state reads weapon_class->animations)."""
    rows = {}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            slots = [x["animation"] for x in cls["animations"]]
            clip = slots[MELEE_SLOT] if MELEE_SLOT < len(slots) and slots[MELEE_SLOT] is not None and slots[MELEE_SLOT] >= 0 else -1
            first = set()
            for wt in cls["weapon types"]:
                label = (wt["label"] or "").lower()
                if len(label) >= 16:
                    raise ValueError(f"weapon type label too long: {label!r}")
                if label not in first:
                    first.add(label)
                    rows[label] = clip
    return rows


def clip_keys(blob):
    """antr blob -> the `key frame index` of every antr animation (the tick the unit's key frame event fires, units.c:10373)"""
    count, offset, _ = struct.unpack_from("<III", blob, al.RF["animations"][0])
    return [struct.unpack_from("<h", blob, offset + al.ANIM_SIZE * k + al.AF["key frame index"][0])[0] for k in range(count)]


def bake_melee(antr, anims, fields, keys, index):
    """'DCMC' blob.  antr: the antr node; anims: anim_lib.load_antr clips; fields: clip_fields; keys: clip_keys; index: usable_index.  -> (blob, report).
    A clip that is not baked (no data) is -1 and a chain is cut where its next is not baked, as bake_fire does; both are reported."""
    n = len(anims)
    baked = lambda i: index.get(i, -1) if i is not None and 0 <= i < n else -1   # noqa: E731
    labels = melee_labels(antr)
    used, order = set(), []
    for head in labels.values():
        c = head
        while c is not None and 0 <= c < n and c not in used:   # the permutation chain, once each (a loop ends here, as the port's guard)
            used.add(c)
            order.append(c)
            if c not in index:
                break
            c = anims[c].next
    dropped = sorted({anims[c].name for c in used if c not in index})
    chains = sorted((index[c], baked(anims[c].next), fields[c][0], max(0, keys[c]) & 0xFFFF, anims[c].frames, anims[c].name) for c in order if c in index)
    rows = {label: baked(head) for label, head in labels.items()}
    blob = MELEE_HEAD.pack(b"DCMC", len(rows), len(chains))
    for label, clip in rows.items():
        blob += MELEE_ROW.pack(label.encode("latin-1"), clip, 0)
    for clip, nxt, weight, key, _, _ in chains:
        blob += MELEE_CHAIN.pack(clip, nxt, weight, key, 0)
    report = {"labels": {label or "unarmed": clip for label, clip in rows.items()}, "with_clips": sum(1 for c in rows.values() if c >= 0),
              "chains": [{"clip": clip, "name": name, "next": nxt, "weight": weight, "key_frame": key, "frames": frames}
                         for clip, nxt, weight, key, frames, name in chains],
              "dropped": dropped, "bytes": len(blob)}
    return blob, report


def read_melee(blob):
    """'DCMC' blob -> dict(labels {label: attack clip}, chains {clip: (next, weight, key_frame)}).  The Python mirror of src/anim.c anim_melee_find."""
    magic, count, chain_count = MELEE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCMC", magic
    labels = {}
    for i in range(count):
        label, clip, _ = MELEE_ROW.unpack_from(blob, MELEE_HEAD.size + MELEE_ROW.size * i)
        labels[label.rstrip(b"\0").decode("latin-1")] = clip
    at = MELEE_HEAD.size + MELEE_ROW.size * count
    chains = {}
    for i in range(chain_count):
        clip, nxt, weight, key, _ = MELEE_CHAIN.unpack_from(blob, at + MELEE_CHAIN.size * i)
        chains[clip] = (nxt, weight, key)
    return {"labels": labels, "chains": chains}


def bake_devices(position, power, index):
    """'DCDV' blob from antr animation indices (-1 none) and usable_index."""
    pick = lambda a: index.get(a, -1) if a >= 0 else -1  # noqa: E731
    return b"DCDV" + struct.pack("<hh", pick(position), pick(power))


def device_report(anims, index):
    """per clip: frames, baked or not, and whether frame 0 is the identity on every node (rotation +-(0,0,0,1), translation 0)"""
    rows = []
    for i, a in enumerate(anims):
        row = {"name": a.name, "type": a.type, "frames": a.frames, "baked": i in index}
        if a.data is not None and a.frames > 0:
            q = np.asarray(a.rot[0])
            row["frame0_identity"] = bool(np.all(np.abs(np.abs(q[:, 3]) - 1.0) < 1e-3) and np.abs(q[:, :3]).max() < 1e-3
                                          and np.abs(a.pos[0]).max() < 1e-5)
        rows.append(row)
    return rows


def clip_fields(blob):
    """antr blob -> [(runtime_normalized_weight, runtime_parent_animation_index)] per antr animation (-1 none): the cache fields
    anim_lib.load_antr does not read ('relative weight' and 'main animation index', models/model_animation_definitions.h)."""
    count, offset, _ = struct.unpack_from("<III", blob, al.RF["animations"][0])
    rows = []
    for k in range(count):
        b = offset + al.ANIM_SIZE * k
        rows.append((struct.unpack_from("<f", blob, b + al.AF["relative weight"][0])[0],
                     struct.unpack_from("<h", blob, b + al.AF["main animation index"][0])[0]))
    return rows


def _flag(struct_name, label):
    return 1 << ht.schema().defs[struct_name]["fields"].index(label)


def damage_variant(tag_index, node):
    """bipd tag (halotags node, or any mapping with its field names) -> one DCDA variant row as a dict.  The ping thresholds are
    fractions of the biped's vitality (units.c unit_ping_animation); the interrupt ticks are the cache's own runtime fields
    (0.3 s = 9, 0.4 s = 12, ... so seconds x 30)."""
    unit_flags, biped_flags = node["unit flags"], node["biped flags"]
    flags = ((1 if unit_flags & _flag("UnitFlags", "resists pings") else 0)
             | (2 if unit_flags & _flag("UnitFlags", "don't reface during pings") else 0)
             | (4 if biped_flags & _flag("BipedFlags", "has no dying airborne") else 0))
    return {"tag": tag_index, "soft_ping": node["soft ping threshold"], "hard_ping": node["hard ping threshold"],
            "hard_death": node["hard death threshold"],
            "soft_ticks": node["soft ping interrupt ticks"], "hard_ticks": node["hard ping interrupt ticks"], "flags": flags}


def dive_heads(antr, labels):
    """The `stand` seat's dive and evade clips (DIVE_SLOTS) of the weapon classes whose weapon types name one of `labels` ('' = unarmed is always in), as antr animation indices.
    OpenCE: actions.c:3495 actor_action_try_to_dive picks among them (global_dive_animation_table :673) and units.c:8719 unit_test_animation_impulse asks the unit's own weapon class;
    biped_update_moving applies their frame info.  The port (F-PARITY-EVADE step 2) finds them by name from the weapon class' idle (anim_find_related) and moves the unit by the DCDA frame info."""
    out = []
    want = set(labels) | {""}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() != "stand":
            continue
        for cls in seat["weapons"]:
            if not ({(wt["label"] or "").lower() for wt in cls["weapon types"]} & want):
                continue
            slots = [x["animation"] for x in cls["animations"]]
            out += [slots[k] for k in DIVE_SLOTS if k < len(slots) and slots[k] is not None and slots[k] >= 0]
    return out


def move_speed(a):
    """The root motion speed of one clip in wu a second: |dx, dy| of its frame info summed, x 30 / frames (bipeds.c:3633-3702: the playing clip's dx / dy per tick
    are the unit's velocity), or None when the clip has no frame info that fits it."""
    floats = INFO_FLOATS.get(a.info_type)
    if not floats or not a.frames or len(a.info) != a.frames * floats * 4:
        return None
    v = struct.unpack("<%df" % (a.frames * floats), bytes(a.info))
    return sum(math.hypot(v[k * floats], v[k * floats + 1]) for k in range(a.frames)) * 30.0 / a.frames


def move_rows(anims, index):
    """(DCN2 clip, milli-wu a second) of every baked move clip with horizontal root motion, ascending clip (the DCDA moves trailer)."""
    rows = []
    for old, new in index.items():
        if 0 <= old < len(anims) and anims[old].name.lower().endswith(MOVE_SUFFIXES):
            s = move_speed(anims[old])
            if s is not None and round(s * 1000.0) >= 1:
                rows.append((new, min(65535, int(round(s * 1000.0)))))
    return sorted(rows)


def bake_damage(table, seat, anims, fields, index, variants, dive=(), moves=False):
    """'DCDA' blob.  table: the antr `unit damage` animation indices (-1 none); seat: the `stand` seat's (airborne-dead,
    landing-dead) antr animation indices; anims: anim_lib.load_antr clips; fields: clip_fields; index: usable_index;
    variants: damage_variant rows; dive: dive_heads() of an AI actor's graph (their frame info is baked too: root motion of the dive, DCDA clip flag `used`);
    moves: an AI actor's graph: the move clips' root motion speeds end the blob (flag bit 1, F-AI-SPEED step 2).  -> (blob, report)"""
    n = len(anims)
    baked = lambda i: index.get(i, -1) if i is not None and 0 <= i < n else -1   # noqa: E731
    used, dropped = set(), []
    for head in [x for x in list(table) + list(seat) + list(dive) if x is not None and 0 <= x < n]:
        c = head
        while c is not None and 0 <= c < n and c not in used:   # the permutation chain, once each (the port guards a loop the same way)
            used.add(c)
            c = anims[c].next
    for old in sorted(used):
        if old not in index:
            dropped.append(anims[old].name)
    order = sorted(index, key=index.get)   # antr indices in DCN2 order
    clips, info, info_types, bad_info = bytearray(), bytearray(), {}, []
    clips_off = DAMAGE_HEAD.size + ((DAMAGE_TABLE * 2 + 3) & ~3)
    variants_off = clips_off + DAMAGE_CLIP.size * len(order)
    info_off = variants_off + DAMAGE_VARIANT.size * len(variants)
    for old in order:
        a = anims[old]
        kind, off, frames, flags = 0, 0, 0, 1 if old in used else 0
        if old in used and a.info_type:
            floats = INFO_FLOATS.get(a.info_type)
            if floats and len(a.info) == a.frames * floats * 4:
                kind, frames, off = a.info_type, a.frames, info_off + len(info)
                info += bytes(a.info)
            else:
                bad_info.append(a.name)   # an authored frame_info that does not fit its clip: no root motion rather than a guess
        if old in used:
            info_types[kind] = info_types.get(kind, 0) + 1
        weight, main = fields[old]
        clips += DAMAGE_CLIP.pack(weight, baked(a.next), baked(main), kind, flags, frames, off)
    ids = [baked(table[i]) if i < len(table) else -1 for i in range(DAMAGE_TABLE)]
    rows = sorted(variants, key=lambda v: v["tag"])
    packed = [DAMAGE_VARIANT.pack(v["tag"], v["soft_ping"], v["hard_ping"], v["hard_death"], v["soft_ticks"], v["hard_ticks"],
                                  v["flags"]) for v in rows]
    identical = len({p[4:] for p in packed}) <= 1
    speeds = move_rows(anims, index) if moves else []
    head = DAMAGE_HEAD.pack(b"DCDA", DAMAGE_TABLE, len(order), baked(seat[0]), baked(seat[1]), len(rows), (1 if identical else 0) | (DAMAGE_FLAG_MOVES if speeds else 0),
                            DAMAGE_HEAD.size, clips_off, variants_off, info_off)
    blob = head + struct.pack("<%dh" % DAMAGE_TABLE, *ids) + b"\0" * (clips_off - DAMAGE_HEAD.size - DAMAGE_TABLE * 2)
    blob += bytes(clips) + b"".join(packed) + bytes(info)
    if speeds:   # the info floats keep the blob 4 byte aligned: the rows start aligned
        blob += b"".join(DAMAGE_MOVE.pack(c, s) for c, s in speeds) + DAMAGE_MOVE_TAIL.pack(len(speeds), DAMAGE_MOVE_MAGIC)
    populated = sum(1 for x in ids if x >= 0)
    report = {"table_populated": populated, "table_none": DAMAGE_TABLE - populated, "clips": len(order),
              "damage_clips": sum(1 for o in used if o in index), "dropped": dropped, "bad_frame_info": bad_info,
              "frame_info_types": {str(k): v for k, v in sorted(info_types.items())}, "airborne_dead": baked(seat[0]),
              "landing_dead": baked(seat[1]), "variants": rows, "variants_identical": identical, "move_speeds": len(speeds), "bytes": len(blob)}
    return blob, report


def read_damage(blob):
    """'DCDA' blob -> dict(table, airborne_dead, landing_dead, clips[{weight, next, main, info_type, flags, info}], variants, flags).
    The Python mirror of src/anim.c anim_damage_init, for tests and reports."""
    magic, tcount, ccount, air, land, vcount, flags, toff, coff, voff, ioff = DAMAGE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCDA", magic
    clips = []
    for i in range(ccount):
        weight, nxt, main, kind, cflags, frames, off = DAMAGE_CLIP.unpack_from(blob, coff + DAMAGE_CLIP.size * i)
        floats = INFO_FLOATS[kind]
        data = struct.unpack_from("<%df" % (frames * floats), blob, off) if kind else ()
        clips.append({"weight": weight, "next": nxt, "main": main, "info_type": kind, "flags": cflags, "frames": frames,
                      "info": [data[k * floats:(k + 1) * floats] for k in range(frames)]})
    variants = []
    for i in range(vcount):
        tag, soft, hard, death, st, ht_, vflags = DAMAGE_VARIANT.unpack_from(blob, voff + DAMAGE_VARIANT.size * i)
        variants.append({"tag": tag, "soft_ping": soft, "hard_ping": hard, "hard_death": death,
                         "soft_ticks": st, "hard_ticks": ht_, "flags": vflags})
    moves = {}
    if flags & DAMAGE_FLAG_MOVES:
        count, magic = DAMAGE_MOVE_TAIL.unpack_from(blob, len(blob) - DAMAGE_MOVE_TAIL.size)
        assert magic == DAMAGE_MOVE_MAGIC, magic
        first = len(blob) - DAMAGE_MOVE_TAIL.size - DAMAGE_MOVE.size * count
        moves = dict(DAMAGE_MOVE.unpack_from(blob, first + DAMAGE_MOVE.size * i) for i in range(count))
    return {"table": list(struct.unpack_from("<%dh" % tcount, blob, toff)), "airborne_dead": air, "landing_dead": land,
            "clips": clips, "variants": variants, "flags": flags, "info_off": ioff, "moves": moves}


def stand_seat(antr):
    """the antr node's `stand` seat (the seat units.c unit_ping_animation forces before choosing a death clip) -> (airborne-dead,
    landing-dead) antr animation indices, -1 none"""
    for seat in antr["units"]:
        if (seat["label"] or "").lower() == "stand":
            slots = [x["animation"] for x in seat["animations"]]
            pick = lambda k: slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1  # noqa: E731
            return pick(SEAT_AIRBORNE_DEAD), pick(SEAT_LANDING_DEAD)
    return -1, -1


def bake_vehicle(antr, anims, index):
    """'DCVS' kind 0 from the antr node (halotags), its anim_lib.load_antr clips and usable_index -> (blob, info).

    OpenCE units/vehicles.c vehicle_update_animation reads graph->vehicle_animations[0] only: animations[0] is the steering overlay (an
    aiming_screen_apply grid of negative + positive + 1 frames), animations[5] the ground-speed overlay, and `suspension animations` pairs a mass
    point with an overlay.  The steering grid is kept as ONE yaw bound, so it must be symmetric with no pitch rows (asserted, a vehicle that
    breaks it has its steering clip dropped and says so in info['steering_note'])."""
    block = antr["vehicles"]
    info = {"steering": -1, "ground_speed": -1, "steering_frames": 0, "ground_speed_frames": 0, "yaw_bound": 0.0, "suspensions": [],
            "steering_note": None, "dropped": [], "door_open": 0, "door_close": 0, "door_frames": [0, 0]}
    # unit_open / unit_close (units.c :5436, :5448) set the unit state opening / closing; unit_animation_set_state looks the clip up in the `stand` unit seat
    # (the only seat of the c_dropship and the Banshee graphs) at the seat animation slot 27 / 28. door_open / door_close = DCN2 clip index + 1, 0 none.
    try:
        seats = antr["units"]
    except (KeyError, TypeError):   # a synthetic graph of the tests has no unit seats
        seats = []
    for seat in seats:
        if (seat["label"] or "").lower() != "stand":
            continue
        seat_slots = [x["animation"] for x in seat["animations"]]
        for key, slot in (("door_open", SEAT_OPENING), ("door_close", SEAT_CLOSING)):
            clip = seat_slots[slot] if slot < len(seat_slots) and seat_slots[slot] is not None and seat_slots[slot] >= 0 else -1
            if clip >= 0 and clip in index:
                info[key] = index[clip] + 1
                info["door_frames"][0 if key == "door_open" else 1] = anims[clip].frames
        break
    if not len(block):
        return VEHICLE_HEAD.pack(b"DCVS", DCVS_VERSION, 0, -1, -1, 0, 0, 0, 0, 0.0), info
    v = block[0]
    slots = [x["animation"] for x in v["animations"]]

    def clip(k):
        a = slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1
        if a < 0:
            return -1, 0
        if a not in index:
            info["dropped"].append(anims[a].name if a < len(anims) else str(a))
            return -1, 0
        return index[a], anims[a].frames

    info["steering"], info["steering_frames"] = clip(VEHICLE_ANIMATION_STEERING)
    info["ground_speed"], info["ground_speed_frames"] = clip(VEHICLE_ANIMATION_GROUND_SPEED)
    right, left = v["right frame count"], v["left frame count"]
    yaw_r, yaw_l = v["right yaw per frame"], v["left yaw per frame"]
    pitch = v["down pitch frame count"] + v["up pitch frame count"]
    info["bounds"] = {"right_frames": right, "left_frames": left, "right_yaw": yaw_r, "left_yaw": yaw_l, "pitch_frames": pitch}
    if info["steering"] >= 0:
        symmetric = right == left and abs(yaw_r - yaw_l) <= 1e-6 and not pitch and info["steering_frames"] == right + left + 1
        if symmetric:
            info["yaw_bound"] = float(yaw_r)
        else:
            info["steering_note"] = "steering grid is not symmetric / has pitch rows / does not match its clip: steering clip dropped"
            info["steering"], info["steering_frames"] = -1, 0
    for sus in v["suspension animations"][:SUSPENSION_MAX]:
        a = sus["animation"]
        if sus["mass point index"] < 0 or a is None or a < 0:
            continue
        if a not in index:
            info["dropped"].append(anims[a].name if a < len(anims) else str(a))
            continue
        info["suspensions"].append({"point": int(sus["mass point index"]), "clip": index[a], "extension": float(sus["full extension ground depth"]),
                                    "compression": float(sus["full compression ground depth"])})
    blob = VEHICLE_HEAD.pack(b"DCVS", DCVS_VERSION, 0, info["steering"], info["ground_speed"], len(info["suspensions"]), 0,
                             info["steering_frames"], info["ground_speed_frames"], info["yaw_bound"])
    blob += b"".join(VEHICLE_SUSPENSION.pack(x["point"], x["clip"]) for x in info["suspensions"])
    return blob, info


def vehicle_aim(antr, anims, index):
    """9c AIM: the vehicle's own aiming screen (the gun turret overlay) from the antr node, its anim_lib.load_antr clips and usable_index -> dict(clip (DCN2, -1 none),
    yaw_neg, yaw_pos, pitch_neg, pitch_pos (frame counts), yaw_neg_delta, yaw_pos_delta, pitch_neg_delta, pitch_pos_delta (radians per frame), note).

    OpenCE: units.c:2637 unit_new -> unit_set_or_test_seat_and_weapon_label(unit, "stand", NULL, TRUE) (:8151): every weapon class of the `stand` seat that has a weapon
    type matches a NULL label and the LAST match sets animation.seat_index / weapon_index (the loop does not stop); units.c:10819-10847 unit_animation_set_state: the
    idle states' aiming screen is the class' animations[25] (_unit_weapon_class_animation_aiming_still, :10051); units.c:11528-11603 unit_preprocess_node_orientations
    applies it with aiming_screen_apply (models/model_animations.c:1756) at the aiming vector relative to the object, with the class' aiming screen bounds
    (model_animation_definitions.h:115: negative = right yaw / down pitch).  aiming_screen_apply does nothing for a clip that is not an overlay or has fewer frames than
    the grid (:1797), so such a clip is dropped here with a note."""
    out = {"clip": -1, "yaw_neg": 0, "yaw_pos": 0, "pitch_neg": 0, "pitch_pos": 0, "yaw_neg_delta": 0.0, "yaw_pos_delta": 0.0, "pitch_neg_delta": 0.0,
           "pitch_pos_delta": 0.0, "note": None}
    try:
        seats = antr["units"]
    except (KeyError, TypeError):   # a synthetic graph of the tests has no unit seats
        return out
    cls = None
    for seat in seats:
        if (seat["label"] or "").lower() != "stand":
            continue
        for c in seat["weapons"]:
            if len(c["weapon types"]):
                cls = c
    if cls is None:
        return out
    slots = [x["animation"] for x in cls["animations"]]
    a = slots[SEAT_CLASS_AIMING_STILL] if len(slots) > SEAT_CLASS_AIMING_STILL and slots[SEAT_CLASS_AIMING_STILL] is not None else -1
    out.update(yaw_neg=int(cls["right frame count"]), yaw_pos=int(cls["left frame count"]), pitch_neg=int(cls["down pitch frame count"]),
               pitch_pos=int(cls["up pitch frame count"]), yaw_neg_delta=float(cls["right yaw per frame"]), yaw_pos_delta=float(cls["left yaw per frame"]),
               pitch_neg_delta=float(cls["down pitch per frame"]), pitch_pos_delta=float(cls["up pitch per frame"]))
    if a < 0:
        return out
    if a not in index:
        out["note"] = f"aim clip {anims[a].name if a < len(anims) else a} not baked"
        return out
    cells = (out["yaw_neg"] + out["yaw_pos"] + 1) * (out["pitch_neg"] + out["pitch_pos"] + 1)
    if anims[a].type != 1 or anims[a].frames < cells or max(out["yaw_neg"], out["yaw_pos"], out["pitch_neg"], out["pitch_pos"]) > 255:
        out["note"] = f"aim clip {anims[a].name}: type {anims[a].type}, {anims[a].frames} frames for a {cells} cell grid (aiming_screen_apply would skip it)"
        return out
    out["clip"] = index[a]
    return out


def read_vehicle(blob):
    """'DCVS' kind 0 -> dict(steering, ground_speed, steering_frames, ground_speed_frames, yaw_bound, suspensions[(mass point, clip)])"""
    magic, version, kind, steering, speed, count, _, sf, gf, bound = VEHICLE_HEAD.unpack_from(blob, 0)
    assert magic == b"DCVS" and version == DCVS_VERSION and kind == 0, (magic, version, kind)
    rows = [VEHICLE_SUSPENSION.unpack_from(blob, VEHICLE_HEAD.size + 4 * i) for i in range(count)]
    return {"steering": steering, "ground_speed": speed, "steering_frames": sf, "ground_speed_frames": gf, "yaw_bound": bound, "suspensions": rows}


def seat_clips(seat, index):
    """one antr unit seat node -> the six seat clips as DCN2 indices (-1 none) and the antr enter clip index (-1)"""
    slots = [x["animation"] for x in seat["animations"]]
    antr_of = lambda k: slots[k] if k < len(slots) and slots[k] is not None and slots[k] >= 0 else -1  # noqa: E731
    idle = -1
    for cls in seat["weapons"]:   # the first weapon class' idle (the driver's unarmed idle, the gunner's fixed idle)
        idles = [x["animation"] for x in cls["animations"]]
        if idles and idles[0] is not None and idles[0] >= 0:
            idle = idles[0]
        break
    pick = lambda a: index.get(a, -1) if a >= 0 else -1  # noqa: E731
    return {"enter": pick(antr_of(SEAT_ENTER)), "exit": pick(antr_of(SEAT_EXIT)), "idle": pick(idle), "acc_fb": pick(antr_of(SEAT_ACC_FB)),
            "acc_lr": pick(antr_of(SEAT_ACC_LR)), "acc_ud": pick(antr_of(SEAT_ACC_UD)), "look": pick(antr_of(SEAT_LOOK))}, antr_of(SEAT_ENTER)


def seat_weapons(seat, index):
    """9c P2: the armed weapon class of one antr unit seat (units.c:8192 unit_set_or_test_seat_and_weapon_label): -> dict(armed_idle, aim (DCN2, -1), armed (0 / 1),
    types (lower case weapon type labels a unit can use in the seat), bounds (x0, x1, y0, y1 radians of the armed class' aiming screen))"""
    pick = lambda a: index.get(a, -1) if a is not None and a >= 0 else -1  # noqa: E731
    out = {"armed_idle": -1, "aim": -1, "armed": 0, "types": [], "bounds": (0.0, 0.0, 0.0, 0.0)}
    for cls in seat["weapons"]:
        types = [(ty["label"] or "").lower() for ty in cls["weapon types"]]
        types = [t for t in types if t]
        if not types:
            continue   # the unarmed '' type, or no type: no weapon is usable through this class
        for t in types:
            if len(t) > RIDER_TYPE_LEN:
                raise ValueError(f"weapon type label too long: {t!r}")
            if t not in out["types"]:
                out["types"].append(t)
        slots = [x["animation"] for x in cls["animations"]]
        armed_idle = pick(slots[SEAT_CLASS_IDLE] if len(slots) > SEAT_CLASS_IDLE else -1)
        # 9c_hog_passenger_fire: one class's clips and screen per row; the FIRST armed class with an idle clip gives them (the cyborg's W-passenger has rifle, pistol,
        # missile and an empty flamethrower class: a later class without clips no longer blanks the row)
        if not out["armed"] or (out["armed_idle"] < 0 and armed_idle >= 0):
            out["armed_idle"] = armed_idle
            out["aim"] = pick(slots[SEAT_CLASS_AIMING_STILL] if len(slots) > SEAT_CLASS_AIMING_STILL else -1)
            out["bounds"] = (-float(cls["right frame count"]) * float(cls["right yaw per frame"]), float(cls["left frame count"]) * float(cls["left yaw per frame"]),
                             -float(cls["down pitch frame count"]) * float(cls["down pitch per frame"]), float(cls["up pitch frame count"]) * float(cls["up pitch per frame"]))
        out["armed"] = 1
    if len(out["types"]) > RIDER_TYPES_MAX:
        raise ValueError(f"seat {seat['label']!r} has {len(out['types'])} weapon types, the row holds {RIDER_TYPES_MAX}")
    return out


def seat_sound(antr, seat, slot):
    """#4: (sound tag index or RIDER_NO_SOUND, sound frame) of the antr animation a seat's slot (SEAT_ENTER / SEAT_EXIT) plays: animations[n]['sound'] indexes
    the antr's sound references (units.c unit_animation_update :10137-10158 plays it at `sound frame index`)"""
    slots = [x["animation"] for x in seat["animations"]]
    a = slots[slot] if slot < len(slots) and slots[slot] is not None and slots[slot] >= 0 else -1
    if a < 0 or a >= len(antr["animations"]):
        return RIDER_NO_SOUND, 0
    anim = antr["animations"][a]
    n = anim["sound"]
    refs = antr["sound references"]
    if n is None or n < 0 or n >= len(refs) or not refs[n]["sound"]:
        return RIDER_NO_SOUND, 0
    return refs[n]["sound"].tag.index, max(int(anim["sound frame index"]), 0)


def bake_riders(antr, index, labels):
    """'DCVS' kind 1 for a biped graph: one row per antr seat whose label (case-insensitive) is in `labels` (the palette vehicles' seat labels), then the 9c P2
    extension rows (seat_weapons). -> (blob or None when no seat matches, rows[dict])"""
    rows = []
    for seat in antr["units"]:
        label = seat["label"] or ""
        if label.lower() not in labels:
            continue
        if len(label) >= 32:
            raise ValueError(f"seat label too long: {label!r}")
        clips, _ = seat_clips(seat, index)
        if all(v < 0 for v in clips.values()):
            continue   # a seat the graph has a label for but no clip at all (the x30 cinematic graph): nothing to play
        es, ef = seat_sound(antr, seat, SEAT_ENTER)
        xs, xf = seat_sound(antr, seat, SEAT_EXIT)
        rows.append(dict(clips, label=label, enter_snd=es, enter_frame=ef, exit_snd=xs, exit_frame=xf, **seat_weapons(seat, index)))
    if not rows:
        return None, rows
    blob = RIDER_HEAD.pack(b"DCVS", DCVS_VERSION, 1, len(rows), RIDER_EXT.size | RIDER_SOUND_FLAG)
    for r in rows:
        blob += RIDER_ROW.pack(r["label"].encode("latin-1"), r["enter"], r["exit"], r["idle"], r["acc_fb"], r["acc_lr"], r["acc_ud"], r["look"],
                               1 if r["enter"] >= 0 else 0)
    for r in rows:
        types = b"".join(t.encode("latin-1").ljust(RIDER_TYPE_LEN, b"\0") for t in r["types"]).ljust(RIDER_TYPES_MAX * RIDER_TYPE_LEN, b"\0")
        blob += RIDER_EXT.pack(r["armed_idle"], r["aim"], r["armed"], len(r["types"]), 0, *r["bounds"], types)
    for r in rows:
        blob += RIDER_SOUND.pack(r["enter_snd"], r["exit_snd"], r["enter_frame"], r["exit_frame"])
    return blob, rows


def read_riders(blob):
    """'DCVS' kind 1 -> {label.lower(): dict(label, enter, exit, idle, acc_fb, acc_lr, acc_ud, look, flags)}"""
    magic, version, kind, count, ext = RIDER_HEAD.unpack_from(blob, 0)
    assert magic == b"DCVS" and version == DCVS_VERSION and kind == 1, (magic, version, kind)
    sound = bool(ext & RIDER_SOUND_FLAG)
    ext &= ~RIDER_SOUND_FLAG
    assert ext in (0, RIDER_EXT.size), ext
    out = {}
    for i in range(count):
        label, enter, exit_, idle, fb, lr, ud, look, flags = RIDER_ROW.unpack_from(blob, RIDER_HEAD.size + RIDER_ROW.size * i)
        label = label.rstrip(b"\0").decode("latin-1")
        out[label.lower()] = {"label": label, "enter": enter, "exit": exit_, "idle": idle, "acc_fb": fb, "acc_lr": lr, "acc_ud": ud,
                              "look": look, "flags": flags}
        if ext:   # 9c P2
            armed_idle, aim, armed, n, _, x0, x1, y0, y1, types = RIDER_EXT.unpack_from(blob, RIDER_HEAD.size + RIDER_ROW.size * count + RIDER_EXT.size * i)
            out[label.lower()].update({"armed_idle": armed_idle, "aim": aim, "armed": armed, "bounds": (x0, x1, y0, y1),
                                       "types": [types[k * RIDER_TYPE_LEN:(k + 1) * RIDER_TYPE_LEN].rstrip(b"\0").decode("latin-1") for k in range(n)]})
        if sound:   # #4: the enter / exit clip sounds
            es, xs, ef, xf = RIDER_SOUND.unpack_from(blob, RIDER_HEAD.size + (RIDER_ROW.size + ext) * count + RIDER_SOUND.size * i)
            out[label.lower()].update({"enter_snd": es, "exit_snd": xs, "enter_frame": ef, "exit_frame": xf})
    return out


def share_equal_clips(dcn2):
    """DCN2 blob -> the same blob with byte-equal clip data of equal frame count stored once, the rows sharing its offset. The runtime reads a clip by row (src/anim.c), never by the next offset."""
    nn, count = struct.unpack_from("<HH", dcn2, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    start = table + 48 * count
    order = sorted(range(count), key=lambda i: struct.unpack_from("<I", dcn2, table + 48 * i + 40)[0])
    out, data, seen = bytearray(dcn2[:start]), bytearray(), {}
    for at, i in enumerate(order):
        off = struct.unpack_from("<I", dcn2, table + 48 * i + 40)[0]
        end = struct.unpack_from("<I", dcn2, table + 48 * order[at + 1] + 40)[0] if at + 1 < count else len(dcn2)
        if off < start or (end - off) & 3:
            return dcn2   # not the plain layout of bake_values: left whole
        key = (struct.unpack_from("<H", dcn2, table + 48 * i + 32)[0], dcn2[off:end])
        if key not in seen:
            seen[key] = start + len(data)
            data += key[1]
        struct.pack_into("<I", out, table + 48 * i + 40, seen[key])
    return bytes(out + data)


def check_shared_clips(whole, shared):
    """Raise unless every row of the shared graph reads the bytes it read in the whole graph; -> bytes saved."""
    nn, count = struct.unpack_from("<HH", whole, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    at = [struct.unpack_from("<I", whole, table + 48 * i + 40)[0] for i in range(count)]
    ends = sorted(at) + [len(whole)]
    for i in range(count):
        off = struct.unpack_from("<I", shared, table + 48 * i + 40)[0]
        size = ends[ends.index(at[i]) + 1] - at[i]
        if off & 3 or whole[at[i]:at[i] + size] != shared[off:off + size] or len(shared) < off + size:
            raise ValueError(f"share_equal_clips: clip {i} changed")
    return len(whole) - len(shared)


def baked_clip_bytes(dcn2):
    """clip_bytes of a graph that may be shared (a baked pak): each row's size to the next higher offset."""
    nn, count = struct.unpack_from("<HH", dcn2, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    offsets = [struct.unpack_from("<I", dcn2, table + 48 * i + 40)[0] for i in range(count)]
    ends = sorted(set(offsets)) + [len(dcn2)]
    return [ends[ends.index(off) + 1] - off for off in offsets]


def clip_bytes(dcn2):
    """DCN2 blob -> [bytes of each clip's data] (node flags, defaults and frames; a clip ends where the next one starts). Not for a shared graph (share_equal_clips)."""
    nn, count = struct.unpack_from("<HH", dcn2, 4)
    table = 64 + ((nn * 2 + 3) & ~3)
    offsets = [struct.unpack_from("<I", dcn2, table + 48 * i + 40)[0] for i in range(count)]
    assert all(a < b for a, b in zip(offsets, offsets[1:])), "clip_bytes: offsets do not rise, a shared graph"
    return [(offsets[i + 1] if i + 1 < count else len(dcn2)) - offsets[i] for i in range(count)]


def seat_enter_root(anims, antr_clip):
    """The translation of node 0 at frame 0 of the enter clip (antr index): OpenCE units.c unit_get_seat_entrance_point reads
    animation_get_root_matrix(model, animation, 0), entry = seat marker matrix x root matrix.  None when the clip has no data."""
    if antr_clip < 0 or antr_clip >= len(anims) or anims[antr_clip].data is None or anims[antr_clip].frames < 1:
        return None
    return tuple(float(x) for x in anims[antr_clip].pos[0][0])


def bake_map(antr_tag, graph_names, model_nodes, identity=False):
    """identity: the graph's nodes ARE the model's (synthesised), so model node i is graph node i even with repeated names"""
    idx = {}
    for i, n in enumerate(graph_names):
        idx.setdefault(n, i)
    mapping = [i if identity else idx.get(n["name"], 255) for i, n in enumerate(model_nodes)]
    raw = struct.pack("<4sIHH", b"DCAR", antr_tag, len(mapping), 0) + bytes(mapping)
    return raw + b"\0" * (-len(raw) % 4), sum(1 for m in mapping if m == 255)


BODY_TRIM_MAPS = MELEE_MAPS | {"a10"}   # the maps whose player body graph is baked lean (a10 since 2026-11-01, F116: -423 KB; --no-a10-trim = the old whole graph, the golden of tests/test_a10_pak_unchanged.py)
A10_KEEP_CLIPS = frozenset({"pilot_fidget01", "pilot_fidget02", "pilot_fidget03"})   # F116
CRYO_MAP = True   # main: the map has a cryotube machine (only a10: level.c campaign_cryo_model), so the Chief keeps the CT-driver seat clips; every other map drops them (-41 KB each, F117)
A10_TRIM = False   # --a10-trim (main): bake a10's actor and body graphs lean too, as the other maps (the P0 RAM piece; keeps the emotion clip, and bake_mouth writes its DCMA spare word for it)
ACTOR_TRIM_MAPS = MELEE_MAPS | {"a10"}   # the maps whose AI actors' graphs are baked lean (actor_keep); a10 since 2026-11-01 (F116; scholar signed the allowlist)
CRYO_SEAT = "ct-driver"   # the cryo tube (level.c: the seated and exiting Chief of a campaign_cryo_model machine); no vehicle palette names it
IDLE_NAMES = ("stand pistol idle", "stand rifle idle", "alert pistol idle", "alert rifle idle", "stand unarmed idle", "alert unarmed idle", "first-person idle")   # src/anim.c anim_find_idle


def name_or_permutations(names, target):
    """Every animation index named `target` or `target%<digits>`: a superset of what src/anim.c find_name_or_permutation can return."""
    out = []
    for i, n in enumerate(names):
        if n == target:
            out.append(i)
        elif n.startswith(target + "%") and n[len(target) + 1:].isdigit():
            out.append(i)
    return out


def related_clips(names, idle_name, action):
    """src/anim.c anim_find_related: the clip named like the idle clip with ' idle' replaced by ' <action>' (permutations too); [] when the idle name does not end that way."""
    at = idle_name.find(" idle")
    if at < 0 or (idle_name[at + 5:] and idle_name[at + 5] != "%"):
        return []
    return name_or_permutations(names, idle_name[:at] + " " + action)


def in_seat_clips(names, idle_name, seat):
    """src/anim.c anim_find_in_seat: the idle clip's name with its first word (the seat) replaced."""
    at = idle_name.find(" ")
    return name_or_permutations(names, seat + idle_name[at:]) if at > 0 else []


def body_keep(antr, anims, fields, clip_key_rows, index, melee, seat_labels, locomotion=False, extra_names=()):
    """The clips of the player's body graph the port can ever play, as antr animation indices (a set).  `index` is the FULL graph's usable_index.
    The body (src/level.c player_body_load) is the death body and the seated driver, and any model over this graph resolves its idle / move / stance
    clips by name and table at load (load_anims_graph):
      1. every clip of the unit seats the map's vehicle palette names (`seat_labels`, lower case: slots and weapon classes), with or without VEHICLES, so the map can be enabled later
         without a re-bake, and the cryo tube's CT-driver;
      2. the unit damage table's clips, the stand seat's airborne / landing death clips and their permutation chains (bake_damage);
      3. the idle clips: the stance rows' idle (DCWC) and the default idle (anim_find_idle), with their permutations: what `idle` / `stance_idle` point at, the pose the
         death blends from and a placed (scripted) Chief stands in.  The cyborg is never an actor (no spawn names its model on any map, checked by
         tests/test_body_graph_trim.py), so nothing walks, falls, crouches or fires with this graph;
      4. the mouth clip;
      5. the `next` closure of all of it.
    locomotion=True (--body-trim-safe) also keeps what an actor on this graph would play: the stance rows' move / airborne clips, each idle's move-front / back / left / right and
    crouch idle (anim_find_related / anim_find_in_seat), every clip of the fire (DCFA) and melee (DCMC) rows.
    extra_names: the clips a baked cutscene walks the Chief in (CINE_BODY_CLIPS, cinematic_paths.bin: recording_play on cyborg / cyborg_unarmed); exact names.
    Everything else (turns, reloads, throws, falls, the 36 crouch / 77 stand variants nothing selects) is not baked."""
    inv = {new: old for old, new in index.items()}
    names = [a.name for a in anims]
    keep = {i for i, n in enumerate(names) if n in extra_names}
    for seat in antr["units"]:
        if (seat["label"] or "").lower() not in seat_labels and (seat["label"] or "").lower() != (CRYO_SEAT if CRYO_MAP else None):
            continue
        for x in seat["animations"]:
            keep.add(x["animation"])
        for cls in seat["weapons"]:
            for x in cls["animations"]:
                keep.add(x["animation"])
    heads = [x["animation"] for x in antr["unit damage"]] + list(stand_seat(antr))
    keep.update(h for h in heads if h is not None)
    _, rows = bake_stances(antr, index, airborne=melee)
    idles = set()
    for clips in rows.values():
        for k, c in enumerate(clips):
            if c >= 0 and (k == 0 or locomotion):
                keep.add(inv[c])
                if k == 0:
                    idles.add(inv[c])
    default_idle = -1
    for n in IDLE_NAMES:
        found = name_or_permutations(names, n)
        if found:
            default_idle = found[0]
            keep.update(found)
            break
    if default_idle < 0:
        default_idle = next((i for i, a in enumerate(anims) if "idle" in a.name and a.frames > 1 and a.data is not None), -1)
    if default_idle >= 0:
        idles.add(default_idle)
        keep.add(default_idle)
    for idle in (idles if locomotion else ()):
        for action in ("move-front", "move-back", "move-left", "move-right"):
            keep.update(related_clips(names, names[idle], action))
        keep.update(in_seat_clips(names, names[idle], "crouch"))
    mouth = mouth_source_clip(antr)
    if mouth >= 0:
        keep.add(mouth)
    emotion = emotion_source_clip(antr) if melee or A10_TRIM else -1   # every map (a10 trimmed too): the scenes' unit_set_emotion overlay (Cortana, the captain)
    if emotion >= 0:
        keep.add(emotion)
    fire_blob, fire_rep = bake_fire(antr, anims, fields, index) if locomotion else (None, {"with_clips": 0})
    if fire_rep["with_clips"]:
        fire = read_fire(fire_blob)
        for clips in fire["labels"].values():
            keep.update(inv[c] for c in clips if c >= 0)
        for clip, (nxt, _) in fire["chains"].items():
            keep.update(inv[c] for c in (clip, nxt) if c >= 0)
    if melee and locomotion:
        melee_blob, melee_rep = bake_melee(antr, anims, fields, clip_key_rows, index)
        if melee_rep["with_clips"]:
            m = read_melee(melee_blob)
            keep.update(inv[c] for c in m["labels"].values() if c >= 0)
            for clip, (nxt, _, _) in m["chains"].items():
                keep.update(inv[c] for c in (clip, nxt) if c >= 0)
    keep = {c for c in keep if c is not None and c in index}
    todo = list(keep)
    while todo:   # the permutation chains: a clip's `next`
        nxt = anims[todo.pop()].next
        if nxt is not None and nxt in index and nxt not in keep:
            keep.add(nxt)
            todo.append(nxt)
    return keep


# The AI actors' graphs (marine, elite, grunt, jackal, ...) are baked lean too, on ACTOR_TRIM_MAPS.  actor_keep names the clips something can select (its docstring has the OpenCE trace
# and the port's readers).  The FIREFIGHT hosts keep their actor graphs whole (FIREFIGHT gives any bot any weapon, and the host's roster is not in the scenario): --actor-trim-ff trims
# them too, --no-actor-trim bakes every map whole.
CINEMATIC_SEATS = ("stand", "alert", "crouch")   # the seats a baked cutscene's recorded movement names its clip in (build_cinematics.py rp.find_clip: "<seat> <class> idle / move-front / turn-left ...")
CINEMATIC_ACTIONS = ("idle", "move-front", "move-back", "move-left", "move-right", "turn-left", "turn-right")


def actor_keep(antr, anims, fields, clip_key_rows, index, melee, seat_labels, labels):
    """The clips of an AI actor's graph the port can ever play, as antr animation indices (a set).  `index` is the FULL graph's usable_index, `labels` the lower case weapon
    labels the map's actors of this graph carry (the actor palette's actv `weapon` label; '' = unarmed is always in).  OpenCE: an actor is created as its actv's unit
    (actors/actor_definitions.c; units.c unit_new reads the bipd's animation graph) and holds the actv's weapon (actors.c:2440 actor_customize_unit); the unit's animation is chosen by
    units.c unit_animation_set_state from the seat (stand / alert / crouch / a vehicle seat) and the weapon class whose weapon types name the weapon's label (units.c:8192).
    The port plays, for an actor, only what its loaders resolve (src/level.c load_anims_graph, and the spawn weapon is the variant's: a campaign map never changes it):
      1. the unit seats of the map's vehicle palette (`seat_labels`), whole (the rider rows DCVS: the same rule as body_keep), with or without VEHICLES;
      2. the unit damage table and the stand seat's airborne / landing death clips (DCDA);
      3. the default idle (anim_find_idle) with its move-front / back / left / right (anim_find_related), the mouth clip;
      4. per carried label: the stance row's idle / move / airborne (DCWC), the idle's move-back / left / right and crouch-seat idle (anim_find_related / anim_find_in_seat),
         the fire overlays of that label (DCFA) and the class' melee attack (DCMC);
      5. what a baked cutscene's recorded movement can name (cinematic_paths.bin is built after this step): every idle / move / turn clip of the stand, alert and crouch seats, any class;
      6. the `next` closure of all of it.
    Everything else (reloads, throws, grenades, surprises, the classes no actor of the map carries, the seats of vehicles the map has not) has no reader in the port."""
    inv = {new: old for old, new in index.items()}
    names = [a.name for a in anims]
    keep = set()
    for seat in antr["units"]:
        if (seat["label"] or "").lower() not in seat_labels:
            continue
        for x in seat["animations"]:
            keep.add(x["animation"])
        for cls in seat["weapons"]:
            for x in cls["animations"]:
                keep.add(x["animation"])
    heads = [x["animation"] for x in antr["unit damage"]] + list(stand_seat(antr))
    keep.update(h for h in heads if h is not None)
    _, rows = bake_stances(antr, index, airborne=melee)
    idles = set()
    for label, clips in rows.items():
        if label not in labels:
            continue
        for k, c in enumerate(clips):
            if c >= 0:
                keep.add(inv[c])
                if k == 0:
                    idles.add(inv[c])
    default_idle = -1
    for n in IDLE_NAMES:
        found = name_or_permutations(names, n)
        if found:
            default_idle = found[0]
            keep.update(found)
            break
    if default_idle < 0:
        default_idle = next((i for i, a in enumerate(anims) if "idle" in a.name and a.frames > 1 and a.data is not None), -1)
    if default_idle >= 0:
        idles.add(default_idle)
        keep.add(default_idle)
    for idle in idles:
        for action in ("move-front", "move-back", "move-left", "move-right"):
            keep.update(related_clips(names, names[idle], action))
        keep.update(in_seat_clips(names, names[idle], "crouch"))
    if A10_TRIM:   # scholar's allowlist (F116): a10's in-level scripted clips that live in a base graph (the pilot's fidgets); the rest of her list is in cinematic_anims.pak or is not a base-graph clip
        keep.update(k for k, n in enumerate(names) if n.split("%")[0].lower() in A10_KEEP_CLIPS)
    mouth = mouth_source_clip(antr)
    if mouth >= 0:
        keep.add(mouth)
    emotion = emotion_source_clip(antr) if melee or A10_TRIM else -1   # every map (a10 trimmed too): the scenes' unit_set_emotion overlay (Cortana, the captain)
    if emotion >= 0:
        keep.add(emotion)
    fire_blob, fire_rep = bake_fire(antr, anims, fields, index)
    if fire_rep["with_clips"]:
        for label, clips in read_fire(fire_blob)["labels"].items():
            if label in labels:
                keep.update(inv[c] for c in clips if c >= 0)
    if melee:
        melee_blob, melee_rep = bake_melee(antr, anims, fields, clip_key_rows, index)
        if melee_rep["with_clips"]:
            keep.update(inv[c] for label, c in read_melee(melee_blob)["labels"].items() if label in labels and c >= 0)
    for seat in antr["units"]:   # 5: the baked cutscenes' recorded movement
        if (seat["label"] or "").lower() not in CINEMATIC_SEATS:
            continue
        for cls in seat["weapons"]:
            for x in cls["animations"]:
                a = x["animation"]
                if a is not None and 0 <= a < len(names) and names[a].split("%")[0].rsplit(" ", 1)[-1] in CINEMATIC_ACTIONS:
                    keep.add(a)
    keep = {c for c in keep if c is not None and c in index}
    todo = list(keep)
    while todo:   # the permutation chains: a clip's `next`
        nxt = anims[todo.pop()].next
        if nxt is not None and nxt in index and nxt not in keep:
            keep.add(nxt)
            todo.append(nxt)
    return keep


# F-D40-ELITE-SWORD-DROP (2026-11-07, Lead ruling, #35 d40b heap): the weapon classes of an AI actor's graph that no actor of the map carries and nothing else names.  d40's elite_special
# carries the plasma rifle and the needler (class `pistol`: DCWC labels pr / ne), never the energy sword (class `sword`, label fb), but actor_keep keeps the sword class whole: the vehicle
# seats of the palette keep their `animations` slots whole (the dive / evade / surprise / land / throw / melee slots alias the stand sword clips) and the cutscene rule keeps every sword idle /
# move / turn.  Neither is read for a sword: the rider rows (DCVS) read the enter / exit / idle / aim slots only, and no d40 cinematic path, body pose or custom clip names a sword clip
# (tests/test_d40_elite_sword_drop.py).  185.6 KB of the 562 KB elite graph (RAM and disc); the campaign pak only, anims_ff.pak (FIREFIGHT: any bot any weapon) keeps the whole graph.
MAP_CLASS_CUT = {"d40": {"characters\\elite\\elite": ("stand sword ", "crouch sword ", "alert sword ")}}


def class_cut(antr, anims, index, keep, seat_labels, prefixes):
    """`keep` without the clips whose name starts with one of `prefixes` (lower case), but never a clip a reader of the port resolves on its own: the unit damage table and the stand seat's
    death clips (DCDA), the rider rows of the palette's seats (seat_clips / seat_weapons), the mouth and emotion overlays, and the `next` chain of those.  -> the new set."""
    inv = {new: old for old, new in index.items()}
    must = {x["animation"] for x in antr["unit damage"]} | set(stand_seat(antr))
    for seat in antr["units"]:
        if (seat["label"] or "").lower() not in seat_labels:
            continue
        clips, _ = seat_clips(seat, index)
        weapons = seat_weapons(seat, index)
        must.update(inv[c] for c in list(clips.values()) + [weapons["armed_idle"], weapons["aim"]] if c >= 0 and c in inv)
    must.update(c for c in (mouth_source_clip(antr), emotion_source_clip(antr)) if c >= 0)
    must = {c for c in must if c is not None and c in index}
    todo = list(must)
    while todo:
        nxt = anims[todo.pop()].next
        if nxt is not None and nxt in index and nxt not in must:
            must.add(nxt)
            todo.append(nxt)
    return {c for c in keep if c in must or not any(anims[c].name.lower().startswith(p) for p in prefixes)}


def actor_graph_labels(scn, rows=None):
    """antr tag index -> the lower case weapon labels the scenario's actor palette (and each variant's major variant) gives actors of that graph; '' (unarmed) is added by the caller.
    rows: only these palette rows (used_actor_rows); None every row.
    The campaign's spawn rows name only these variants (src/level.c spawn: weapon_variant(s->variant_tag), tools/assets/export_weapons.py variant_records walks the same palette)."""
    out = {}
    seen = set()
    todo = [e["reference"] for i, e in enumerate(scn["actor palette"]) if e["reference"] and (rows is None or i in rows)]
    while todo:
        dep = todo.pop()
        if dep.tag.index in seen:
            continue
        seen.add(dep.tag.index)
        a = dep.tag.node
        if a["major variant"]:
            todo.append(a["major variant"])
        unit = a["unit"].tag.node if a["unit"] else None
        graph = unit["animation graph"] if unit is not None else None
        if graph is None or not graph.tag:
            continue
        weap = a["weapon"]
        label = ((weap.tag.node["label"] or "") if weap else "").lower()
        out.setdefault(graph.tag.index, set()).add(label)
    return out


# Heap diet (2026-11-01, b30 and a30 under the 2 MB gate, Lead's call in docs/EXECUTIVEACTIONS.md): on DIET_MAPS the campaign pak narrows actor_keep / body_keep to what a reader in the port resolves
# (reader_keep).  The clips stay byte identical; FIREFIGHT reads anims_ff.pak, which this never touches (--out-name).  tests/test_heap_diet.py resolves every reader on the lean graph.
DIET_MAPS = frozenset({"a30", "b30", "b40"})   # b40 since 2026-11-05 (F-HEAP-GATE: b40_a and b40_b under the 2 MB gate; Lead: reader_keep narrowing, no DIET_CUT)
SHARE_CLIP_MAPS = frozenset({"a30", "b40"})   # F-HEAP-GATE: a30_b / b40 under the 2 MB gate; byte-equal clips stored once
# The AI's action clips.  The port plays none of them yet, OpenCE does (ai/actions.c:3495, :673, :3466, :1601; units/units.c:8573-8586): kept for F-PARITY-EVADE (Lead: held in the pak).
HELD_ACTIONS = ("dive-", "evade-", "surprise-", "throw-grenade", "land-", "celebrate", "signal-", "warn", "berserk", "melee-airborne", "panic")
# The base-graph clips other data names by exact name, per graph: cinematic_paths.bin (build_cinematics.py fails on a name that is not here), bodies.bin poses, customanim.bin.
# DEPARTURE (RAM, Lead, b30 only, F-PARITY-EVADE): these held clips leave b30's campaign pak, what the map needs over the gate.  OpenCE plays them, the port plays none today: if F-PARITY-EVADE codes them, this list and b30's offset come back to the Lead.
DIET_CUT = {"b30": ("stand sword surprise-", "stand sword dive-", "stand sword evade-", "stand sword land-", "celebrate", "warn", "signal-", "panic")}
# The Chief's walk in a baked cutscene (2026-11-05, hardware boot: "the Chief's walk doesn't play"): build_cinematics bakes his recorded walk (recording_play) as a path whose clips level.c plays by name on the
# Chief's OWN graph (anim_find on cyborg / cyborg_unarmed), and the lean body graph (body_keep) drops every move and turn clip because the Chief is never an AI actor, so the unit stood in its idle.
# The names below are what each map's paths name that its lean cyborg graph lacks (tools/assets/build_cinematics.py checks every path against its own graph at bake time).  Whole graph maps (c40, d40) and a10
# (frozen, pak golden) need none.  Sizes in the whole graph, table row included: alert unarmed move-front 4936 B, turn-left / turn-right 2928 B each, stand rifle move-front 3648 B, alert rifle move-front 6208 B.
CINE_BODY_CLIPS = {
    "a50": ("alert unarmed move-front", "alert unarmed turn-right", "alert unarmed turn-left"),   # rescue chief_walk_1, energy_lift chief_lift_watch
    "b30": ("alert unarmed move-front",),                                                         # ledge chief_ledge_walk
    "b40": ("alert unarmed move-front", "crouch pistol move-front"),                              # extraction chief_walk_1 / chief_walk_2; a recorded crouch walk (v0.60 rebake: reader_keep alone cannot keep a clip body_keep dropped)
    "c10": ("stand rifle move-front",),                                                           # x50 chief_crouch_walk
    "d20": ("alert rifle move-front",),                                                           # captain chief_walk_1
}
READER_NAMES = {"a30": {}, "b30": {"characters\\cyborg\\cyborg": ("alert unarmed idle%1", "alert unarmed move-front")},
                "b40": {"characters\\cyborg\\cyborg": ("alert unarmed idle%1", "alert unarmed move-front", "crouch pistol idle", "crouch pistol move-front"),   # b40: the Chief's recorded paths (cinematic_paths.bin)
                        "characters\\grunt\\grunt": ("crouch pistol idle", "crouch pistol move-front")}}   # and the crouching grunt of cinematic path 2 (v0.60 rebake)
LOOPED_ACTIONS = ("idle", "move-front", "move-back", "move-left", "move-right")


def runtime_pick(names, family):
    """src/anim.c find_name_or_permutation: the exact name, else %0, else the first permutation; -1 none.  The looped idle and move clips play this one clip: anim_update walks no `next` of a looping animator."""
    found = name_or_permutations(names, family)
    if not found:
        return -1
    for i in found:
        if names[i] == family:
            return i
    for i in found:
        if names[i] == family + "%0":
            return i
    return found[0]


def reader_keep(antr, anims, fields, clip_key_rows, index, seat_labels, labels, extra_names, body, cut=()):
    """The clips a reader in the port resolves, as antr indices.  labels: what the map's used squads carry (actor_graph_labels with rows); body: the player's graph.
    DCVS (seat_clips, seat_weapons: not every slot of every class of a palette seat), DCWC (src/level.c load_anims_graph), the default idle and its moves, anim_find_in_seat crouch,
    aim-still / aim-move of a kept idle (level.c load of aim_cache, anim_find_related), DCDA, DCFA, DCMC, the mouth and emotion overlays, extra_names; the `next` closure only through
    what a one-shot or a damage / fire / melee chain walks.  A stand-seat idle stays for every class: cinematic_stance_idle reads it for the weapon a scene gives an actor."""
    names = [a.name for a in anims]
    inv = {new: old for old, new in index.items()}
    roots, chained = set(), set()
    idles = set()
    for seat in antr["units"]:
        label = (seat["label"] or "").lower()
        if label not in seat_labels and not (body and label == CRYO_SEAT and CRYO_MAP):
            continue
        slots = [x["animation"] for x in seat["animations"]]
        for k in (SEAT_ENTER, SEAT_EXIT, SEAT_ACC_FB, SEAT_ACC_LR, SEAT_ACC_UD, SEAT_LOOK):
            if k < len(slots):
                chained.add(slots[k])
        first = True
        for cls in seat["weapons"]:
            clips = [x["animation"] for x in cls["animations"]]
            armed = any(ty["label"] for ty in cls["weapon types"])
            if clips and (first or armed):
                if clips[0] is not None and 0 <= clips[0] < len(names):
                    roots.add(clips[0])
                    for action in ("aim-still", "aim-move"):
                        found = related_clips(names, names[clips[0]], action)
                        if found:
                            roots.add(runtime_pick(names, base_name(names[found[0]])))
                if armed and len(clips) > SEAT_CLASS_AIMING_STILL:
                    roots.add(clips[SEAT_CLASS_AIMING_STILL])
            first = False
            if label == CRYO_SEAT:
                chained.update(clips)
    chained.update(x["animation"] for x in antr["unit damage"])
    chained.update(stand_seat(antr))
    _, rows = bake_stances(antr, index, airborne=True)
    for label, clips in rows.items():
        for k, c in enumerate(clips):
            if c < 0:
                continue
            if k == 0:
                roots.add(inv[c])
            if not body and label in labels:
                roots.add(inv[c])
                if k == 0:
                    idles.add(inv[c])
    for n in IDLE_NAMES:
        found = runtime_pick(names, n)
        if found >= 0:
            roots.add(found)
            idles.add(found)
            break
    for idle in idles:
        for action in ("move-front", "move-back", "move-left", "move-right", "aim-still", "aim-move"):
            found = related_clips(names, names[idle], action)
            if found and not body:
                roots.add(runtime_pick(names, base_name(names[found[0]])))
        found = in_seat_clips(names, names[idle], "crouch")
        if found and not body:
            roots.add(runtime_pick(names, base_name(names[found[0]])))
    for clip in (mouth_source_clip(antr), emotion_source_clip(antr)):
        if clip >= 0:
            roots.add(clip)
    fire_blob, fire_rep = bake_fire(antr, anims, fields, index)
    if fire_rep["with_clips"]:
        for label, clips in read_fire(fire_blob)["labels"].items():
            if body or label in labels:
                chained.update(inv[c] for c in clips if c >= 0)
    melee_blob, melee_rep = bake_melee(antr, anims, fields, clip_key_rows, index)
    if melee_rep["with_clips"]:
        for label, c in read_melee(melee_blob)["labels"].items():
            if c >= 0:   # every label: src/gameplay.c melee_def_of names the graph's melee classes outright (the sword class of a map whose elites carry none too), and DCMC keeps their rows
                chained.add(inv[c])
    roots.update(i for i, n in enumerate(names) if n in extra_names)
    roots.update(i for i, n in enumerate(names) if any(a in n for a in HELD_ACTIONS) and not any(c in n for c in cut))
    keep = {c for c in roots | chained if c is not None and c in index}
    todo = [c for c in keep if c in chained or base_name(names[c]).rsplit(" ", 1)[-1] not in LOOPED_ACTIONS]
    while todo:
        nxt = anims[todo.pop()].next
        if nxt is not None and nxt in index and nxt not in keep:
            keep.add(nxt)
            todo.append(nxt)
    return keep


def base_name(name):
    return name.split("%")[0]


def used_actor_rows(scn):
    """The actor palette rows a squad names, and the rows its starting locations override it with (convert_campaign.py package: k < max(counts), squad_location_row; encounters.c:3219): a row in neither never
    carries its weapon on this map."""
    rows = set()
    for enc in scn["encounters"]:
        for sq in enc["squads"]:
            rows.add(sq["actor type"])
            locations = sorted(sq["starting locations"], key=lambda location: not location["flags"] & 1)   # convert_campaign.squad_locations, required first
            placed = max(sq["normal diff count"], sq["insane diff count"])
            rows.update(location["actor type"] for location in (locations[:placed] if placed < len(locations) else locations) if placed > 0)
    rows.discard(-1)
    return rows


def pak_graph_clips(path):
    """anims.pak -> {antr tag index: the set of clip names of that DCN2 graph} (build_cinematics.py: a recorded path's clips must be in the graph of the unit that walks it)."""
    d = Path(path).read_bytes()
    out = {}
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        key, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        if (key & 0xF0000000) == 0x80000000 and d[off:off + 4] == b"DCN2":
            nn, cnt = struct.unpack_from("<HH", d, off + 4)
            table = off + 64 + ((nn * 2 + 3) & ~3)
            out[key & 0xFFFF] = {d[table + 48 * c:table + 48 * c + 32].split(b"\0")[0].decode("latin-1") for c in range(cnt)}
    return out


def pak_clip_names(path):
    """anims.pak -> the set of clip names of its DCN2 graphs (build_cinematics.py: a recorded path's clip must exist)."""
    d = Path(path).read_bytes()
    out = set()
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        key, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        if (key & 0xF0000000) == 0x80000000 and d[off:off + 4] == b"DCN2":
            nn, cnt = struct.unpack_from("<HH", d, off + 4)
            table = off + 64 + ((nn * 2 + 3) & ~3)
            out.update(d[table + 48 * c:table + 48 * c + 32].split(b"\0")[0].decode("latin-1") for c in range(cnt))
    return out

# TP2b (FIREFIGHT's third person Chief; Halo: DCE DEPARTURE): the clips of the player's graph the lean body graph leaves out and FIREFIGHT plays, in their own file assets_build/<map>/ffbody.bin
# ('DCFB' | antr u32 | a DCN2 of the same node tree holding only them; src/level.c ff_body_merge appends it to the graph for a FIREFIGHT run, src/anim.c anim_set_append). The campaign never reads it, so its
# headroom is untouched (the lead's ruling 2026-10-25). Maps: FIREFIGHT's hosts (src/level.c ff_hosts; ffmaw copies d40's folder).
FIREFIGHT_BODY_MAPS = frozenset({"c40", "d40", "b30", "a10", "a30", "a50", "b40", "c10", "c20", "d20"})   # the hosts + the OUTPOST contract maps (build_map.py ANIMS_FF_MAPS; bug report b8)
FFBODY_FILE = "ffbody.bin"
FFBODY_MELEE_CLASSES = ("rifle", "pistol", "missile", "support")   # the stand seat weapon classes: "stand <class> <label> melee" (weapon type slot 8, OpenCE bipeds.c:4366)
FFBODY_TURN_CLASSES = ("rifle", "pistol", "missile")               # "stand <class> turn-left / turn-right" (class slots 2 / 3)
FFBODY_CROUCH_CLASSES = ("rifle", "pistol")                        # (the loadout classes; +30.6 KB on d40, all three classes +46 KB; a rocket launcher crouches in its crouch idle) "crouch <class> move-front / back / left / right" (the crouch base seat, OpenCE units.c unit_animation_set_state :10236)
FFBODY_LAND_CLASSES = ("rifle", "pistol")                         # the loadout classes: +30.7 KB on d40 / b30 / ffmaw (6 clips: stand rifle and pistol, crouch rifle; lead 2026-10-25); the missile class and the unarmed column play on with the legs; add "missile" for its landings
FFBODY_MOVES = ("move-front", "move-back", "move-left", "move-right")
FFBODY_AIM_CLASSES = ("rifle", "pistol", "missile")             # "stand|crouch <class> aim-still / aim-move": the aiming screen overlays (9 to 15 frame grids) of the loadout classes (OpenCE slots 25 / 26)
# F-A10-BODY-LOCO: a10 hosts OUTPOST contracts but has no anims_ff.pak (A10_STEPS has no anims-ff step) and its campaign pak keeps the Chief's graph lean (no move clips: a10 BODY_TRIM_MAPS, F116),
# so the player's body stood in its idle pose and slid (b1 report). Only a10 bakes the stand moves here: every other FIREFIGHT map reads them from its own whole / safe graph.
FFBODY_STAND_MOVE_MAPS = frozenset({"a10"})
FFBODY_STAND_MOVE_CLASSES = ("rifle", "pistol", "missile")      # "stand <class> move-front / back / left / right" (Parity 2026-11-06: rocket launchers appear in FIREFIGHT from wave 5-6; the missile class is +11,952 B on a10)
FFBODY_CROUCH_IDLE_CLASSES = ("rifle", "pistol", "missile")      # "crouch <class> idle": the lean graph keeps no crouch idle, and without it the crouch seat has no clip at all (level.c ff_tp_seat_get: stance_crouch -1), so the crouch moves above never play


def firefight_body_extra(anims, keep, labels, stand_moves=False):
    """antr indices of the FIREFIGHT clips the lean graph (keep) lacks: the melee of each weapon label the map carries, the stand turns, the crouch seat's moves and the landings of both seats
    (the third person pose, src/firefight_tp.h fftp_pose), and with stand_moves (FFBODY_STAND_MOVE_MAPS) the stand seat's moves and the crouch idles of the weapon classes; usable clips only, in antr order."""
    want = []
    for i, a in enumerate(anims):
        if a.data is None or a.frames <= 0 or (keep is not None and i in keep):
            continue
        words = a.name.split("%")[0].split(" ")
        melee = len(words) == 4 and words[0] == "stand" and words[1] in FFBODY_MELEE_CLASSES and words[2] in labels and words[3] == "melee"
        turn = len(words) == 3 and words[0] == "stand" and words[1] in FFBODY_TURN_CLASSES and words[2] in ("turn-left", "turn-right")
        crouch = len(words) == 3 and words[0] == "crouch" and words[1] in FFBODY_CROUCH_CLASSES and words[2] in FFBODY_MOVES
        land = len(words) == 3 and words[0] in ("stand", "crouch") and words[1] in FFBODY_LAND_CLASSES and words[2] in ("land-soft", "land-hard")
        aim = len(words) == 3 and words[0] in ("stand", "crouch") and words[1] in FFBODY_AIM_CLASSES and words[2] in ("aim-still", "aim-move")
        stand_move = stand_moves and len(words) == 3 and words[0] == "stand" and words[1] in FFBODY_STAND_MOVE_CLASSES and words[2] in FFBODY_MOVES
        crouch_idle = stand_moves and len(words) == 3 and words[0] == "crouch" and words[1] in FFBODY_CROUCH_IDLE_CLASSES and words[2] == "idle"
        if melee or turn or crouch or land or aim or stand_move or crouch_idle:
            want.append(i)
    return want


def actor_palette_bipeds(scn):
    """The bipd tags the scenario ACTOR palette spawns (OpenCE actors/actor_definitions.c: actv `unit` -> the bipd the actor is created
    as, units/units.c unit_new reads its model + animation graph; actor_create_for_unit.  The encounter squads name palette entries, so a
    jackal / hunter / engineer exists in the map only through here, never in the biped palette).  Order of first use, no duplicates."""
    out, seen = [], set()
    for a in scn["actor palette"]:
        if not a["reference"]:
            continue
        unit = a["reference"].tag.node["unit"]
        t = unit.tag if unit else None
        if (t is not None and t.cls == "bipd" and t.index not in seen and t.node["model"] and t.node["animation graph"]
                and len(t.node["animation graph"].tag.node["nodes"])):   # a graph with no nodes (the engineer's) maps nothing
            seen.add(t.index)
            out.append(t)
    return out


def placed_biped_graphs(scn):
    """One default graph per mesh. OpenCE objects/objects.c object_new assigns the graph from the object tag,
    independently of its mesh; DC's shared model map keeps one default per model.
    Two real graphs on one mesh: the first palette entry wins, so a pose-only biped cannot replace it (a30
    marine_armored, then sitting_1 on the marine mesh; tests/test_anims_actor_palette.py).
    A cinematics\\ graph takes part in last-wins: it replaces a real default and a real graph replaces it
    (a10 model 1386: cyborg_unarmed 1393, then the cinematic cyborg 1911, the DCAR the cinematic path reads;
    c10 model 592: the cinematic marine_suicidal 1589 comes first, then the marine 633, which stays the default).
    Every pairing except the first-wins one above keeps the pre-e17dd52 last-wins result (player_body.py).
    """
    pairs, cinematic_default = {}, set()
    for e in scn["biped palette"]:
        o = e["name"].tag.node
        if o["model"] and o["animation graph"]:
            model, graph = o["model"].tag.index, o["animation graph"].tag
            is_cinematic = graph.path.startswith("cinematics\\")
            if model not in pairs or is_cinematic or model in cinematic_default:
                pairs[model] = graph.index
                if is_cinematic:
                    cinematic_default.add(model)
                else:
                    cinematic_default.discard(model)
    return pairs


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    global A10_TRIM, CRYO_MAP
    A10_TRIM = name == "a10" and "--no-a10-trim" not in argv   # 2026-11-01 (F116, scholar PASS): a10 is trimmed like every other map; --no-a10-trim bakes the old whole graphs (the golden of tests/test_a10_pak_unchanged.py)
    CRYO_MAP = any(t.path.lower().endswith("devices\\cryotube\\cryotube") for t in ht.load_map(name).tags)
    melee = name in MELEE_MAPS or "--melee" in argv
    actor_trim = name in ACTOR_TRIM_MAPS and (A10_TRIM or name != "a10") and "--no-actor-trim" not in argv and (name not in FIREFIGHT_BODY_MAPS or "--actor-trim-ff" in argv or A10_TRIM)   # the AI actors' graphs lean (actor_keep)
    trim = name in BODY_TRIM_MAPS and (A10_TRIM or name != "a10") and "--no-body-trim" not in argv   # the player's body graph lean (body_keep); --no-body-trim: the whole graph as before   # the AI melee clips (DCMC): a map that ports them; every other map's pak stays as it was
    root = ht.ROOT / "assets_build" / name
    m = ht.load_map(name)
    scn = m.find("scnr")[0].node
    pak = read_pak(root)
    mp = (root / "models.pak").read_bytes()
    models = {struct.unpack_from("<I", mp, 8 + 12 * i)[0] for i in range(struct.unpack_from("<I", mp, 4)[0])}
    by_index = {t.index: t for t in m.tags}

    # a30 lists marine_armored before sitting_1, which shares its mesh but has
    # no locomotion or vehicle clips. It must not replace the Marine default.
    pairs = placed_biped_graphs(scn)
    for t in m.tags:
        if t.cls == "bipd" and t.path in BIPEDS and t.node["model"] and t.node["animation graph"]:
            pairs[t.node["model"].tag.index] = t.node["animation graph"].tag.index
    actor_units = actor_palette_bipeds(scn)
    for t in actor_units:   # setdefault: a model the passes above already mapped keeps that graph (a30 marine_armored shares the marine model)
        pairs.setdefault(t.node["model"].tag.index, t.node["animation graph"].tag.index)
    # M4: the graphs of every biped the map can place or spawn get a DCDA, and `pairs` above is keyed by MODEL so a model used with
    # two graphs keeps only the last one (a10: the player's cyborg model 1386 has graphs 1393 and 1911, the empty cinematic x30).
    damage_graphs = {e["name"].tag.node["animation graph"].tag.index for e in scn["biped palette"] if e["name"].tag.node["animation graph"]}
    damage_graphs |= {t.node["animation graph"].tag.index for t in m.tags if t.cls == "bipd" and t.path in BIPEDS and t.node["animation graph"]}
    player_graphs = {t.node["animation graph"].tag.index for t in m.tags if t.cls == "bipd" and t.path in PLAYER_BIPEDS and t.node["animation graph"]}
    damage_graphs |= {t.node["animation graph"].tag.index for t in actor_units}   # DCDA for jackal / hunter / engineer graphs too
    damage_graphs |= player_graphs
    bipeds_of = {}   # antr tag -> every bipd tag of the map that uses it
    for t in m.tags:
        if t.cls == "bipd" and t.node["animation graph"]:
            bipeds_of.setdefault(t.node["animation graph"].tag.index, []).append(t)
    weapons =[e["name"].tag for e in scn["weapon palette"]] + [t for t in m.tags if t.cls == "weap" and t.path in WEAPONS]
    weapon_models = {}   # first person model tag -> antr tag
    for t in weapons:
        o = t.node
        if o["first person model"] and o["first person animations"]:
            weapon_models[o["first person model"].tag.index] = o["first person animations"].tag.index
    arms = [t.index for t in m.tags if t.cls == "mode" and t.path == ARMS]

    machines = {}   # machine model tag -> antr tag (scenario machine palette: doors, platforms, lights, cryotubes)
    for e in scn["machine palette"]:
        o = e["name"].tag.node
        if o["model"] and o["animation graph"]:
            machines[o["model"].tag.index] = o["animation graph"].tag.index
    for mt in [k for k in machines if k in pairs or k in weapon_models]:
        del machines[mt]   # a model already baked as a biped / weapon keeps that role

    biped_graphs = set(pairs.values()) | player_graphs | {t.node["animation graph"].tag.index for t in m.tags
                                                          if t.cls == "bipd" and t.path in BIPEDS and t.node["animation graph"]}
    vehicles = {}   # --vehicles: vehicle model tag -> antr tag (scenario vehicle palette: warthog, banshee, pelican, c_dropship, lifepod_entry, lifepod)
    seat_labels = set()   # the palette vehicles' seat labels, lower case: what a rider graph is asked for
    if "--vehicles" in argv:
        for e in scn["vehicle palette"]:
            o = e["name"].tag.node
            seat_labels |= {(seat["label"] or "").lower() for seat in o["seats"] if seat["label"]}
            if o["model"] and o["animation graph"]:
                vehicles[o["model"].tag.index] = o["animation graph"].tag.index
        seat_labels -= {"stand", "crouch"}   # a biped's own locomotion seats (lifepod_entry's `cyborg stand`): the stance rows (DCWC) cover them
        for mt in [k for k in vehicles if k in pairs or k in weapon_models or k in machines]:
            del vehicles[mt]   # a model already baked as a biped / weapon / machine keeps that role

    jobs = [(mt, mt, at) for mt, at in sorted(pairs.items())] + [(wm, wm, at) for wm, at in sorted(weapon_models.items())]
    jobs += [(ARMS_KEY | wm, arms[0], at) for wm, at in sorted(weapon_models.items()) if arms]
    jobs += [(mt, mt, at) for mt, at in sorted(machines.items())]
    jobs += [(mt, mt, at) for mt, at in sorted(vehicles.items())]
    graphs, rows, blobs, report, device_done = {}, [], bytearray(), {}, set()
    vehicle_done = set()
    graph_blobs = {}   # antr tag -> its DCN2 blob (for the seat clip report)
    decoded = {}   # antr tag -> anim_lib.load_antr clips (decoding is the slow part; the biped graphs are read twice)

    def clips_of(at):
        if at not in decoded:
            decoded[at] = al.load_antr(pak[at][1])[1]
        return decoded[at]

    palette_labels = {(seat["label"] or "").lower() for e in scn["vehicle palette"] for seat in e["name"].tag.node["seats"] if seat["label"]} - {"stand", "crouch"}
    actor_labels = actor_graph_labels(scn)   # antr tag -> the weapon labels its actors carry on this map
    diet = name in DIET_MAPS and "--out-name" not in argv   # the campaign pak only: anims_ff.pak stays whole
    used_labels = actor_graph_labels(scn, used_actor_rows(scn)) if diet else {}
    keep_of = {}   # antr tag -> the clips of the player's body graph that are baked (body_keep); None: the whole graph

    def keep_for(at):
        """The player's graph of a BODY_TRIM_MAPS map is baked lean when no AI actor and no biped but the player's (cyborg, cyborg_unarmed) uses it (the cyborg is the Chief, never an
        actor: tests/test_body_graph_trim.py checks every built map).  Every table of that graph is then indexed through index_of."""
        if at not in keep_of and actor_trim and at in actor_labels and at not in player_graphs and at in {t.node["animation graph"].tag.index for t in actor_units}:
            keep_of[at] = actor_keep(by_index[at].node, clips_of(at), clip_fields(pak[at][1]), clip_keys(pak[at][1]), usable_index(clips_of(at)), melee, palette_labels,
                                     actor_labels[at] | {""})
            if diet:
                keep_of[at] &= reader_keep(by_index[at].node, clips_of(at), clip_fields(pak[at][1]), clip_keys(pak[at][1]), usable_index(clips_of(at)), palette_labels,
                                           used_labels.get(at, set()) | {""}, READER_NAMES[name].get(by_index[at].path, ()), False, DIET_CUT.get(name, ()))
            if by_index[at].path in MAP_CLASS_CUT.get(name, {}) and "--no-actor-trim" not in argv:   # F-D40-ELITE-SWORD-DROP
                before = len(keep_of[at])
                keep_of[at] = class_cut(by_index[at].node, clips_of(at), usable_index(clips_of(at)), keep_of[at], palette_labels, MAP_CLASS_CUT[name][by_index[at].path])
                print(f"  class cut {by_index[at].path}: {before - len(keep_of[at])} clips of the classes no actor carries")
            if A10_TRIM: print(f"  actor trim {by_index[at].path}: keeps {len(keep_of[at])} of {len(clips_of(at))} clips")
        if at not in keep_of:
            lean = (trim and at in player_graphs and len(by_index[at].node["unit damage"])
                    and at not in {t.node["animation graph"].tag.index for t in actor_units}
                    and all(t.path.startswith(PLAYER_BIPEDS) for t in bipeds_of.get(at, [])))   # cyborg and cyborg_unarmed: the Chief, one model, one graph
            keep_of[at] = None
            if lean:
                anims = clips_of(at)
                keep_of[at] = body_keep(by_index[at].node, anims, clip_fields(pak[at][1]), clip_keys(pak[at][1]), usable_index(anims), melee, palette_labels,
                                         "--body-trim-safe" in argv, CINE_BODY_CLIPS.get(name, ()))
                if diet:
                    keep_of[at] &= reader_keep(by_index[at].node, anims, clip_fields(pak[at][1]), clip_keys(pak[at][1]), usable_index(anims), palette_labels, set(),
                                               READER_NAMES[name].get(by_index[at].path, ()), True)
        return keep_of[at]

    def index_of(at):
        return usable_index(clips_of(at), keep_for(at))

    def add(key, blob):
        if any(r[0] == key for r in rows):
            raise ValueError(f"anims.pak key {key:#x} is already taken (DCVS shares the DCDV prefix: one antr cannot be a machine and a vehicle)")
        if name in SHARE_CLIP_MAPS and "--out-name" not in argv and blob[:4] == b"DCN2":
            whole, blob = blob, share_equal_clips(blob)
            print(f"  shared clips {key:#x}: {check_shared_clips(whole, blob)} B saved")
        while len(blobs) % 32:
            blobs.append(0)
        rows.append((key, len(blobs), len(blob)))
        blobs.extend(blob)

    def add_fire(at):
        """the biped graph's DCFA (AI fire / charged / chamber overlays); no row when the graph has none, the runtime then plays no overlay"""
        blob, rep = bake_fire(by_index[at].node, clips_of(at), clip_fields(pak[at][1]), index_of(at))
        if not rep["with_clips"]:
            print(f"  fire   {by_index[at].path:47} no fire / charged / chamber overlay: no DCFA")
            return
        add(FIRE_KEY | at, blob)
        report[f"fire {by_index[at].path}"] = dict(rep, antr_tag=at)
        print(f"  fire   {by_index[at].path:47} {rep['with_clips']:2}/{len(rep['labels'])} weapon labels, {rep['chains']} chain clips, {rep['bytes']} B"
              + (f"  DROPPED {rep['dropped']}" if rep["dropped"] else "") + (f"  NOT OVERLAY {rep['not_overlay']}" if rep["not_overlay"] else ""))

    def add_melee(at):
        """the biped graph's DCMC (the melee attack clip per weapon label); no row when no label has one, the runtime then plays no swing clip"""
        anims = clips_of(at)
        blob, rep = bake_melee(by_index[at].node, anims, clip_fields(pak[at][1]), clip_keys(pak[at][1]), index_of(at))
        if not rep["with_clips"]:
            print(f"  melee  {by_index[at].path:47} no melee attack clip: no DCMC")
            return
        add(MELEE_KEY | at, blob)
        report[f"melee {by_index[at].path}"] = dict(rep, antr_tag=at)
        print(f"  melee  {by_index[at].path:47} {rep['with_clips']:2}/{len(rep['labels'])} weapon labels, {len(rep['chains'])} chain clips, {rep['bytes']} B"
              + (f"  DROPPED {rep['dropped']}" if rep["dropped"] else ""))

    for key, mt, at in jobs:
        if mt not in models or at not in pak:
            continue
        machine, vehicle = key in machines, key in vehicles
        device = machine or vehicle
        if device and at in graphs and len(graphs[at]) != len(by_index[mt].node["nodes"]):
            print(f"  SKIP  {by_index[mt].path}: graph {by_index[at].path} was baked for another node layout")
            report[f"device {by_index[mt].path}"] = {"model_tag": mt, "antr_tag": at, "skipped": "graph node count differs from the model"}
            continue
        if at not in graphs:
            blob, count, names = bake_graph(pak[at][1], by_index[mt].node["nodes"] if device else None, tag_flags=bool(vehicle),
                                            tag_flag_clips={mouth_source_clip(by_index[at].node)}, keep=keep_for(at))
            graphs[at] = names
            graph_blobs[at] = blob
            add(GRAPH_KEY | at, blob)
            report[f"graph {by_index[at].path}"] = {"antr_tag": at, "nodes": len(names), "animations": count, "bytes": len(blob)}
            print(f"  graph {by_index[at].path:48} {len(names):3} nodes {count:4} anims {len(blob) / 1024:8.1f} KB")
            if mt in pairs and by_index[at].node["units"]:   # a biped graph: its stand seat weapon classes
                stance, stance_rows = bake_stances(by_index[at].node, index_of(at), airborne=melee)
                add(STANCE_KEY | at, stance)
                add(MOUTH_KEY | at, bake_mouth(by_index[at].node, index_of(at), emotion=bool(melee or A10_TRIM)))
                if name in FIREFIGHT_BODY_MAPS:
                    aim_blob, aim_rows = bake_aim(by_index[at].node, index_of(at))
                    add(AIM_KEY | at, aim_blob)
                    report[f"aim {by_index[at].path}"] = {"rows": len(aim_rows), "bytes": len(aim_blob)}
                report[f"stances {by_index[at].path}"] = {label or "unarmed": list(v) for label, v in stance_rows.items()}
                add_fire(at)
                if melee:
                    add_melee(at)
        synthesised = device and not len(by_index[at].node["nodes"])
        mapped, missing = bake_map(at, graphs[at], by_index[mt].node["nodes"], identity=synthesised)
        add(key, mapped)
        label = by_index[mt].path + (f" (hands for {key & 0xFFFFFF})" if key & ARMS_KEY else "")
        report[label] = {"model_tag": mt, "antr_tag": at, "unmapped_nodes": missing}
        print(f"  map   {label:48} {len(by_index[mt].node['nodes']):3} nodes, {missing} without a graph node")
        if vehicle and at not in vehicle_done:
            vehicle_done.add(at)
            _, anims = al.load_antr(pak[at][1], model_nodes=by_index[mt].node["nodes"])
            index = usable_index(anims)
            blob, info = bake_vehicle(by_index[at].node, anims, index)
            add(VEHICLE_KEY | at, blob)
            report[f"vehicle {by_index[at].path}"] = dict(info, antr_tag=at, model_tag=mt, synthesised_nodes=synthesised, bytes=len(blob),
                                                          clips=device_report(anims, index))
            print(f"  vehicle {by_index[at].path:46} steering {info['steering']} ({info['steering_frames']} frames, bound {info['yaw_bound']:.4f}) "
                  f"ground-speed {info['ground_speed']} ({info['ground_speed_frames']}) suspension {len(info['suspensions'])}"
                  + (f" DROPPED {info['dropped']}" if info["dropped"] else "") + (f" {info['steering_note']}" if info["steering_note"] else ""))
        if machine and at not in device_done:
            device_done.add(at)
            _, anims = al.load_antr(pak[at][1], model_nodes=by_index[mt].node["nodes"])
            index = usable_index(anims)
            position, power = al.device_animations(by_index[at].node)
            add(DEVICE_KEY | at, bake_devices(position, power, index))
            clips = device_report(anims, index)
            p_new, w_new = (index.get(x, -1) if x >= 0 else -1 for x in (position, power))
            report[f"device {by_index[at].path}"] = {"antr_tag": at, "model_tag": mt, "synthesised_nodes": synthesised,
                                                     "position_anim": p_new, "power_anim": w_new, "clips": clips}
            dropped = [c["name"] for c in clips if not c["baked"]]
            moved = [c["name"] for c in clips if c.get("frame0_identity") is False]
            print(f"  device {by_index[at].path:47} position {p_new} power {w_new}"
                  + (f" DROPPED {dropped}" if dropped else "") + (f" FRAME0 NOT IDENTITY {moved}" if moved else ""))

    for at in sorted(damage_graphs):
        if at not in pak or not len(by_index[at].node["unit damage"]):
            continue
        node = by_index[at].node
        if at not in graphs and at not in player_graphs:
            continue   # a graph no model chose above (the wounded marines' poses share the marine model): that model draws with the marine graph
        if at not in graphs:   # the player's graph, lost by the model->graph map above: bake it for its death clips and stance table
            blob, count, names = bake_graph(pak[at][1], tag_flag_clips={mouth_source_clip(node)}, keep=keep_for(at))
            graphs[at] = names
            graph_blobs[at] = blob
            add(GRAPH_KEY | at, blob)
            report[f"graph {by_index[at].path}"] = {"antr_tag": at, "nodes": len(names), "animations": count, "bytes": len(blob),
                                                    "note": "biped graph without a model map in this pak (damage animations only)"}
            print(f"  graph {by_index[at].path:48} {len(names):3} nodes {count:4} anims {len(blob) / 1024:8.1f} KB  (no model map)")
            if node["units"]:
                stance, stance_rows = bake_stances(node, index_of(at), airborne=melee)
                add(STANCE_KEY | at, stance)
                add(MOUTH_KEY | at, bake_mouth(node, index_of(at), emotion=bool(melee or A10_TRIM)))
                if name in FIREFIGHT_BODY_MAPS:
                    aim_blob, aim_rows = bake_aim(node, index_of(at))
                    add(AIM_KEY | at, aim_blob)
                    report[f"aim {by_index[at].path}"] = {"rows": len(aim_rows), "bytes": len(aim_blob)}
                report[f"stances {by_index[at].path}"] = {label or "unarmed": list(v) for label, v in stance_rows.items()}
                add_fire(at)
                if melee:
                    add_melee(at)
        anims = clips_of(at)
        index = index_of(at)
        table = [x["animation"] for x in node["unit damage"]]
        variants = [damage_variant(t.index, t.node) for t in bipeds_of.get(at, [])]
        if not variants:
            continue
        blob, rep = bake_damage(table, stand_seat(node), anims, clip_fields(pak[at][1]), index, variants, [h for h in dive_heads(node, actor_labels[at]) if h in index] if at in actor_labels else (), moves=at in actor_labels)   # moves: the AI graphs' move clip speeds (F-AI-SPEED step 2). Only the dive clips the pak keeps: a trimmed graph (a10) bakes no root motion for clips it does not hold (no RAM added)
        if not rep["table_populated"] and rep["airborne_dead"] < 0 and rep["landing_dead"] < 0:
            print(f"  damage {by_index[at].path:47} no death or ping clip at all: no DCDA (the runtime keeps its old behaviour)")
            continue
        add(DAMAGE_KEY | at, blob)
        report[f"damage {by_index[at].path}"] = dict(rep, antr_tag=at, bipeds=[by_index[v["tag"]].path for v in rep["variants"]])
        print(f"  damage {by_index[at].path:47} {rep['table_populated']:3}/176 table, {rep['damage_clips']:2} clips, {rep['bytes'] / 1024:5.1f} KB, "
              f"{len(rep['variants'])} biped(s)" + ("" if rep["variants_identical"] else "  THRESHOLDS DIFFER between the bipeds (per-tag rows)")
              + (f"  DROPPED {rep['dropped']}" if rep["dropped"] else "") + (f"  BAD FRAME INFO {rep['bad_frame_info']}" if rep["bad_frame_info"] else ""))
    for at in sorted(graphs):   # --vehicles: the biped graphs that can sit in a palette vehicle's seat get their seat clips (DCVS kind 1)
        if not seat_labels or at not in graph_blobs or at not in biped_graphs or not len(by_index[at].node["units"]):
            continue   # a vehicle's or machine's graph is no rider
        anims = clips_of(at)
        blob, seats = bake_riders(by_index[at].node, index_of(at), seat_labels)
        if blob is None:
            continue
        sizes = clip_bytes(graph_blobs[at])
        used = {x[k] for x in seats for k in ("enter", "exit", "idle", "acc_fb", "acc_lr", "acc_ud", "look") if x[k] >= 0}
        add(VEHICLE_KEY | at, blob)
        report[f"riders {by_index[at].path}"] = {"antr_tag": at, "seats": seats, "bytes": len(blob), "graph_bytes": len(graph_blobs[at]),
                                                 "seat_clip_bytes": sum(sizes[c] for c in used), "seat_clips": len(used)}
        print(f"  riders {by_index[at].path:47} {len(seats):2} vehicle seats, {len(used):3} clips = {sum(sizes[c] for c in used) / 1024:6.1f} KB of the "
              f"{len(graph_blobs[at]) / 1024:.0f} KB graph (already resident), new data {len(blob)} B")
    import campaign_maps   # CUSTOM_CLIP_SOURCES: {base biped antr path: (level specific antr path, (clip names))}; campaign_maps/a50.py
    for base_path, (custom_path, clip_names) in sorted(getattr(campaign_maps.load(name), "CUSTOM_CLIP_SOURCES", {}).items()):
        base = next((t.index for t in m.tags if t.cls == "antr" and t.path == base_path), None)
        custom = next((t.index for t in m.tags if t.cls == "antr" and t.path == custom_path), None)
        if base is None or base not in graphs or custom is None or custom not in pak:
            continue   # the map has no such biped graph (or the clips' antr): nothing to play
        wanted = {c.lower() for c in clip_names}
        cnodes, canims = al.load_antr(pak[custom][1], decode_compressed=True)   # a level specific cutscene clip is stored compressed
        found = {i for i, a in enumerate(canims) if a.name.lower() in wanted and a.data is not None and a.frames > 0}
        if len({canims[i].name.lower() for i in found}) != len(wanted):
            raise ValueError(f"{custom_path} lacks usable custom clips {sorted(wanted - {canims[i].name.lower() for i in found})}")
        blob, count, names = bake_values(cnodes, canims, slots_of(pak[custom][1]), keep=found)
        if names != graphs[base]:
            raise ValueError(f"custom clips {custom_path} have another node list than {base_path}")
        shadowed = {c.lower() for c in clip_names} & {a.name.lower() for a in clips_of(base)}
        if shadowed:
            raise ValueError(f"custom clips {sorted(shadowed)} are named like clips of {base_path}: anim_find would reach the base clip")
        add(CUSTOM_KEY | base, blob)
        report[f"custom {base_path}"] = {"antr_tag": base, "source": custom_path, "clips": sorted(clip_names), "bytes": len(blob)}
        print(f"  custom {base_path:47} {len(found)} clips from {custom_path}: {len(blob) / 1024:.1f} KB")
    ffbody = root / FFBODY_FILE
    made_ffbody = False
    if name in FIREFIGHT_BODY_MAPS:
        labels = {(t.node["label"] or "").lower() for t in weapons} - {""}
        for at in sorted(player_graphs):
            if at not in pak or keep_of.get(at) is None:
                continue   # no lean graph: the whole graph is baked, nothing to add
            extra = firefight_body_extra(clips_of(at), keep_of[at], labels, stand_moves=name in FFBODY_STAND_MOVE_MAPS)
            if not extra:
                continue
            blob, count, _ = bake_graph(pak[at][1], keep=set(extra))
            ffbody.write_bytes(b"DCFB" + struct.pack("<I", at) + blob)
            made_ffbody = True
            report[f"ffbody {by_index[at].path}"] = {"antr_tag": at, "clips": [clips_of(at)[i].name for i in extra], "bytes": len(blob) + 8}
            print(f"  ffbody {by_index[at].path:47} {count} FIREFIGHT clips (melee, turns, crouch moves, landings), {(len(blob) + 8) / 1024:.1f} KB in {FFBODY_FILE}")
            break
    if not made_ffbody and ffbody.exists():   # never deleted (AGENTS.md): harmless, the runtime skips clips the graph already has and another graph's file
        print(f"  ffbody {FFBODY_FILE} of an earlier bake left in place (not this bake's: the runtime ignores it when it does not fit)")
    hdr =(8 + 12 * len(rows) + 31) & ~31
    out = bytearray(b"DCAP" + struct.pack("<I", len(rows)))
    for key, off, size in rows:
        out += struct.pack("<III", key, hdr + off, size)
    out += b"\0" * (hdr - len(out)) + blobs
    out_name = argv[argv.index("--out-name") + 1] if "--out-name" in argv else "anims.pak"   # build_map's anims-ff step: the FIREFIGHT-only whole copy, anims_ff.pak (+ anims_ff.json)
    (root / out_name).write_bytes(out)
    (root / out_name.replace(".pak", ".json")).write_text(json.dumps(report, indent=1))
    print(f"{out_name} {len(out) / 1048576:.2f} MB, {len(graphs)} graphs, {len(rows) - len(graphs)} model maps")


if __name__ == "__main__":
    main(sys.argv[1:])
