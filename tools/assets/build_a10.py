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
only if assets_build/audio is missing or --force-audio), sfx (residency groups, needs audio + bsp).  Stages assets_build/disc/ (= menu files + a10/) and writes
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
  a10/campaign/doorcoll.pak, objcoll.pak   door / scenery collision models (convert_door_collision.py, convert_object_collision.py)
  a10/campaign/cinematics.bin      in-engine cinematic cameras/actors/audio cues
  a10/sfx/sfx_{common,script,<bsp>}.bin + sfx_index.bin          AICA ADPCM effects split by residency group
  (json reports, previews and the PC map editor's files never go on the disc: build_map.disc_file)
  a10/video/intro.{m1v,adpcm,json}
"""
import json
import argparse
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

STEPS = {
    "loading": ["tools/assets/convert_loading.py"],
    "fonts": ["tools/assets/convert_fonts.py"],   # fonts.pak at the disc root, needs only the map
    "bitmaps": ["tools/assets/convert_bitmaps.py"],
    "hud-sprites": ["tools/assets/export_hud_sprites.py"],   # needs bitmaps.json
    "bsp": ["tools/assets/convert_bsp.py"],
    "models": ["tools/assets/convert_models.py"],
    "placements": ["tools/assets/convert_placements.py"],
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
    "video": ["tools/assets/convert_video.py"],
    "audio": ["tools/audio/convert_audio.py"],
    "stitch-music": ["tools/audio/stitch_music.py"],
    "dialogue": ["tools/assets/build_dialogue.py"],
    "campaign-runtime": ["tools/assets/convert_campaign.py"],
    "cinematics": ["tools/assets/build_cinematics.py"],
    "scripted-impostors": ["tools/assets/bake_scripted_impostors.py"],  # needs cinematic graphs + models
    "sfx": ["tools/assets/sfx_areas.py"],
}
# Explicit groups for --only. Order matters: placements/cinematics read the frozen pin, scripted clips follow the cinematic graphs.
GROUPS = {"profile-bake": ["custom-models", "campaign-runtime", "placements", "cinematics", "scripted-impostors"]}
PROFILE_STEPS = ("campaign-runtime", "placements", "cinematics", "scripted-impostors")   # steps that depend on the pinned editor version
SOUND_RAM = 2 * 1024 * 1024  # AICA


def run(step, profile_path=None):
    t = time.time()
    print(f"== {step}", flush=True)
    command = [sys.executable, *[s if s.startswith("-") else str(ROOT / s) for s in STEPS[step]]]   # flags stay flags
    if step in ("campaign-runtime", "placements", "cinematics") and profile_path:
        command.extend(("--profile", str(profile_path)))
    subprocess.run(command, check=True)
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
    if (magic != b"DCCI" or version != 1 or scene_count != 3 or event_size != 48 or
            len(data) != 24 + scene_count * 16 + event_count * event_size):
        raise ValueError("invalid cinematics.bin")
    models, sounds, music, sfx = {}, set(), set(), set()
    for scene in range(scene_count):
        start, count, _, bsp = struct.unpack_from("<4I", data, 24 + scene * 16)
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
        if magic != b"DCDL" or version not in (1, 2) or entry_size != 24 or loop_size != 24 or len(data) != 24 + (rows + loop_count) * 24:
            raise ValueError("invalid dialogue index")
        sizes = [(staged / f"audio/{name}.bin").stat().st_size for name in ("music", "dialog", "cutscene")]
        for tag, offset, size, _, _, _, pak, _, skip in struct.iter_unpack("<IIIIHBBHH", data[24:24 + rows * 24]):
            if pak >= len(sizes) or offset > sizes[pak] or size > sizes[pak] - offset:
                raise ValueError(f"streamed sound {tag} outside staged audio pak")
            if version == 1 and skip:
                raise ValueError(f"v1 streamed sound {tag} has nonzero reserved field")
            streamed.add(tag)
        for tag, start, loop, stop, _, _, _ in struct.iter_unpack("<IIIIHHI", data[24 + rows * 24:]):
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
        if magic != b"DCSX" or version != 1 or len(data) != start + rows * 24 + tags * 12 + areas * 24 + preload * 4:
            raise ValueError("invalid SFX index")
        group_sizes = []
        for i in range(groups):
            raw = data[28 + i * 24:52 + i * 24]
            name = raw.split(b"\0", 1)[0].decode("ascii")
            if not name or any(c not in "abcdefghijklmnopqrstuvwxyz0123456789_" for c in name):
                raise ValueError("invalid SFX group name")
            group_sizes.append((staged / f"sfx/sfx_{name}.bin").stat().st_size)
        for tag, offset, size, _, _, _, group, _, flags in struct.iter_unpack("<IIIIHBBHH", data[start:start + rows * 24]):
            if group >= len(group_sizes) or offset > group_sizes[group] or size > group_sizes[group] - offset:
                raise ValueError(f"SFX tag {tag} outside staged pak")
            if not flags & 1:
                effects.add(tag)
    missing = (sounds - streamed - effects) | (music - streamed - loops) | (sfx - effects)
    if missing:
        raise ValueError(f"campaign audio tags absent/unplayable: {sorted(missing)}")
    return {"missing_tags": [], "sfx_fallback_tags": sorted(sounds - streamed),
            "streamed_sound_references": len(sounds & streamed), "music_references": len(music),
            "sfx_references": len(sfx)}


def campaign_dependencies(source, staged):
    """Report asset-only main-RAM floor, not a measured whole-game budget.

    Models are shared per BSP; graph blobs are shared by graph tag. First-person
    hands are loaded twice, once for each weapon rig. GPU and AICA allocations
    belong to separate budgets and are deliberately not counted as main RAM.
    """
    if not (staged / "campaign" / "a10.dccp").exists():
        return {"available": False, "missing_models": [], "areas": {}}
    required = ("models.pak", "anims.pak", "tagindex.bin", "bitmaps.pak")
    for name in required:
        if not (staged / name).is_file():
            raise ValueError(f"campaign dependency absent: {name}")
    models = pak_entries(staged / "models.pak", b"DCMP")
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
    fp_paths = ("weapons\\pistol\\fp\\fp", "weapons\\assault rifle\\fp\\fp", "characters\\cyborg\\fp\\fp")
    missing_paths = [name for name in fp_paths if name not in names]
    if missing_paths:
        raise ValueError(f"campaign first-person dependencies absent: {missing_paths}")
    fp = {names[name] for name in fp_paths}
    hands = names[fp_paths[-1]]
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
    with (staged / "anims.pak").open("rb") as animation_file:
        for bsp_index, bsp_name in enumerate(("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g", "a10_space", "x10hangar")):
            area = staged / "bsp" / bsp_name
            for suffix in (".dcb", ".pl", ".dcc"):
                if not area.with_suffix(suffix).exists():
                    raise ValueError(f"campaign dependency absent: bsp/{bsp_name}{suffix}")
            needed, count = placement_models(area.with_suffix(".pl"))
            needed |= fp | actor_models.get(bsp_index, set())
            missing |= needed - models.keys()
            model_bytes = sum(models[t][1] for t in needed if t in models)
            if hands in models:
                model_bytes += models[hands][1]  # separate hand rig for second weapon
            graphs = set()
            map_keys = needed | {0x40000000 | names[path] for path in fp_paths[:2]}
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
            animation_bytes = sum(anims[key][1] for key in graphs)
            bsp_bytes = area.with_suffix(".dcb").stat().st_size
            collision_bytes = area.with_suffix(".dcc").stat().st_size
            areas[bsp_name] = dict(placements=count, models=len(needed), model_bytes=model_bytes,
                                   animation_graphs=len(graphs), animation_bytes=animation_bytes,
                                   bsp_bytes=bsp_bytes, collision_bytes=collision_bytes,
                                   main_ram_asset_floor=bsp_bytes + collision_bytes + model_bytes + animation_bytes + campaign_bytes)
    if missing:
        raise ValueError(f"campaign model tags absent from models.pak: {sorted(missing)}")
    return {"available": True, "missing_models": [], "areas": areas,
            "cinematic_sound_tags": sorted(cinema_sounds), "cinematic_music_tags": sorted(cinema_music),
            "cinematic_sfx_tags": sorted(cinema_sfx),
            "audio": audio_report,
            "notes": ["Asset floor excludes executable, stacks, render/skin scratch, per-model rigs, indexes, state and allocator overhead.",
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

    if DISC.exists():
        # Refuse a junction/symlink that redirects recursive removal elsewhere.
        if DISC.resolve() != ROOT.resolve() / "assets_build" / "disc":
            raise ValueError("disc staging path escapes workspace")
        shutil.rmtree(DISC)
    for f in (B / "menu").glob("*"):
        if f.is_file() and build_map.disc_file(f):
            copy(f, DISC / f.name)
    a = B / "a10"
    for name in ("tagindex.bin", "bitmaps.pak", "hud_sprites.pak", "models.pak", "anims.pak", "impostors.pak",
                 "weapons.bin", "map.bin"):
        if (a / name).exists():
            copy(a / name, A10 / name)
    if (a / "tags.pak").exists():   # without the sbsp blobs: the console reads the BSPs from bsp/*.dcb/.dcc/.dcv (build_map.py)
        A10.mkdir(parents=True, exist_ok=True)
        (A10 / "tags.pak").write_bytes(build_map.strip_sbsp((a / "tags.pak").read_bytes()))
    for f in (a / "bsp").glob("*"):
        if f.suffix in (".dcb", ".pl", ".dcc", ".dcv", ".dco"):
            copy(f, A10 / "bsp" / f.name)
    for f in (a / "video").glob("*"):
        if f.is_file() and f.suffix in (".vqv", ".pcm"):   # src/video.c reads these two
            copy(f, A10 / "video" / f.name)
    for name in ("a10.dccp", "cinematics.bin", "cinematic_anims.pak", "scripted_impostors.pak", "doorcoll.pak", "objcoll.pak"):
        if (a / "campaign" / name).is_file():
            copy(a / "campaign" / name, A10 / "campaign" / name)
    have_sfx = (a / "sfx" / "sfx_areas.json").exists()
    for name in ("sfx.bin", "music.bin", "dialog.bin", "cutscene.bin", "dialogue_index.bin"):
        if (B / "audio" / name).exists() and not (name == "sfx.bin" and have_sfx):   # sfx.bin is replaced by the group paks
            copy(B / "audio" / name, A10 / "audio" / name)
    if have_sfx:
        for f in (a / "sfx").glob("*.bin"):
            copy(f, A10 / "sfx" / f.name)

    dependency_report = campaign_dependencies(a, A10)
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
