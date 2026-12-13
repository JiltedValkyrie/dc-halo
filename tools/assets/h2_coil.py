#!/usr/bin/env python3
r"""Halo 2 props that blow up when shot (the fusion coils, MULTIPLAYER): which placed props explode, the table the engine
damages them by (src/mp_coil.h), the solids the nav bake still sees, and the explosion's sound.

  python tools/assets/h2_coil.py --map bloodgulch [--plan]     (the "h2-coil-audio" step: after "h2-gate-audio", before "sfx")

Halo: DCE DEPARTURE (Halo 2 data, no OpenCE counterpart). The engine follows OpenCE's damage rules (objects/damage.c, src/mp_coil.h
says which): a prop whose body is used up blows up once, its blast damages what is near, nearby props chain, and nobody gets the kill.

What a map holds (zanzibar.map, read 2026-12-13):
  crate fusion_coil (bloc): object +0x38 its hlmt. hlmt damage info (+0x60, h2_weapon.HLMT_DAMAGE_INFO): body vitality 15.
  hlmt damage info +0x104: a block of damage responses, rows of 0xA0 B (LIKELY, tag data: the rows repeat their fields every 0xA0).
    Row +0x0C / +0x10 the effect played (group, datum), +0x14 / +0x18 the damage effect (group, datum); a row with neither is none.
    The coil's second row names effects\...\fusion_coil_destroyed and objects\...\damage_effects\fusion_coil_explosion.
  effe fusion_coil_destroyed: a scorch decal (grenade_char), a light, the sound sound\visual_effects\fusion_coil_destroyed
    (13 permutations, 1.9 to 5.7 s, 44.1 kHz mono) and particles. The first snd! the effect names is its sound (LIKELY, tag data).
  jpt! fusion_coil_explosion (h2_weapon offsets, CONFIRMED): radius 0.8 to 2.0 wu, damage 80.
A prop blows up when its damage responses name an effect and a damage effect with a radius, and its body vitality is above 0.
Only the effects in TAKEN are built (the fusion coils); the other props that blow up stay solid scenery (Lockout's power modules,
Colossus's gas containers, Midship's and Headlong's batteries, Containment's expelled cores).

Table 'DCCO' (coil_<arena>.bin in the host folder, little endian, every field 4 byte aligned):
  head  32 B  'DCCO', version u32 (1), types u32, coils u32, sound tag u32 (0xFFFFFFFF none), 12 B zero
  types x 32 B { body vitality f32, falloff f32, cutoff f32 (wu), damage lower f32, lo f32, hi f32, flags u32 (0), 4 B zero }
  coils x 48 B { model tag u32, type u32, position f32 x3, box lo f32 x3, box hi f32 x3 (the model's own space), 4 B zero }
The rows match the .pl rows of the props (h2_props.build): the engine finds each coil's placement by model tag and position.

Sound: the coils' sound as its own play block (two permutations, the pair that differ most, as a Halo 2 gun's sounds: mp_h2_sounds),
at 11,025 Hz AICA ADPCM, attached only to the arenas with coils; sfx_areas counts it and steps quality down before anything fails."""
import json
import struct
import sys
import tempfile
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))

OBJECT_MODEL = 0x38
RESPONSES = 0x104          # hlmt damage info: the damage responses block
RESPONSE_ROW = 0xA0
RESPONSE_EFFECT = 0x10     # datum; the group at +0x0C
RESPONSE_DAMAGE = 0x18     # datum; the group at +0x14
EFFECT_SCAN = 0x200        # bytes of the effect's events block searched for its sound
EFFE_EVENTS = 0x58
HEAD = b"DCCO"
VERSION = 1
HEAD_ROW = struct.Struct("<4sIIII12x")
TYPE_ROW = struct.Struct("<6fI4x")
COIL_ROW = struct.Struct("<II3f3f3f4x")
assert HEAD_ROW.size == 32 and TYPE_ROW.size == 32 and COIL_ROW.size == 48
NO_SOUND = 0xFFFFFFFF
COILS_MAX = 64             # src/mp_coil.h MP_COIL_MAX: the ITEMS bits a match has for them
# apart from the other synthetic sfx tags (h2snd 0x4F560000, vehicle_audio 0x4F570000, h2_ambience 0x4F580000,
# h2_gate 0x4F590000, mp_banshee_audio 0x4F5A0000, mp_h2_sounds 0x4D570000)
SOUND_TAG = 0x4F5B0000
SOUND_RATE = 11025
SOUND_BLOCK = "h2coil"
TAKEN = ("fusion_coil_destroyed",)   # the destroyed effects built; any other prop that blows up stays scenery


def _ref(mp, at, group):
    """The tag name of the datum at `at`, if it is a tag of `group`, else None."""
    datum = mp.u32(at)
    if datum == 0xFFFFFFFF:
        return None
    t = next((t for t in mp.tags if t[1] == datum), None)
    return t[4] if t and t[0] == group else None


def _sound(mp, effect):
    """The first sound the effect names (its events block, EFFECT_SCAN bytes), or None."""
    n, events = mp.block(mp.tag_offset("effe", effect), EFFE_EVENTS)
    if n < 1:
        return None
    for rel in range(0, EFFECT_SCAN, 4):
        name = _ref(mp, events + rel, "snd!")
        if name:
            return name
    return None


def blast(mp, tag):
    """dict(body, effect, damage, sound, falloff, cutoff, lower, lo, hi) of an object tag that blows up, or None."""
    import h2_objects as h2o
    import h2_weapon
    obj = None
    for g in h2o.OBJECT_GROUPS:
        try:
            obj = mp.tag_offset(g, tag)
            break
        except h2o.h2map.H2Error:
            continue
    if obj is None:
        return None
    hlmt = mp.ref_name(mp.u32(obj + OBJECT_MODEL))
    if not hlmt:
        return None
    count, info = mp.block(mp.tag_offset("hlmt", hlmt), h2_weapon.HLMT_DAMAGE_INFO)
    if count < 1:
        return None
    body = struct.unpack_from("<f", mp.m, info + h2_weapon.DAMAGE_BODY)[0]
    rows, base = mp.block(info, RESPONSES)
    for k in range(rows):
        row = base + RESPONSE_ROW * k
        effect = _ref(mp, row + RESPONSE_EFFECT, "effe")
        damage = _ref(mp, row + RESPONSE_DAMAGE, "jpt!")
        if not effect or not damage or effect.split(chr(92))[-1] not in TAKEN:
            continue
        o = mp.tag_offset("jpt!", damage)
        f = lambda rel: struct.unpack_from("<f", mp.m, o + rel)[0]
        cutoff = f(h2_weapon.JPT_RADIUS)
        if body > 0.0 and cutoff > 0.0:
            return dict(body=body, effect=effect, damage=damage, sound=_sound(mp, effect),
                        falloff=f(h2_weapon.JPT_RADIUS_LOWER), cutoff=cutoff,
                        lower=f(h2_weapon.JPT_DAMAGE_MIN), lo=f(h2_weapon.JPT_DAMAGE_LOWER),
                        hi=f(h2_weapon.JPT_DAMAGE_UPPER))
    return None


def type_key(b):
    return (b["body"], b["falloff"], b["cutoff"], b["lower"], b["lo"], b["hi"])


def table(coils) -> bytes:
    """coils: [(model tag, blast, position, lo, hi)] in .pl row order -> the 'DCCO' table, or b"" for none."""
    if not coils:
        return b""
    if len(coils) > COILS_MAX:
        raise ValueError(f"{len(coils)} props that blow up, the engine has {COILS_MAX}")
    types = sorted({type_key(b) for _t, b, _p, _lo, _hi in coils})
    sound = NO_SOUND if all(b["sound"] is None for _t, b, _p, _lo, _hi in coils) else SOUND_TAG
    out = HEAD_ROW.pack(HEAD, VERSION, len(types), len(coils), sound)
    out += b"".join(TYPE_ROW.pack(*t, 0) for t in types)
    for tag, b, pos, lo, hi in coils:
        out += COIL_ROW.pack(tag, types.index(type_key(b)), *map(float, pos), *map(float, lo), *map(float, hi))
    return out


def report(coils) -> dict:
    if not coils:
        return {}
    first = coils[0][1]
    return dict(coils=len(coils), types=len({type_key(b) for _t, b, _p, _lo, _hi in coils}),
                effect=first["effect"].split(chr(92))[-1], damage=first["damage"].split(chr(92))[-1],
                body=first["body"], radius=[first["falloff"], first["cutoff"]],
                damage_range=[first["lower"], first["lo"], first["hi"]])


def arenas_of(host: str) -> list:
    """The Halo 2 arenas hosted in `host` with their objects whose map names a prop that blows up."""
    import mp_maps
    import h2map
    import h2_objects as h2o
    out = []
    for a in sorted(a for a, h in mp_maps.MP_H2_HOSTED.items() if h == host and a in mp_maps.MP_H2_OBJECTS):
        path = h2map.find_map(a + ".map")
        if path is None:
            continue
        mp = h2map.H2Map(path)
        try:
            if any(blast(mp, pl["tag"]) for pl in h2o.placements(mp)):
                out.append(a)
        finally:
            mp.close()
    return out


def coil_sound(mp) -> str:
    """The sound of the arena's props that blow up (one sound for all, else an error), or None."""
    import h2_objects as h2o
    names = {b["sound"] for b in (blast(mp, pl["tag"]) for pl in h2o.placements(mp)) if b and b["sound"]}
    if len(names) > 1:
        raise ValueError(f"props that blow up play {len(names)} sounds, the table holds one")
    return next(iter(names), None)


def bake_sound(mp, name: str, tmp: Path) -> list:
    """The two most different permutations of `name`, mono at SOUND_RATE, AICA ADPCM (mp_h2_sounds.bake_sound's rules, uncut)."""
    import mp_h2_sounds as hs
    g = dict(sound_dir="", block=SOUND_BLOCK)
    return hs.bake_sound(mp, g, dict(name=name.split(chr(92))[-1], path=name, keep=None), tmp)


def export(host: str, plan_only: bool = False):
    import halotags as ht
    import h2map
    map_dir = ht.ROOT / "assets_build" / host
    stale = [map_dir / "sfx" / "play_blocks_h2coil.json", map_dir / "h2coil" / "clips.dat", map_dir / "h2coil" / "h2coil.json"]
    arenas = arenas_of(host)
    if not arenas:
        if not plan_only:
            for f in stale:
                f.unlink(missing_ok=True)
        print(f"h2_coil {host}: no arena with props that blow up: no coil sound")
        return None
    perms, rep = None, dict(map=host, arenas=arenas)
    mp = h2map.H2Map(h2map.find_map(arenas[0] + ".map"))   # the sound files are the same on every Halo 2 map
    try:
        name = coil_sound(mp)
        if name:
            with tempfile.TemporaryDirectory() as t:
                perms = bake_sound(mp, name, Path(t))
    finally:
        mp.close()
    if not perms:
        print(f"h2_coil {host}: the props that blow up name no sound")
        return rep
    entries, data = [], bytearray()
    for p in perms:
        while len(data) % 32:
            data.append(0)
        entries.append(dict(tag=SOUND_TAG, file="h2coil/clips.dat", offset=len(data), size=p["size"],
                            rate=p["rate"], channels=1, samples=p["samples"]))
        data += p["data"]
    aica = sum((p["size"] + 31) // 32 * 32 for p in perms)
    rep.update(sound=name, seconds=[p["seconds"] for p in perms], bytes=len(data), aica_bytes=aica)
    print(f"h2_coil {host}: {', '.join(arenas)}: sound {len(perms)} variations {rep['seconds']} s, "
          f"{aica} B of AICA ({'planned only' if plan_only else 'written'})")
    if not plan_only:
        (map_dir / "h2coil").mkdir(parents=True, exist_ok=True)
        (map_dir / "sfx").mkdir(parents=True, exist_ok=True)
        (map_dir / "h2coil" / "clips.dat").write_bytes(bytes(data))
        block = dict(name=SOUND_BLOCK, bsps=arenas, entries=entries)
        (map_dir / "sfx" / "play_blocks_h2coil.json").write_text(json.dumps({"blocks": [block]}, indent=1), encoding="utf-8")
        (map_dir / "h2coil" / "h2coil.json").write_text(json.dumps(rep, indent=1), encoding="utf-8")
    return rep


def main(argv=None):
    import argparse
    import bake_limits
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True, help="the host map folder (assets_build/<map>), e.g. bloodgulch")
    ap.add_argument("--plan", action="store_true", help="bake in a temp folder and print the numbers; writes nothing")
    a = ap.parse_args(argv)
    bake_limits.apply()
    export(a.map, a.plan)


if __name__ == "__main__":
    main()
