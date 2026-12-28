#!/usr/bin/env python3
"""Build and stage the campaign maps (docs/MAPS.md).

  python tools/assets/build_map.py --map a30 [--only step,step] [--skip-audio]   convert one Alpha map into assets_build/<map>
  python tools/assets/build_map.py --all [--skip-audio]                            convert every Alpha map
  python tools/assets/build_map.py --mp-all [--effort N]                           convert every MULTIPLAYER map (F15.content; with --all: both halves)
  python tools/assets/build_map.py --stage [DIR] [--disc N]                        stage built maps into DIR (default assets_build/disc)
  python tools/assets/build_map.py --map a10 [--only step,group] [--stage-only]
      [--bake-missing-cards] [--skip-audio] [--force-audio]

a10, the full campaign (A10_STEPS below; until 2026-10-27 its own script build_a10.py, now a shim that forwards here for one release), builds
into assets_build/a10 and then ALWAYS stages the disc folder: menu files, gallery, a10/, disc_report/a10_index.json, then stage_alpha_maps() so
a disc folder always holds every map that has been built. `--only profile-bake` = custom-models, preferred-models, campaign-runtime,
placements, cinematics, scripted-impostors (the pinned dce-map-editor version), then a card report; `--stage-only` stages without converting.
--all is every map but a10, as before.

Cutscene patches (any map): tools/assets/cs_patch/<map>.json holds the Dreamcast rules laid over the map's CINEMATIC_SCENES rows (a stitch:
"merge", a lock: "skippable", a trim: "tail", ...); campaign_maps.cinematic_scenes applies and validates it for every consumer, and a build of
the map checks it before its first step (a patch naming a scene or option that does not exist fails the build). Format: docs/ASSETS.md "Cutscene patches".

a30 is built here as a compiled campaign (vehicles spec P-A4): the same steps, and its campaign-runtime
step writes the full package (scripts, AI, checkpoints) instead of the scriptless one; it has no dialogue, music or cutscenes yet. An Alpha map loads and is walkable: its BSPs, placed objects (minus the ones only scripts
create), pickups, starting profile, BSP switch volumes and doors; no AI, scripts, vehicles, cutscenes, dialogue or music yet.
A map in DIALOGUE_MAPS (a30, F4) converts every audio category, stitches the music chunk chains (tools/audio/stitch_music.py), builds audio/dialogue_index.bin
(build_dialogue.py) and stages audio/{dialogue_index,music,dialog,cutscene}.bin; its unit vocals come from aivox.py (docs/AUDIO.md "Dialogue and music on a30").

Steps per Alpha map (each converter gets --map X): tags, bitmaps, hud-sprites, bsp, models (--vehicle-lod on a map with VEHICLES), placements
(--skip-not-automatic on an Alpha map; a30 keeps its script-created rows, absent until object_create), weapons, map-info, collision, door-collision, object-collision, anims (--vehicles on a map with VEHICLES), vehicles (only a map
with VEHICLES: export_vehicles.py, vehicles.bin), impostors, audio (sound effects only), ambient, aivox (nothing
without unit dialog audio), footsteps (sfx/footsteps.bin + play block), matfx (sfx/matfx.bin), vehfx (sfx/vehfx.bin), sfx, campaign (inspect_campaign),
campaign-runtime (convert_campaign --alpha).

Staging copies only what the runtime reads, and leaves the sbsp blobs out of tags.pak: the console reads the BSPs from
bsp/*.dcb / .dcc / .dcv, only the host collision converter reads sbsp from tags.pak (about 30 MB on a10, 10 MB on a30).
"""
import argparse
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import threading
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import disc_profile    # the disc-space cuts (default none): the credits roll's song rate
import player_body     # the Chief's third-person body: the player corpse (M4), counted in a10's campaign_dependencies
import outpost_roster   # OUTPOST roster data (docs/plans/OUTPOST.md): its file is staged beside the FIREFIGHT hosts
import outpost_lines    # OUTPOST's authored chat lines and story texts: repo data too, packed by their tools and staged beside the hosts
import outpost_story
import pack_bsp         # F-BSP-VPACK (#138): the packed disc copy of the BSPs it names (a50 interiors)
import step_stamps      # #315: per-step stamps (record after a step; a current step is skipped; DCE_STEP_STAMPS=dry reports, =off runs every step)
import bake_reuse       # whole-map reuse (2026-11-29): --all / --mp-all keep a map whose bake is current (assets_build/<map>/bake_reuse.json)
import subtitle_blob     # F-SUBTITLES-DCSB: the ONE list of the subtitle files (disc_file_names), shared with disc_sort and verify_build_inputs
import static_bakes     # #310 locked chunk visibility: the approved .vis of every locked BSP, no ray for an unchanged map
from campaign_h2_sword import SWORD_MAPS as H2_SWORD_MAPS  # noqa: E402
import mp_h2_weapons   # #530: the switch of the Halo 2 weapon kinds (weapon.h WPN_H2_ON), read by the h2-weapon-audio step
import mp_maps          # MULTIPLAYER disc 3 (docs/archive/multiplayer/MP_PORT_PLAN.md S4): its maps build as alpha maps + the netgame / mp-nav steps
import mp_banshee_audio   # Banshee and Wraith loops of the arenas that place one (banshee-audio)
# the OUTPOST files the build writes from repo data (a host source folder may hold its own, which wins): name -> the tool's bytes
OUTPOST_REPO_FILES = {outpost_roster.BIN_NAME: outpost_roster.roster_bytes, outpost_lines.BIN_NAME: outpost_lines.lines_bytes, outpost_story.BIN_NAME: outpost_story.story_bytes}
ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
LEAN_BODY_HOSTS = ("b30",)   # heap diet: this host's campaign pak leaves the walk clips to anims_ff.pak, as a contract map does (level.c open_anims reads it first in firefight mode)
FIREFIGHT_HOSTS = ("c40", "d40", "b30")   # the maps that host FIREFIGHT (src/level.c firefight_host)
# The OUTPOST contract maps that are no FIREFIGHT host (src/outpost_chain.h): a contract runs in firefight_mode on its own level, and open_anims reads <map>/anims_ff.pak (the whole AI graphs) first.
# Without it a contract fell back to the campaign anims.pak, trimmed to the clips that map's campaign actors play (bug report b8, a30 Contract 3 animations failed; lead ruling 2026-10-28).
# Only the whole-graph copy and the FIREFIGHT body clips (convert_anims.py FIREFIGHT_BODY_MAPS) follow this list: voices, roster and discography stay with FIREFIGHT_HOSTS.
OUTPOST_CONTRACT_MAPS = ("a10", "a30", "a50", "b40", "c10", "c20", "d20")
ANIMS_FF_MAPS = FIREFIGHT_HOSTS + OUTPOST_CONTRACT_MAPS
# FIREFIGHT / OUTPOST buy terminal (src/ff_terminal.h; Halo: DCE DEPARTURE): every map a run or an OUTPOST contract is hosted on carries the cryo bay's computer bank
# (ff_terminal_model.py copies it from the built a10 / d40, which have it in their own tags; a10 needs no copy)
FF_TERMINAL_MAPS = ("a30", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
T = "tools/assets/"

# OpenCE main/main.c:717 scenario_paths, and the release disc of each (docs/MAPS.md)
MAPS = {"a10": 1, "a30": 1, "a50": 1, "b30": 1, "b40": 1, "c10": 2, "c20": 2, "c40": 2, "d20": 2, "d40": 2}
CAMPAIGN = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}   # compiled campaigns (campaign_maps/): scripts, AI, checkpoints. map.bin flag alpha 0, src/map.c alpha 0
CREDITS_RATE = 44100   # credits.dcm sample rate: the movie's own rate, 2026-10-23 ("credits go"); 22050 was 15.4 MB, 44100 is 30.9 MB in each disc root (docs/AUDIO.md)
CREDITS_MAP = "d40"   # past it main_roll_credits (OpenCE main.c:1934): audio/credits.dcm (export_credits_audio.py) is built with this map and staged to the ROOT of every disc (stage_credits)
PREVIEW_MARKER = "vehicle_preview.flag"   # DC_VEHICLE_PREVIEW=1 at staging time; src/level.c vehicle_defs_load
FULL_CAMPAIGN = "a10"      # built by A10_STEPS (dialogue, music, cinematics, the editor profile) and staged with the disc root (stage_a10_disc), not by steps() / stage_map
DIALOGUE_MAPS = {"a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}
# A dialogue map that streams only some categories (music.bin / aivox.bin written empty, the index holds no music loop). Empty: c10 builds the full
# audio (2026-10-29: "most people use real hardware with GDemu"); a later CD-R (gdrom) profile may cut music and unit vocals here.
DIALOGUE_CATEGORIES = {}
# #53 #45 (b12 boot, Lead 11-07: 0 NOT loaded, no content dropped): the unit vocalizations (aivox.bin, AICA RAM) of the maps whose sound already sits at the 11025 Hz floor
# and still left combat chatter (*_c) out: 8000 Hz frees about 27 % of every voice block (a30 96 KB, b30 93, b40 93, c40 61; c10 and d20: 11-08, b16/b17/b12 logs show c10 v_bisenti / v_fitzgerald / v_grunt_c / v_jackal_c / v_flood_c and d20 v_grunt_c / v_elite_c NOT loaded). Halo: DCE DEPARTURE (sound RAM): lower voice rate.
AIVOX_RATE_MAPS = {"a30": 8000, "b30": 8000, "b40": 8000, "c10": 8000, "c40": 8000, "d20": 8000}
# build(): the steps run again when sfx_areas.py asks for an sfx quality re-encode (exit 2): the conversion at the planned class rates and what packs its clips.
SFX_REENCODE_PASSES = 3   # F-BUILD-SFX-PASSES: the first sfx run + up to two re-encodes (c40 needed two, 11-07)
# maps that stream campaign dialogue and music (F4): all audio categories, stitched music,
# dialogue_index.bin, staged audio/ (src/map.c map_has_dialogue)
SFX_REENCODE_STEPS = (
    "audio", "stitch-music", "dialogue", "aivox", "footsteps", "ambient", "h2-ambience",
    "h2-weapon-audio", "h2-gate-audio", "weapon-audio", "vehicle-audio", "banshee-audio",
    "outpost-voices", "sfx",
)


# sfx/*.bin that stay on the PC (docs/plans/DISC_LOAD_PLAN.md D6): weapon_audio.py's charge loop (and scripted loop) is copied into sfx_play.bin by sfx_areas.py
# (play block "wpncharge"); nothing on the Dreamcast opens it.
SFX_PC_ONLY = {"weapon_charge.bin", "weapon_flame.bin", "weapon_pilot.bin", "script_loop.bin", "boom_skull.bin"}   # #363: script_loop.bin, the scripted sfx loop (play block "scrloop"), the same way; #473: boom_skull.bin (play block "boomskull"); PC flamethrower wpnflame/wpnpilot


def disc_sfx_files(sfx_dir):
    """The sfx/*.bin a disc needs: not the PC-only intermediates and not an empty group pak. src/sfx.c opens a group pak (group_stream) only for
    an index entry or a block of that group; sfx_areas.py writes an empty pak for a group (a BSP, script) with no entry, so it is never opened.
    Raises ValueError when an empty group pak still has an index entry."""
    files = sorted(f for f in sfx_dir.glob("*.bin") if f.name not in SFX_PC_ONLY)
    empty = {f.name for f in files if f.name.startswith("sfx_") and f.name != "sfx_index.bin" and f.stat().st_size == 0}
    index = sfx_dir / "sfx_index.bin"
    if empty and index.exists():
        data = index.read_bytes()
        _, _, groups, rows = struct.unpack_from("<4s3I", data)
        names = [data[28 + 24 * i:52 + 24 * i].split(b"\0", 1)[0].decode("ascii") for i in range(groups)]
        for row in struct.iter_unpack("<IIIIHBBHH", data[28 + 24 * groups:28 + 24 * groups + 24 * rows]):
            if row[6] < groups and f"sfx_{names[row[6]]}.bin" in empty:
                raise ValueError(f"{sfx_dir}: sfx_{names[row[6]]}.bin is empty but sound tag {row[0]} is in it")
    return [f for f in files if f.name not in empty]


def skull_maps():
    """The maps that carry the skull model (skull_model.py): every campaign map (#474: HEAD START and a carried skull hold it on a map with no skull place too; the model is loaded only where
    the art is wanted, level.c skull_art_wanted, so a map without a place costs disc only)."""
    import export_skulls
    return sorted(set(export_skulls.CAMPAIGN) | {p["map"] for p in export_skulls.load()[1]})


def has_vehicles(name):
    """True when the map's campaign module declares VEHICLES (vehicles spec D5): gameplay vehicles as meshes, vehicles.bin, the vehicle graphs.
    Every other map (a10 included) converts its models and anims exactly as before and gets no vehicles.bin."""
    if name in MP_VEHICLE_MAPS:
        return True
    import campaign_maps
    module = campaign_maps.load(name)
    return bool(module is not None and getattr(module, "VEHICLES", False))


# F15.v (b3 item 13): the multiplayer maps that place vehicles (docs/archive/multiplayer/MP_MAP_INVENTORY.md, ISO 2026-11-03: 2 warthog, 4 ghost_mp, 2 scorpion_mp each).
# Every placement is baked (vehicles.bin, the campaign tools unchanged); the match places its variant set's (src/mp_vehicles.h, Slayer: the 2 Warthogs).
# All 6 Halo CE PC retail exclusive maps also place vehicles (including rwarthog, banshee_mp, scorpion_mp, ghost_mp, c gun turret_mp).
MP_VEHICLE_MAPS = ("bloodgulch", "sidewinder") + mp_maps.MP_PC_MAPS


ALPHA = [m for m in MAPS if m not in CAMPAIGN]
BUILDABLE = [m for m in MAPS if m != FULL_CAMPAIGN]   # what steps() converts and stage_map stages (--all, --stage): every map but a10


def has_vehicle_paths(name):
    """True when the map's campaign module lists VEHICLE_PATH_OBJECTS (vehicles spec P-C2): scripted ships baked into vehpaths.bin."""
    import campaign_maps
    module = campaign_maps.load(name)
    return bool(module is not None and getattr(module, "VEHICLE_PATH_OBJECTS", ()))


def steps(name):
    """step -> command (argv after the python executable), in build order."""
    m = ["--map", name]
    vehicles = has_vehicles(name)
    table = {
        "tags": [T + "export_tags.py", *m],
        # --chunks auto (#315 sharding 2): the tag loop over this step's share of the #314 thread budget (one process when maps bake side by side); bytes as one loop
        "bitmaps": [T + "convert_bitmaps.py", *m, "--chunks", "auto"] + (["--vehicle-lod"] if vehicles else []),
        "hud-sprites": [T + "export_hud_sprites.py", *m],
        "bsp": [T + "convert_bsp.py", *m],
        "object-lights": [T + "export_object_lights.py", *m],   # bsp/<name>.dcl: object lightmap sample grid (optional; docs/CAMPAIGN_PRESENTATION.md)
        "models": [T + "convert_models.py", *m] + (["--vehicle-lod"] if vehicles else []),
        # an Alpha map runs no script, so a `not placed` row is never created: it is left out. A compiled campaign (a30) keeps it in the .pl as
        # always-present, like a10: objects.bin flags it 'not automatic' and src/level.c apply_scripted_objects hides it until object_create
        "placements": [T + "convert_placements.py", *m] + ([] if name in CAMPAIGN else ["--skip-not-automatic"]),
        "water": [T + "export_water.py", *m],   # bsp/<name>.dcw: the water fog planes for footsteps and material effects under water (src/water.h); needs only the map
        "planar-fog": [T + "export_planar_fog.py", *m],   # bsp/<name>.dcf: the BSP fog planes and their fog tags; needs only the map
        "dynamic-lights": [T + "export_dynamic_lights.py", *m],   # bsp/<name>.dyl: the placed objects' dynamic ligh attachments + lit shaders; after placements
        "chunk-vis": [T + "export_chunk_vis.py", *m],   # bsp/<name>.vis: baked chunk visibility of the OUTDOOR BSPs (src/chunkvis.h); after bsp
        # bsp/<name>.att + attachments.json: the pctl / effe emitters of the placed objects (CE fidelity B1); after placements and bitmaps
        # (and vehicles, which moves it below)
        "attachments": [T + "export_attachments.py", *m],
        # export_weapons + the campaign's sword kind (kind 8); a match map swaps in mp_weapons.py
        "weapons": [T + "campaign_sword_weapons.py", *m],
        "map-info": [T + "export_map_info.py", *m],
        "collision": [T + "convert_collision.py", *m],
        "door-collision": [T + "convert_door_collision.py", *m],
        "object-collision": [T + "convert_object_collision.py", *m],   # scenery / control / light fixture coll tags
        # FIREFIGHT (docs/plans/FIREFIGHT.md): the host maps bake the player body's walk clips too (--body-trim-safe, about 105 KB more on the body graph), so the third person Chief walks
        # Only a host's campaign pak takes --body-trim-safe. A contract map (ANIMS_FF_MAPS, no host) reads anims_ff.pak in firefight mode (level.c open_anims), which
        # already has the walk clips, so its campaign pak stays lean (tests/test_body_graph_trim.py). Contract maps keep the actor trim (--actor-trim-ff; a30 -597 KB)
        "anims": [T + "convert_anims.py", *m] + (["--vehicles"] if vehicles else [])
                 + (["--body-trim-safe", "--actor-trim-ff"] if name in FIREFIGHT_HOSTS and name not in LEAN_BODY_HOSTS else ["--actor-trim-ff"] if name in ANIMS_FF_MAPS else []),   # the campaign pak of a FIREFIGHT host is trimmed too; the whole copy is the anims-ff step
        "preferred-models": [T + "apply_preferred_models.py", *m],  # opt-in import/prefer/<retail tag path>.dcactor geometry swaps
        "impostors": [T + "bake_impostors.py", *m],
        "cutscene-cards": [T + "cutscene_cards.py", *m],   # cutscene_cards.pak: the atlases of the baked scenes' card rows only (2026-10-30); after placements, campaign and impostors
        "cross-quads": [T + "xfar.py", *m],   # cross_quads.pak: the far-far cross-quads (docs/PERF_NOTES.md "Far-far props"); after models (reads models.pak / models.json); models_x.pak is written by the models step
        "decals": [T + "decals.py", *m],   # decals.pak (#379 phase 1): the scenario's floor paint / signage and scorches, the sign textures VQ; reads the tags only; campaign maps (the MULTIPLAYER maps drop it below)
        "audio": ["tools/audio/convert_audio.py", *m, "--categories", "sfx"],
        "aivox": [T + "aivox.py", *m],   # no unit vocal audio on an Alpha map yet (no AI): removes stale outputs and does nothing else
        "footsteps": [T + "export_footsteps.py", *m],   # sfx/footsteps.bin + the "footsteps" play block; needs collision, audio; before sfx
        "matfx": [T + "export_matfx.py", *m],   # sfx/matfx.bin: the material effects (water splashes, tyre slip); needs bitmaps + footsteps
        "vehfx": [T + "export_vehfx.py", *m],   # sfx/vehfx.bin: the vehicles' death blast and sound (DCVD); after matfx (the death effect's particles are matfx recipes)
        "ambient": [T + "ambient_bank.py", *m],   # background sounds, sound scenery loops: play blocks + sfx/ambient.bin; before sfx
        "weapon-audio": [T + "weapon_audio.py", *m],
        "sfx": [T + "sfx_areas.py", *m],
        "campaign": [T + "inspect_campaign.py", *m, "--root", f"mission_{name}", "--lenient-root"],
        # a30: the full package through its campaign_maps module (audit, objects.bin, ai.bin, cameras.bin); every other map the scriptless one
        "campaign-runtime": [T + "convert_campaign.py", *m] + ([] if name in CAMPAIGN else ["--alpha"]),
        "sfx-use": [T + "sfx_use.py", *m],   # sfx/sfxuse.bin: the response / melee hit sounds this map cannot request (the campaign preload skips them, src/sfx_use.h); after weapons, collision, vehicles, the campaign audit (campaign-runtime) and sfx (sizes in the report)
    }
    if vehicles:   # after models, bitmaps, bsp and anims (it reads their outputs); a map without VEHICLES has no such step
        order = list(table)
        order.insert(order.index("anims") + 1, "vehicles")
        table["vehicles"] = [T + "export_vehicles.py", *m]
        order.insert(order.index("vehicles") + 1, "vehicle-collision")   # VEHICLES B: the ships' coll models for the biped mover (vehcoll.pak / vehfeat.pak), one row per vehicles.bin type
        table["vehicle-collision"] = [T + "convert_vehicle_collision.py", *m]
        order.remove("attachments")   # the emitter templates of the vehicles.bin types read vehicles.json
        order.insert(order.index("vehicles") + 1, "attachments")
        # F7: the lsnd attachments of those vehicles (engines, dropship, Pelican, Banshee, lifepod): sfx/vehsfx.bin + the play blocks vehl<n> / vehs0.
        # After audio (the manifest) and ambient, before sfx (which merges the blocks into the index)
        order.insert(order.index("sfx"), "vehicle-audio")
        table["vehicle-audio"] = [T + "vehicle_audio.py", *m]
        if has_vehicle_paths(name):   # P-C2: after the campaign inventory (the object name indices) and the collision BSPs (the ground contact of the bake)
            order.insert(order.index("campaign") + 1, "vehicle-paths")
            table["vehicle-paths"] = [T + "recorded_paths.py", *m, "--pack"]
        table = {k: table[k] for k in order}
    else:   # no gameplay vehicles: the looping sounds of the machines and controls still need their play blocks (DCVF version 3, docs/AUDIO.md "Machine and control loops")
        order = list(table)
        order.insert(order.index("sfx"), "vehicle-audio")
        table["vehicle-audio"] = [T + "vehicle_audio.py", *m]
        table = {k: table[k] for k in order}
    if name in DIALOGUE_MAPS:   # F4: every audio category (the default), the music chunk chains joined to whole streams, the bounded stream index
        order = list(table)
        at = order.index("audio") + 1
        table["audio"] = ["tools/audio/convert_audio.py", *m] + (["--categories", DIALOGUE_CATEGORIES[name]] if name in DIALOGUE_CATEGORIES else []) \
                         + (["--aivox-rate", str(AIVOX_RATE_MAPS[name])] if name in AIVOX_RATE_MAPS else [])
        table["stitch-music"] = ["tools/audio/stitch_music.py", *m]
        table["dialogue"] = [T + "build_dialogue.py", "--audio", f"assets_build/{name}/audio"]
        table["subtitles"] = [T + "convert_subtitles.py", *m]   # F-SUBTITLES-BAKE: assets_editable/subtitles/<code>/<map>.json -> subtitles_<code>.bin; inert without the file, removes its own older output
        order[at:at] = ["stitch-music", "dialogue", "subtitles"]
        table = {k: table[k] for k in order}
    if name in MAPS:   # F-GRUNT-BIRTHDAY: the skull fanfare (Halo 2 Grunt Birthday Party, 14553 B) appended to the sfx pak + a tagindex row by name (fanfare_audio.py; convert_audio.py untouched; after custom_models / ff-terminal rows, found by name on a re-run)
        table["audio"] = [T + "fanfare_audio.py"] + table["audio"][1:]
    # the Halo 2 sword in the Elites' hands: after the models and bitmaps steps
    if name in H2_SWORD_MAPS:
        order = list(table)
        order.insert(order.index("preferred-models") + 1, "h2-sword")
        table["h2-sword"] = [T + "campaign_h2_sword.py", *m]
        table = {k: table[k] for k in order}
    if name in ANIMS_FF_MAPS:   # anims_ff.pak: the whole AI graphs (no actor_keep trim) a FIREFIGHT run reads instead of anims.pak (src/level.c open_anims); FIREFIGHT gives any bot any weapon and the FFVEH seats
        order = list(table)
        order.insert(order.index("anims") + 1, "anims-ff")
        table["anims-ff"] = [T + "convert_anims.py", *m] + (["--vehicles"] if vehicles else []) + ["--body-trim-safe", "--no-actor-trim", "--out-name", "anims_ff.pak"]
        table = {k: table[k] for k in order}
    if name in FIREFIGHT_HOSTS:   # OUTPOST voices (Halo: DCE DEPARTURE, h2snd.py): the Halo 2 marine and sergeant banks as sfx/outpost_voice.bin + play blocks with no area; before sfx (which merges the blocks into the index); no Halo 2 map = no voices
        order = list(table)
        order.insert(order.index("sfx"), "outpost-voices")
        table["outpost-voices"] = [T + "h2snd.py", "--map", name]
        table = {k: table[k] for k in order}
    if name in FIREFIGHT_HOSTS:   # DISCOGRAPHY: the OLD arena songs taken back out of the host's campaign sound files (discography_pack.py; 2026-10-27 the fight music moved to /cd/ffmusic, tools/assets/outpost_music.py); does nothing when there are none
        order = list(table)
        after = "dialogue" if "dialogue" in table else "audio"
        order.insert(order.index(after) + 1, "discography-arena")
        table["discography-arena"] = [T + "discography_pack.py", "--audio", f"assets_build/{name}/audio"]
        table = {k: table[k] for k in order}
    import campaign_maps
    module = campaign_maps.load(name)
    if module is not None and name != FULL_CAMPAIGN and campaign_maps.cinematic_scenes(module):   # baked cutscenes (d40 x70): after the package (inventory, scripts) and the models / anims
        order = list(table)
        table["cinematics"] = [T + "build_cinematics.py", *m]
        # before "aivox": build_cinematics reads the campaign package (inventory, scripts, the vehicle recordings, runtime_audit) and aivox.scripted_sound_tags reads cinematics.bin
        # and adds the scenes' sound tags only when the file exists when it runs. So the campaign steps and cinematics move in front of aivox (as A10_STEPS), keeping their order.
        group = [k for k in ("campaign", "vehicle-paths", "campaign-runtime") if k in order] + ["cinematics"]
        order = [k for k in order if k not in group]
        at = order.index("aivox") if "aivox" in order else len(order)
        order[at:at] = group
        table = {k: table[k] for k in order}
    if name in FF_TERMINAL_MAPS:   # last: it appends to the tags, bitmaps and models steps' output (a later --only of one of them needs --only ff-terminal again)
        table["ff-terminal"] = [T + "ff_terminal_model.py", *m]
    if name in skull_maps() and name != FULL_CAMPAIGN:   # GitHub #33: the found-skull pickup's model (the ball model + a 32 x 32 map) appended to models / bitmaps / tagindex; after every step that rewrites them (skull_model.py)
        table["skull-model"] = [T + "skull_model.py", "--map", name]
    if name == CREDITS_MAP:   # the credits roll's music (src/credits.h): the last campaign map ends on it
        table["credits-audio"] = [T + "export_credits_audio.py", *m, "--rate", str(disc_profile.song_rate(CREDITS_RATE))]   # 44100; the gdrom profile's music_rates cut: 22050
        table["credits-art"] = [T + "build_credits_art.py", *m]   # the picture carousel behind the roll (src/credits_art.h): <map>/credits_art.pak, staged to the ROOT of every disc
    import cut_bsp_chunks
    if name in cut_bsp_chunks.SPLITS:   # F-BSP-CHUNKS: <base>_out / <base>_cave .dcb .dco .dcn cut from the baked BSP (only DEBUG AI > BSP CHUNKS loads them); right after bsp, it reads only its three files
        order = list(table)
        order.insert(order.index("bsp") + 1, "bsp-chunks")
        table["bsp-chunks"] = [T + "cut_bsp_chunks.py", *m]
        table = {k: table[k] for k in order}
    table["cutscene-cards"] = table.pop("cutscene-cards")   # last: it reads the placements' .pl rows and the campaign's cinematics.bin card rows
    if name in mp_maps.MP_MAPS:   # MULTIPLAYER: mpgame.bin after map-info (it reads only the map), mpnav.bin after collision (the .dcc) and netgame (the starts)
        order = list(table)
        mp = mp_maps.mp_step_commands(name, T)
        order.insert(order.index("map-info") + 1, "netgame")
        order.insert(order.index("object-collision") + 1, "mp-nav")
        order.insert(order.index("collision") + 1, "dco-touch")   # F-MP-DCO-TOUCH: the .dco owners gain every cluster a chunk's triangles touch (needs the .dcc and the .dcv)
        table["dco-touch"] = [T + "dco_touch.py", *m]
        order += [k for k in mp if k not in order]   # a hosted Halo 2 map's netgame / nav steps (mp_maps.MP_H2_HOSTED): last, after the host's own
        table.update(mp)
        order.remove("decals"); table.pop("decals")   # #379: placed decals are campaign only
        table["cross-quads"] = table["cross-quads"] + ["--no-rock-cards", "--no-cards"]   # 2026-11-04 order: no rock cross-quads in a match; a rock's far form is its models_x.pak hand cut (import/3d/<map>/scenery/<name>/), else it fades at OBJECT DISTANCE. Trees and plants keep their cards. The campaign maps never take this branch.
        table["anims"] = [T + "mp_anims.py"] + table["anims"][1:]   # convert_anims + the match's player unit's rig map (mp_anims.py; convert_anims.py untouched)
        table["bsp"] = [T + "mp_bsp.py"] + table["bsp"][1:]   # the maps in mp_cut.CUTS: a lighter shell (convert_bsp.py untouched)
        table["models"] = [T + "mp_models.py"] + table["models"][1:]   # convert_models + the female Spartan (mp_spartan_f.py: spartan_f.bin; convert_models.py untouched)
        table["weapons"] = [T + "mp_weapons.py"] + table["weapons"][1:]   # export_weapons + mpcamo.bin, the weapons' camo ding / regrowth (F15.k; export_weapons.py untouched)
        table["bitmaps"] = [T + "mp_bitmaps.py"] + table["bitmaps"][1:]   # F15.c team colours: the armour base map untinted (mp_cc.py; convert_bitmaps.py untouched)
        # F15.y death voices: the player unit's death sounds (sound class 19 -> the aivox pak) and the MP table (mp_deathvox.py; aivox.py untouched)
        table["audio"] = table["audio"][:table["audio"].index("--categories") + 1] + ["sfx,aivox"]
        table["audio"] = [T + "mp_audio.py"] + table["audio"][1:]   # F15.ann: the match announcer (sound\dialog\multiplayer1) and the teleporter into the sfx pak, mono (mp_audio.py; convert_audio.py untouched)
        table["aivox"] = [T + "mp_deathvox.py", "--map", name]
        if any(host == name for host in mp_maps.MP_H2_HOSTED.values()):   # F15.n: the hosted Halo 2 maps' ambience (h2_ambience.py): into sfx/ambient.bin after "ambient" rewrote it, before "sfx" (areas, play blocks)
            order.insert(order.index("sfx"), "h2-ambience")
            table["h2-ambience"] = [T + "h2_ambience.py", "--map", name]
            if mp_h2_weapons.enabled():   # #530: the Halo 2 gun's sounds (mp_h2_sounds.py): play blocks next to the ambience's, read by "sfx"; nothing while weapon.h WPN_H2_ON is 0
                order.insert(order.index("sfx"), "h2-weapon-audio")
                table["h2-weapon-audio"] = [T + "mp_h2_sounds.py", "--map", name]
            order.insert(order.index("sfx"), "h2-gate-audio")   # #569: Zanzibar's gate open sound (h2_gate.py): a play block read by "sfx"; nothing on a host without a gate arena
            table["h2-gate-audio"] = [T + "h2_gate.py", "--map", name]
            if mp_banshee_audio.sound_arenas(name):   # vehsfx_<arena>.bin + its play blocks
                order.insert(order.index("sfx"), "banshee-audio")
                table["banshee-audio"] = [T + "mp_banshee_audio.py", "--map", name]
        table = {k: table[k] for k in order}
    return table


def run(command, env=None):
    argv = [sys.executable, *[c if c.startswith("-") or not c.endswith(".py") else str(ROOT / c) for c in command]]
    subprocess.run(argv, check=True, cwd=ROOT, env=env)


# 2026-11-04: maps bake side by side, only the chunk-vis step runs one map at a time (it is the long, multi-threaded step) and takes the whole thread budget.
CHUNK_VIS_STEPS = ("chunk-vis",)
CHUNK_VIS_LOCK = threading.Lock()

# 2026-11-05 (a bake of several maps): schedule by STEP TYPE, not map by map. Every campaign map finishes a phase before any map starts the next one: the light bakes
# together, the sound bakes together, the cards together, then chunk-vis one map after another on the whole budget. Four groups became seven phases because of real inputs
# (docs/archive/build/BUILD_PHASES.md): vehfx reads matfx <- footsteps <- the converted audio (so it rides with the sound); campaign-runtime and cinematics read the audio and dialogue
# durations; aivox, sfx and sfx-use read cinematics.bin and the campaign audit (so the sound splits around the campaign chain); cutscene-cards reads cinematics.bin.
# A step not listed is P0 (core: tags ... anims, in its table order). One map alone, and the MULTIPLAYER maps, keep the table's own order (build(phase=None)).
PHASES = ("P0", "P1", "P2a", "P2b", "P2c", "P3", "P4")
PHASE = {
    "object-lights": "P1", "dynamic-lights": "P1", "planar-fog": "P1",
    "audio": "P2a", "stitch-music": "P2a", "dialogue": "P2a", "subtitles": "P2a", "discography-arena": "P2a", "weapon-audio": "P2a", "ambient": "P2a", "footsteps": "P2a", "matfx": "P2a", "vehfx": "P2a", "vehicle-audio": "P2a",
    "campaign": "P2b", "vehicle-paths": "P2b", "campaign-runtime": "P2b", "cinematics": "P2b",
    "aivox": "P2c", "outpost-voices": "P2c", "h2-ambience": "P2c", "h2-weapon-audio": "P2c",
    "h2-gate-audio": "P2c", "banshee-audio": "P2c", "sfx": "P2c", "sfx-use": "P2c",
    "credits-audio": "P2c", "credits-art": "P2c",
    "impostors": "P3", "cutscene-cards": "P3", "ff-terminal": "P3", "skull-model": "P3",
    "chunk-vis": "P4",
}
AUDIO_PHASES = ("P2a", "P2c")
AUDIO_PHASE_WIDTH = 2   # Lead 2026-11-05 six, 2026-11-21 two: three audio bakes at once hit WinError 1455 (the page file, the commit limit) in b19; the commit peak of one job is still unmeasured
LAST_STEP = {}   # map -> the step it started last (the report of a failed phase names it)


def step_phase(step):
    return PHASE.get(step, "P0")


DONE_DIR = ".step_done"   # <map>/.step_done/<step>.txt: the step finished with exit 0 under this cache key (PC only: .txt is never staged)
# Maps where a step really ran in this process (build_batches runs every phase in one process): every later step of such a map runs too, so a
# step that edits an earlier step's packs in place (preferred-models, ff-terminal, skull-model, the audio fanfare row) always follows a fresh one.
RAN = set()
RAN_LOCK = threading.Lock()


def keep_step(name, step, command, ignore_done=False):
    """True when the step finished with exit 0 before and nothing earlier in this map ran again in this build; else the map is marked as
    running, so every later step of it runs."""
    with RAN_LOCK:
        if not ignore_done and name not in RAN and step_done(name, step, command):
            return True
        RAN.add(name)
        return False


def done_key(command):
    """The cache key of a finished step: its command line and the bytes of its own script. A fix in that script (or an update that
    changes it) runs the step once more; a change anywhere else (this driver, another step's script) runs nothing again."""
    script = ROOT / command[0]
    try:
        body = script.read_bytes()
    except OSError:
        return ""
    return hashlib.sha256(json.dumps(command).encode("utf-8") + b"\0" + body).hexdigest()


def step_done(name, step, command):
    """True when this step of this map finished with exit 0 under its current key."""
    key = done_key(command)
    if not key:
        return False
    try:
        return (B / name / DONE_DIR / f"{step}.txt").read_text(encoding="utf-8") == key
    except OSError:
        return False


def mark_done(name, step, command):
    key = done_key(command)
    if key:
        folder = B / name / DONE_DIR
        folder.mkdir(parents=True, exist_ok=True)
        (folder / f"{step}.txt").write_text(key, encoding="utf-8")


SKULL_DONOR = "bloodgulch"   # skull_model.SOURCE_MAP: the map whose tags.pak the skull model's ball animations are read from
SKULL_DONOR_LOCK = threading.Lock()   # the maps of a phase bake side by side (threads of one process): the donor's tags step runs once


def ensure_skull_donor():
    """skull_model.py reads the ball's first person animations from bloodgulch's tags.pak. A PC that has baked no bloodgulch yet has none:
    its tags step runs first, once, whichever map's skull-model step asks first."""
    with SKULL_DONOR_LOCK:
        if not (B / SKULL_DONOR / "tags.pak").is_file():
            print(f"== {SKULL_DONOR} tags (the skull model reads it; none baked yet)", flush=True)
            run(steps(SKULL_DONOR)["tags"])


def placements_need_campaign(name):
    """True when the map's placements read its campaign package first: a map with an editor pin (its own folder or the shipped Recommended
    Settings) fingerprints campaign/inventory.json and scripts.json before the pin applies (cutscene_profiles.map_pin). The campaign step
    that writes them is phase P2b, so a first bake, with no earlier one, must run it before the placements."""
    import cutscene_profiles as cp
    pdir = cp.PROJECT / "maps" / name
    has_pin = (pdir / "project.json").is_file() or bool(cp.recommended_map_of(pdir))
    missing = not all((B / name / "campaign" / f).is_file() for f in ("inventory.json", "scripts.json"))
    return name != "a10" and has_pin and missing


def chunk_vis_locked(name):
    """#310 (docs/archive/build/STATIC_BAKES_PLAN.md): the lock (tools/assets/static_bakes/chunkvis.json) reuses or restores every locked BSP of the map and
    returns the outdoor BSPs it does not cover ([] = the exporter must not run), None with no lock or no bsp step yet (the exporter runs as it always did).
    Checked before CHUNK_VIS_LOCK and its thread budget; an explicit --only chunk-vis does not defeat it. A BSP whose visibility inputs moved stops the
    build here (SystemExit), never a silent rebake; static_bakes.py --refresh is the developer's way to move a locked table."""
    if not (B / name / "bsp" / "bsp_index.json").is_file():
        return None
    return static_bakes.lock_step(name, B)


def run_exclusive(command):
    """One chunk-vis step at a time over all maps being built, with the whole bake thread budget (not the 1/width share the maps side by side get)."""
    import bake_limits
    env = dict(os.environ, BAKE_WIDTH="1")
    for name in bake_limits.THREAD_VARS:
        env[name] = str(bake_limits.budget())
    with CHUNK_VIS_LOCK:
        run(command, env)


def stamp_before(name, step, command=None):
    """#315 S1: the step's stamp, taken before it runs (it may rewrite its own inputs); None for an undeclared step. S2 (DCE_STEP_STAMPS=dry):
    also say whether the step would be skipped, and run it anyway; the decision goes to the dry report."""
    before = step_stamps.stamp(B / name, step, command) if (B / name).is_dir() else None
    if step_stamps.mode() == "dry":
        ok, why = step_stamps.current(B / name, step, before) if before else (False, "not declared (always runs)")
        print(f"   {name} {step}: {'would skip' if ok else 'runs'} ({why})", flush=True)
        step_stamps.dry_report(name, step, ok, why, expected=step_stamps.read(B / name).get(step, {}).get("outputs") if ok else None)
    return before


def stamp_skips(name, step, before):
    """#315 S3 (the default; DCE_STEP_STAMPS=off or dry run every step): True when the step is current and is not run. A cached
    step (bitmaps, models) gets its own outputs back from .step_cache/ first, so the later steps that rewrite them in place run as before."""
    if before is None or step_stamps.mode() != "skip":
        return False
    ok, why = step_stamps.current(B / name, step, before)
    if ok and step_stamps.declared(step).get("cache") and not step_stamps.restore(B / name, step):
        ok, why = False, "cache could not be restored"
    print(f"   {name} {step}: {'skipped, ' + why if ok else 'runs (' + why + ')'}", flush=True)
    return ok


def record_bake(name, step, since):
    """After a step that started at `since`: its generator files' hashes into assets_build/<name>/bake_record.json (tools/verify_build_inputs.py
    STEP_SOURCES; PC only, never staged), when the step wrote its output. make disc compares them with the files of the tree it builds from and
    refuses a map baked by another converter."""
    tools = str(Path(__file__).resolve().parents[1])
    if tools not in sys.path:
        sys.path.append(tools)   # appended: tools/ never shadows a tools/assets module
    import verify_build_inputs
    if (B / name).is_dir():
        verify_build_inputs.record_step(B / name, step, ROOT, since)


def check_cs_patch(name):
    """The map's cutscene patch (tools/assets/cs_patch/<name>.json, campaign_maps.cs_patch) fits its scenes, before the first step runs: a patch naming
    a scene, an option or a merge target the map does not have stops the build here with the file and the reason. Returns the scene rows it checked."""
    import campaign_maps
    module = campaign_maps.load(name)
    if module is None:
        if (campaign_maps.PATCH_DIR / f"{name}.json").is_file():
            raise SystemExit(f"tools/assets/cs_patch/{name}.json: {name} has no campaign module, so no cutscenes to patch")
        return ()
    try:
        return campaign_maps.cinematic_scenes(module)
    except ValueError as error:
        raise SystemExit(f"cutscene patch: {error}") from None


# IMPOSTORS ARE DEPRECATED (2026-10-29, src/level.c IMPOSTORS_DEPRECATED, docs/IMPOSTORS.md): the full 'impostors' bake does not run in a map build (#315: the
# step bakes the cutscene card rows only, impostor_card_args; --bake-impostors bakes every model) and impostors.pak is never staged. The scripts and any file already in assets_build stay, nothing is deleted. XFAR cross-quads
# (cross_quads.pak) are another system and are staged as before. Set False only together with the runtime constant.
# CUTSCENE CARD ROWS (2026-10-30, reverses it for baked scenes only): 'scripted-impostors' (the scenes' clip cards) runs again, and 'cutscene-cards'
# (cutscene_cards.py) keeps impostors.pak's atlases of the scenes' card rows; both are staged (campaign/scripted_impostors.pak, cutscene_cards.pak) and read in a cutscene only.
IMPOSTORS_DEPRECATED = True
IMPOSTOR_STEPS = ("impostors",)
CARD_PAKS = {"cutscene_cards.pak", "impostors.pak"}   # the card paks themselves: left out of the impostor bake's input fingerprint
IMPOSTOR_INPUTS = "impostors_inputs.json"   # PC only, never staged: the sha256 of every pack (and weapons.json) the map folder held when its impostors were baked


def pack_fingerprint(name):
    """{file name: sha256} of every .pak of the map's folder except impostors.pak itself, plus weapons.json (which the impostor bake reads)."""
    import hashlib
    root = B / name
    files = sorted(p for p in root.glob("*.pak") if p.name not in CARD_PAKS)
    if (root / "weapons.json").is_file():
        files.append(root / "weapons.json")
    return {p.name: hashlib.sha256(p.read_bytes()).hexdigest() for p in files}


def impostors_current(name):
    """True when impostors.pak / impostors.json exist and every pack of the map folder is byte-identical to what it was when the impostors were last
    baked (IMPOSTOR_INPUTS). No record, a changed, new or missing pack: False, and the impostors are baked (and recorded)."""
    root = B / name
    try:
        recorded = json.loads((root / IMPOSTOR_INPUTS).read_text())
    except (OSError, ValueError):
        return False
    return (root / "impostors.pak").is_file() and (root / "impostors.json").is_file() and recorded == pack_fingerprint(name)


# #315 (Lead 2026-11-12): with impostors deprecated, a map build bakes only the impostor rows its cutscene cards copy (cutscene_cards.py: the
# cinematics.bin card actors and the .pl card rows), 40 of 827 rows on the 10 campaign maps (MEASURED 2026-11-12); the full bake is --bake-impostors.
IMPOSTOR_CARD_INPUTS = "impostor_cards_inputs.json"   # PC only, never staged: what the card rows were last baked from
# the bake scripts and every local module they import, lazy imports too (step_stamps.source_closure, #315 S1; Parity 315b: convert_bitmaps' decode,
# tint and VQ encoder write the card texture, halotags reads the tags)
IMPOSTOR_CARD_SOURCES = ("tools/assets/bake_impostors.py", "tools/assets/cortana_card.py", "tools/assets/halotags.py")


def impostor_card_record(name):
    """{packs, tags, sources, disc}: the packs and weapons.json the bake reads (pack_fingerprint), the card tags the map's scenes ask for, the bake
    scripts' hashes and the source disc's identity (halotags.load_map reads the map's tags from HALO_XISO: path, size, modified time, hashed; the
    path is never written). A change of any of them rebakes every card row (a few models: seconds)."""
    import cutscene_cards as cc
    root = B / name
    tags = set(cc.cinematic_card_tags(root / "campaign" / "cinematics.bin", cc.held_weapons(root), cc.model_names(root)))
    tags |= set(cc.placement_card_tags(root / "bsp"))
    return {"packs": pack_fingerprint(name), "tags": sorted(tags),
            "sources": {s: step_stamps.source_sha(s) for s in step_stamps.source_closure(IMPOSTOR_CARD_SOURCES)},   # #315 S1: every import, lazy too
            "disc": step_stamps.setting("HALO_XISO")}


def impostor_card_args(name):
    """The arguments that make the impostors step bake the card rows only, or None when there is nothing to bake (no card row, or the record
    says every card row is current)."""
    record = impostor_card_record(name)
    if not record["tags"]:
        return None
    try:
        if json.loads((B / name / IMPOSTOR_CARD_INPUTS).read_text()) == record and (B / name / "impostors.pak").is_file():
            return None
    except (OSError, ValueError):
        pass
    return ["--only-model", ",".join(map(str, record["tags"]))]


def build(name, only=None, skip_audio=False, rebake_impostors=False, phase=None, skip=(), ignore_done=False):
    """phase: only the steps of that PHASES entry (build_batches runs every phase over all the maps); None = the whole table in its own order.
    skip: steps another job of the same map runs (#315: a hosted arena's own job, mp_jobs)."""
    if name == FULL_CAMPAIGN:
        raise SystemExit(f"{name} is the full campaign: build it with build_map.py --map {name} (build_a10_map)")
    check_cs_patch(name)
    table = steps(name)
    unknown = set(only or ()) - table.keys()
    if unknown:
        raise SystemExit(f"unknown steps: {', '.join(sorted(unknown))}")
    if only and "dco-touch" in table and ("bsp" in only or "collision" in only) and "dco-touch" not in only:
        only = [*only, "dco-touch"]   # a rewritten .dco has lost the touch pass (and a new .dcc changes the clusters it finds): an MP map's bsp / collision step always chains it (steps() holds it for the MP maps only)
    bake_reuse.invalidate(B / name)   # this bake may write the folder: never reused until a whole batch of it succeeds again (build_batches records it)
    for step, command in table.items():
        if only and step not in only:
            continue
        if step in skip:
            continue
        if phase is not None and step_phase(step) != phase:
            continue
        if skip_audio and step == "audio" and (B / name / "audio" / "audio_manifest.json").exists():
            continue
        card_only = IMPOSTORS_DEPRECATED and step in IMPOSTOR_STEPS and not rebake_impostors
        if card_only:   # #315: the cutscene card rows only (--bake-impostors: the full bake)
            card_args = impostor_card_args(name)
            if card_args is None:
                print(f"== {name} {step}: kept (the cutscene card rows are current; impostors are deprecated in gameplay, --bake-impostors bakes all)", flush=True)
                continue
            command = [*command, *card_args]
        # 2026-10-28: rebake the impostors only when a pack of the map is not byte-identical to what they were baked from (the step took
        # 3-4 minutes per map). --bake-impostors always bakes; the card-only bake has its own record (impostor_card_args).
        if step == "impostors" and not card_only and not only and not rebake_impostors and impostors_current(name):
            print(f"== {name} impostors: kept (every pack is byte-identical to the last bake's; --bake-impostors rebakes them)", flush=True)
            continue
        if keep_step(name, step, command, ignore_done):   # ignore_done: refresh_stale found the output stale, the marker cannot overrule it
            print(f"   {name} {step}: kept (finished with exit 0 before)", flush=True)
            continue
        if step == "skull-model":
            ensure_skull_donor()
        if step == "bitmaps" and "models" in table and command[0].endswith("mp_bitmaps.py") and not (B / name / "models.pak").is_file():
            # mp_bitmaps.py reads the host's own cyborg row from models.pak (mp_h2_body), and the models step comes after it: a first bake makes it first
            print(f"== {phase + ' ' if phase else ''}{name} models (the multiplayer bitmaps read its cyborg; none baked yet)", flush=True)
            run(table["models"])
        if step == "placements" and "campaign" in table and placements_need_campaign(name):
            print(f"== {phase + ' ' if phase else ''}{name} campaign (the placements read its inventory; none baked yet)", flush=True)
            run(table["campaign"])
        t = time.time()
        LAST_STEP[name] = step
        print(f"== {phase + ' ' if phase else ''}{name} {step}", flush=True)
        left = chunk_vis_locked(name) if step in CHUNK_VIS_STEPS else None
        if left == []:
            print(f"   {name} {step} done in {time.time() - t:.0f}s", flush=True)
            continue
        before = stamp_before(name, step, command)
        if stamp_skips(name, step, before):
            continue
        try:
            if step not in CHUNK_VIS_STEPS:
                run(command)
            else:
                for one in ([[*command, "--bsp", b] for b in left] if left else [command]):   # only the BSPs the lock does not cover: a locked neighbour is never rebaked
                    run_exclusive(one)
        except subprocess.CalledProcessError as e:
            # sfx_areas.py exit 2 = "re-encode": the sound quality plan (sfx/sfx_quality.json) names class rates the audio was not converted at
            # (a map's first full audio build, c10 2026-10-30). Up to SFX_REENCODE_PASSES runs: the audio steps up to this one again, convert_audio.py reads the plan;
            # a re-encode can move the plan once more (c40 11-07: 4 -> 6 steps between the passes, exact sizes replacing the scaled estimate), so sfx may ask again.
            if step != "sfx" or e.returncode != 2 or "audio" not in table:
                raise
            order = list(table)
            for again_pass in range(2, SFX_REENCODE_PASSES + 1):
                for again in order[order.index("audio"):order.index("sfx") + 1]:
                    if again not in SFX_REENCODE_STEPS:
                        continue   # campaign, cinematics, matfx...: they read clip lengths, not the sfx class rates
                    print(f"== {name} {again} (pass {again_pass}: sfx quality re-encode)", flush=True)
                    try:
                        run(table[again])
                    except subprocess.CalledProcessError as e2:
                        if again != "sfx" or e2.returncode != 2 or again_pass == SFX_REENCODE_PASSES:
                            raise
                        break   # the plan moved again: one more pass
                else:
                    break   # sfx converged
        record_bake(name, step, t)
        mark_done(name, step, command)
        step_stamps.record(B / name, step, before, t, time.time() - t)   # #315 S1: what this step ran from and wrote
        if step == "impostors" and card_only:
            (B / name / IMPOSTOR_CARD_INPUTS).write_text(json.dumps(impostor_card_record(name), indent=1))   # what the next card check compares with
        elif step == "impostors" and (B / name / "impostors.pak").is_file():
            (B / name / IMPOSTOR_INPUTS).write_text(json.dumps(pack_fingerprint(name), indent=1))   # what the next build compares its packs with
        print(f"   {name} {step} done in {time.time() - t:.0f}s", flush=True)
        if step == "anims":   # first-person rigs of every weapon kind the map has, and their per-map budget (fp_rigs.py)
            import fp_rigs
            r = fp_rigs.check(name)
            print(f"   {name} first-person rigs: {len(r['kinds'])} kinds, {r['total_bytes'] / 1024:.0f} KB "
                  f"(guns {r['gun_bytes']}, graphs {r['graph_bytes']}, hands {r['hands_bytes']} once, maps {r['map_bytes']})", flush=True)
            # the Chief's body for the player corpse (M4): the cyborg model + graph + DCDA rows, and the per-map body budget (player_body.py)
            import player_body
            print(f"   {name} {player_body.line(player_body.check(name))}", flush=True)


# The disc carries only what the Dreamcast reads. Reports, previews and anything of the PC map editor (dce-map-editor,
# assets_editable/) stay on the PC: the runtime opens no json, and the editor never runs on the Dreamcast.
PC_ONLY_SUFFIXES = {".json", ".png", ".obj", ".md", ".txt", ".py"}
REPORTS = B / "disc_report"


# Songs that left the game (2026-10-27: Svet Sinteze and AnniH8tion are out of the fights and the DISCOGRAPHY). An older build of tools/import-discography.py may have
# left them in assets_build/menu; the files stay where they are (nothing is deleted), stage_a10_disc just never stages them.
RETIRED_MENU_FILES = ("dce_svet_sinteze.dcm", "dce_annih8tion.dcm")
DOSSIER_FONTS_PAK = "dossier_fonts.pak"   # F-DOSSIER-SAIRA-DISC: staged only while convert_fonts.dossier_ships() (MW_DOSSIER_SAIRA 1); an old one in assets_build/menu stays there, off the disc
# Folders of assets_build/menu that go into the disc root whole (tools/stage_discs.py ROOT_DIRS puts them on both discs).
MENU_DIRS = ("ffmusic",)


def disc_file(src):
    """True when a file may go on the disc."""
    src = Path(src)
    return src.suffix.lower() not in PC_ONLY_SUFFIXES and "assets_editable" not in src.parts


def copy(src, dst):
    if not disc_file(src) or not disc_file(dst):
        raise ValueError(f"PC-only file must not go on the disc: {src}")
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def strip_sbsp(data):
    """tags.pak without the sbsp blobs ('DCTG' | count | count x {index, class[4], offset, size} | blobs)."""
    if data[:4] != b"DCTG":
        raise ValueError("tags.pak: bad magic")
    count = struct.unpack_from("<I", data, 4)[0]
    rows = [struct.unpack_from("<I4sII", data, 8 + 16 * i) for i in range(count)]
    keep = [r for r in rows if r[1][::-1] != b"sbsp"]
    head = 8 + 16 * len(keep)
    at = (head + 3) & ~3
    table, body = bytearray(), bytearray()
    for index, cls, offset, size in keep:
        while (at + len(body)) % 4:
            body.append(0)
        table += struct.pack("<I4sII", index, cls, at + len(body), size)
        body += data[offset:offset + size]
    return b"DCTG" + struct.pack("<I", len(keep)) + bytes(table) + b"\0" * (at - head) + bytes(body)




def subtitle_files():
    """The subtitle files this disc takes: every language's blob (and the ja glyph file) but
    those src/lang.h LANG_DISABLED_MASK leaves out (none while it is 0). Baked by the
    separate 'subtitles' localisation step; absent without it, so nothing is staged (the copy loops skip a missing file)."""
    sys.path.insert(0, str(ROOT / "tools"))
    import lang_strings
    return subtitle_blob.disc_file_names(lang_strings.disabled_codes())


STAGED_FILES = [   # a map's top-level files staged before the subtitle files, in this order
    "tagindex.bin",
    "bitmaps.pak",
    "hud_sprites.pak",
    "models.pak",
    "models_b.pak",
    "models_f.pak",
    "shadow_proxy.pak",
    "models_a.pak",
    "models_x.pak",
    "cross_quads.pak",
    "decals.pak",
    "cutscene_cards.pak",
    "anims.pak",
    "anims_ff.pak",
]
STAGED_FILES_AFTER_SUBTITLES = [   # the rest, staged after the subtitle files
    "weapons.bin",
    "bodymesh.bin",
    "map.bin",
    "shield.bin",
    "vehicles.bin",
    "vehpaths.bin",
    "vehcoll.pak",
    "vehfeat.pak",
    "ffbody.bin",   # FIREFIGHT's extra clips of the Chief, never read by the campaign
    "mpgame.bin",
    "mpnav.bin",
    "mpcamo.bin",
    "spartan_f.bin",
    "spartan_h2.bin",
    "h2hud.pak",
]


def h2guns_files():
    """Each hosted Halo 2 arena's gun HUD pak, or none while the Halo 2 guns are off."""
    if not mp_h2_weapons.enabled():
        return []
    return [f"h2guns_{h2}.pak" for h2 in mp_maps.MP_H2_HOSTED]


# The files an arena with its own vehicle types loads instead of its host's (src/level.c
# mp_arena_file): its weapons, its vehicles' hulls and their feature rows.
ARENA_FILE_KINDS = (("weapons", ".bin"), ("vehcoll", ".pak"), ("vehfeat", ".pak"),
                    ("vehsfx", ".bin"))


def arena_files():
    """The per-arena files the vehicle-imports step writes (mp_banshee.py)."""
    return [f"{stem}_{h2}{ext}" for h2 in mp_maps.MP_VEHICLE_ARENAS
            for stem, ext in ARENA_FILE_KINDS]


def staged_files():
    """Every top-level file stage_map copies when the map has it, in staging order."""
    match_files = [f"mp{k}_{h2}.bin" for h2 in mp_maps.MP_H2_HOSTED for k in ("game", "nav")]
    vehicle_files = [f"vehicles_{h2}.bin" for h2 in mp_maps.MP_H2_VEHICLES]
    return [*STAGED_FILES, *subtitle_files(), *STAGED_FILES_AFTER_SUBTITLES,
            *h2guns_files(), *match_files, *vehicle_files, *arena_files()]


def stage_map(name, disc):
    """Copy one built map's runtime files into disc/<name>; returns the staged byte count."""
    src, dst = B / name, disc / name
    import mover_files   # K2-C3: a map without its OpenCE mover files must not reach a disc (the fallback mover has no step-up)
    mover_files.require(src / "bsp", src / "campaign")
    if dst.exists():
        if dst.resolve().parent != disc.resolve():
            raise ValueError("staging path escapes the disc folder")
        shutil.rmtree(dst)
    if (src / "bodymesh.bin").exists() and (src / "campaign" / "runtime_audit.json").exists():
        import body_mesh   # the lead's rule: a map over the floor tripwire drops its largest non-hero body mesh, never raises the tripwire
        body_mesh.fit(name)
    for f in staged_files():
        if (src / f).exists():
            copy(src / f, dst / f)
    if (src / "tags.pak").exists():
        dst.mkdir(parents=True, exist_ok=True)
        (dst / "tags.pak").write_bytes(strip_sbsp((src / "tags.pak").read_bytes()))
    if name in FIREFIGHT_HOSTS:   # OUTPOST's roster (Halo: DCE DEPARTURE): FIREFIGHT hosts only, the campaign never reads it
        dst.mkdir(parents=True, exist_ok=True)
        for f, make in OUTPOST_REPO_FILES.items():
            (dst / f).write_bytes((src / f).read_bytes() if (src / f).exists() else make())
    arenas = ROOT / "tools" / "assets" / "outpost_arenas" / f"{name}.bin"   # OUTPOST M2: this map's contract pieces (arena_bake.py, repo data): read one piece at a time on a run's entry, never resident (src/firefight_arena_file.h)
    if arenas.exists():
        copy(arenas, dst / "arenas.bin")
    chunk_vis_locked(name)   # #310: the locked .vis restored before it is copied (an outdoor BSP the lock does not cover keeps what its bake wrote)
    import ram_ladder   # docs/plans/RAM_DEGRADE_LADDER.md: a tight BSP leaves out the files its ladder steps name (tools/assets/ram_ladder.json), by data
    ladder = ram_ladder.load()
    for f in (src / "bsp").glob("*"):
        if f.suffix in (".dcb", ".pl", ".dcc", ".dcm", ".dcv", ".dco", ".dcn", ".dcl", ".dlu", ".dyl", ".vis", ".att", ".dcf", ".dcw"):   # .dlu: per-pixel lightmap uv (src/lmlayer.h); .dyl: dynamic lights (src/dynlight.h); .att: attachment emitters (src/fx.h); .dcf: planar fog (src/planarfog.h)
            if f.suffix in ram_ladder.skipped_suffixes(name, f.stem, ladder):
                print(f"ram ladder: {name}/{f.stem}: {f.name} not staged ({f.stat().st_size} B of main RAM kept free)")
                continue
            if f.suffix == ".dcb" and f.stem in pack_bsp.PACKED_BSPS:   # F-BSP-VPACK (#138): the disc copy keeps 20 B vertices (assets_build stays float for the tools)
                packed, r = pack_bsp.pack(f.read_bytes())
                if r["seam_breaks"] or r["worst_xyz_wu"] > 0.002:
                    raise SystemExit(f"{name}/{f.name}: packed vertices off the grid ({r})")
                (dst / "bsp").mkdir(parents=True, exist_ok=True)
                (dst / "bsp" / f.name).write_bytes(packed)
                print(f"vertex pack: {name}/{f.name} {r['bytes_before']:,} -> {r['bytes_after']:,} B, worst {r['worst_xyz_wu']:.4f} wu, 0 seam breaks")
                continue
            copy(f, dst / "bsp" / f.name)
    for f in (f"{name}.dccp", "doorcoll.pak", "doorfeat.pak", "objcoll.pak", "objfeat.pak", "objects.bin", "ai.bin", "cameras.bin", "controls.bin", "devfx.bin", "blips.bin", "bodies.bin", "targets.bin", "customanim.bin", "profiles.bin"):   # objects, ai, cameras: a compiled campaign only (a30); controls.bin: a map with a ctrl placement; devfx.bin: the sounds of its machines and controls; bodies.bin: a map with placed-dead bipeds (a30)
        if (src / "campaign" / f).exists():
            copy(src / "campaign" / f, dst / "campaign" / f)
    for f in disc_sfx_files(src / "sfx"):
        copy(f, dst / "sfx" / f.name)
    index_rows = (src / "audio" / "dialogue_index.bin").read_bytes()[8:12] if (src / "audio" / "dialogue_index.bin").exists() else b""
    if index_rows and (name in DIALOGUE_MAPS or index_rows != b"\0\0\0\0"):   # the streamed campaign audio (a30, F4); aivox.bin and the manifest stay on the PC. A host's index emptied by discography_pack.py (c40, d40: the fight music is /cd/ffmusic now) stays off the disc
        for f in ("dialogue_index.bin", "music.bin", "dialog.bin", "cutscene.bin") if name in DIALOGUE_MAPS else ("dialogue_index.bin", "music.bin"):   # a host with only the DISCOGRAPHY arena songs (d40) has no dialog or cutscene stream: its stale PC-side files stay off the disc
            copy(src / "audio" / f, dst / "audio" / f)
    # F-SUBTITLES: the map's lines per language (subtitle_files above, baked by the separate localisation step), keyed by the tags of audio/dialogue_index.bin; a file of a switched-off language stays in assets_build
    for f in ("cinematics.bin", "cinematic_paths.bin", "cinematic_vpaths.bin", "cinematic_anims.pak", "scripted_impostors.pak"):   # a map with baked cutscenes (build_cinematics.py); cinematics_report.json stays on the PC
        if (src / "campaign" / f).exists():
            copy(src / "campaign" / f, dst / "campaign" / f)
    if has_vehicles(name) and os.environ.get("DC_VEHICLE_PREVIEW") == "1":
        # DEV PREVIEW (vehicles spec P-B3): a30's Warthogs are all script-created, so a dev image could not show one. With this empty marker the
        # runtime creates the Warthogs of each BSP at load (src/level.c vehicle_preview). Written only on request, and every restage removes it.
        dst.mkdir(parents=True, exist_ok=True)
        (dst / PREVIEW_MARKER).write_bytes(b"1")
    stage_h2_arenas(name, dst)
    stage_mp_hosted(name, dst)
    stage_lang_map(name, dst)   # D2 T: the map's tag text per language (after the copy: the folder was just made new)
    return sum(p.stat().st_size for p in dst.rglob("*") if p.is_file())


# FIREFIGHT's Flood host on disc 1 (Halo: DCE DEPARTURE, not OpenCE; src/level.c ff_hosts, FF_MAW_FOLDER): a copy of the Maw's files a FIREFIGHT run opens, in a folder that is no map id,
# so the CAMPAIGN list, the disc prompt (/cd/<id>/map.bin) and DREAMCAST MAGIC (/cd/<id>/models.pak) never see a d40 on disc 1. Never the BSPs, the campaign package, the vehicle paths or the
# dialogue / cutscene streams (campaign/objcoll.pak + objfeat.pak are the props' collision, P70): level.c load_assets_firefight builds one empty cluster, campaign_synth is in memory (docs/plans/FIREFIGHT.md "The Maw on disc 1").
FIREFIGHT_HOST = "d40"
FIREFIGHT_HOST_FOLDER = "ffmaw"
FIREFIGHT_HOST_FILES = ("tagindex.bin", "map.bin", "models.pak", "models_b.pak", "models_f.pak", "bitmaps.pak", "weapons.bin", "bodymesh.bin", "anims_ff.pak", "anims.pak", "models_x.pak", "cross_quads.pak", 
                        "shadow_proxy.pak", "models_a.pak", "hud_sprites.pak", "tags.pak", "shield.bin", "audio/dialogue_index.bin", "audio/music.bin", "ffbody.bin",
                        "vehicles.bin", "vehcoll.pak", "vehfeat.pak", "outpost_roster.bin", "outpost_lines.bin", "outpost_story.bin",
                        "campaign/objcoll.pak", "campaign/objfeat.pak")   # P70: the CE collision tags of the props (objcoll.pak 18,896 B, objfeat.pak the same parts' features); FFVEH: the Warthog of a FIREFIGHT run (45,132 B); never vehpaths.bin   # sfx/: every disc sfx file (disc_sfx_files)


# 69 ARENA A4 (Halo: DCE DEPARTURE): disc 1's Flood host becomes ffc40, the same kind of copy of Two Betrayals (c40) plus the ONE BSP its arenas are pieces of (c40_a: PURGATORY the
# canyon, TERMINUS the snow bowl; src/firefight_arenas.h). Staged instead of ffmaw when the source has c40 (level.c ff_hosts tries ffc40 before ffmaw: an older disc keeps the Maw).
FIREFIGHT_FLOOD_HOST = "c40"
FIREFIGHT_FLOOD_FOLDER = "ffc40"
FIREFIGHT_FLOOD_BSPS = ("c40_a",)
FIREFIGHT_BSP_SUFFIXES = (".dcb", ".dcv", ".dco", ".dcn", ".dlu", ".dcc", ".dcl", ".dyl", ".vis", ".dcf", ".dcw", ".att", ".pl", ".dcm")   # what level.c load_assets opens of a BSP (tools/disc_sort.py BSP_EXTENSIONS)


# H2b (Halo: DCE DEPARTURE, docs/plans/H2B_WAR_GAMES.md): the Halo 2 war game arenas, assets_build/h2/<name> (tools/assets/convert_h2bsp.py --out), staged into the FIREFIGHT hosts
# that offer them (arena_bake.py H2_ARENAS: the hosts of its rows): bsp/<name>.* beside the host's own BSPs, the host's biped rows in the .dcm, its own textures in bsp/<name>.h2bm (the host's bitmaps.pak untouched: no campaign RAM).


def stage_h2_arenas(host, dst):
    """Every Halo 2 arena that `host` offers into the staged folder dst; the names staged. Nothing when assets_build/h2/<name> was not converted (the table's Halo 2 rows then
    point at a BSP the disc lacks and level.c offers no such arena: firefight_bsp_arena_find). A host without biped rows yet is a warning, not a failed disc."""
    import stage_h2_arena
    from arena_bake import H2_ARENAS
    done = []
    objects = os.environ.get("H2_OBJECTS") == "1"   # the variant with the placed scenery, machines and crates (convert_h2bsp.py --objects): off unless asked, the hosts are tight on RAM
    for name, (hosts, _pick, _label) in H2_ARENAS.items():
        if host in hosts and (B / "h2" / name / f"{name}.dcb").exists() and Path(dst).exists():
            variant = objects and (B / "h2" / name / f"{name}.objects.dcb").exists()
            if objects and not variant:
                print(f"Halo 2 arena {name}: H2_OBJECTS=1 but no {name}.objects.dcb (convert with --objects); staging the plain level")
            try:
                stage_h2_arena.stage(B / "h2" / name, Path(dst), name, force=True, objects=variant)
                done.append(name)
            except (ValueError, FileNotFoundError) as exc:
                print(f"Halo 2 arena {name} not staged into {dst}: {exc}")
    return done


def has_halo2_vehicle(name):
    """True when the arena's vehicle entry (mp_maps.MP_VEHICLE_ARENAS) holds a vehicle that is
    read from its Halo 2 map; that arena's textures come from its h2tex pak."""
    import mp_banshee
    return any(mp_banshee.is_h2(key) for key in mp_maps.MP_VEHICLE_ARENAS.get(name, ()))


def stage_arena_textures(host, dst, name):
    """The arena's Halo 2 vehicle textures (vehicle-imports, mp_maps.MP_ARENA_TEXTURES) appended
    to its staged bsp/<name>.h2bm; nothing when the arena has none. The built .h2bm stays.
    Raises SystemExit when a Halo 2 vehicle needs the pak and the pak is missing or unreadable."""
    import stage_h2_arena
    extra = B / host / mp_maps.MP_ARENA_TEXTURES.format(name)
    staged = Path(dst) / "bsp" / f"{name}.h2bm"
    if not staged.is_file():
        return 0
    data = extra.read_bytes() if extra.is_file() else b""
    if not data or not stage_h2_arena.read_pak(data):
        if has_halo2_vehicle(name):
            raise SystemExit(f"MULTIPLAYER: {name} places a Halo 2 vehicle, but {extra} is "
                             f"missing or unreadable: run the {host} build's vehicle-imports step")
        return 0
    staged.write_bytes(stage_h2_arena.merge_textures(staged.read_bytes(), data))
    return len(data)


def stage_mp_hosted(host, dst):
    """MULTIPLAYER (F15; mp_maps.MP_H2_HOSTED): the Halo 2 match maps `host` carries (MIDSHIP in hangemhigh) into the staged folder dst, as stage_h2_arenas stages a FIREFIGHT
    arena: bsp/<name>.dcb .dco .dcn .dcc, the .dcm with the host's biped physics, an empty .pl and the .h2bm texture pak (stage_map's bsp copy leaves .h2bm out; level.c
    h2_arena_textures_prepare reads it in a match too). RAISES when the hosted map is not converted or does not stage (Senior 2026-11-03): the menu offers the match
    (map.c MP rows), and a match on a missing map is worse than a failed build. A campaign map hosts nothing: its stage is as before."""
    import stage_h2_arena
    done = []
    for name, folder in mp_maps.MP_H2_HOSTED.items():
        if folder != host:
            continue
        if not (B / "h2" / name / f"{name}.dcb").exists():
            raise SystemExit(f"MULTIPLAYER: {host} hosts {name}, but assets_build/h2/{name}/{name}.dcb is not converted "
                             f"(python tools/assets/convert_h2bsp.py <the Halo 2 {name}.map> --out assets_build/h2/{name})")
        objects = name in mp_maps.MP_H2_OBJECTS   # #499: Midship stages its placed objects (platform crate, mid pillars) and the solids of them, not the plain level
        if objects and not (B / "h2" / name / f"{name}.objects.dcb").exists():
            raise SystemExit(f"MULTIPLAYER: {host} hosts {name} with its placed objects (mp_maps.MP_H2_OBJECTS), but assets_build/h2/{name}/{name}.objects.dcb is not converted "
                             f"(python tools/assets/convert_h2bsp.py <the Halo 2 {name}.map> --out assets_build/h2/{name} --objects)")
        try:
            stage_h2_arena.stage(B / "h2" / name, Path(dst), name, force=True, objects=objects)
            stage_arena_textures(host, Path(dst), name)
        except (ValueError, FileNotFoundError) as exc:
            raise SystemExit(f"MULTIPLAYER: {name} did not stage into {dst}: {exc}") from None
        import h2_ambience
        # Each staged cluster names its own bed (sfx/ambient.bin); no bed = stays as converted.
        h2_ambience.mark_staged(B / host, Path(dst), name)
        # bsp/<name>.pl: level.c load_models opens it outside FIREFIGHT and fails the load without it (b3 boot 2026-11-03: "Opening object placements
        # /cd/hangemhigh/bsp/midship.pl"). A Halo 2 map has no CE scenario placements (its scenery is not converted, as FIREFIGHT's Halo 2 arenas, which skip the
        # .pl): an empty DCPL, 8 bytes (convert_placements.py format). The match items are mpgame_<name>.bin rows (level.c mp_item_rows), not .pl rows.
        # An objects arena whose props are separate objects (h2_props.py) stages their rows instead, and its prop models join the host's models.pak (load_models
        # reads only the tags a .pl names, so the host's own maps load as before).
        pl = Path(dst) / "bsp" / f"{name}.pl"
        props_pl, props_pak = B / "h2" / name / f"{name}.objects.pl", B / "h2" / name / f"{name}.objects.props.pak"
        if objects and props_pl.exists() and props_pak.exists():
            import h2_props
            pak = Path(dst) / "models.pak"
            pak.write_bytes(h2_props.merge(pak.read_bytes(), props_pak.read_bytes()))
            copy(props_pl, pl)
            spins = B / "h2" / name / f"{name}.objects.spin"   # the machines that turn on the spot (h2_props.spin; level.c prop_spin_load reads spin_<name>.bin)
            if spins.exists():
                (Path(dst) / f"spin_{name}.bin").write_bytes(spins.read_bytes())
            for ext, staged_ext in (("objcoll", "pak"), ("objfeat", "pak"), ("props", "bin")):   # a destructible prop's solid and numbers (convert_h2bsp.destructible_files; level.c mp_arena_file reads <ext>_<arena>.<pak|bin>)
                solid, staged_solid = B / "h2" / name / f"{name}.objects.{ext}", Path(dst) / f"{ext}_{name}.{staged_ext}"
                if solid.exists():
                    staged_solid.write_bytes(solid.read_bytes())
                else:
                    staged_solid.unlink(missing_ok=True)
            gate, staged_gate = B / "h2" / name / f"{name}.objects.gate", Path(dst) / f"gate_{name}.bin"   # #569: the gate's moving parts (h2_gate.py; level.c mp_gate_load reads gate_<name>.bin)
            if name in mp_maps.MP_H2_GATES and not gate.exists():
                raise SystemExit(f"MULTIPLAYER: {name}'s gate has no {gate.name}: the match would "
                                 f"draw it closed and let players through (python tools/assets/"
                                 f"convert_h2bsp.py <the Halo 2 {name}.map> --out "
                                 f"assets_build/h2/{name} --objects)")
            if gate.exists():
                staged_gate.write_bytes(gate.read_bytes())
            else:
                staged_gate.unlink(missing_ok=True)
        else:
            pl.write_bytes(b"DCPL" + struct.pack("<I", 0))
        done.append(name)
    zsky = B / host / "sky_zanzibar.bin"   # F-ZANZIBAR-SKY: tools/assets/zanzibar_sky.py's 512 px cloud composite (made from the retail map when missing), read by Zanzibar's match (src/level.c og_sky_patch)
    if "zanzibar" in done:
        if not zsky.exists():
            import zanzibar_sky
            zanzibar_sky.main(["--map", host])
        if zsky.exists():
            copy(zsky, Path(dst) / "sky_zanzibar.bin")
    return done


def stage_firefight_host(disc, src=None, host=FIREFIGHT_HOST, folder=FIREFIGHT_HOST_FOLDER, bsps=()):
    """disc/<folder> (ffmaw by default) from src, a folder holding the host's runtime files (a staged disc's map, or assets_build/<host> by default), plus bsp/<b>.* of `bsps`
    (a BSP arena's level). Returns the staged byte count; 0 (nothing made) when src has no models.pak. tags.pak is stripped of its sbsp blobs as stage_map does (a second strip
    changes nothing)."""
    src = Path(src) if src else B / host
    dst = Path(disc) / folder
    if not (src / "models.pak").exists():
        return 0
    if dst.exists():
        if dst.resolve().parent != Path(disc).resolve():
            raise ValueError("staging path escapes the disc folder")
        shutil.rmtree(dst)
    for f in FIREFIGHT_HOST_FILES:
        if f in OUTPOST_REPO_FILES:   # OUTPOST's roster, lines and story (Halo: DCE DEPARTURE): repo data, not a map conversion; a host source without one gets the file the tool writes
            (dst / f).parent.mkdir(parents=True, exist_ok=True)
            (dst / f).write_bytes((src / f).read_bytes() if (src / f).exists() else OUTPOST_REPO_FILES[f]())
            continue
        if not (src / f).exists():
            continue
        if f == "anims.pak" and (src / "anims_ff.pak").exists():
            continue   # a FIREFIGHT-only folder opens anims_ff.pak (the whole graphs, src/level.c open_anims); the trimmed campaign pak is no use here
        if f.startswith("audio/") and (src / "audio" / "dialogue_index.bin").is_file() and (src / "audio" / "dialogue_index.bin").read_bytes()[8:12] == b"\0\0\0\0":
            continue   # an index discography_pack.py emptied (the fight music is /cd/ffmusic now): not staged, as stage_map leaves it out
        if f == "tags.pak":
            dst.mkdir(parents=True, exist_ok=True)
            (dst / f).write_bytes(strip_sbsp((src / f).read_bytes()))
        else:
            copy(src / f, dst / f)
    if (src / "sfx").is_dir():
        for f in disc_sfx_files(src / "sfx"):
            copy(f, dst / "sfx" / f.name)
    arenas = ROOT / "tools" / "assets" / "outpost_arenas" / f"{host}.bin"   # OUTPOST M2: the host map's contract pieces (stage_map does the same for the campaign folder)
    if arenas.exists():
        copy(arenas, dst / "arenas.bin")
    for b in bsps:
        for suffix in FIREFIGHT_BSP_SUFFIXES:
            if (src / "bsp" / (b + suffix)).exists():
                copy(src / "bsp" / (b + suffix), dst / "bsp" / (b + suffix))
    stage_h2_arenas(host, dst)
    return sum(p.stat().st_size for p in dst.rglob("*") if p.is_file())


def stage_firefight_disc1(disc, root):
    """Disc 1's FIREFIGHT Flood host from root (a folder of map folders): ffc40 when root has c40, else ffmaw from d40. (folder, bytes), (None, 0) for neither."""
    root = Path(root)
    n = stage_firefight_host(disc, root / FIREFIGHT_FLOOD_HOST, FIREFIGHT_FLOOD_HOST, FIREFIGHT_FLOOD_FOLDER, FIREFIGHT_FLOOD_BSPS)
    if n:
        return FIREFIGHT_FLOOD_FOLDER, n
    n = stage_firefight_host(disc, root / FIREFIGHT_HOST)
    return (FIREFIGHT_HOST_FOLDER, n) if n else (None, 0)


def built(name):
    return all((B / name / f).exists() for f in ("map.bin", "tags.pak", "models.pak", f"campaign/{name}.dccp"))


def stage_credits(disc):
    """The credits roll's music (<CREDITS_MAP>/audio/credits.dcm, export_credits_audio.py) and its picture pack (<CREDITS_MAP>/credits_art.pak,
    build_credits_art.py) go to the ROOT of the disc folder, whichever maps are staged: the roll plays from the menu (any disc) and after d40, and music.dat /
    gallery_night.dcm already sit in both roots. Moved, not copied: no map folder holds them. Returns the staged byte count, 0 when neither is built (the
    roll then plays silent over its drawn background; a missing pack alone keeps the music)."""
    staged = 0
    for src, name in ((B / CREDITS_MAP / "audio" / "credits.dcm", "credits.dcm"), (B / CREDITS_MAP / "credits_art.pak", "credits_art.pak")):
        if src.exists():
            copy(src, Path(disc) / name)
            staged += src.stat().st_size
    return staged


STORY_ART = B / "story_art.pak"   # OUTPOST's story pictures (tools/assets/story_art.py from her docs/images/outpost; src/outpost_story_art.h)


def stage_story_art(disc):
    """OUTPOST's story pictures (assets_build/story_art.pak, tools/assets/story_art.py) go to the ROOT of the disc folder, so both release discs carry them
    (tools/stage_discs.py: a root file goes to both): the opening, the briefings, the reports and the ending are read on either disc. Returns the bytes staged,
    0 when the pack is not built (the story pages then show their drawn backdrop, as before the pictures)."""
    if not STORY_ART.exists():
        return 0
    copy(STORY_ART, Path(disc) / STORY_ART.name)
    return STORY_ART.stat().st_size


def stage_alpha_maps(disc, maps=None):
    """Stage every built Alpha map (or `maps`) into disc; returns {map: bytes}."""
    stage_credits(disc)
    stage_story_art(disc)
    sizes = {}
    for name in BUILDABLE if maps is None else maps:
        if built(name):
            sizes[name] = stage_map(name, disc)
            print(f"staged {name}: {sizes[name] / 1048576:.1f} MB")
        else:
            print(f"  {name}: not built, not staged")
    return sizes


# ------------------------------------------------------------------------------------------------ a10, the full campaign
# (until 2026-10-27 tools/assets/build_a10.py, moved here unchanged; build_a10.py forwards to `build_map.py --map a10` for one release)
#
# Runs, in order: bitmaps, bsp, models, placements, tags (everything else),
# collision (bsp/*.dcc from tags.pak), anims (anims.pak), impostors, audio
# (tools/audio/convert_audio.py, only if assets_build/audio is missing or --force-audio), ambient (needs audio + bsp), footsteps (needs collision + audio),
# sfx (residency groups, needs audio + bsp + ambient + footsteps). Then stages assets_build/disc/ (= menu files + a10/) and writes disc_report/a10_index.json
# (PC only, never on the disc) with sizes and a budget report. `make disc` uses assets_build/disc automatically afterwards.
#
# Disc layout (assets_build/disc/):
#   <menu files>                     unchanged (music.dat, scene.bin, logo.argb, *.pcm)
#   a10/tagindex.bin                 tag index: class + name for all 3357 tags (tag indices are used by every pak)
#   a10/tags.pak                     relocatable tag blobs (scenario, scripts, shaders, objects, effects, UI, collision, ...), without the sbsp blobs
#   a10/bitmaps.pak, models.pak      PVR textures, skinned DCMD models
#   a10/anims.pak, impostors.pak     baked antr animations (convert_anims.py), object impostor atlases (bake_impostors.py, docs/IMPOSTORS.md)
#   a10/bsp/*.dcb, *.pl, *.dcc ...   render chunks per BSP + object placements + collision BSP + mover features
#   a10/audio/{music,dialog,cutscene}.bin + dialogue_index.bin    AICA ADPCM (streamed), bounded voice/music index
#   a10/campaign/a10.dccp            campaign predicates, tracks, actors, doors; doorcoll/doorfeat/objcoll/objfeat.pak; cinematics.bin
#   a10/sfx/sfx_{common,script,<bsp>}.bin + sfx_index.bin, sfx_play.bin + aivox.bin    AICA ADPCM effects by residency group, the play group, unit vocals
#   (json reports, previews and the PC map editor's files never go on the disc: disc_file)
A10_STEPS = {
    # "loading" (convert_loading.py: the loading art, loading.rgb565) is gone: the loading screen is a coloured gradient, no art file (2026-10-24)
    "fonts": ["tools/assets/convert_fonts.py"],   # fonts.pak at the disc root, needs only the map
    "bitmaps": ["tools/assets/convert_bitmaps.py"],
    "hud-sprites": ["tools/assets/export_hud_sprites.py"],   # needs bitmaps.json
    "bsp": ["tools/assets/convert_bsp.py"],
    "bsp-chunks": ["tools/assets/cut_bsp_chunks.py"],   # F-BSP-CHUNKS: bsp/<base>_out|_cave .dcb .dco .dcn (a30 only); needs bsp
    "object-lights": ["tools/assets/export_object_lights.py"],   # bsp/<name>.dcl: the OpenCE object lightmap sample as a grid (reflection tint of the Chief visor); optional, needs only the map
    "models": ["tools/assets/convert_models.py"],
    "placements": ["tools/assets/convert_placements.py"],
    "water": ["tools/assets/export_water.py"],   # bsp/<name>.dcw: the water fog planes (src/water.h); needs only the map
    "planar-fog": ["tools/assets/export_planar_fog.py"],   # bsp/<name>.dcf: the BSP fog planes and their fog tags (the a10a smoke); needs only the map
    "dynamic-lights": ["tools/assets/export_dynamic_lights.py"],   # bsp/<name>.dyl: the placed objects' dynamic ligh attachments + lit shaders; after placements
    "chunk-vis": ["tools/assets/export_chunk_vis.py"],   # bsp/<name>.vis: baked chunk visibility of the outdoor BSPs (src/chunkvis.h); needs bsp
    "attachments": ["tools/assets/export_attachments.py"],   # bsp/<name>.att + attachments.json: the pctl / effe emitters (CE fidelity B1); after placements and bitmaps
    "tags": ["tools/assets/export_tags.py"],
    "weapons": ["tools/assets/campaign_sword_weapons.py", "--map", "a10"],   # the empty sword kind
    "map-info": ["tools/assets/export_map_info.py"],   # map.bin: starting profile, the hud tags (docs/MAPS.md)
    "campaign": ["tools/assets/inspect_campaign.py"],   # host evidence; needs tags
    "collision": ["tools/assets/convert_collision.py"],   # needs tags
    "door-collision": ["tools/assets/convert_door_collision.py"],   # coll tags of the door machines, needs tags + models
    "object-collision": ["tools/assets/convert_object_collision.py"],   # scenery / control / light fixture coll tags, needs tags + models
    "anims": ["tools/assets/convert_anims.py"],   # needs tags and models
    "impostors": ["tools/assets/bake_impostors.py", "--preview"],   # needs models and anims; editor card previews
    "custom-models": ["tools/assets/custom_models.py"],   # imported actors appended to models/bitmaps/anims/tagindex (no retail map)
    "preferred-models": ["tools/assets/apply_preferred_models.py"],  # opt-in import/prefer/<retail tag path>.dcactor geometry swaps
    "skull-model": ["tools/assets/skull_model.py", "--map", "a10"],   # GitHub #33: the found-skull pickup's model + 32 x 32 map appended to models / bitmaps / tagindex; after custom-models and preferred-models
    "audio": ["tools/assets/fanfare_audio.py"],   # F-GRUNT-BIRTHDAY: convert_audio + the skull fanfare (sfx pak entry + tagindex row)
    "stitch-music": ["tools/audio/stitch_music.py"],
    "dialogue": ["tools/assets/build_dialogue.py"],
    "subtitles": ["tools/assets/convert_subtitles.py"],   # F-SUBTITLES-BAKE: the committed translations -> subtitles_<code>.bin (a10 rows: folders x10 x20 x30); after dialogue
    "campaign-runtime": ["tools/assets/convert_campaign.py"],
    "cinematics": ["tools/assets/build_cinematics.py"],
    "scripted-impostors": ["tools/assets/bake_scripted_impostors.py"],  # needs cinematic graphs + models
    "cutscene-cards": ["tools/assets/cutscene_cards.py"],   # cutscene_cards.pak: impostors.pak's atlases of the card rows of the scenes (cinematics.bin, .pl) only; after cinematics and placements
    "decals": ["tools/assets/decals.py", "--map", "a10"],   # decals.pak: floor paint, signs
    # unit vocals: play blocks + aivox.bin for "sfx". After campaign-runtime and cinematics: it gates on campaign/runtime_audit.json (the map
    # spawns actors) and proves from cinematics.bin that no cutscene plays a class 19 sound before it trims a legacy dialog.bin; before
    # them a clean build found neither file and exported no vocals. A legacy split rebuilds dialogue_index.bin itself.
    "aivox": ["tools/assets/aivox.py"],
    "footsteps": ["tools/assets/export_footsteps.py"],   # sfx/footsteps.bin + the "footsteps" play block; needs collision (bsp/*.materials.json), audio; before "sfx"
    "matfx": ["tools/assets/export_matfx.py"],   # sfx/matfx.bin: material effects (water splashes, tyre slip); needs bitmaps + footsteps
    "ambient": ["tools/assets/ambient_bank.py"],   # background sounds + sound scenery loops: play blocks and sfx/ambient.bin; before sfx
    "weapon-audio": ["tools/assets/weapon_audio.py"],
    "vehicle-audio": ["tools/assets/vehicle_audio.py", "--map", "a10"],   # sfx/vehsfx.bin + the play blocks vehl<n>: the looping sounds of a10's machines (doors, klaxons, the shield generator); no gameplay vehicles. After ambient, before sfx
    "sfx": ["tools/assets/sfx_areas.py"],
    "sfx-use": ["tools/assets/sfx_use.py", "--map", "a10"],   # sfx/sfxuse.bin: the response / melee hit sounds a10 cannot request (src/sfx_use.h); after campaign-runtime (runtime_audit.json) and sfx (sizes)
}
# Explicit groups for --only. Order matters: placements/cinematics read the frozen pin, scripted clips follow the cinematic graphs.
A10_GROUPS = {"profile-bake": ["custom-models", "preferred-models", "skull-model", "campaign-runtime", "placements", "cinematics", "scripted-impostors", "cutscene-cards"]}
A10_PROFILE_STEPS = ("campaign-runtime", "placements", "cinematics", "scripted-impostors", "cutscene-cards")   # steps that depend on the pinned editor version
SOUND_RAM = 2 * 1024 * 1024  # AICA


def run_a10_step(step, profile_path=None, bake_impostors=False):
    t = time.time()
    if step in CHUNK_VIS_STEPS and chunk_vis_locked(FULL_CAMPAIGN) == []:   # a10: every BSP intentional-none (rooms; F78 / F82 displays)
        print(f"== {step}", flush=True)
        print(f"   {step} done in {time.time() - t:.0f}s", flush=True)
        return
    command = [sys.executable, *[str(ROOT / s) if s.endswith(".py") else s for s in A10_STEPS[step]]]   # script paths only: option values such as --map a10 stay literal
    card_only = IMPOSTORS_DEPRECATED and step in IMPOSTOR_STEPS and not bake_impostors
    if card_only:   # #315: the cutscene card rows only, as build() (--bake-impostors: the full bake)
        card_args = impostor_card_args(FULL_CAMPAIGN)
        if card_args is None:
            print(f"== {step}: kept (the cutscene card rows are current; --bake-impostors bakes all)", flush=True)
            return
        command.extend(card_args)
    print(f"== {step}", flush=True)
    if step in ("campaign-runtime", "placements", "cinematics") and profile_path:
        command.extend(("--profile", str(profile_path)))
    before = stamp_before(FULL_CAMPAIGN, step, command)   # with --profile: the pin (assets_build/cutscene-profile-build.json) is a cinematics input
    if stamp_skips(FULL_CAMPAIGN, step, before):
        return
    subprocess.run(command, check=True)
    record_bake("a10", step, t)   # bake_record.json: the generator hashes (tools/verify_build_inputs.py STEP_SOURCES)
    step_stamps.record(B / FULL_CAMPAIGN, step, before, t, time.time() - t)   # #315 S1
    if card_only:
        (B / FULL_CAMPAIGN / IMPOSTOR_CARD_INPUTS).write_text(json.dumps(impostor_card_record(FULL_CAMPAIGN), indent=1))
    print(f"   {step} done in {time.time() - t:.0f}s", flush=True)


def expand_steps(only):
    """['profile-bake', 'sfx'] -> ['placements', 'cinematics', 'scripted-impostors', 'sfx'] (duplicates dropped, order kept)."""
    out = []
    for name in only:
        for step in A10_GROUPS.get(name, [name]):
            if IMPOSTORS_DEPRECATED and step in IMPOSTOR_STEPS and name != step:
                continue   # deprecated 2026-10-29: a group never bakes the full impostors (an explicit --only impostors does)
            if step not in out:
                out.append(step)
    return out


def ensure_a10_campaign():
    """The a10 pin (freeze_pin) fingerprints a10's campaign/inventory.json and scripts.json, which its own tags and campaign steps write later
    in A10_STEPS. A first bake, with no earlier one, runs those two steps first."""
    if all((B / FULL_CAMPAIGN / "campaign" / f).is_file() for f in ("inventory.json", "scripts.json")):
        return
    print(f"== {FULL_CAMPAIGN} tags and campaign (the pin reads its inventory; none baked yet)", flush=True)
    if not (B / FULL_CAMPAIGN / "tags.pak").is_file():
        run_a10_step("tags")
    run_a10_step("campaign")


def freeze_pin(path=None):
    """Snapshot the pinned editor version for this build (read-only on the project). None when no editor project exists."""
    from cutscene_profiles import load_selected_build_profile
    profile = load_selected_build_profile(B / "a10")
    if not profile:
        return None
    path = path or B / "cutscene-profile-build.json"
    path.write_text(json.dumps(profile, indent=2) + "\n", encoding="utf-8")
    print(f"Cutscene build version: {profile.get('name')} ({profile.get('id')}), "
          f"{len(profile.get('actors', []))} actor and {len(profile.get('placements', []))} placement overrides", flush=True)
    return path


def bake_missing_cards(profile_path):
    """Static atlases for card choices of the pin that have none yet (bakeable models only), before the cinematic build."""
    import cutscene_baking as cb
    if IMPOSTORS_DEPRECATED:
        print("== missing cards: none baked (impostors are deprecated, 2026-10-29: a profile 'card' row resolves to the mesh)")
        return
    import cutscene_profiles as cp
    profile = cp.upgrade_profile(json.loads(profile_path.read_text(encoding="utf-8")))
    ctx = cp.ProfileContext.from_assets(B / "a10")
    tags = cb.missing_static_cards(profile, ctx)
    if not tags:
        print("== missing cards: none")
        return
    print(f"== bake missing static cards: {tags}", flush=True)
    subprocess.run([sys.executable, str(ROOT / "tools/assets/bake_impostors.py"), "--only-model",
                    ",".join(map(str, tags)), "--preview"], check=True)


def card_report(profile_path):
    """After the bakes: validator + card availability of the pin, so a card the Dreamcast cannot draw is visible now."""
    import cutscene_baking as cb
    print("== card report", flush=True)
    code = cb.main(["check", "--assets", str(B / "a10"), "--profile", str(profile_path)])
    if code == 1:
        raise ValueError("the pinned cutscene/placement profile has errors (see above)")


def pak_entries(path, magic):
    """Read/validate only a pack's index; keep large blobs off host memory."""
    with path.open("rb") as stream:
        header = stream.read(8)
        if len(header) != 8 or header[:4] != magic:
            raise ValueError(f"invalid {path.name} header")
        count, = struct.unpack_from("<I", header, 4)
        size = path.stat().st_size
        if count > 65536 or 8 + count * 12 > size:
            raise ValueError(f"invalid {path.name} table")
        result = {}
        for tag, offset, length in struct.iter_unpack("<III", stream.read(count * 12)):
            if tag in result or offset < 8 + count * 12 or offset > size or length > size - offset:
                raise ValueError(f"invalid {path.name} entry {tag}")
            result[tag] = (offset, length)
        return result


TIER_PAKS = ("models_b.pak", "models_f.pak")   # convert_models.CHARACTER_TIER_PAKS: the Balanced and Fidelity / Xtreme character tier blobs


def tier_pak_entries(path):
    """A DCMT character tier side pak's index (convert_models.write_tier_pak) -> {tag: (offset, size)}; {} when absent."""
    if not path.exists():
        return {}
    with path.open("rb") as stream:
        header = stream.read(8)
        if len(header) != 8 or header[:4] != b"DCMT":
            raise ValueError(f"invalid {path.name} header")
        count, = struct.unpack_from("<I", header, 4)
        size = path.stat().st_size
        if count > 65536 or 8 + count * 16 > size:
            raise ValueError(f"invalid {path.name} table")
        result = {}
        for tag, offset, length, _crc in struct.iter_unpack("<IIII", stream.read(count * 16)):
            if tag in result or offset < 8 + count * 16 or offset > size or length > size - offset:
                raise ValueError(f"invalid {path.name} entry {tag}")
            result[tag] = (offset, length)
        return result


def model_entries(folder):
    """models.pak's index with each character's size its HEAVIEST tier blob (models.pak / models_b.pak / models_f.pak): a level loads one tier
    (level.c model_row), the floor is the most a setting can take."""
    models = pak_entries(folder / "models.pak", b"DCMP")
    for name in TIER_PAKS:
        for tag, (_, size) in tier_pak_entries(folder / name).items():
            if tag in models and size > models[tag][1]:
                models[tag] = (models[tag][0], size)
    return models


def placement_models(path):
    data = path.read_bytes()
    if len(data) < 8 or data[:4] != b"DCPL":
        raise ValueError(f"invalid {path.name}")
    count, = struct.unpack_from("<I", data, 4)
    # a .pl row is 48 bytes (32-byte base row + 16-byte halo block, convert_placements.py, src/level.c PL_ROW_BYTES); the 32-byte rows of a
    # .pl not yet rebuilt are still read here (only the model index is used), so the pre-bake restage works on an old assets_build
    row = next((n for n in (48, 32) if len(data) == 8 + count * n), 0)
    if count > 4096 or not row:
        raise ValueError(f"invalid {path.name} placements")
    return {struct.unpack_from("<I", data, 8 + i * row)[0] for i in range(count)}, count


def cinematic_dependencies(path):
    """Follow creates/destroys across scene BSP switches for model residency."""
    if not path.exists():
        return {}, set(), set(), set()
    data = path.read_bytes()
    if len(data) < 24:
        raise ValueError("truncated cinematics.bin")
    magic, version, scene_count, event_count, event_size, _ = struct.unpack_from("<4s5I", data)
    if (magic != b"DCCI" or version != 1 or not 1 <= scene_count <= 8 or event_size != 48 or
            len(data) != 24 + scene_count * 16 + event_count * event_size):
        raise ValueError("invalid cinematics.bin")
    models, sounds, music, sfx = {}, set(), set(), set()
    for scene in range(scene_count):
        start, count, _, bsp = struct.unpack_from("<4I", data, 24 + scene * 16)
        bsp &= 0xFF   # src/cinematic.h CINEMATIC_SCENE_BSP: the word's high bits are flags (CINEMATIC_SCENE_LOCKED)
        if start > event_count or count > event_count - start:
            raise ValueError("invalid cinematic scene event range")
        active = {}
        for i in range(start, start + count):
            _, op, arg, aux = struct.unpack_from("<4I", data, 24 + scene_count * 16 + i * event_size)
            if op == 1:
                bsp = arg
                models.setdefault(bsp, set()).update(active.values())
            elif op == 3:
                active[arg] = aux
                models.setdefault(bsp, set()).add(aux)
            elif op == 4:
                active.pop(arg, None)
            elif op == 10:
                active.clear()
            elif op == 7:
                sounds.add(arg)
            elif op == 8:
                music.add(arg)
            elif op == 11:
                sfx.add(arg)
    return models, sounds, music, sfx


def audio_dependencies(staged, sounds, music, sfx):
    if not (sounds or music or sfx):
        return {"missing_tags": [], "sfx_fallback_tags": []}
    streamed, loops, effects = set(), set(), set()
    index = staged / "audio/dialogue_index.bin"
    if index.exists():
        data = index.read_bytes()
        if len(data) < 24:
            raise ValueError("truncated dialogue index")
        magic, version, rows, loop_count, entry_size, loop_size = struct.unpack_from("<4s5I", data)
        fixed = 24 + rows * entry_size + loop_count * loop_size + (loop_count * 8 if version in (3, 4) else 0)
        if magic != b"DCDL" or version not in (1, 2, 3, 4) or entry_size not in (24, 32) or loop_size != 24 or len(data) < fixed or (version < 4 and len(data) != fixed):
            raise ValueError("invalid dialogue index")
        sizes = [(staged / f"audio/{name}.bin").stat().st_size for name in ("music", "dialog", "cutscene")]
        entry_format = "<IIIIHBBHHII" if version == 4 else "<IIIIHBBHH"
        for row in struct.iter_unpack(entry_format, data[24:24 + rows * entry_size]):
            tag, offset, size, _, _, _, pak, _, skip = row[:9]
            pak &= 0x0f   # bits 4-6: the sound class priority, bit 7: a scripted dialogue class sound (src/dialogue.c PAK_PRIO_SHIFT, PAK_DIALOGUE)
            if pak >= len(sizes) or offset > sizes[pak] or size > sizes[pak] - offset:
                raise ValueError(f"streamed sound {tag} outside staged audio pak")
            if version == 1 and skip:
                raise ValueError(f"v1 streamed sound {tag} has nonzero reserved field")
            streamed.add(tag)
        loops_start = 24 + rows * entry_size
        for tag, start, loop, stop, _, _, _ in struct.iter_unpack("<IIIIHHI", data[loops_start:loops_start + loop_count * loop_size]):
            if any(ref != 0xffffffff and ref not in streamed for ref in (start, loop, stop)):
                raise ValueError(f"loop {tag} references absent streamed sound")
            loops.add(tag)
    index = staged / "sfx/sfx_index.bin"
    if index.exists():
        data = index.read_bytes()
        if len(data) < 28:
            raise ValueError("truncated SFX index")
        magic, version, groups, rows, areas, tags, preload = struct.unpack_from("<4s6I", data)
        start = 28 + groups * 24
        base = start + rows * 24 + tags * 12 + areas * 24 + preload * 4
        # version 2 appends u32 block_count + block_count x 32 byte block rows (sfx_areas.write_index); 1 has none
        tail = 4 + 32 * struct.unpack_from("<I", data, base)[0] if version in (2, 3, 4) and len(data) >= base + 4 else 0 if version == 1 else -1
        if version in (3, 4) and tail >= 0:   # version 3 appends u32 gain_count + gain_count x 8 byte rows
            tail = tail + 4 + 8 * struct.unpack_from("<I", data, base + tail)[0] if len(data) >= base + tail + 4 else -1
        if version == 4 and tail >= 0:   # version 4 appends u32 pitch_count + pitch_count x 12 byte rows
            tail = tail + 4 + 12 * struct.unpack_from("<I", data, base + tail)[0] if len(data) >= base + tail + 4 else -1
        if magic != b"DCSX" or version not in (1, 2, 3, 4) or groups > 24 or tail < 0 or len(data) != base + tail:
            raise ValueError("invalid SFX index")
        group_sizes = []
        for i in range(groups):
            raw = data[28 + i * 24:52 + i * 24]
            name = raw.split(b"\0", 1)[0].decode("ascii")
            if not name or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789_" for c in name):
                raise ValueError("invalid SFX group name")
            pak = staged / f"sfx/sfx_{name}.bin"
            group_sizes.append(pak.stat().st_size if pak.exists() else 0)   # an empty group pak is not staged (build_map.disc_sfx_files)
        for tag, offset, size, _, _, _, group, _, flags in struct.iter_unpack("<IIIIHBBHH", data[start:start + rows * 24]):
            if group >= len(group_sizes) or offset > group_sizes[group] or size > group_sizes[group] - offset:
                raise ValueError(f"SFX tag {tag} outside staged pak")
            if not flags & 1:
                effects.add(tag)
    missing = (sounds - streamed - effects) | (music - streamed - loops) | (sfx - effects)
    if missing:
        # sound class 19 (unit vocalizations) lives in the PC-only aivox pak, not in dialog.bin (tools/assets/aivox.py): a script,
        # conversation or cinematic that plays one is reported here, and aivox.py keeps such a sound in dialog.bin
        raise ValueError(f"campaign audio tags absent/unplayable: {sorted(missing)} (run tools/assets/aivox.py --audit)")
    return {"missing_tags": [], "sfx_fallback_tags": sorted(sounds - streamed),
            "streamed_sound_references": len(sounds & streamed), "music_references": len(music),
            "sfx_references": len(sfx)}


def vocals_report(source):
    """AICA bytes of the unit vocals each BSP loads (KB): the play blocks of aivox.bin's voices, from sfx_areas.json."""
    table, areas = source / "sfx" / "aivox.bin", source / "sfx" / "sfx_areas.json"
    if not (table.exists() and areas.exists()):
        return {}
    import aivox
    voices = {v["name"] for v in aivox.read_dcav(table.read_bytes())["voices"]}
    per = {}
    for block in json.loads(areas.read_text(encoding="utf-8"))["report"].get("play_blocks", []):
        if block["name"] in voices:
            for bsp in block["bsps"] or []:
                per[bsp] = per.get(bsp, 0) + block["bytes"]
    return {bsp: size // 1024 for bsp, size in sorted(per.items())}


GRAPH_SIBLINGS = (0xA0000000, 0xC0000000, 0x20000000)   # DCDA damage, DCWC stance, DCDV device rows (convert_anims.py), keyed by the antr tag


# The OpenCE biped mover (src/actor_mover.c over src/bipmove.c) holds, for the ONE BSP that is loaded: its bsp/<name>.dcm (read in place), the bipmove_bsp_t with the decode caches
# (sizeof(bipmove_bsp_t) 288 + its decode cache 28,448 = 28,736 on x86-64, never more on the SH4: its pointers are half the size; F-MOVER-SURFACE-BOX: +8 B a cached surface for its box, 32 surface slots instead of 64)
# and, shared by every loaded BSP, the feature list scratch
# (sizeof scratch_t = 77,332). A map with scenery collision (campaign/objfeat.pak, K2-C2) also holds the scenery's collision features: the pak + one 288 B part table per part + ONE shared decode cache
# (20,640 B): object_mover_bytes. A BSP
# without a .dcm runs the old mover and holds none of it. tests/test_actor_mover.py compiles bipmove.c and checks both constants.
# The player walks on this mover in EVERY BSP (src/level.c load_bsp loads the .dcm of each one; K2), so every BSP with a .dcm counts it, whether a walking unit is placed in it or not
# (until K2 only the BSPs with a walking spawn row held it).
MOVER_STRUCT_BYTES = 28736
MOVER_SCRATCH_BYTES = 77332
MOVER_PART_BYTES = 288
MOVER_OBJECT_CACHE_BYTES = 20640


def mover_bytes(area):
    """Main RAM the OpenCE mover holds while BSP `area` (path without suffix) is loaded; 0 without a .dcm (the old mover runs and holds none of it)."""
    dcm = area.with_suffix(".dcm")
    return dcm.stat().st_size + MOVER_STRUCT_BYTES + MOVER_SCRATCH_BYTES if dcm.exists() else 0


def object_mover_bytes(campaign):
    """Main RAM the placed objects' collision features hold for a map (src/objcoll.c objcoll_load_features): campaign/objfeat.pak read in place, a part table per part, ONE shared
    decode cache. 0 without an objfeat.pak (no scenery collision: the old mover would run on that map, src/level.c). The door panels' doorfeat.pak (src/level.c door_features_load)
    is the same layout with a cache of its own."""
    import struct
    total = 0
    for name in ("objfeat.pak", "doorfeat.pak"):
        pak = Path(campaign) / name
        if not pak.exists():
            continue
        with pak.open("rb") as stream:
            parts = struct.unpack("<4sIII", stream.read(16))[2]
        total += pak.stat().st_size + parts * MOVER_PART_BYTES + MOVER_OBJECT_CACHE_BYTES
    return total


def graph_bytes(anims, graphs):
    """Bytes of the graph rows `graphs` (0x80000000 | antr) and of the damage / stance / device rows that sit beside each one."""
    return sum(anims[key][1] for key in graphs) + sum(anims[sibling | (key & 0x7FFFFFFF)][1]
                                                       for key in graphs for sibling in GRAPH_SIBLINGS if sibling | (key & 0x7FFFFFFF) in anims)


def campaign_dependencies(source, staged):
    """Report asset-only main-RAM floor, not a measured whole-game budget.

    Models are shared per BSP; graph blobs are shared by graph tag, with the damage / stance / device rows that sit beside them.
    First-person hands are loaded once (their mesh is shared; each weapon has only a small ARMS map). The player's body
    (player_body.py: the cyborg model and graph the player corpse draws, referenced by no DCAR or placement) is counted in
    every area, its own share in `player_body_bytes`. GPU and AICA allocations belong to separate budgets and are deliberately
    not counted as main RAM.
    """
    if not (staged / "campaign" / "a10.dccp").exists():
        return {"available": False, "missing_models": [], "areas": {}}
    required = ("models.pak", "anims.pak", "tagindex.bin", "bitmaps.pak")
    for name in required:
        if not (staged / name).is_file():
            raise ValueError(f"campaign dependency absent: {name}")
    models = model_entries(staged)
    anims = pak_entries(staged / "anims.pak", b"DCAP")
    index = (staged / "tagindex.bin").read_bytes()
    if len(index) < 8 or index[:4] != b"DCTI":
        raise ValueError("invalid tagindex.bin")
    tag_count, = struct.unpack_from("<I", index, 4)
    if tag_count > 65536 or 8 + tag_count * 12 > len(index):
        raise ValueError("invalid tagindex.bin table")
    names = {}
    for i in range(tag_count):
        offset, = struct.unpack_from("<I", index, 8 + i * 12 + 4)
        if offset >= len(index) or index.find(b"\0", offset) < 0:
            raise ValueError("invalid tagindex.bin name")
        if index[8 + i * 12:12 + i * 12] == b"edom":
            names[index[offset:index.index(0, offset)].decode("ascii")] = i
    # first-person rigs: one per weapon kind the map has (weapons.json fp_model; optional kinds are simply absent), the hands once
    import fp_rigs
    weapons = json.loads((source / "weapons.json").read_text(encoding="utf-8"))["weapons"]
    fp_models = [w["fp_model"] for w in weapons if w.get("fp_model") not in (None, 0xFFFFFFFF)]
    hands = names.get(fp_rigs.HANDS)
    if fp_models and hands is None:
        raise ValueError(f"campaign first-person dependencies absent: {fp_rigs.HANDS}")
    fp_report = fp_rigs.check(source.name, source)   # raises on a missing rig or over the per-map budget
    # the player corpse (M4): the body model + graph 1393 + their rows must be in the paks and fit player_body.PLAYER_BODY_LIMIT. A tagindex
    # without the cyborg (the synthetic fixtures of tests/test_campaign_staging.py) has no player body to account for.
    body = player_body.check(source.name, staged) if ("mode", player_body.BODY) in player_body.tag_names(staged) else None
    fp = set(fp_models) | ({hands} if fp_models else set())
    actor_models = {}
    audit_path = source / "campaign" / "runtime_audit.json"
    if audit_path.exists():
        audit = json.loads(audit_path.read_text(encoding="utf-8"))
        for spawn in audit["spawns"]:
            actor_models.setdefault(spawn["bsp"], set()).add(spawn["model"])
    else:
        raise ValueError("campaign runtime_audit.json absent; rebuild campaign-runtime")
    cinema_models, cinema_sounds, cinema_music, cinema_sfx = cinematic_dependencies(staged / "campaign" / "cinematics.bin")
    for bsp, tags in cinema_models.items():
        actor_models.setdefault(bsp, set()).update(tags)
    audio_report = audio_dependencies(staged, cinema_sounds | set(audit.get("sound_tags", [])),
                                      cinema_music | set(audit.get("music_tags", [])), cinema_sfx)
    areas, missing = {}, set()
    campaign_bytes = sum(p.stat().st_size for p in (staged / "campaign").glob("*.bin"))
    campaign_bytes += (staged / "campaign" / "a10.dccp").stat().st_size
    bodymesh = (staged / "bodymesh.bin").stat().st_size if (staged / "bodymesh.bin").exists() else 0   # the actors' collision meshes (body_mesh.py), per map
    with (staged / "anims.pak").open("rb") as animation_file:
        for bsp_index, bsp_name in enumerate(("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar")):
            area = staged / "bsp" / bsp_name
            for suffix in (".dcb", ".pl", ".dcc"):
                if not area.with_suffix(suffix).exists():
                    raise ValueError(f"campaign dependency absent: bsp/{bsp_name}{suffix}")
            needed, count = placement_models(area.with_suffix(".pl"))
            needed |= fp | actor_models.get(bsp_index, set())
            graphs = set()
            map_keys = needed | {0x40000000 | tag for tag in fp_models}
            for key in map_keys & anims.keys():
                offset, size = anims[key]
                animation_file.seek(offset)
                mapping = animation_file.read(min(12, size))
                if len(mapping) == 12 and mapping[:4] == b"DCAR":
                    graph, = struct.unpack_from("<I", mapping, 4)
                    graph_key = 0x80000000 | graph
                    if graph_key not in anims:
                        raise ValueError(f"animation graph {graph} absent for model {key}")
                    graphs.add(graph_key)
            # The player's body (M4): its mesh is in models.pak whether or not anything places it, and its graph is named by no DCAR the loop
            # above follows (a10: the model's DCAR is the cinematic graph; the loader takes the graph by name, player_body.py).
            body_models, body_graphs = ({body["model_tag"]} - needed, {body["graph_key"]} - graphs) if body else (set(), set())
            body_share = sum(models[t][1] for t in body_models if t in models) + graph_bytes(anims, body_graphs)
            needed |= body_models
            graphs |= body_graphs
            missing |= needed - models.keys()
            model_bytes = sum(models[t][1] for t in needed if t in models)
            animation_bytes = graph_bytes(anims, graphs)
            bsp_bytes = area.with_suffix(".dcb").stat().st_size
            collision_bytes = area.with_suffix(".dcc").stat().st_size
            light_bytes = area.with_suffix(".dcl").stat().st_size if area.with_suffix(".dcl").exists() else 0   # object light grid (optional)
            light_bytes += area.with_suffix(".dlu").stat().st_size if area.with_suffix(".dlu").exists() else 0   # per-pixel lightmap uv (a10_space)
            mover = mover_bytes(area)
            areas[bsp_name] = dict(placements=count, models=len(needed), model_bytes=model_bytes,
                                   animation_graphs=len(graphs), animation_bytes=animation_bytes,
                                   player_body_bytes=body_share,
                                   bsp_bytes=bsp_bytes, collision_bytes=collision_bytes, object_light_bytes=light_bytes, mover_bytes=mover,
                                   bodymesh_bytes=bodymesh,
                                   main_ram_asset_floor=bsp_bytes + collision_bytes + light_bytes + mover + model_bytes + animation_bytes + campaign_bytes + bodymesh)
    if missing:
        raise ValueError(f"campaign model tags absent from models.pak: {sorted(missing)}")
    return {"available": True, "missing_models": [], "areas": areas,
            "first_person": {k: v for k, v in fp_report.items() if k != "problems"},
            "player_body": {k: v for k, v in body.items() if k != "problems"} if body else None,
            "cinematic_sound_tags": sorted(cinema_sounds), "cinematic_music_tags": sorted(cinema_music),
            "cinematic_sfx_tags": sorted(cinema_sfx),
            "audio": audio_report,
            "notes": ["Asset floor excludes executable, stacks, render/skin scratch, per-model rigs, indexes, state and allocator overhead.",
                      "Includes the OpenCE biped mover of the loaded BSP (mover_bytes: its .dcm + decode caches + the shared feature scratch) when the BSP has a .dcm.",
                      "Every area's floor includes the Chief's third-person body for the player corpse (player_body_bytes: cyborg model + graph + damage rows).",
                      "Includes all authored encounter model types per area, not just currently visible actors.",
                      "Graphs over renderer MAX_GRAPHS may use bind-pose fallback; profile in-engine."]}

DISC = B / "disc"            # the disc folder the a10 build stages (Makefile DISC_ASSETS): menu files + a10/ + every built map
A10_DISC = DISC / FULL_CAMPAIGN


def build_a10_map(only=None, stage_only=False, bake_missing=False, skip_audio=False,
                  force_audio=False, bake_impostors=False, disc_maps=None, ignore_done=False):
    """a10's build (the former build_a10.py main, unchanged): the steps of `only` (names or groups, every A10_STEPS step when None), the
    profile pin around them, then the disc staging (stage_a10_disc), which always runs."""
    only = [] if stage_only else expand_steps(only) if only else list(A10_STEPS)
    unknown = set(only) - A10_STEPS.keys()
    if unknown:
        raise SystemExit(f"unknown steps: {', '.join(sorted(unknown))}")
    if skip_audio:
        only = [s for s in only if s != "audio"]
    if only:
        check_cs_patch(FULL_CAMPAIGN)
    if any(s in only for s in A10_PROFILE_STEPS):
        ensure_a10_campaign()
    profile_path = freeze_pin() if any(s in only for s in A10_PROFILE_STEPS) else None
    for s in only:
        if s == "audio" and (B / "audio" / "audio_manifest.json").exists() and not force_audio:
            print("== audio (already converted, --force-audio to redo)")
            continue
        if keep_step(FULL_CAMPAIGN, s, A10_STEPS[s], ignore_done):
            print(f"   {FULL_CAMPAIGN} {s}: kept (finished with exit 0 before)", flush=True)
            continue
        if s == "cinematics" and profile_path and bake_missing:
            bake_missing_cards(profile_path)
        run_a10_step(s, profile_path, bake_impostors)
        mark_done(FULL_CAMPAIGN, s, A10_STEPS[s])
    if profile_path and "scripted-impostors" in only:
        card_report(profile_path)
    stage_a10_disc(disc_maps)


def stage_lang_map(name, dst):
    """D2 T (F-LANG-TABLE): each translation's rows of this map's tag text, baked to dst/lang_<code>.bin (src/lang.c lang_level_open reads map_dir/lang_<code>.bin);
    none while the translation has none of the map's rows, none without the Saira paks (no language is offered then). -> the bytes written."""
    import convert_fonts
    if not convert_fonts.dossier_ships():
        return 0
    sys.path.insert(0, str(ROOT / "tools"))
    import lang_strings
    english, n = None, 0
    for src in sorted((ROOT / "src").glob("lang_*.json")):
        code = src.stem[len("lang_"):]
        # left out by src/lang.h LANG_DISABLED_MASK: not staged
        if code == "en" or code in lang_strings.disabled_codes():
            continue
        english = english or lang_strings.load_all()
        data = lang_strings.bake(english, json.loads(src.read_text(encoding="utf-8")), {"pt": "pt-br"}.get(code, code), "T", name)
        if data:
            (dst / f"lang_{code}.bin").write_bytes(data)
            n += len(data)
            print(f"LANG: {src.name} -> {name}/lang_{code}.bin ({len(data)} B)")
    return n


def stage_lang_tables(disc, ships, blobs=("M", "H", "F", "O", "P"), with_story=True):
    """H3 (F-LANG-TABLE): each translation src/lang_<code>.json baked to /cd/lang_<code>.bin in its code page (tools/lang_strings.py), from the committed
    text at every stage (nothing stale to check). Only with the Saira paks: the menu font carries the letters (src/lang.c lang_probe needs both files).
    D2: the level's tables beside it (src/lang.c lang_level_open): H lang_<code>_hud.bin, F lang_<code>_ff.bin, O lang_<code>_op.bin, P lang_<code>_mp.bin (a match
    only, the MULTIPLAYER ELF; here too because the single image's match reads the campaign's root files); none while the translation has no row of that table.
    #344: the OUTPOST story translated, lang_<code>_story.bin (outpost_story.story_bytes_lang, src/lang.c lang_story_load), none while no story text has a row.
    blobs / with_story: the MULTIPLAYER stages (stage_discs.py stage_mp) take the menu, HUD and match tables only (M, H, P), no OUTPOST story."""
    sys.path.insert(0, str(ROOT / "tools"))
    import lang_strings
    for src in sorted((ROOT / "src").glob("lang_*.json")) if ships else ():
        code = src.stem[len("lang_"):]
        # left out by src/lang.h LANG_DISABLED_MASK: not on the disc
        if code == "en" or code in lang_strings.disabled_codes():
            continue
        english, tr, lang = lang_strings.load_all(), json.loads(src.read_text(encoding="utf-8")), {"pt": "pt-br"}.get(code, code)
        disc.mkdir(parents=True, exist_ok=True)
        for blob, name in (("M", f"lang_{code}.bin"), ("H", f"lang_{code}_hud.bin"), ("F", f"lang_{code}_ff.bin"), ("O", f"lang_{code}_op.bin"), ("P", f"lang_{code}_mp.bin")):
            if blob not in blobs:
                continue
            data = lang_strings.bake(english, tr, lang, blob)
            if data:
                (disc / name).write_bytes(data)
                print(f"LANG: {src.name} -> {name} ({len(data)} B)")
        problems = []
        story = outpost_story.story_bytes_lang(tr, lang_strings.CODEPAGES[lang], problems) if with_story else None
        if story:
            (disc / f"lang_{code}_story.bin").write_bytes(story)
            print(f"LANG: {src.name} -> lang_{code}_story.bin ({len(story)} B)" + (f", {len(problems)} rows kept English (first: {ascii(problems[0])})" if problems else ""))
    built = B / "lang_pt.bin"   # the PT-BR menu table a localisation step bakes (assets_build only); absent without it, and a committed src/lang_pt.json (a human translation, baked above) wins
    if ships and built.is_file() and not (ROOT / "src" / "lang_pt.json").is_file():
        disc.mkdir(parents=True, exist_ok=True)
        (disc / "lang_pt.bin").write_bytes(built.read_bytes())
        print(f"LANG: assets_build/lang_pt.bin -> lang_pt.bin ({built.stat().st_size} B)")


def ensure_fonts():
    """The font paks of this tree before a disc stage (Lead 2026-11-13: a fresh clone's stage-only build had no dossier_fonts_ru.pak): convert_fonts.py
    --if-stale, its lines in build/convert_fonts.log, one line here; a failure stops the stage (verify_build_inputs would refuse the disc later)."""
    log = ROOT / "build" / "convert_fonts.log"
    log.parent.mkdir(parents=True, exist_ok=True)
    with log.open("w", encoding="utf-8") as f:
        r = subprocess.run([sys.executable, str(ROOT / "tools" / "assets" / "convert_fonts.py"), "--if-stale"], stdout=f, stderr=subprocess.STDOUT, cwd=ROOT)
    last = (log.read_text(encoding="utf-8", errors="replace").strip().splitlines() or [""])[-1]
    if r.returncode:
        raise SystemExit(f"convert_fonts.py failed (exit {r.returncode}), see {log}: {last}")
    print(last if last.startswith("fonts: current") else f"fonts: rebuilt ({log})", flush=True)


def stage_a10_disc(disc_maps=None):
    """Stage assets_build/disc: the menu files, the gallery, a10/ (with the dependency report), then every other built map (stage_alpha_maps), or
    only `disc_maps` (a test image: the menu keeps its INSERT DISC prompts)."""
    ensure_fonts()
    import mover_files   # every BSP needs its .dcm: the OpenCE mover is not optional on a disc (K2-C3)
    mover_files.require(B / "a10" / "bsp", B / "a10" / "campaign")   # a missing / stale .dcm or objfeat.pak is a build failure: the fallback mover cannot leave the a30 start pod
    A10 = A10_DISC
    if DISC.exists():
        # Refuse a junction/symlink that redirects recursive removal elsewhere.
        if DISC.resolve() != ROOT.resolve() / "assets_build" / "disc":
            raise ValueError("disc staging path escapes workspace")
        shutil.rmtree(DISC)
    import convert_fonts
    sys.path.insert(0, str(ROOT / "tools"))
    import lang_strings
    off = {"ja": (convert_fonts.DOSSIER_JA_OUT.name, *convert_fonts.ja_pause_names()), "el": (convert_fonts.DOSSIER_EL_OUT.name, convert_fonts.HUD_EL_OUT.name, convert_fonts.SUBTITLE_EL_OUT.name)}
    switched_off = tuple(n for c in lang_strings.disabled_codes() for n in off.get(c, ()))   # LANG_DISABLED_MASK: those fonts stay in assets_build, off the disc
    skip = RETIRED_MENU_FILES + switched_off + (() if convert_fonts.dossier_ships() else (DOSSIER_FONTS_PAK, convert_fonts.DOSSIER_RU_OUT.name, convert_fonts.DOSSIER_EL_OUT.name, convert_fonts.DOSSIER_JA_OUT.name, *convert_fonts.ja_pause_names()))
    for f in (B / "menu").glob("*"):
        if f.is_file() and disc_file(f) and f.name not in skip:
            copy(f, DISC / f.name)
    stage_lang_tables(DISC, convert_fonts.dossier_ships())
    for d in MENU_DIRS:   # FIREFIGHT's fight music (tools/assets/outpost_music.py): a root folder, on both discs (tools/stage_discs.py ROOT_DIRS)
        for f in sorted((B / "menu" / d).glob("*")) if (B / "menu" / d).is_dir() else ():
            if f.is_file() and disc_file(f):
                copy(f, DISC / d / f.name)
    # DREAMCAST MAGIC (tools/assets/build_gallery.py): the viewer's gallery.pak, in the disc root. DISC_GALLERY=assets_build/gallery/disc1 (or disc2) picks
    # the file; unset, the dev image takes disc1's when it has been built. Both hold every entry, so either disc works. Not in assets_build/menu: that folder
    # is copied above, the pak would be staged twice.
    gallery_dir = os.environ.get("DISC_GALLERY")
    gallery_pak = (ROOT / gallery_dir if gallery_dir else B / "gallery" / "disc1") / "gallery.pak"
    if gallery_pak.is_file():
        copy(gallery_pak, DISC / "gallery.pak")
        gallery_proxy = gallery_pak.with_name("gallery_shadow_proxy.pak")
        if gallery_proxy.is_file():
            copy(gallery_proxy, DISC / gallery_proxy.name)
    elif gallery_dir:
        raise ValueError(f"DISC_GALLERY={gallery_dir}: {gallery_pak} is not built (python tools/assets/build_gallery.py)")
    a = B / "a10"
    if (a / "bodymesh.bin").exists():
        import body_mesh   # floor fit before staging (body_mesh.fit: drops the largest non-hero body mesh over the tripwire)
        body_mesh.fit("a10")
    for name in ("tagindex.bin", "bitmaps.pak", "hud_sprites.pak", "models.pak", "models_b.pak", "models_f.pak", "shadow_proxy.pak", "models_a.pak", "models_x.pak", "cutscene_cards.pak", "anims.pak", 
                 *subtitle_files(), "weapons.bin", "bodymesh.bin", "map.bin", "shield.bin",
                 "decals.pak",
                 "ffbody.bin"):   # F-A10-BODY-LOCO: the Chief's FIREFIGHT clips (stand moves, turns, crouch, landings, aim, melee) for an a10 OUTPOST contract body; level.c ff_body_merge, firefight_mode only: the campaign never opens it
        if (a / name).exists():
            copy(a / name, A10 / name)
    arenas = ROOT / "tools" / "assets" / "outpost_arenas" / "a10.bin"   # OUTPOST contracts 1 and 2 (MESS HALL, LIFEBOAT BAY): stage_map copies this for every other map; a10 is staged here, so without this line the b2 disc had no arenas.bin and contract 1 could not start
    if arenas.exists():
        copy(arenas, A10 / "arenas.bin")
    if (a / "tags.pak").exists():   # without the sbsp blobs: the console reads the BSPs from bsp/*.dcb/.dcc/.dcv (py)
        A10.mkdir(parents=True, exist_ok=True)
        (A10 / "tags.pak").write_bytes(strip_sbsp((a / "tags.pak").read_bytes()))
    for f in (a / "bsp").glob("*"):
        if f.suffix in (".dcb", ".pl", ".dcc", ".dcm", ".dcv", ".dco", ".dcn", ".dcl", ".dlu", ".dyl", ".vis", ".att", ".dcf", ".dcw"):   # .dlu: per-pixel lightmap uv (src/lmlayer.h); .dyl: dynamic lights (src/dynlight.h); .att: attachment emitters (src/fx.h); .dcf: planar fog (src/planarfog.h)
            copy(f, A10 / "bsp" / f.name)
    for name in ("a10.dccp", "objects.bin", "ai.bin", "cameras.bin", "devfx.bin", "blips.bin", "profiles.bin", "cinematics.bin", "cinematic_paths.bin", "cinematic_vpaths.bin", "cinematic_anims.pak", "scripted_impostors.pak", "doorcoll.pak", "doorfeat.pak", "objcoll.pak", "objfeat.pak"):
        if (a / "campaign" / name).is_file():
            copy(a / "campaign" / name, A10 / "campaign" / name)
    have_sfx = (a / "sfx" / "sfx_areas.json").exists()
    for name in ("sfx.bin", "music.bin", "dialog.bin", "cutscene.bin", "dialogue_index.bin"):
        if (B / "audio" / name).exists() and not (name == "sfx.bin" and have_sfx):   # sfx.bin is replaced by the group paks
            copy(B / "audio" / name, A10 / "audio" / name)
    if have_sfx:
        for f in disc_sfx_files(a / "sfx"):
            copy(f, A10 / "sfx" / f.name)
    A10.mkdir(parents=True, exist_ok=True)
    stage_lang_map("a10", A10)   # D2 T: a10's tag text per language (stage_map does it for every other map; without it a10's own hud messages, help and objective stayed English)

    dependency_report = campaign_dependencies(a, A10)
    body = dependency_report.get("player_body")
    if body:   # like the fp rigs line: what the player corpse costs, and the worst area it lands on
        worst = max(dependency_report["areas"].items(), key=lambda kv: kv[1]["main_ram_asset_floor"])
        print(player_body.line(body))
        print(f"   worst area {worst[0]}: asset floor {worst[1]['main_ram_asset_floor'] / 1048576:.2f} MiB, "
              f"{(worst[1]['main_ram_asset_floor'] - worst[1]['player_body_bytes']) / 1048576:.2f} MiB without the body "
              f"(if the body does not fit at run time: camera-only dead camera, tools/assets/player_body.py)", flush=True)
    files = {str(p.relative_to(A10)).replace("\\", "/"): p.stat().st_size for p in sorted(A10.rglob("*")) if p.is_file()}
    total = sum(files.values())
    menu_total = sum(p.stat().st_size for p in DISC.glob("*") if p.is_file())
    sfx = files.get("audio/sfx.bin", 0) or sum(v for n, v in files.items() if n.startswith("sfx/") and n.endswith(".bin"))
    areas = json.loads((a / "sfx" / "sfx_areas.json").read_text())["preload"] if have_sfx else {}
    bsp_sizes = {n: s for n, s in files.items() if n.startswith("bsp/") and n.endswith(".dcb")}
    budget = {
        "disc_total_mb": round((total + menu_total) / 1048576, 1),
        "a10_mb": round(total / 1048576, 1),
        "textures_total_mb": round(files.get("bitmaps.pak", 0) / 1048576, 2),
        "sfx_total_kb": sfx // 1024,
        "sfx_over_sound_ram": sfx > SOUND_RAM,
        "sfx_preload_kb_per_area": {k: v["bytes"] // 1024 for k, v in areas.items()},
        "vocal_kb_per_bsp": vocals_report(a),
        "largest_bsp_mb": round(max(bsp_sizes.values(), default=0) / 1048576, 2),
        "campaign_dependencies": dependency_report,
        "notes": [
            "Sound effects: groups common/script/<bsp> (sfx_areas.json); the player, weapons and shared AI need ~6.5 MB per area, "
            "so each area has a 60% preload list and remaining samples load into the bounded AICA LRU cache.",
            "Campaign voice/music streams reserve 64 KB AICA; sound file totals are disc storage, not simultaneous residency.",
            "BSP geometry is Halo's own (not decimated, as halo-64), lighting baked to vertex colour, strips; 39-62k tris per section, PVS + portal rectangles + back faces do the culling.",
        ],
    }
    cinema_report = a / "campaign" / "cinematics_report.json"
    selected_profile = json.loads(cinema_report.read_text(encoding="utf-8")).get("cutscene_profile") if cinema_report.exists() else None
    REPORTS.mkdir(parents=True, exist_ok=True)
    (REPORTS / "a10_index.json").write_text(json.dumps({"files": files, "budget": budget,
                                                 "cutscene_profile": selected_profile}, indent=1))
    print(json.dumps(budget, indent=1))
    print(f"staged {DISC}  ({len(files)} a10 files)")
    # the dev image holds every map: the Alpha maps built so far (tools/assets/py, docs/MAPS.md)
    stage_alpha_maps(DISC, disc_maps)



def refresh_stale(only=None):
    """Rebake every map's pack that was made by other generator files than this tree's (tools/verify_build_inputs.py stale_bake_steps), and what must
    follow it (rebake_steps), so `make disc` can never refuse a stale bake after the long compile. The nine Alpha maps are rebaked whole by
    `--all`; a10 is not, so this is what keeps its models.pak / bitmaps.pak / matfx.bin current. a10 restages itself; the others are staged by the
    caller (build-game.ps1 stages every built map next). `only`: a test image's maps; a10 always."""
    tools = str(Path(__file__).resolve().parents[1])
    if tools not in sys.path:
        sys.path.append(tools)
    import verify_build_inputs as vbi
    refreshed = []
    for name in [FULL_CAMPAIGN, *BUILDABLE]:
        if only is not None and name != FULL_CAMPAIGN and name not in only:
            continue
        if not (B / name / "models.pak").is_file():
            continue   # never built here: nothing to refresh
        if name != FULL_CAMPAIGN and not bake_reuse.read(B / name).get("complete"):
            continue   # a bake that stopped half way (no whole bake recorded): --all rebakes it whole; one step alone would run without its inputs
        steps = vbi.stale_bake_steps(B, name, ROOT)
        if not steps:
            continue
        want = vbi.rebake_steps(name, steps)
        if not want:   # an empty list is nothing to build (build_a10_map([]) and build(name, set()) would run every step)
            print(f"== {name}: stale {', '.join(steps)} (baked by other generator files): no step rebuilds it here, skipped", flush=True)
            continue
        print(f"== {name}: stale {', '.join(steps)} (baked by other generator files): rebaking {', '.join(want)}", flush=True)
        if name == FULL_CAMPAIGN:
            build_a10_map(want, force_audio="audio" in want, ignore_done=True)   # a10 skips an already converted audio folder otherwise: a stale fanfare would never be redone
        else:
            build(name, set(want), ignore_done=True)
        refreshed.append(name)
    print(f"refresh-stale: {', '.join(refreshed) if refreshed else 'nothing stale'}", flush=True)
    return refreshed


def phase_environment(width, original):
    """The thread share of a phase that runs `width` maps at once, in this process's environment (the children inherit it). bake_limits.apply only ever lowers a share, so a phase
    of fewer maps than the first sets its larger share here; a thread count the caller set in the environment before the bake stays the ceiling (`original`)."""
    import bake_limits
    os.environ[bake_limits.WIDTH_VAR] = str(width)
    share = bake_limits.worker_threads(width=width)
    for var in bake_limits.THREAD_VARS:
        os.environ[var] = str(max(1, min(original.get(var, share), share)))


def run_phase(names, phase, width, original, only=None, skip_audio=False, rebake_impostors=False):
    """One phase over all the maps: side by side (width at once; AUDIO_PHASE_WIDTH at most in the audio phases), chunk-vis one map after another. Every map finishes the phase even
    when another failed in it; then the failures are named (map + step) and the bake stops before the next phase. -> list of (map, step, error)."""
    from concurrent.futures import ThreadPoolExecutor

    failed = []
    if phase == "P4":   # one chunk-vis at a time on the whole thread budget (run_exclusive); the maps' other steps of this phase do not exist
        for name in names:
            try:
                build(name, only, skip_audio, rebake_impostors, phase)
            except (Exception, SystemExit) as error:   # a step's SystemExit too: every map still finishes the phase
                failed.append((name, LAST_STEP.get(name, "?"), error))
        return failed
    workers = max(1, min(width, len(names), AUDIO_PHASE_WIDTH if phase in AUDIO_PHASES else width))
    phase_environment(workers, original)
    with ThreadPoolExecutor(max_workers=workers) as pool:
        futures = [(name, pool.submit(build, name, only, skip_audio, rebake_impostors, phase)) for name in names]
        for name, future in futures:
            try:
                future.result()
            except (Exception, SystemExit) as error:
                failed.append((name, LAST_STEP.get(name, "?"), error))
    return failed


# #315 sharding 1 (b10 MEASURED: bloodgulch 1,351 s in one job, its own nav 800 s + mp-nav-zanzibar 439 s one after the other): a hosted Halo 2 arena's
# netgame + nav run as a job of their own beside the host. They read only the Halo 2 map, assets_build/h2/<h2>/ and the host's mpgame_<h2>.bin that
# the arena's netgame step writes (mp_nav_bake.py arena_paths, export_netgame_h2.py main); no host step reads their outputs. vehicles-<h2> stays in the
# host's job (it reads the host's vehicles.bin).
def arena_steps(h2):
    return (f"netgame-{h2}", f"mp-nav-{h2}")


def mp_jobs(names, only=None):
    """[(map, only, skip)]: each map's own job (without the steps of its arenas' jobs), then one job per hosted arena; the hosts first, longest first."""
    hosts, rest, arenas = [], [], []
    for name in names:
        split = []
        for h2, host in mp_maps.MP_H2_HOSTED.items():
            steps = [s for s in arena_steps(h2) if not only or s in only]
            if host == name and steps:
                arenas.append((name, set(steps), ()))
                split += steps
        (hosts if split else rest).append((name, only, tuple(split)))
    return hosts + arenas + rest


def reuse_plan(names, rebake_impostors=False, rebake_all=False, force=()):
    """bake_reuse: (the maps to bake, {map: fingerprint and hasher} to record after them). A current map is kept and named; --rebake-all bakes all;
    force: the maps named on the command line (--map / --maps), always baked."""
    tables = {n: steps(n) for n in names}
    verdicts = bake_reuse.plan(names, tables, reuse_flags(rebake_impostors), force=force)
    bake = []
    for n in names:
        current, why = verdicts[n][:2]
        if current and not rebake_all:
            print(f"== {n}: reused (its bake is current; --rebake-all bakes it)", flush=True)
            continue
        print(f"== {n}: baked ({'--rebake-all' if current else why})", flush=True)
        bake.append(n)
    print(f"bake reuse: {len(names) - len(bake)} of {len(names)} maps kept", flush=True)
    return bake, {n: verdicts[n][2:] for n in bake}


def reuse_flags(rebake_impostors=False):
    return {"bake_impostors": bool(rebake_impostors)}


def retake_fingerprint(records, name):
    """The record of a map baked in this run, its other-map files read again as they are now.

    A map reads other maps' outputs (b30's anims.pak and weapons.bin). The plan's fingerprint
    named them as they were before this run rebaked those maps. Its sources, data and settings
    stay as the plan took them, so an edit made during a long build is not recorded as baked."""
    fingerprint, hasher = records[name]
    records[name] = (bake_reuse.retake_externals(fingerprint, name, steps(name), hasher), hasher)


def skull_readers(names):
    """The maps of names whose skull-model step reads skull_model.SOURCE_MAP's tags.pak (a campaign map's P3 step: it runs before the MULTIPLAYER
    jobs rebake bloodgulch, so build_batches runs it once more after them)."""
    import skull_model
    return [n for n in names if n != skull_model.SOURCE_MAP and "skull-model" in steps(n)]


def build_batches(names, only=None, skip_audio=False, effort=0, rebake_impostors=False, reuse=False, rebake_all=False, force=()):
    """Several campaign maps: PHASES (every map finishes a phase before the next starts). One map alone, and the MULTIPLAYER maps (their appended steps follow the host's own),
    build in the table's own order, side by side like before. The campaign maps finish before the MULTIPLAYER jobs start (zanzibar's ambience reads b30's
    loops.bin); a campaign skull-model that read bloodgulch's tags.pak runs again after bloodgulch's rebake in the same run. Callers stage only after success.
    The phase / pool decision is made from the REQUESTED names (Parity 2026-11-29), never from the list reuse left.
    reuse (--all / --mp-all without --only / --skip-audio): a map whose bake is current is not baked (bake_reuse; force: always baked). A map is
    recorded once its own whole bake succeeded (Lead 2026-11-29: the maps are independent; an MP failure keeps the campaign maps' records)."""
    from concurrent.futures import ThreadPoolExecutor

    if not names:
        return
    requested = list(names)
    records = {}
    bake = list(names)
    if reuse and not only and not skip_audio:
        bake, records = reuse_plan(requested, rebake_impostors, rebake_all, force)
        if not bake:
            return
    for n in bake:   # on the main thread, before any job: two jobs of one map (an MP host and its arena) never race on the record
        bake_reuse.invalidate(B / n)
    import bake_limits
    original = {}
    for var in bake_limits.THREAD_VARS:
        try:
            original[var] = int(os.environ[var])
        except (KeyError, ValueError):
            pass
    width = bake_limits.plan(effort or len(bake))[0]   # total threads of all maps at once <= the bake budget
    bake_limits.apply(width=width)
    phased = len([n for n in requested if n not in mp_maps.MP_MAPS]) > 1
    campaign = [n for n in bake if n not in mp_maps.MP_MAPS]
    mp = [n for n in bake if n in mp_maps.MP_MAPS]

    def record(done):
        for n in done:
            if n in records:
                bake_reuse.write(B / n, *records[n])

    def pool(order):
        jobs = mp_jobs(order, only)
        pool_width = bake_limits.plan(effort or len(jobs))[0]   # #314: width x threads each <= the bake budget, however many jobs
        phase_environment(pool_width, original)
        failed, errors = set(), []
        with ThreadPoolExecutor(max_workers=pool_width) as ex:
            futures = [(name, ex.submit(build, name, steps, skip_audio, rebake_impostors, None, skip)) for name, steps, skip in jobs]
            for name, future in futures:
                try:
                    future.result()
                except (Exception, SystemExit) as error:   # a step's SystemExit too: the other jobs still finish; a map with a failed job is not recorded
                    failed.add(name)
                    errors.append(error)
        return failed, errors

    if campaign and phased:
        for phase in PHASES:
            failed = run_phase(campaign, phase, width, original, only, skip_audio, rebake_impostors)
            if failed:
                for name, step, error in failed:
                    print(f"== PHASE {phase} FAILED: {name} step {step}: {error}", flush=True)
                raise SystemExit(f"phase {phase} failed on {', '.join(f'{n} ({s})' for n, s, _ in failed)}: the later phases did not start")
    elif campaign:
        failed, errors = pool(campaign)
        if errors:
            raise errors[0]
    import skull_model
    rerun = skull_readers(campaign) if skull_model.SOURCE_MAP in mp and (not only or "skull-model" in only) else []
    record([n for n in campaign if n not in rerun])
    errors = []
    if mp:
        failed, errors = pool(mp)
        for n in mp:   # they read the campaign maps' files of this run: the record names those
            if n not in failed and n in records:
                retake_fingerprint(records, n)
        record([n for n in mp if n not in failed])
        if skull_model.SOURCE_MAP in failed:
            rerun = []   # bloodgulch did not finish: those maps keep what they read and stay unrecorded (baked again next run)
    for n in rerun:   # bloodgulch's tags.pak is this run's now: the skull graph follows it (skull_model.py is idempotent: its rows are found by name)
        print(f"== {n} skull-model: again after {skull_model.SOURCE_MAP}'s rebake", flush=True)
        build(n, {"skull-model"})
        if n in records:   # made from this run's bloodgulch now: the fingerprint is taken again (the one from before the run named the old tags.pak)
            retake_fingerprint(records, n)
        record([n])
    if errors:
        raise errors[0]


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", choices=list(MAPS) + list(mp_maps.MP_MAPS))
    parser.add_argument("--all", action="store_true", help="every map but a10")
    parser.add_argument("--maps", help="comma-separated maps (not a10) built side by side like --all; chunk-vis still one map at a time")
    parser.add_argument("--mp-all", action="store_true", help="every MULTIPLAYER map (mp_maps.MP_MAPS; F15.content: the multiplayer build profile), at once like --all")
    parser.add_argument("--effort", type=int, choices=(0, 1, 3), default=0,
                        help="map batches: 0 ALL maps at once, phase by phase (default, her order 2026-11-05), 3 at a time, 1 sequential (never)")
    parser.add_argument("--only", help="comma-separated steps (a10: also groups, profile-bake)")
    parser.add_argument("--skip-audio", action="store_true", help="keep already converted audio (a10: leave the audio step out)")
    parser.add_argument("--refresh-stale", action="store_true", help="rebake the packs of any built map made by older generator files than this tree's (build-game.ps1 does it first)")
    parser.add_argument("--bake-impostors", action="store_true", help="the full impostor bake (every model); without it only the cutscene card rows are baked")
    parser.add_argument("--rebake-all", action="store_true", help="--all / --mp-all: bake every map, also the ones whose bake is current (bake_reuse)")
    parser.add_argument("--stage", nargs="?", const=str(B / "disc"), help="stage the built Alpha maps into this disc folder")
    parser.add_argument("--disc", type=int, choices=(1, 2, mp_maps.DISC_MP), help="with --stage: only that release disc's maps (3: MULTIPLAYER)")
    a10 = parser.add_argument_group("a10 only (the full campaign; it always restages assets_build/disc)")
    a10.add_argument("--stage-only", action="store_true", help="stage existing converted assets without conversion")
    a10.add_argument("--bake-missing-cards", action="store_true", help="with the profile steps: bake static atlases the pinned version needs but lacks")
    a10.add_argument("--force-audio", action="store_true")
    a10.add_argument("--disc-maps", help="stage only these other maps (comma-separated, may be empty)")
    args = parser.parse_args(argv)
    if args.refresh_stale:
        refresh_stale([m for m in (args.maps or "").split(",") if m] if args.maps else None)
        return
    a10_only = args.stage_only or args.bake_missing_cards or args.force_audio
    disc_maps = None if args.disc_maps is None else [m for m in args.disc_maps.split(",") if m]
    unstageable = [m for m in disc_maps or () if m not in BUILDABLE]
    if unstageable:
        parser.error(f"--disc-maps: unknown map(s) {', '.join(unstageable)}")
    if disc_maps is not None and args.map != FULL_CAMPAIGN:
        parser.error("--disc-maps is a10's (--map a10)")
    if args.map != FULL_CAMPAIGN and a10_only:
        parser.error("--stage-only, --bake-missing-cards and --force-audio are a10's"
                     " (--map a10)")
    if args.map == FULL_CAMPAIGN and not args.all:
        steps = args.only.split(",") if args.only else None
        build_a10_map(steps, args.stage_only, args.bake_missing_cards, args.skip_audio,
                      args.force_audio, args.bake_impostors, disc_maps)
    only = set(args.only.split(",")) if args.only else None
    listed = [m for m in (args.maps or "").split(",") if m]
    unknown_maps = [m for m in listed if m not in BUILDABLE and m not in mp_maps.MP_MAPS]
    if unknown_maps:
        parser.error(f"--maps: unknown or unbuildable map(s) {', '.join(unknown_maps)}")
    names = list(BUILDABLE if args.all else listed if listed else [args.map] if args.map and args.map != FULL_CAMPAIGN else [])
    if args.mp_all:   # F15.content: the MULTIPLAYER half; with --all both halves in one batch run
        names += [m for m in mp_maps.MP_MAPS if m not in names]
    named = [] if args.all else listed or ([args.map] if args.map and args.map != FULL_CAMPAIGN else [])   # named on the command line: never reused
    build_batches(names, only, args.skip_audio, args.effort, args.bake_impostors, reuse=args.all or args.mp_all, rebake_all=args.rebake_all,
                  force=named)
    if args.stage:
        maps = [m for m in BUILDABLE + list(mp_maps.MP_MAPS) if args.disc is None or {**MAPS, **mp_maps.MP_MAPS}[m] == args.disc]
        sizes = stage_alpha_maps(Path(args.stage), maps)
        if args.disc == 1:   # disc 1 hosts FIREFIGHT's Flood on a FIREFIGHT-only copy (ffc40 when c40 is built, else the Maw's ffmaw); the dev folder (no --disc) has the maps themselves
            folder, n = stage_firefight_disc1(Path(args.stage), B)
            if folder:
                sizes[folder] = n
                print(f"staged {folder} (FIREFIGHT only): {n / 1048576:.1f} MB")
        print(json.dumps({k: round(v / 1048576, 1) for k, v in sizes.items()}))


if __name__ == "__main__":
    import bake_limits
    bake_limits.apply()   # the desktop stays usable during a bake; the map steps inherit it
    main()
