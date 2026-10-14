#!/usr/bin/env python3
"""Build every Pillar of Autumn (a10) asset and stage the Dreamcast disc directory.

  python tools/assets/build_a10.py [--skip-audio] [--skip-video] [--only bitmaps,bsp,models,tags,video,audio]

Runs, in order: bitmaps, bsp, models, placements, tags (everything else), video, audio (existing tools/audio/convert_audio.py,
only if assets_build/audio is missing or --force-audio), sfx (residency groups, needs audio + bsp).  Stages assets_build/disc/ (= menu files + a10/) and writes
a10/index.json with sizes and a budget report.  `make disc` uses assets_build/disc automatically afterwards.

Disc layout (assets_build/disc/):
  <menu files>                     unchanged (music.dat, scene.bin, logo.argb, *.pcm)
  a10/index.json                   file list + sizes + budgets
  a10/tagindex.bin                 tag index: class + name for all 3357 tags (tag indices are used by every pak)
  a10/tags.pak                     relocatable tag blobs (scenario, scripts, shaders, objects, effects, UI, collision, ...)
  a10/bitmaps.pak + bitmaps.json   PVR textures (twiddled/mipmapped/VQ)
  a10/models.pak                   skinned DCMD models
  a10/bsp/*.dcb, *.pl             render chunks per BSP + object placements (+ bsp_index.json)
  a10/audio/{music,dialog,cutscene}.bin + audio_manifest.json    AICA ADPCM (streamed)
  a10/sfx/sfx_{common,script,<bsp>}.bin + sfx_areas.json         AICA ADPCM effects split by residency group
  a10/video/intro.{m1v,adpcm,json}
"""
import json
import shutil
import subprocess
import sys
import time
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
B = ROOT / "assets_build"
DISC = B / "disc"
A10 = DISC / "a10"

STEPS = {
    "bitmaps": ["tools/assets/convert_bitmaps.py"],
    "bsp": ["tools/assets/convert_bsp.py"],
    "models": ["tools/assets/convert_models.py"],
    "placements": ["tools/assets/convert_placements.py"],
    "tags": ["tools/assets/export_tags.py"],
    "video": ["tools/assets/convert_video.py"],
    "audio": ["tools/audio/convert_audio.py"],
    "sfx": ["tools/assets/sfx_areas.py"],
}
SOUND_RAM = 2 * 1024 * 1024  # AICA


def run(step):
    t = time.time()
    print(f"== {step}", flush=True)
    subprocess.run([sys.executable, *[str(ROOT / s) for s in STEPS[step]]], check=True)
    print(f"   {step} done in {time.time() - t:.0f}s", flush=True)


def copy(src, dst):
    dst.parent.mkdir(parents=True, exist_ok=True)
    shutil.copy2(src, dst)


def main(argv):
    only = argv[argv.index("--only") + 1].split(",") if "--only" in argv else list(STEPS)
    if "--skip-audio" in argv:
        only = [s for s in only if s != "audio"]
    if "--skip-video" in argv:
        only = [s for s in only if s != "video"]
    for s in only:
        if s == "audio" and (B / "audio" / "audio_manifest.json").exists() and "--force-audio" not in argv:
            print("== audio (already converted, --force-audio to redo)")
            continue
        run(s)

    if DISC.exists():
        shutil.rmtree(DISC)
    for f in (B / "menu").glob("*"):
        if f.is_file():
            copy(f, DISC / f.name)
    a = B / "a10"
    for name in ("tagindex.bin", "tags.pak", "bitmaps.pak", "bitmaps.json", "models.pak"):
        if (a / name).exists():
            copy(a / name, A10 / name)
    for f in (a / "bsp").glob("*"):
        if f.suffix in (".dcb", ".json", ".pl"):
            copy(f, A10 / "bsp" / f.name)
    for f in (a / "video").glob("*"):
        copy(f, A10 / "video" / f.name)
    have_sfx = (a / "sfx" / "sfx_areas.json").exists()
    for name in ("sfx.bin", "music.bin", "dialog.bin", "cutscene.bin", "audio_manifest.json"):
        if (B / "audio" / name).exists() and not (name == "sfx.bin" and have_sfx):   # sfx.bin is replaced by the group paks
            copy(B / "audio" / name, A10 / "audio" / name)
    if have_sfx:
        for f in (a / "sfx").glob("*"):
            copy(f, A10 / "sfx" / f.name)

    files = {str(p.relative_to(A10)).replace("\\", "/"): p.stat().st_size for p in sorted(A10.rglob("*")) if p.is_file()}
    total = sum(files.values())
    menu_total = sum(p.stat().st_size for p in DISC.glob("*") if p.is_file())
    sfx = files.get("audio/sfx.bin", 0) or sum(v for n, v in files.items() if n.startswith("sfx/") and n.endswith(".bin"))
    areas = json.loads((A10 / "sfx" / "sfx_areas.json").read_text())["preload"] if have_sfx else {}
    bsp_sizes = {n: s for n, s in files.items() if n.startswith("bsp/") and n.endswith(".dcb")}
    budget = {
        "disc_total_mb": round((total + menu_total) / 1048576, 1),
        "a10_mb": round(total / 1048576, 1),
        "textures_total_mb": round(files.get("bitmaps.pak", 0) / 1048576, 2),
        "sfx_total_kb": sfx // 1024,
        "sfx_over_sound_ram": sfx > SOUND_RAM,
        "sfx_preload_kb_per_area": {k: v["bytes"] // 1024 for k, v in areas.items()},
        "largest_bsp_mb": round(max(bsp_sizes.values(), default=0) / 1048576, 2),
        "notes": [
            "Sound effects: groups common/script/<bsp> (sfx_areas.json); the player, weapons and shared AI need ~6.5 MB per area, "
            "so each area has a 60% preload list and the rest loads on first use into an LRU cache (engine side not written).",
            "BSP geometry is decimated ~30% (quadric collapse, chunk outlines and UV seams preserved, lighting baked to vertex colour); 26-42k tris per section, clusters/portals do the culling.",
        ],
    }
    (A10 / "index.json").write_text(json.dumps({"files": files, "budget": budget}, indent=1))
    print(json.dumps(budget, indent=1))
    print(f"staged {DISC}  ({len(files)} a10 files)")


if __name__ == "__main__":
    main(sys.argv[1:])
