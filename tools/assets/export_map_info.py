#!/usr/bin/env python3
"""Export the per-map facts the runtime needs at load as map.bin (docs/archive/campaign/MAPS.md).

  python tools/assets/export_map_info.py [--map a30]

Output: assets_build/<map>/map.bin ('DCMI'), map.json (the same, readable)

The runtime used to carry a10's tag numbers (hud warning sounds, the hud messages tag); tag indices differ per map, so they are
resolved here by tag path. The starting profile is the scenario's `player starting profile` 0, which OpenCE applies when a
single player spawns (game/players.c:1491-1510 player_add_equipment).

Layout (little endian, NONE = 0xFFFFFFFF), 484 bytes:
  'DCMI', version u16 (3; 2 was 228 bytes with 20 byte skies, still read: no fog), flags u16 (bit 0: Alpha map: no scripts / AI / vehicles yet; a10 and a30 are compiled campaigns, bit 0 clear),
  primary weapon tag u32, primary rounds loaded s16, reserved s16, secondary weapon tag u32, loaded s16, reserved s16,
  frag grenades u8, plasma grenades u8, pad u16, health modifier f32, shield modifier f32,
  hud messages tag u32 (levels\\<map>\\hud messages), hud warning sounds u32[5] (shield charge, shield hit, shield low,
  shield depleted, health low heart: src/hud_sound.c order), far clip f32 (world units; 0: the port default),
  sky count u32, 8 x {sky model tag u32, outdoor fog colour rgb f32[3], outdoor fog opaque distance f32, outdoor fog maximum
  density f32, outdoor fog start distance f32, indoor fog colour rgb f32[3], indoor fog maximum density f32, indoor fog start
  distance f32, indoor fog opaque distance f32} (52 bytes): the scenario `skies` (the cluster sky index of the BSP). OpenCE
  render_sky.c draws the sky model at the camera; the port clears to the fog colour behind it. The fog is OpenCE's atmospheric
  fog (scenario.c scenario_get_atmospheric_fog, src/atmofog.h): a cluster with a sky uses its outdoor fog, one without the
  indoor fog of sky 0. The far clip of every map but a10 is its skies' largest fog opaque distance, within [90, 400] world units (docs/archive/campaign/MAPS.md).
"""
import json
import struct
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import halotags as ht  # noqa: E402
import plasma_shield  # noqa: E402

NONE = 0xFFFFFFFF
VERSION = 3   # 2: skies; 3: the sky fog density, start and indoor fog
MAX_SKIES = 8
SKY = "<I12f"   # model, outdoor rgb, opaque, density, start, indoor rgb, density, start, opaque
FORMAT = "<4sHHIhhIhhBBHff6If"
assert struct.calcsize(FORMAT) == 64 and struct.calcsize(SKY) == 52
SIZE = 64 + 4 + MAX_SKIES * 52
CAMPAIGN = {"a10", "a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"}   # compiled campaigns (campaign_maps/): scripts, AI and checkpoints; the others are Alpha maps (docs/archive/campaign/MAPS.md)
HUD_SOUNDS = ("sound\\sfx\\ui\\shield_charge", "sound\\sfx\\ui\\shield_hit", "sound\\sfx\\ui\\shield_low",
              "sound\\sfx\\ui\\shield_depleted", "sound\\sfx\\ui\\health_low_heart")


def find(m, cls, path):
    return next((t.index for t in m.tags if t.cls == cls and t.path == path), NONE)


def build(m, name):
    scn = m.by_id[m.scenario_id].node
    profiles = scn["player starting profile"]
    p = profiles[0] if profiles else None
    dep = lambda d: d.tag.index if d else NONE
    get = lambda k, default=0: p[k] if p is not None else default
    info = dict(map=name, alpha=name not in CAMPAIGN,
                primary=dep(get("primary weapon", None)), primary_rounds=(get("primary rounds loaded"), get("primary rounds reserved")),
                secondary=dep(get("secondary weapon", None)),
                secondary_rounds=(get("secondary rounds loaded"), get("secondary rounds reserved")),
                frag=get("starting fragmentation grenade count"), plasma=get("starting plasma grenade count"),
                health=float(get("starting health modifier", 1.0)) or 1.0, shield=float(get("starting shield modifier", 1.0)) or 1.0,
                hud_messages=find(m, "hmt ", f"levels\\{name}\\hud messages"),
                hud_sounds=[find(m, "snd!", s) for s in HUD_SOUNDS], far_clip=0.0, skies=[])
    for entry in list(scn["skies"])[:MAX_SKIES]:
        sky = entry["sky"]
        n = sky.tag.node if sky else None
        model = n["model"].tag.index if n is not None and n["model"] else NONE
        def fog(side):
            if n is None:
                return dict(color=(0.0, 0.0, 0.0), density=0.0, start=0.0, opaque=0.0)
            return dict(color=tuple(float(c) for c in n[f"{side} fog color"]), density=float(n[f"{side} fog maximum density"]),
                        start=float(n[f"{side} fog start distance"]), opaque=float(n[f"{side} fog opaque distance"]))
        out, ind = fog("outdoor"), fog("indoor")
        info["skies"].append(dict(model=model, fog=out["color"], fog_far=out["opaque"], fog_density=out["density"], fog_start=out["start"],
                                  indoor=ind, path=sky.tag.path if sky else None))
    if name != "a10":   # draw out to where OpenCE's outdoor fog turns opaque (the fog itself: src/atmofog.h; a30 is an outdoor map too)
        far = max((s["fog_far"] for s in info["skies"]), default=0.0)
        info["far_clip"] = min(max(far, 90.0), 400.0)
    blob = struct.pack(FORMAT, b"DCMI", VERSION, int(info["alpha"]), info["primary"], *info["primary_rounds"],
                       info["secondary"], *info["secondary_rounds"], min(info["frag"], 255), min(info["plasma"], 255), 0,
                       info["health"], info["shield"], info["hud_messages"], *info["hud_sounds"], info["far_clip"])
    blob += struct.pack("<I", len(info["skies"]))
    none = dict(model=NONE, fog=(0.0, 0.0, 0.0), fog_far=0.0, fog_density=0.0, fog_start=0.0,
                indoor=dict(color=(0.0, 0.0, 0.0), density=0.0, start=0.0, opaque=0.0))
    for s in info["skies"] + [none] * (MAX_SKIES - len(info["skies"])):
        i = s["indoor"]
        blob += struct.pack(SKY, s["model"], *s["fog"], s["fog_far"], s["fog_density"], s["fog_start"], *i["color"], i["density"], i["start"],
                            i["opaque"])
    assert len(blob) == SIZE
    return blob, info


def main(argv):
    name = argv[argv.index("--map") + 1] if "--map" in argv else "a10"
    out = ht.ROOT / "assets_build" / name
    tags = ht.load_map(name)
    blob, info = build(tags, name)
    out.mkdir(parents=True, exist_ok=True)
    (out / "map.bin").write_bytes(blob)
    (out / "map.json").write_text(json.dumps(info, indent=1), encoding="utf-8")
    shield = plasma_shield.build(tags)   # the Chief's shield flare (src/plasma_shield.h); a map without the cyborg tag has none
    if shield is None:
        (out / "shield.bin").unlink(missing_ok=True)
    else:
        (out / "shield.bin").write_bytes(shield)
    print(f"map.bin {name}: {json.dumps(info)}")


if __name__ == "__main__":
    main(sys.argv[1:])
