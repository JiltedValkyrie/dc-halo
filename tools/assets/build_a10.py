#!/usr/bin/env python3
"""Build every Pillar of Autumn (a10) asset and stage the Dreamcast disc directory.

  python tools/assets/build_a10.py [--skip-audio] [--skip-video] [--only campaign,campaign-runtime,cinematics,dialogue]
  python tools/assets/build_a10.py --only profile-bake [--bake-missing-cards]   # the pinned editor version, explicitly
  python tools/assets/build_a10.py --stage-only

`profile-bake` = custom-models, campaign-runtime, placements, cinematics, scripted-impostors (in that order): everything
the pinned dce-map-editor version changes (imported actors appended to the model / texture / rig / name files, disabled and
re-modelled spawns in a10.dccp, .pl representation/cull bytes and left-out rows, cinematic REPRESENTATION events, clip
atlases), then a card report of the result. The pin is
read read-only; nothing here writes assets_editable/. Run it with the Windows Python (numpy + Pillow); tools/build-game.ps1 does.

Runs, in order: bitmaps, bsp, models, placements, tags (everything else), collision (bsp/*.dcc from tags.pak), anims (anims.pak), impostors, video, audio (existing tools/audio/convert_audio.py,
only if assets_build/audio is missing or --force-audio), ambient (ambient loops as play blocks, needs audio + bsp), footsteps (sfx/footsteps.bin + play block, needs collision + audio), sfx (residency groups, needs audio + bsp + ambient + footsteps).  Stages assets_build/disc/ (= menu files + a10/) and writes
disc_report/a10_index.json (PC only, never on the disc) with sizes and a budget report.  `make disc` uses assets_build/disc automatically afterwards.

Disc layout (assets_build/disc/):
  <menu files>                     unchanged (music.dat, scene.bin, logo.argb, *.pcm)
  (disc_report/a10_index.json      file list + sizes + budgets: PC only)
  a10/tagindex.bin                 tag index: class + name for all 3357 tags (tag indices are used by every pak)
  a10/tags.pak                     relocatable tag blobs (scenario, scripts, shaders, objects, effects, UI, collision, ...)
  a10/bitmaps.pak                  PVR textures (twiddled/mipmapped/VQ)
  a10/models.pak                   skinned DCMD models
  a10/anims.pak                    baked antr animations per model (DCAP/DCAN, tools/assets/convert_anims.py)
  a10/impostors.pak                object impostor atlases (DCIP, tools/assets/bake_impostors.py, docs/IMPOSTORS.md)
  a10/bsp/*.dcb, *.pl, *.dcc      render chunks per BSP + object placements + collision BSP
  a10/audio/{music,dialog,cutscene}.bin + dialogue_index.bin    AICA ADPCM (streamed)
  a10/audio/dialogue_index.bin     bounded voice/music index
  a10/campaign/a10.dccp            campaign predicates, tracks, actors, doors
  a10/campaign/doorcoll.pak, objcoll.pak, objfeat.pak   door / scenery collision models and the scenery's collision features (convert_door_collision.py, convert_object_collision.py)
  a10/campaign/cinematics.bin      in-engine cinematic cameras/actors/audio cues
  a10/sfx/sfx_{common,script,<bsp>}.bin + sfx_index.bin          AICA ADPCM effects split by residency group
  a10/sfx/sfx_play.bin + aivox.bin  the play group (blocks the feature exporters add) and the unit vocal table (tools/assets/aivox.py)
  (json reports, previews and the PC map editor's files never go on the disc: build_map.disc_file)
  a10/video/intro.{m1v,adpcm,json}
"""
import json
import argparse
import os
import shutil
import struct
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
DISC = B / "disc"
A10 = DISC / "a10"

sys.path.insert(0, str(Path(__file__).resolve().parent))
import build_map  # noqa: E402  (Alpha map staging)
import player_body  # noqa: E402  (the Chief's third-person body: the player corpse, M4)
import mover_files  # noqa: E402  (every BSP needs its .dcm: the OpenCE mover is not optional on a disc, K2-C3)

STEPS = {
    # "loading" (convert_loading.py: the loading art, loading.rgb565) is gone: the loading screen is a coloured gradient, no art file (user 2026-10-24)
    "fonts": ["tools/assets/convert_fonts.py"],   # fonts.pak at the disc root, needs only the map
    "bitmaps": ["tools/assets/convert_bitmaps.py"],
    "hud-sprites": ["tools/assets/export_hud_sprites.py"],   # needs bitmaps.json
    "bsp": ["tools/assets/convert_bsp.py"],
    "object-lights": ["tools/assets/export_object_lights.py"],   # bsp/<name>.dcl: the OpenCE object lightmap sample as a grid (reflection tint of the Chief visor); optional, needs only the map
    "models": ["tools/assets/convert_models.py"],
    "placements": ["tools/assets/convert_placements.py"],
    "water": ["tools/assets/export_water.py"],   # bsp/<name>.dcw: the water fog planes (src/water.h); needs only the map
    "planar-fog": ["tools/assets/export_planar_fog.py"],   # bsp/<name>.dcf: the BSP fog planes and their fog tags (the a10a smoke); needs only the map
    "dynamic-lights": ["tools/assets/export_dynamic_lights.py"],   # bsp/<name>.dyl: the placed objects' dynamic ligh attachments + lit shaders; after placements
    "attachments": ["tools/assets/export_attachments.py"],   # bsp/<name>.att + attachments.json: the pctl / effe emitters (CE fidelity B1); after placements and bitmaps
    "tags": ["tools/assets/export_tags.py"],
    "weapons": ["tools/assets/export_weapons.py"],   # weapons.bin: weapon / grenade / actor variant / pickup tables, needs only the map
    "map-info": ["tools/assets/export_map_info.py"],   # map.bin: starting profile, the hud tags (docs/MAPS.md)
    "campaign": ["tools/assets/inspect_campaign.py"],   # host evidence; needs tags
    "collision": ["tools/assets/convert_collision.py"],   # needs tags
    "door-collision": ["tools/assets/convert_door_collision.py"],   # coll tags of the door machines, needs tags + models
    "object-collision": ["tools/assets/convert_object_collision.py"],   # scenery / control / light fixture coll tags, needs tags + models
    "anims": ["tools/assets/convert_anims.py"],   # needs tags and models
    "impostors": ["tools/assets/bake_impostors.py", "--preview"],   # needs models and anims; editor card previews
    "custom-models": ["tools/assets/custom_models.py"],   # imported actors appended to models/bitmaps/anims/tagindex (no retail map)
    "preferred-models": ["tools/assets/apply_preferred_models.py"],  # opt-in import/prefer/<retail tag path>.dcactor geometry swaps
    "video": ["tools/assets/convert_video.py"],
    "audio": ["tools/audio/convert_audio.py"],
    "stitch-music": ["tools/audio/stitch_music.py"],
    "dialogue": ["tools/assets/build_dialogue.py"],
    "campaign-runtime": ["tools/assets/convert_campaign.py"],
    "cinematics": ["tools/assets/build_cinematics.py"],
    "scripted-impostors": ["tools/assets/bake_scripted_impostors.py"],  # needs cinematic graphs + models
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
GROUPS = {"profile-bake": ["custom-models", "preferred-models", "campaign-runtime", "placements", "cinematics", "scripted-impostors"]}
PROFILE_STEPS = ("campaign-runtime", "placements", "cinematics", "scripted-impostors")   # steps that depend on the pinned editor version
SOUND_RAM = 2 * 1024 * 1024  # AICA


def run(step, profile_path=None):
    t = time.time()
    print(f"== {step}", flush=True)
    command = [sys.executable, *[str(ROOT / s) if s.endswith(".py") else s for s in STEPS[step]]]   # script paths only: option values such as --map a10 stay literal
    if step in ("campaign-runtime", "placements", "cinematics") and profile_path:
        command.extend(("--profile", str(profile_path)))
    subprocess.run(command, check=True)
    build_map.record_bake("a10", step, t)   # bake_record.json: the generator hashes (tools/verify_build_inputs.py STEP_SOURCES)
    print(f"   {step} done in {time.time() - t:.0f}s", flush=True)


def expand_steps(only):
    """['profile-bake', 'sfx'] -> ['placements', 'cinematics', 'scripted-impostors', 'sfx'] (duplicates dropped, order kept)."""
    out = []
    for name in only:
        for step in GROUPS.get(name, [name]):
            if step not in out:
                out.append(step)
    return out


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


def copy(src, dst):
    build_map.copy(src, dst)   # refuses PC-only files (reports, previews, editor data): the disc carries runtime files only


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
    if count > 4096 or len(data) != 8 + count * 32:
        raise ValueError(f"invalid {path.name} placements")
    return {struct.unpack_from("<I", data, 8 + i * 32)[0] for i in range(count)}, count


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
        tail = 4 + 32 * struct.unpack_from("<I", data, base)[0] if version == 2 and len(data) >= base + 4 else 0 if version == 1 else -1
        if magic != b"DCSX" or version not in (1, 2) or groups > 24 or tail < 0 or len(data) != base + tail:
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
# (sizeof(bipmove_bsp_t) 288 + its decode cache 37,152 = 37,440 on x86-64, never more on the SH4: its pointers are half the size) and, shared by every loaded BSP, the feature list scratch
# (sizeof scratch_t = 77,332). A map with scenery collision (campaign/objfeat.pak, K2-C2) also holds the scenery's collision features: the pak + one 288 B part table per part + ONE shared decode cache
# (18,592 B): object_mover_bytes. A BSP
# without a .dcm runs the old mover and holds none of it. tests/test_actor_mover.py compiles bipmove.c and checks both constants.
# The player walks on this mover in EVERY BSP (src/level.c load_bsp loads the .dcm of each one; K2), so every BSP with a .dcm counts it, whether a walking unit is placed in it or not
# (until K2 only the BSPs with a walking spawn row held it).
MOVER_STRUCT_BYTES = 37440
MOVER_SCRATCH_BYTES = 77332
MOVER_PART_BYTES = 288
MOVER_OBJECT_CACHE_BYTES = 18592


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


def main(argv):
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--only", help="comma-separated converter steps or groups (profile-bake)")
    parser.add_argument("--bake-missing-cards", action="store_true",
                        help="with the profile steps: bake static atlases the pinned version needs but lacks")
    parser.add_argument("--stage-only", action="store_true", help="stage existing converted assets without conversion")
    parser.add_argument("--skip-audio", action="store_true")
    parser.add_argument("--skip-video", action="store_true")
    parser.add_argument("--force-audio", action="store_true")
    args = parser.parse_args(argv)
    only = [] if args.stage_only else expand_steps(args.only.split(",")) if args.only else list(STEPS)
    unknown = set(only) - STEPS.keys()
    if unknown:
        parser.error(f"unknown steps: {', '.join(sorted(unknown))}")
    if args.skip_audio:
        only = [s for s in only if s != "audio"]
    if args.skip_video:
        only = [s for s in only if s != "video"]
    profile_path = freeze_pin() if any(s in only for s in PROFILE_STEPS) else None
    for s in only:
        if s == "audio" and (B / "audio" / "audio_manifest.json").exists() and not args.force_audio:
            print("== audio (already converted, --force-audio to redo)")
            continue
        if s == "cinematics" and profile_path and args.bake_missing_cards:
            bake_missing_cards(profile_path)
        run(s, profile_path)
    if profile_path and "scripted-impostors" in only:
        card_report(profile_path)

    mover_files.require(B / "a10" / "bsp", B / "a10" / "campaign")   # a missing / stale .dcm or objfeat.pak is a build failure: the fallback mover cannot leave the a30 start pod
    if DISC.exists():
        # Refuse a junction/symlink that redirects recursive removal elsewhere.
        if DISC.resolve() != ROOT.resolve() / "assets_build" / "disc":
            raise ValueError("disc staging path escapes workspace")
        shutil.rmtree(DISC)
    for f in (B / "menu").glob("*"):
        if f.is_file() and build_map.disc_file(f) and f.name not in build_map.RETIRED_MENU_FILES:
            copy(f, DISC / f.name)
    for d in build_map.MENU_DIRS:   # FIREFIGHT's fight music (tools/assets/outpost_music.py): a root folder, on both discs (tools/stage_discs.py ROOT_DIRS)
        for f in sorted((B / "menu" / d).glob("*")) if (B / "menu" / d).is_dir() else ():
            if f.is_file() and build_map.disc_file(f):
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
    for name in ("tagindex.bin", "bitmaps.pak", "hud_sprites.pak", "models.pak", "models_b.pak", "models_f.pak", "shadow_proxy.pak", "models_a.pak", "models_x.pak", "anims.pak", "impostors.pak",
                 "weapons.bin", "bodymesh.bin", "map.bin", "shield.bin"):
        if (a / name).exists():
            copy(a / name, A10 / name)
    arenas = ROOT / "tools" / "assets" / "outpost_arenas" / "a10.bin"   # OUTPOST contracts 1 and 2 (MESS HALL, LIFEBOAT BAY): build_map.stage_map copies this for every other map; a10 is staged here, so without this line the b2 disc had no arenas.bin and contract 1 could not start
    if arenas.exists():
        copy(arenas, A10 / "arenas.bin")
    if (a / "tags.pak").exists():   # without the sbsp blobs: the console reads the BSPs from bsp/*.dcb/.dcc/.dcv (build_map.py)
        A10.mkdir(parents=True, exist_ok=True)
        (A10 / "tags.pak").write_bytes(build_map.strip_sbsp((a / "tags.pak").read_bytes()))
    for f in (a / "bsp").glob("*"):
        if f.suffix in (".dcb", ".pl", ".dcc", ".dcm", ".dcv", ".dco", ".dcn", ".dcl", ".dlu", ".dyl", ".att", ".dcf", ".dcw"):   # .dlu: per-pixel lightmap uv (src/lmlayer.h); .dyl: dynamic lights (src/dynlight.h); .att: attachment emitters (src/fx.h); .dcf: planar fog (src/planarfog.h)
            copy(f, A10 / "bsp" / f.name)
    for f in (a / "video").glob("*"):
        if f.is_file() and f.suffix in (".vqv", ".pcm"):   # src/video.c reads these two
            copy(f, A10 / "video" / f.name)
    for name in ("a10.dccp", "objects.bin", "ai.bin", "cameras.bin", "devfx.bin", "profiles.bin", "cinematics.bin", "cinematic_paths.bin", "cinematic_vpaths.bin", "cinematic_anims.pak", "scripted_impostors.pak", "doorcoll.pak", "doorfeat.pak", "objcoll.pak", "objfeat.pak"):
        if (a / "campaign" / name).is_file():
            copy(a / "campaign" / name, A10 / "campaign" / name)
    have_sfx = (a / "sfx" / "sfx_areas.json").exists()
    for name in ("sfx.bin", "music.bin", "dialog.bin", "cutscene.bin", "dialogue_index.bin"):
        if (B / "audio" / name).exists() and not (name == "sfx.bin" and have_sfx):   # sfx.bin is replaced by the group paks
            copy(B / "audio" / name, A10 / "audio" / name)
    if have_sfx:
        for f in build_map.disc_sfx_files(a / "sfx"):
            copy(f, A10 / "sfx" / f.name)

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
    build_map.REPORTS.mkdir(parents=True, exist_ok=True)
    (build_map.REPORTS / "a10_index.json").write_text(json.dumps({"files": files, "budget": budget,
                                                 "cutscene_profile": selected_profile}, indent=1))
    print(json.dumps(budget, indent=1))
    print(f"staged {DISC}  ({len(files)} a10 files)")
    # the dev image holds every map: the Alpha maps built so far (tools/assets/build_map.py, docs/MAPS.md)
    build_map.stage_alpha_maps(DISC)


if __name__ == "__main__":
    main(sys.argv[1:])
