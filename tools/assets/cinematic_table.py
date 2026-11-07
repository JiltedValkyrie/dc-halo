#!/usr/bin/env python3
"""The fidelity table of a map's baked cutscene scenes (build_cinematics.py), one markdown file per scene.

  python tools/assets/cinematic_table.py --map d40 [--out docs/cutscenes]

The scene is compiled again with a tracer around build_cinematics.Compiler.eval: every statement the scene's scripts run is one row, in
script order, with the scene tick it runs at (tick-exact: the compiler's own clock), the thread (the script it is in), the statement, where
OpenCE defines the hs function (source/hs/hs.c: the definition line, its evaluator, the C function the evaluator calls and that function's
file:line, found by searching the OpenCE source), the cinematics.bin ops it became and a status:

  CONFIRMED   the port plays it as OpenCE does (the op named, or pure timing / control flow the compiler folds)
  DEPARTURE   played differently, the reason given (a Dreamcast or baked-scene constraint)
  HYPOTHESIS  played, but the port's result is not verified against OpenCE yet
  MISSING     not played; the reason and the owner given

Then the sounds, the actors with their OpenCE level of detail rule (render_objects.c object_get_level_of_detail_pixels) and the port's, and an
acceptance checklist with timestamps for the boot. The scripts are the scenario's compiled hs (assets_build/<map>/campaign/scripts.json): the
HSC text is not in OpenCE, so a row names the script and the syntax node datum instead of a source line.
"""
import argparse
import json
import re
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(Path(__file__).resolve().parent))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
import build_cinematics as bc  # noqa: E402
import campaign_maps  # noqa: E402
from inspect_campaign import expression_text  # noqa: E402

sys.path.append(str(ROOT / "tests"))
from opence_path import UNAVAILABLE, opence_source  # noqa: E402   OPENCE_SOURCE (environment or config/config.local)

OPENCE = opence_source()   # None when OPENCE_SOURCE is not set or not on this machine
OP_NAMES = {v: k for k, v in vars(bc).items() if k.isupper() and isinstance(v, int) and 1 <= v <= 42 and k not in ("MAX_PATHS", "PATH_NAME", "MAX_VPATHS")}
STRUCTURE = {"begin", "begin_random", "if", "set", "=", "!=", ">", "<", ">=", "<=", "+", "-", "*", "/", "and", "or", "not"}
PREDICATES = {"camera_time", "sound_impulse_time", "unit_get_custom_animation_time", "recording_time", "game_difficulty_get_real", "scenery_get_animation_time", "ai_command_list_status",
              "player0", "player1", "players"}
# functions the compiler does not emit, with what that means. (status, reason)
NOT_EMITTED = {
    "cinematic_start": ("CONFIRMED", "the baked scene is the port's cinematic mode: letterbox, player input and HUD off (level.c play_campaign_scene)"),
    "cinematic_stop": ("CONFIRMED", "the scene's end; its near clip reset is the NEAR 0 row"),
    # b40 extraction (2026-11-05, F86): OpenCE main/main.c:929 main_won_map only sets won_map (and clears saving_map); the scene's last statement and game_win_script's own
    # (game_won) after `(if (cinematic_skip_start) (cutscene_extraction))` are the same moment, so the one campaign event "win" (convert_campaign.py: game_won -> event win,
    # campaign_maps/b40.py SKIPPABLE_BODIES) is the OpenCE result (tests/test_campaign_b40.py test_game_won_is_reachable). c20's scene row is run by the VM instead (its option vm).
    "game_won": ("CONFIRMED", "the level's win: OpenCE main/main.c:929 main_won_map sets won_map; the campaign script game_win_script runs the one `win` event right after the scene (convert_campaign.py game_won, campaign_maps/b40.py), the same moment as this last statement"),
    "camera_control": ("CONFIRMED", "the scene's camera is the scripted camera throughout"),
    "print": ("CONFIRMED", "a console print: nothing on screen in OpenCE either"),
    "object_pvs_activate": ("DEPARTURE", "the port draws every scene actor whatever the PVS (cinematic_models bypasses cluster reach)"),
    # d20 insertion pvs_rifle (2026-11-05): OpenCE objects.c:550 only sets the ACTIVATING cluster (objects.c:620 objects_get_activating_cluster_index -> players.c:1815
    # players_compute_combined_pvs): which objects update, not what is drawn (render.c structure_visibility_find_camera uses the camera's own leaf)
    "object_pvs_set_object": ("DEPARTURE", "object activation only (objects.c:550 -> :582 objects_get_activating_cluster_index -> players.c:1815 combined PVS: which objects update, not what is drawn); a baked scene updates every actor"),
    "unit_suspended": ("DEPARTURE", "no unit physics in a baked scene: the units are posed by their clips and paths"),
    "ai_attach_free": ("DEPARTURE", "no AI in a baked scene: the biped exists from its object_create; its command lists are baked walks"),
    # d20 cinematic_outro / outro_banshees (2026-11-05): `(if (> (list_count (players)) 1) both Banshees, else (if (vehicle_test_seat_list ending_banshee1 "b-driver" (players)) Banshee 1, destroy 2; else Banshee 2, destroy 1))`.
    # The port is a single player game (co-op is out of scope), so the one-player branch is the OpenCE result: the compiler takes it (build_cinematics.py: list_count is not folded, 0 or 1 is not > 1;
    # vehicle_test_seat_list answers by the vehicle vehicle_load_magic seated (player0) in) and the scene plays ending_banshee1 and destroys ending_banshee2.
    "list_count": ("CONFIRMED", "(players) is the one player of the port's single player game, so the `> 1` branch (co-op: both Banshees) is not taken; the compiler takes the one-player branch (hs/hs.c:6158 object_list_count_evaluate)"),
    "vehicle_test_seat_list": ("CONFIRMED", "true for the Banshee the single player was loaded into (units/units.c:1688 unit_scripting_vehicle_test_seat_list: a unit of the list sits in that seat): the compiler answers by the vehicle vehicle_load_magic seated (player0) in, so Banshee 1 plays and Banshee 2 is destroyed"),
    "unit": ("CONFIRMED", "hs `unit` hands the object's unit on: a scene object is one thing, the compiler takes the object itself"),
    "cinematic_screen_effect_start": ("MISSING", "screen filters: owned by session b1"),
    "cinematic_screen_effect_stop": ("MISSING", "screen filters: owned by session b1"),
    "cinematic_screen_effect_set_filter": ("MISSING", "screen filters: owned by session b1"),
    "cinematic_screen_effect_set_filter_desaturation_tint": ("MISSING", "screen filters: owned by session b1"),
    "cinematic_screen_effect_set_convolution": ("DEPARTURE", "DEPARTURE F-X1-CONVOLUTION (Lead ruling 2026-11-04): needs a front-buffer read or render-to-texture (150-600 KB VRAM, 3+ ms), no cheap PVR form; not compiled, the scene shows the tint / flash only"),
    "rasterizer_model_ambient_reflection_tint": ("HYPOTHESIS", "OP_MODEL_TINT -> cinematic_frame_t.model_tint (alpha red green blue; rasterizer_xbox_models.c:543, used by the model pass :2155-2175 while any is > 0); the scene renderer's env pass reading it is dc-halo-graphics' (level.c)"),
    "device_set_power": ("MISSING", "devices do not run inside a baked scene"),
    "unit_set_emotion_unused": ("DEPARTURE", "a10 only: the face keeps its neutral pose and the mouth follows the voice (a10 is frozen, its cinematics pak must stay byte-identical, so build_cinematics.py skips unit_set_emotion there). Every other map bakes OP_EMOTION (src/cinematic.c, OpenCE units.c:4089 unit_set_emotion: the stand seat's emotions overlay clip at that frame)"),
    "vehicle_hover": ("DEPARTURE", "a baked scene poses its vehicles from the recorded path / animation and runs no vehicle physics: OpenCE vehicle_hover (hs.c:10727, units/vehicles.c:371 vehicle_hover, flag 1 skips the physics and holds the pose) has nothing to change here: false before a recording releases a hold nothing applies, true after one holds the last pose, which is what the baked track already does; the jets / hover texanim inputs read 1 while a clip poses the ship (level.c)"),
    "unit_set_seat": ("MISSING", "not compiled: the object is not a biped actor of the scene"),
    "cinematic_suppress_bsp_object_creation": ("HYPOTHESIS", "CODED, baked in window 4 (d40 cinematics.bin), boot pending (the OpenCE side is confirmed: hs.c:10245, cinematics.c:228, objects/object_types.c:1170): scene flag CINEMATIC_SCENE_NO_BSP_OBJECTS (build_cinematics.py option suppress_bsp_objects, d40.py); the baked scene then draws none of the BSP's placed rows (draw_models only), only its own cast"),
    "effect_new_on_object_marker": ("MISSING", "not compiled: the object is not an actor of the scene"),
    "cinematic_show_letterbox": ("DEPARTURE", "a baked scene always draws its fixed letterbox bars (level.c play_campaign_scene); the argument is ignored"),
    "show_hud": ("DEPARTURE", "the HUD is never drawn in a baked scene (level.c: hud_game_frame needs walk mode, not cinema_mode); a show_hud true is ignored, a false is what the port does anyway"),
    "ai_kill": ("DEPARTURE", "no AI or damage in a baked scene: the unit is a posed actor (its death is its clip), nothing to kill"),
    "ai_kill_silent": ("DEPARTURE", "no AI or damage in a baked scene: the unit is a posed actor"),
    "ai_erase": ("DEPARTURE", "no AI in a baked scene: the squad's units are posed actors the scene creates and destroys itself"),
    "ai_erase_all": ("DEPARTURE", "no AI in a baked scene: nothing but the scene's own actors exists"),
    "ai_attach": ("DEPARTURE", "no AI in a baked scene: the unit is a posed actor (ai_attach_free likewise)"),
    "ai_set_blind": ("DEPARTURE", "no AI in a baked scene (nothing perceives)"),
    "ai_set_deaf": ("DEPARTURE", "no AI in a baked scene (nothing perceives)"),
    "object_cannot_take_damage": ("DEPARTURE", "no damage in a baked scene (nothing shoots)"),
    "object_can_take_damage": ("DEPARTURE", "no damage in a baked scene (nothing shoots)"),
    "numeric_countdown_timer_set": ("HYPOTHESIS", "OP_COUNTDOWN -> cinematic_frame_t.countdown_ms; the d40 countdown display's digits (convert_models numeric limit 255) read it (level.c numeric_entry, shaders.c:735-840 numeric_countdown_timer_get); not booted"),
    "numeric_countdown_timer_stop": ("HYPOTHESIS", "OP_COUNTDOWN aux 1 (see numeric_countdown_timer_set)"),
    "numeric_countdown_timer_restart": ("HYPOTHESIS", "OP_COUNTDOWN aux 2 (see numeric_countdown_timer_set)"),
    "breakable_surfaces_enable": ("DEPARTURE", "no damage in a baked scene: nothing breaks a BSP surface, so enabling or disabling breaking has no visible effect there (the level's own glass state is not touched)"),
    "breakable_surfaces_reset": ("DEPARTURE", "no damage in a baked scene: no surface is broken to restore; the level's broken glass is not restored by the scene (not verified)"),
    "object_pvs_clear": ("DEPARTURE", "the port draws every scene actor whatever the PVS (cinematic_models bypasses cluster reach), so clearing the PVS camera has nothing to undo"),
    "object_type_predict": ("DEPARTURE", "a resource prefetch only (objects.c:666 object_definition_predict -> predicted_resources_precache): no visible effect; the port loads the scene's models before the scene starts (preload_scene_models)"),
    "objects_predict": ("DEPARTURE", "a resource prefetch only (hs_library_external.c:689 hs_objects_predict -> objects.c:678 object_predict): no visible effect; the port loads the scene's models before the scene starts"),
    "game_skip_ticks": ("CONFIRMED", "main.c:1650 main_skip -> :2045 main_skip_private: game time runs N ticks ahead of the world, so every later script event is N ticks earlier (build_cinematics apply_game_skips); the tick column is script time"),
    "object_pvs_set_camera": ("DEPARTURE", "the port draws every scene actor whatever the PVS (cinematic_models bypasses cluster reach)"),
    "rasterizer_lights_reset_for_new_map": ("DEPARTURE", "clears OpenCE's rasterizer light list for the new map; the port builds the scene's lights again at every BSP load"),
    "render_lights": ("MISSING", "object lights (objects/object_lights.c:845 lights_enable) are not switched by the scene: the port's dynamic lights exist only at OBJECT LIGHTING 'ROOM + ALL LAMPS' and stay on there"),
    "ai_detach": ("DEPARTURE", "no AI in a baked scene (ai_script.c ai_scripting_detach_unit): the unit is a posed actor"),
    "time_code_show": ("CONFIRMED", "a debug time code: off in OpenCE release builds"),
    "time_code_start": ("CONFIRMED", "a debug time code: off in OpenCE release builds"),
    "ai_command_list_by_unit": ("DEPARTURE", "no AI in a baked scene: a list the walk and flight simulators do not drive (a look-only list: look, look object, look player) is not played. OpenCE evidence for the look-only lists: units.c:11603-11607 lays the looking screen (the head turn) only on a unit that holds a weapon or is a player, and not on a vehicle seat, so the weapon-less monitor shows no head turn there either; whether the list turns its body (facing) is NOT verified"),
}
APPROXIMATED = {   # approximation counters of a statement that did emit rows -> (status, reason)
    "permutation_is_object_variant": ("DEPARTURE", "object_set_permutation becomes the actor's variant number (the permutation's own, objects.c object_permute_region): that variant's permutation in every region, variant 0 shows the region's first ordinary permutation again"),
    "permutation_not_in_model": ("MISSING", "the model has no permutation of that name"),
    "command_list_walked_without_ai": ("DEPARTURE", "the command list walked without AI: each go to is forward throttle at the unit's own move clip, no pathfinding, the set radius not honoured"),
    "command_list_walk_clip_of_another_weapon": ("DEPARTURE", "the unit has no walk clip of its own weapon class: the pistol walk"),
    "command_list_flown_without_ai": ("DEPARTURE", "the command list flown without AI: OpenCE's flying biped physics (bipeds.c:2368 / :3889) at full throttle to each go to, braking to stop on it; the AI's own throttle easing is not reproduced"),
    "recorded_biped_root_motion_replayed": ("HYPOTHESIS", "the recorded unit control walked by recorded_paths.simulate_biped (root motion of the unit's clips)"),
    "recorded_vehicle_path_replayed": ("HYPOTHESIS", "the recorded controls run through the vehicle physics offline"),
    "recorded_ground_vehicle_idle_not_baked": ("DEPARTURE", "a recording of zero controls: the vehicle stands where it was teleported (OpenCE lets the vehicle physics settle its suspension on the floor; the port draws the placed pose)"),
    "recorded_unit_controls_not_replayed": ("MISSING", "the recording is not replayed: the unit holds its pose"),
    "held_weapon": ("DEPARTURE", "the unit's initial weapon is an attached object at the hand marker in OpenCE (units.c:7675 unit_ready_desired_weapon, objects.c:4126); the port draws the weapon's impostor card there, as for a gameplay actor (user ruling 2026-10-22: no 3D weapons for non-hero characters, level.c capture_cine_held -> draw_held_cards, docs/IMPOSTORS.md held weapons)"),
    "weapon_in_non_hero_hand_is_a_card": ("DEPARTURE", "a weapon model attached to a character other than Cortana and the captain is drawn as its impostor card at the hand marker, not as the 3D object (user ruling 2026-10-22, the gameplay held weapon path: level.c capture_cine_held -> draw_held_cards)"),
    "first_person_camera": ("HYPOTHESIS", "the camera at the unit's camera position (units.c:7413: standing, the origin up the standing camera height; seated, the seat's camera marker), looking along its aiming vector baked from the recording's aim controls with units.c:5905 angular_accelerate_to_position (OpenCE turns a unit with an aiming screen by unit_euler_aiming_update, :5848, same limits), up from forward, 70 degrees; the unit and what it carries are not drawn (render_objects.c:497)"),
    "recorded_seated_unit_aim_only": ("DEPARTURE", "a seated unit: the recording turns its aim (the first person look track) and the body keeps its seat idle; OpenCE also plays the seat's aim pose"),
    "seated_unit_without_seat_clip": ("DEPARTURE", "the unit's graph has no seat of this label with a weapon class idle (units.c:8192 unit_set_or_test_seat_and_weapon_label, by index: build_cinematics.py seat_class_idle), or the clip is not in the baked set: it sits on the seat marker in its stand idle"),
    "effect_on_marker_not_followed": ("DEPARTURE", "the effect starts at the marker's world position and facing on the frame of the call (objects.c object_get_marker_by_name); OpenCE's effect_new_attached_from_markers attaches it to the node for its lifetime, the port's does not follow the node"),
    "effect_on_marker_object_parts_not_made": ("DEPARTURE", "the effect has object (proj) parts: the port makes none for an effect on a marker"),
    "unit_set_seat_idle_loop": ("CONFIRMED", "units.c:3677 unit_scripting_set_seat -> magic_seat_index, :10269 the desired base seat, :8151 '<seat> <weapon> idle' looping (ANIMATION value[2] = 1)"),
    "unit_set_seat_default_idle": ("CONFIRMED", "units.c:3677: the seat is the default stand (or none: 'combat' is not a base seat label, :7779), so the unit keeps / returns to its stand idle"),
    "unit_set_seat_without_clip": ("DEPARTURE", "the unit's graph has no '<seat> <weapon> idle' clip for it: the unit keeps its stand idle (not verified against OpenCE's unit_set_or_test_seat_and_weapon_label for a label the graph lacks)"),
    "unit_set_seat_while_clip_plays": ("DEPARTURE", "a recording or custom animation owns the pose: a recording is walked in the seat's clip family (recorded_paths.simulate_biped magic_seat); a custom animation holds its last frame and the seat idle does not resume (OpenCE returns to the seat's idle at its end)"),
}


class OpenCE:
    """hs function name -> 'hs/hs.c:<line> <evaluator> -> <impl> <file>:<line>' from the OpenCE source."""
    def __init__(self):
        if OPENCE is None:
            raise SystemExit(UNAVAILABLE)
        self.hs = (OPENCE / "hs" / "hs.c").read_text(encoding="latin-1").split("\n")
        self.cache, self.defs = {}, None

    def where(self, name):
        if name in self.cache: return self.cache[name]
        out = "not found in OpenCE hs.c"
        for i, line in enumerate(self.hs):
            if line.strip() == f'"{name}",':
                evaluator = next((self.hs[k].strip().rstrip(",") for k in range(i + 1, min(i + 4, len(self.hs))) if self.hs[k].strip().endswith("_evaluate,")), None)
                out = f"hs/hs.c:{i + 1}"
                if evaluator:
                    body = next((l for l in self.hs if re.match(rf"HS_EVALUATE\w*\({re.escape(evaluator)}\b", l)), "")
                    m = re.search(r"\(\(?\s*(\w+)\(", body.split(evaluator, 1)[1]) if body else None
                    impl = m.group(1) if m else None
                    out += f" {evaluator}"
                    if impl and impl not in ("hs_return",):
                        out += f" -> {impl} {self.define(impl)}"
                break
        self.cache[name] = out
        return out

    def define(self, function):
        if self.defs is None:
            self.defs = {}
            for path in OPENCE.rglob("*.c"):
                try: lines = path.read_text(encoding="latin-1").split("\n")
                except OSError: continue
                for i, line in enumerate(lines):
                    m = re.match(r"(?:(?:static|extern|const|unsigned|struct|enum)\s+)*(?:[A-Za-z_]\w*\s+\**)?([A-Za-z_]\w*)\(", line)   # "name(" or "type name(" at column 0
                    if not m or not i or lines[i - 1].startswith(("#", "//")) or line.rstrip().endswith(";"):
                        continue
                    # a definition: the opening brace comes before any ';' (a prototype ends with ");")
                    tail = "\n".join(lines[i:i + 12])
                    brace, semi = tail.find("{"), tail.find(";")
                    if brace >= 0 and (semi < 0 or brace < semi):
                        self.defs[m.group(1)] = f"{path.relative_to(OPENCE).as_posix()}:{i + 1}"
        return self.defs.get(function, "(definition not found)")


class Tracer(bc.Compiler):
    rows = None

    def call_script(self, name, depth):
        self.thread.append(name)
        try:
            return super().call_script(name, depth)
        finally:
            self.thread.pop()

    def eval(self, datum, depth=0):
        r = self.nodes[datum]
        if r["flags"] & 1 or self.rows is None:
            return super().eval(datum, depth)
        child = self.nodes[r["child"]]
        name = self.inventory["scripts"][r["index_union"]]["name"] if r["flags"] & 2 else child.get("text", "")
        if r["flags"] & 2 or name in STRUCTURE or name in PREDICATES:
            return super().eval(datum, depth)
        tick, before, approximations, unreplayed = self.tick, len(self.events), Counter(self.approximations), len(self.unreplayed)
        row = dict(tick=tick, thread=self.thread[-1] if self.thread else "?", name=name, datum=datum,
                   text=readable(expression_text(datum, self.nodes, self.inventory), self.inventory, self.tag_paths))
        self.rows.append(row)
        result = super().eval(datum, depth)
        row["ops"] = [OP_NAMES.get(e[1], str(e[1])) for e in self.events[before:]]
        row["delta"] = sorted((Counter(self.approximations) - approximations).keys())
        if name.startswith("recording_play"):   # the script literal is not the scenario recording's name: label the statement with the recording the baker played (the compiled index)
            played = [e for e in self.events[before:] if e[1] == bc.RECORDING]
            if played and 0 <= int(played[0][4]) < len(self.recordings):
                index = int(played[0][4])
                head = " ".join(row["text"].split(" ")[:2])
                row["text"] = f"{head} {self.recordings[index][5]} [recording {index}])"
        row["end"] = self.tick
        row["unreplayed"] = self.unreplayed[unreplayed:]   # "<object>: <recording> (tick n)" of the recordings this statement did not replay
        return result


def status(row, vm=()):
    name, ops, delta = row["name"], row["ops"], row["delta"]
    if row["thread"] == row.get("scene_script") and name in vm:
        return "CONFIRMED", "run by the campaign VM before / after the scene, in the script's order (convert_campaign scene_with_vm, the row's option vm)", ""
    if name == "object_teleport" and re.match(r"\(object_teleport \(player[01]\)", row["text"]):
        return "DEPARTURE", "the player out of view (OpenCE keeps the unit, hidden by the cinematic); the baked scene has no player unit", ""
    if name == "vehicle_load_magic" and not ops and row["text"].endswith(" (player1))"):
        return "DEPARTURE", "co-op only: there is no player 1 in the port's single player game (co-op is out of scope), so (player1) is an empty unit list and units/units.c:5365 vehicle_scripting_load_magic seats nobody; player 0 sits in ending_banshee1", ""
    if name in ("sleep", "sleep_until"):
        return "CONFIRMED", f"waits {row['end'] - row['tick']} ticks (hs_runtime.c {name}: the scene clock)", ""
    if name == "wake":
        return ("CONFIRMED", "the woken script runs inline from this tick (its rows follow, thread = its name)", "") if row.get("inline") else ("MISSING", "the woken script is not played in the scene", "")
    if "recorded_unit_controls_not_replayed" in delta and row.get("unreplayed") and all("idle" in u.split(":", 1)[1].lower() for u in row["unreplayed"]):
        return "DEPARTURE", "an idle recording (zero controls): the vehicle stands where it was teleported (OpenCE lets the vehicle physics settle its suspension on the floor; the port draws the placed pose)", ""
    for key in delta:
        if key in APPROXIMATED and (APPROXIMATED[key][0] != "CONFIRMED" or not ops):
            return APPROXIMATED[key][0], APPROXIMATED[key][1], ""
    if name == "ai_command_list_by_unit" and not ops and re.search(r"_fire\)$", row["text"]):
        return "MISSING", "a shoot atom at a point for 2 to 3 s (ai/actions.c command list atom shoot; the sentinel fires its weapon at the point): the port plays no actor weapon fire in a baked scene; needs the sentinel's weapon projectile from its muzzle marker toward the list's point", ""
    seat = re.match(r"\(unit_enter_vehicle \(player([01])\) ", row["text"]) if name == "unit_enter_vehicle" and not ops else None
    if seat:
        # b40 insertion (2026-11-05): pelican_up seats the players in the Pelican. The campaign VM runs the wake of pelican_up after the movie (scene option vm), where convert_campaign.py
        # compiles player 0's seat to the vehicle event `enter` (units/units.c:4837 unit_scripting_enter_vehicle) and notes that player 1 does not exist.
        if seat.group(1) == "1":
            return "DEPARTURE", "co-op only: there is no player 1 in the port's single player game (co-op is out of scope), so no unit takes the seat (convert_campaign.py notes it)", ""
        return "DEPARTURE", "the baked scene has no player unit, so the Chief is not drawn in the Pelican for the scene's remaining ticks; the campaign VM runs this wake after the movie and seats player 0 there (convert_campaign.py unit_enter_vehicle -> vehicle event enter, units/units.c:4837 unit_scripting_enter_vehicle), the gameplay ride starts seated", ""
    if ops:
        return "CONFIRMED", "", ""
    if name == "object_create" and "object_without_renderable_model" not in delta:
        return "CONFIRMED", "the object already exists: hs_object_create keeps it (hs_library_external.c:451 hs_object_create, a console warning)", ""
    if name in NOT_EMITTED:
        return NOT_EMITTED[name][0], NOT_EMITTED[name][1], ""
    if name in ("sound_impulse_start", "sound_looping_start"):
        return "MISSING", "no row: the sound is not in the map's audio manifest", ""
    return "MISSING", "not compiled by build_cinematics.py", ""


def readable(text, inventory, tags):
    """expression_text's <type=T,raw=0x...> values: an object name index (0xffff in the high half) by name, a tag datum by its path."""
    def name(m):
        raw = int(m.group(2), 16)
        if raw >> 16 == 0xFFFF:
            i = raw & 0xFFFF
            return inventory["object names"][i]["name"] if i < len(inventory["object names"]) else m.group(0)
        t = tags.get(raw & 0xFFFF)
        return t.split("\\")[-1] if t else m.group(0)
    return re.sub(r"<type=(\d+),raw=0x([0-9a-f]+)>", name, text)


def skip_window_scripts(scripts):
    """The scripts OpenCE runs inside a skip window: reached from the body of an `(if (cinematic_skip_start) body)`, through every wrapper script (c20, d20: cinematic_intro -> cutscene_insertion).
    `scripts`: scripts.json. A scene row's "skippable" must agree with this (CINEMATIC_SCENE_LOCKED otherwise; the caller decides, never the scene's own body)."""
    by_name = {e.get("name"): e for e in scripts["expressions"] if e.get("category") == "script"}
    def below(calls, node, found):
        call = calls.get(node)
        if not call:
            return
        if call["script_call"] and call["name"] not in found:
            found.add(call["name"])
            if call["name"] in by_name:
                inner = by_name[call["name"]]
                below({c["node"]: c for c in inner["calls"]}, inner["root"], found)
        for a in call["arguments"]:
            below(calls, a, found)
    found = set()
    for e in by_name.values():
        calls = {c["node"]: c for c in e.get("calls", [])}
        for c in e.get("calls", []):
            if c["name"] == "if" and len(c["arguments"]) >= 2 and calls.get(c["arguments"][0], {}).get("name") == "cinematic_skip_start":
                below(calls, c["arguments"][1], found)
    return found


def clock(tick):
    s = tick / 30.0
    return f"{int(s // 60)}:{s % 60:04.1f}"


def main(argv=None):
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--map", default="d40")
    ap.add_argument("--out", type=Path, default=ROOT / "docs" / "cutscenes")
    a = ap.parse_args(argv)
    from cinematic_anims import Catalog
    from inspect_campaign import load_scenario
    bc.MAP = a.map
    assets = ROOT / "assets_build" / a.map
    module = campaign_maps.load(a.map)
    scenes = campaign_maps.cinematic_scenes(module)
    inventory = json.loads((assets / "campaign/inventory.json").read_text(encoding="utf-8"))
    scripts = json.loads((assets / "campaign/scripts.json").read_text(encoding="utf-8"))
    if a.map != "a10":   # a10 goes by its movies and tail rows
        wrapped = skip_window_scripts(scripts)
        for scene_name, script, options in scenes:
            if (script in wrapped) != bool(options.get("skippable")):
                raise ValueError(f"{a.map} {scene_name}: the \"skippable\" option disagrees with the script's callers (skip_window_scripts)")
    audio_path = ROOT / "assets_build/audio/audio_manifest.json" if a.map == "a10" else assets / "audio/audio_manifest.json"
    audio = json.loads(audio_path.read_text(encoding="utf-8"))
    models = json.loads((assets / "models.json").read_text(encoding="utf-8"))
    scenario, _, _ = load_scenario(assets)
    recordings = [(r["length of animation"], r["version"], r["recorded animation event stream"].size, r["unit control data version"],
                   r["recorded animation event stream"].bytes(), r["name"]) for r in scenario["recorded animations"]]
    profile = None
    if a.map == "a10":
        from cutscene_profiles import load_selected_build_profile, upgrade_profile
        profile = upgrade_profile(load_selected_build_profile(assets))
    baker = None   # the vehicles' recorded controls are run through the vehicle physics as in build_cinematics.main: without it every vehicle recording would read as not replayed
    try:
        import cinematic_vehicles as cv
        baker = cv.Baker(assets, a.map)
    except (ImportError, OSError, RuntimeError, KeyError, ValueError) as error:
        print(f"WARNING: vehicle recordings are not baked ({error}): their rows read MISSING", flush=True)
    c = Tracer(inventory, scripts, audio, bc.object_models(assets), Catalog(assets, a.map), recordings, profile,
               model_names={int(r["tag"]): r["name"] for r in models}, bounding_offsets=bc.object_bounding_offsets(assets), scenes=scenes, map_name=a.map, baker=baker)
    c.model_tags = {int(r["tag"]) for r in models}
    c.tag_paths = {t: v.path for t, v in bc.map_tags().items()}
    names = {int(r["tag"]): r["name"] for r in models}
    sound_paths = {e["tag"]: e["sound"] for e in audio.get("entries", [])}
    tag_paths = {t: v.path for t, v in bc.map_tags().items()}
    oce = OpenCE()
    a.out.mkdir(parents=True, exist_ok=True)
    playing_dialogue = True   # src/map.c map_has_dialogue: true on every campaign map (dialogue_index.bin is baked and played on all ten)
    for scene_name, script, options in scenes:
        c.rows, c.thread = [], []
        events, ticks, first_bsp, report = c.compile_scene(scene_name)
        rows = c.rows
        vm = tuple(options.get("vm", ()))
        for r in rows:
            r["scene_script"] = script
        inline = set(report["scripts"])
        for r in rows:
            if r["name"] == "wake":
                m = re.match(r"\(wake (\S+)\)", r["text"])
                r["inline"] = bool(m and m.group(1) in inline and m.group(1).startswith(c.wake_inline))
        lines = [f"# {a.map} scene {scene_name}: `{script}`" + (f" (game_difficulty_get_real {', '.join(map(str, options['difficulty']))})" if options.get("difficulty") else ""),
                 "",
                 f"Generated by `tools/assets/cinematic_table.py --map {a.map}` from the compile of `build_cinematics.py` (do not edit by hand). "
                 f"{ticks} ticks ({clock(ticks)}), {report['events']} cinematics.bin rows, {report['cameras']} camera keys, first BSP {first_bsp} "
                 f"({inventory['structure bsps'][first_bsp]['structure bsp']['path'].split(chr(92))[-1]}), "
                 f"{'skippable (START)' if options.get('skippable') else 'not skippable (CINEMATIC_SCENE_LOCKED: OpenCE has no cinematic_skip_start around it)'}. "
                 "Times are scene time from its first frame; the scene clock holds while a BSP loads (docs/CAMPAIGN_PRESENTATION.md), so on the console a "
                 "BSP switch adds its load time to the wall clock but not to these times.",
                 "",
                 "Timing departures outside the table: the campaign thread waits 12 ticks (movie_settle, convert_campaign.py) before the movie starts so the music "
                 "threads see their stop; OpenCE starts the cinematic in the same tick.",
                 ""]
        held = report["approximations"].get("held_weapon", 0)
        if held:
            lines += [f"Weapon departure outside the table: the {held} initial weapons of the scene's units (OpenCE `units.c:7675` unit_ready_desired_weapon attaches the weapon object at the hand "
                      "marker, `objects.c:4126`) are drawn as the weapon's impostor card there, as for a gameplay actor (user ruling 2026-10-22: no 3D weapons for non-hero characters; "
                      "`level.c` capture_cine_held -> draw_held_cards, docs/IMPOSTORS.md held weapons). A weapon whose card is not resident is drawn as its mesh.", ""]
        counts = Counter(status(r, vm)[0] for r in rows)
        lines += ["## Summary", "", "| status | statements |", "| --- | ---: |"] + [f"| {k} | {v} |" for k, v in sorted(counts.items())] + [""]
        missing = Counter(r["name"] for r in rows if status(r, vm)[0] == "MISSING")
        if missing:
            lines += ["Missing, by function: " + ", ".join(f"`{k}` x{v}" for k, v in sorted(missing.items())), ""]
        lines += ["## Statements", "", "| tick | time | thread | statement | OpenCE | port rows | status | note |", "| ---: | ---: | --- | --- | --- | --- | --- | --- |"]
        for r in rows:
            st, why, _ = status(r, vm)
            text = r["text"] if len(r["text"]) <= 110 else r["text"][:107] + "..."
            text = text.replace("|", "\\|")
            ops = ", ".join(f"{k} x{v}" if v > 1 else k for k, v in Counter(r["ops"]).items()) or "-"
            lines.append(f"| {r['tick']} | {clock(r['tick'])} | {r['thread']} | `{text}` | {oce.where(r['name'])} | {ops} | {st} | {why} |")
        lines += ["", "## Sounds", "", "| tick | time | sound | kind | heard on the console |", "| ---: | ---: | --- | --- | --- |"]
        for e in events:
            if e[1] in (bc.SOUND, bc.SFX, bc.MUSIC) and not (e[1] == bc.SFX and e[3] == 0):
                kind = {bc.SOUND: "dialogue stream", bc.SFX: "sound effect", bc.MUSIC: "looping sound / music"}[e[1]]
                heard = ("yes" if e[1] == bc.SFX or playing_dialogue else "NO: the map has no dialogue / music stream yet (sound session 4d)")
                lines.append(f"| {e[0]} | {clock(e[0])} | `{sound_paths.get(e[2], tag_paths.get(e[2], e[2]))}` | {kind} | {heard} |")
        lines += ["", "## Actors and their level of detail", "",
                  "OpenCE `render/render_objects.c:456 object_get_level_of_detail_pixels`: during a cinematic an object with the movie star bit (hs `object_beautify`) "
                  "takes the highest level of detail; every other object its level by its on-screen diameter. Port: a movie star (BEAUTIFY row) or an actor that "
                  "speaks in the scene keeps its mesh at the OBJECT DETAIL tier's best level (src/level.c character LOD); the others follow the port's distance LOD.",
                  "", "| object | model | kind | movie star | speaks |", "| --- | --- | --- | --- | --- |"]
        actors, stars, speakers = {}, set(), set()
        for e in events:
            if e[1] == bc.CREATE and e[2] < bc.PART_OBJECT_BASE:
                actors.setdefault(e[2], e[3])
                if not int(e[11]) & 16: speakers.add(e[2])
            if e[1] == bc.BEAUTIFY and e[3]: stars.add(e[2])
        kinds = {0: "scenery", 1: "biped", 2: "vehicle", 3: "equipment", 4: "weapon", 5: "machine", 6: "control"}
        for index, model in sorted(actors.items()):
            obj = inventory["object names"][index]["name"] if index < len(inventory["object names"]) else f"held weapon of {inventory['object names'][index - bc.HELD_BASE]['name']}" if index >= bc.HELD_BASE else str(index)
            kind = next((kinds.get(int(e[11]) & 15, "?") for e in events if e[1] == bc.CREATE and e[2] == index), "?")
            lines.append(f"| {obj} | `{names.get(model, model)}` | {kind} | {'yes' if index in stars else 'no'} | {'yes' if index in speakers else 'no'} |")
        lines += ["", "## Acceptance checklist (compare on the boot)", "",
                  "Each line: scene time, what OpenCE shows there. A shot that starts more than a second off, a missing actor or a wrong BSP is a failure.", ""]
        last_camera = None
        for r in rows:
            if r["name"] in ("camera_set", "camera_set_relative"):
                point = r["text"].split()[1] if len(r["text"].split()) > 1 else "?"
                if point != last_camera:
                    lines.append(f"- [ ] {clock(r['tick'])} camera to `{point}` ({r['thread']})")
                    last_camera = point
            elif r["name"] == "switch_bsp":
                lines.append(f"- [ ] {clock(r['tick'])} BSP switch: `{r['text']}` (the load holds the scene clock)")
            elif r["name"] in ("fade_in", "fade_out"):
                lines.append(f"- [ ] {clock(r['tick'])} `{r['text']}`")
            elif r["name"] in ("custom_animation", "unit_custom_animation_at_frame", "scenery_animation_start", "scenery_animation_start_at_frame") and r["ops"]:
                lines.append(f"- [ ] {clock(r['tick'])} `{r['text']}`")
        lines.append(f"- [ ] {clock(ticks)} the scene ends")
        path = a.out / f"{a.map}_{scene_name}.md"
        path.write_text("\n".join(lines) + "\n", encoding="utf-8", newline="\n")
        print(f"{path}: {len(rows)} statements, {dict(counts)}")


if __name__ == "__main__":
    main()
