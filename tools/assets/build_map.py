#!/usr/bin/env python3
"""Build and stage the campaign maps (docs/MAPS.md).

  python tools/assets/build_map.py --map a30 [--only step,step] [--skip-audio]   convert one Alpha map into assets_build/<map>
  python tools/assets/build_map.py --all [--skip-audio]                            convert every Alpha map
  python tools/assets/build_map.py --stage [DIR] [--disc N]                        stage built maps into DIR (default assets_build/disc)

a10, the full campaign, is still built and staged by build_a10.py; it calls stage_alpha_maps() at the end so a disc folder always
holds every map that has been built. a30 is built here as a compiled campaign (vehicles spec P-A4): the same steps, and its campaign-runtime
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
import json
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import outpost_roster   # OUTPOST roster data (docs/plans/OUTPOST.md): its file is staged beside the FIREFIGHT hosts
import outpost_lines    # OUTPOST's authored chat lines and story texts: repo data too, packed by their tools and staged beside the hosts
import outpost_story
# the OUTPOST files the build writes from repo data (a host source folder may hold its own, which wins): name -> the tool's bytes
OUTPOST_REPO_FILES = {outpost_roster.BIN_NAME: outpost_roster.roster_bytes, outpost_lines.BIN_NAME: outpost_lines.lines_bytes, outpost_story.BIN_NAME: outpost_story.story_bytes}
ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
FIREFIGHT_HOSTS = ("c40", "d40", "b30")   # the maps that host FIREFIGHT (src/level.c firefight_host)
# FIREFIGHT / OUTPOST buy terminal (src/ff_terminal.h; Halo: DCE DEPARTURE): every map a run or an OUTPOST contract is hosted on carries the cryo bay's computer bank
# (ff_terminal_model.py copies it from the built a10 / d40, which have it in their own tags; a10 is built by build_a10.py and needs no copy)
FF_TERMINAL_MAPS = ("a30", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
T = "tools/assets/"

# OpenCE main/main.c:712 scenario_paths, and the release disc of each (docs/MAPS.md)
MAPS = {"a10": 1, "a30": 1, "a50": 1, "b30": 1, "b40": 1, "c10": 2, "c20": 2, "c40": 2, "d20": 2, "d40": 2}
CAMPAIGN = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}   # compiled campaigns (campaign_maps/): scripts, AI, checkpoints. map.bin flag alpha 0, src/map.c alpha 0
CREDITS_RATE = 44100   # credits.dcm sample rate: the movie's own rate, the user's call 2026-10-23 ("credits go"); 22050 was 15.4 MB, 44100 is 30.9 MB in each disc root (docs/AUDIO.md)
CREDITS_MAP = "d40"   # past it main_roll_credits (OpenCE main.c:1923): audio/credits.dcm (export_credits_audio.py) is built with this map and staged to the ROOT of every disc (stage_credits)
PREVIEW_MARKER = "vehicle_preview.flag"   # DC_VEHICLE_PREVIEW=1 at staging time; src/level.c vehicle_defs_load
BUILT_BY_A10 = {"a10"}      # build_a10.py builds and stages these (dialogue, music, cinematics, the editor profile)
DIALOGUE_MAPS = {"a30", "a50", "b30", "b40"}     # maps that stream campaign dialogue and music (F4): all audio categories, stitched music, dialogue_index.bin, staged audio/ (src/map.c map_has_dialogue)


# sfx/*.bin that stay on the PC (docs/plans/DISC_LOAD_PLAN.md D6): weapon_audio.py's charge loop is copied into sfx_play.bin by sfx_areas.py
# (play block "wpncharge"); nothing on the Dreamcast opens it.
SFX_PC_ONLY = {"weapon_charge.bin"}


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


def has_vehicles(name):
    """True when the map's campaign module declares VEHICLES (vehicles spec D5): gameplay vehicles as meshes, vehicles.bin, the vehicle graphs.
    Every other map (a10 included) converts its models and anims exactly as before and gets no vehicles.bin."""
    import campaign_maps
    module = campaign_maps.load(name)
    return bool(module is not None and getattr(module, "VEHICLES", False))


ALPHA = [m for m in MAPS if m not in CAMPAIGN]
BUILDABLE = [m for m in MAPS if m not in BUILT_BY_A10]   # what this tool converts and stages: the Alpha maps and a30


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
        "bitmaps": [T + "convert_bitmaps.py", *m] + (["--vehicle-lod"] if vehicles else []),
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
        # bsp/<name>.att + attachments.json: the pctl / effe emitters of the placed objects (CE fidelity B1); after placements and bitmaps
        # (and vehicles, which moves it below)
        "attachments": [T + "export_attachments.py", *m],
        "weapons": [T + "export_weapons.py", *m],
        "map-info": [T + "export_map_info.py", *m],
        "collision": [T + "convert_collision.py", *m],
        "door-collision": [T + "convert_door_collision.py", *m],
        "object-collision": [T + "convert_object_collision.py", *m],   # scenery / control / light fixture coll tags
        # FIREFIGHT (docs/plans/FIREFIGHT.md): the host maps bake the player body's walk clips too (--body-trim-safe, about 105 KB more on the body graph), so the third person Chief walks
        "anims": [T + "convert_anims.py", *m] + (["--vehicles"] if vehicles else []) + (["--body-trim-safe", "--actor-trim-ff"] if name in FIREFIGHT_HOSTS else []),   # the campaign pak of a FIREFIGHT host is trimmed too; the whole copy is the anims-ff step
        "preferred-models": [T + "apply_preferred_models.py", *m],  # opt-in import/prefer/<retail tag path>.dcactor geometry swaps
        "impostors": [T + "bake_impostors.py", *m],
        "xfar-cards": [T + "xfar.py", *m],   # xfar_cards.pak: the far-far cross-4 tree cards (docs/PERF_NOTES.md "Far-far props"); after models (reads models.pak / models.json); models_x.pak is written by the models step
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
        table["audio"] = ["tools/audio/convert_audio.py", *m]
        table["stitch-music"] = ["tools/audio/stitch_music.py", *m]
        table["dialogue"] = [T + "build_dialogue.py", "--audio", f"assets_build/{name}/audio"]
        order[at:at] = ["stitch-music", "dialogue"]
        table = {k: table[k] for k in order}
    if name in FIREFIGHT_HOSTS:   # anims_ff.pak: the whole AI graphs (no actor_keep trim) a FIREFIGHT run reads instead of anims.pak (src/level.c open_anims); FIREFIGHT gives any bot any weapon and the FFVEH seats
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
    if module is not None and name not in BUILT_BY_A10 and campaign_maps.cinematic_scenes(module):   # baked cutscenes (d40 x70): after the package (inventory, scripts) and the models / anims
        table["cinematics"] = [T + "build_cinematics.py", *m]
    if name in FF_TERMINAL_MAPS:   # last: it appends to the tags, bitmaps and models steps' output (a later --only of one of them needs --only ff-terminal again)
        table["ff-terminal"] = [T + "ff_terminal_model.py", *m]
    if name == CREDITS_MAP:   # the credits roll's music (src/credits.h): the last campaign map ends on it
        table["credits-audio"] = [T + "export_credits_audio.py", *m, "--rate", str(CREDITS_RATE)]
        table["credits-art"] = [T + "build_credits_art.py", *m]   # the picture carousel behind the roll (src/credits_art.h): <map>/credits_art.pak, staged to the ROOT of every disc
    return table


def run(command):
    argv = [sys.executable, *[c if c.startswith("-") or not c.endswith(".py") else str(ROOT / c) for c in command]]
    subprocess.run(argv, check=True, cwd=ROOT)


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


def build(name, only=None, skip_audio=False):
    if name in BUILT_BY_A10:
        raise SystemExit(f"{name} is the full campaign: build it with tools/assets/build_a10.py")
    table = steps(name)
    unknown = set(only or ()) - table.keys()
    if unknown:
        raise SystemExit(f"unknown steps: {', '.join(sorted(unknown))}")
    for step, command in table.items():
        if only and step not in only:
            continue
        if skip_audio and step == "audio" and (B / name / "audio" / "audio_manifest.json").exists():
            continue
        t = time.time()
        print(f"== {name} {step}", flush=True)
        run(command)
        record_bake(name, step, t)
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


# Songs that left the game (her ruling 2026-10-27: Svet Sinteze and AnniH8tion are out of the fights and the DISCOGRAPHY). An older build of tools/import-discography.py may have
# left them in assets_build/menu; the files stay where they are (nothing is deleted), build_a10.py just never stages them.
RETIRED_MENU_FILES = ("dce_svet_sinteze.dcm", "dce_annih8tion.dcm")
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
    for f in ("tagindex.bin", "bitmaps.pak", "hud_sprites.pak", "models.pak", "models_b.pak", "models_f.pak", "shadow_proxy.pak", "models_a.pak", "models_x.pak", "xfar_cards.pak", "anims.pak", "anims_ff.pak", "impostors.pak", "weapons.bin", "bodymesh.bin", "map.bin", "shield.bin", "vehicles.bin", "vehpaths.bin", "vehcoll.pak", "vehfeat.pak", "ffbody.bin"):   # ffbody.bin: FIREFIGHT's extra clips of the Chief (convert_anims.py), never read by the campaign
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
    import ram_ladder   # docs/plans/RAM_DEGRADE_LADDER.md: a tight BSP leaves out the files its ladder steps name (tools/assets/ram_ladder.json), by data
    ladder = ram_ladder.load()
    for f in (src / "bsp").glob("*"):
        if f.suffix in (".dcb", ".pl", ".dcc", ".dcm", ".dcv", ".dco", ".dcn", ".dcl", ".dlu", ".dyl", ".att", ".dcf", ".dcw"):   # .dlu: per-pixel lightmap uv (src/lmlayer.h); .dyl: dynamic lights (src/dynlight.h); .att: attachment emitters (src/fx.h); .dcf: planar fog (src/planarfog.h)
            if f.suffix in ram_ladder.skipped_suffixes(name, f.stem, ladder):
                print(f"ram ladder: {name}/{f.stem}: {f.name} not staged ({f.stat().st_size} B of main RAM kept free)")
                continue
            copy(f, dst / "bsp" / f.name)
    for f in (f"{name}.dccp", "doorcoll.pak", "doorfeat.pak", "objcoll.pak", "objfeat.pak", "objects.bin", "ai.bin", "cameras.bin", "controls.bin", "devfx.bin", "bodies.bin", "profiles.bin"):   # objects, ai, cameras: a compiled campaign only (a30); controls.bin: a map with a ctrl placement; devfx.bin: the sounds of its machines and controls; bodies.bin: a map with placed-dead bipeds (a30)
        if (src / "campaign" / f).exists():
            copy(src / "campaign" / f, dst / "campaign" / f)
    for f in disc_sfx_files(src / "sfx"):
        copy(f, dst / "sfx" / f.name)
    index_rows = (src / "audio" / "dialogue_index.bin").read_bytes()[8:12] if (src / "audio" / "dialogue_index.bin").exists() else b""
    if index_rows and (name in DIALOGUE_MAPS or index_rows != b"\0\0\0\0"):   # the streamed campaign audio (a30, F4); aivox.bin and the manifest stay on the PC. A host's index emptied by discography_pack.py (c40, d40: the fight music is /cd/ffmusic now) stays off the disc
        for f in ("dialogue_index.bin", "music.bin", "dialog.bin", "cutscene.bin") if name in DIALOGUE_MAPS else ("dialogue_index.bin", "music.bin"):   # a host with only the DISCOGRAPHY arena songs (d40) has no dialog or cutscene stream: its stale PC-side files stay off the disc
            copy(src / "audio" / f, dst / "audio" / f)
    for f in ("cinematics.bin", "cinematic_paths.bin", "cinematic_vpaths.bin", "cinematic_anims.pak"):   # a map with baked cutscenes (build_cinematics.py); cinematics_report.json stays on the PC
        if (src / "campaign" / f).exists():
            copy(src / "campaign" / f, dst / "campaign" / f)
    if has_vehicles(name) and os.environ.get("DC_VEHICLE_PREVIEW") == "1":
        # DEV PREVIEW (vehicles spec P-B3): a30's Warthogs are all script-created, so a dev image could not show one. With this empty marker the
        # runtime creates the Warthogs of each BSP at load (src/level.c vehicle_preview). Written only on request, and every restage removes it.
        dst.mkdir(parents=True, exist_ok=True)
        (dst / PREVIEW_MARKER).write_bytes(b"1")
    stage_h2_arenas(name, dst)
    return sum(p.stat().st_size for p in dst.rglob("*") if p.is_file())


# FIREFIGHT's Flood host on disc 1 (Halo: DCE DEPARTURE, not OpenCE; src/level.c ff_hosts, FF_MAW_FOLDER): a copy of the Maw's files a FIREFIGHT run opens, in a folder that is no map id,
# so the CAMPAIGN list, the disc prompt (/cd/<id>/map.bin) and DREAMCAST MAGIC (/cd/<id>/models.pak) never see a d40 on disc 1. Never the BSPs, the campaign package, the vehicle paths or the
# dialogue / cutscene streams (campaign/objcoll.pak + objfeat.pak are the props' collision, P70): level.c load_assets_firefight builds one empty cluster, campaign_synth is in memory (docs/plans/FIREFIGHT.md "The Maw on disc 1").
FIREFIGHT_HOST = "d40"
FIREFIGHT_HOST_FOLDER = "ffmaw"
FIREFIGHT_HOST_FILES = ("tagindex.bin", "map.bin", "models.pak", "models_b.pak", "models_f.pak", "bitmaps.pak", "weapons.bin", "bodymesh.bin", "anims_ff.pak", "anims.pak", "impostors.pak",
                        "shadow_proxy.pak", "models_a.pak", "hud_sprites.pak", "tags.pak", "shield.bin", "audio/dialogue_index.bin", "audio/music.bin", "ffbody.bin",
                        "vehicles.bin", "vehcoll.pak", "vehfeat.pak", "outpost_roster.bin", "outpost_lines.bin", "outpost_story.bin",
                        "campaign/objcoll.pak", "campaign/objfeat.pak")   # P70: the CE collision tags of the props (objcoll.pak 18,896 B, objfeat.pak the same parts' features); FFVEH: the Warthog of a FIREFIGHT run (45,132 B); never vehpaths.bin   # sfx/: every disc sfx file (disc_sfx_files)


# 69 ARENA A4 (Halo: DCE DEPARTURE): disc 1's Flood host becomes ffc40, the same kind of copy of Two Betrayals (c40) plus the ONE BSP its arenas are pieces of (c40_a: PURGATORY the
# canyon, TERMINUS the snow bowl; src/firefight_arenas.h). Staged instead of ffmaw when the source has c40 (level.c ff_hosts tries ffc40 before ffmaw: an older disc keeps the Maw).
FIREFIGHT_FLOOD_HOST = "c40"
FIREFIGHT_FLOOD_FOLDER = "ffc40"
FIREFIGHT_FLOOD_BSPS = ("c40_a",)
FIREFIGHT_BSP_SUFFIXES = (".dcb", ".dcv", ".dco", ".dcn", ".dlu", ".dcc", ".dcl", ".dyl", ".dcf", ".dcw", ".att", ".pl", ".dcm")   # what level.c load_assets opens of a BSP (tools/disc_sort.py BSP_EXTENSIONS)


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
    for name in maps or BUILDABLE:
        if built(name):
            sizes[name] = stage_map(name, disc)
            print(f"staged {name}: {sizes[name] / 1048576:.1f} MB")
        else:
            print(f"  {name}: not built, not staged")
    return sizes


def main(argv=None):
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--map", choices=BUILDABLE)
    parser.add_argument("--all", action="store_true", help="every Alpha map")
    parser.add_argument("--only", help="comma-separated steps")
    parser.add_argument("--skip-audio", action="store_true", help="keep already converted audio")
    parser.add_argument("--stage", nargs="?", const=str(B / "disc"), help="stage the built Alpha maps into this disc folder")
    parser.add_argument("--disc", type=int, choices=(1, 2), help="with --stage: only that release disc's maps")
    args = parser.parse_args(argv)
    only = set(args.only.split(",")) if args.only else None
    for name in BUILDABLE if args.all else [args.map] if args.map else []:
        build(name, only, args.skip_audio)
    if args.stage:
        maps = [m for m in BUILDABLE if args.disc is None or MAPS[m] == args.disc]
        sizes = stage_alpha_maps(Path(args.stage), maps)
        if args.disc == 1:   # disc 1 hosts FIREFIGHT's Flood on a FIREFIGHT-only copy (ffc40 when c40 is built, else the Maw's ffmaw); the dev folder (no --disc) has the maps themselves
            folder, n = stage_firefight_disc1(Path(args.stage), B)
            if folder:
                sizes[folder] = n
                print(f"staged {folder} (FIREFIGHT only): {n / 1048576:.1f} MB")
        print(json.dumps({k: round(v / 1048576, 1) for k, v in sizes.items()}))


if __name__ == "__main__":
    main()
