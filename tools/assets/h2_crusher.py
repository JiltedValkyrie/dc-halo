#!/usr/bin/env python3
r"""Waterworks' main crusher (#546, MULTIPLAYER): the frames its sounds and camera shake play
on, and the sounds.

  python tools/assets/h2_crusher.py --map bloodgulch [--plan]
                                  (also run by h2_gate.py, the "h2-gate-audio" step, before "sfx")

Halo: DCE DEPARTURE (Halo 2 data, no OpenCE counterpart).

What the map holds (waterworks.map):
  machine main_crusher: one clip, device:position, 35 frames. The crusher node drops 6.2 wu along
    the model's z axis in frames 0 to 2, stays down to frame 12, rises in frames 13 to 20 and
    stays up to frame 34 (the last frame is the first again). The device runs the clip at the
    machine's powered speed, 0.1 a second: one cycle in 10 s.
  The clip's events (LIKELY: the layout is read from the data, the frames fit the motion, the
  crusher is at the bottom in frame 2): five 12 B rows in the graph from +0x118 name four sounds
  and one effect; the clip lists sound events at +0x54 (8 B: sound index u16, frame u16, 4 B)
  and effect events at +0x5C (12 B: effect index u16, frame u16, 8 B); the indexes count the
  sounds and the effects among the five rows.
    frame 0 crusher_drop (1.5 s), frame 2 crusher_hit (8.3 s) and crusher_hit_closer (1.4 s) and
    the effect main_crusher_shake, frame 6 crusher_raise (5.0 s, four permutations, the first
    kept).
  Each sound's own playback row in the sound gestalt (snd! +6 indexes it; 56 B rows, f32 minimum
  distance, maximum distance, +0x10 gain in dB) gives the distances the sound is heard within
  and its gain: 30 and 60 wu, -3 dB (crusher_hit_closer 15 and 40 wu).
  The effect's damage part (jpt! main_source_shake): shake 1.5 s, 0.05 wu, 0.044 rad, reach
    35 wu, wobble function 1 (zero) with weight 0.5. A zero wobble makes the shake's scale
    (weight * 0 + 1 - weight) * amount, so the row keeps the translation and the turn at half.

Output of the sound step (assets_build/<host>/): h2crusher/clips.dat, sfx/play_blocks_h2crusher.json
(read by sfx_areas.py), h2crusher/h2crusher.json (the report). One block, h2crusher, in the area
of the arena. The events table rides in the arena's spin file (h2_props.spin_table).

Events table, after the spin file's rows and keys:
  head 16 B   'DCEV', version u32 (1), sound rows u32, shake rows u32
  sound row   24 B  model tag u32, tick u32, sound tag u32, volume f32 (0..255), min f32, max f32
  shake row   48 B  model tag u32, tick u32, then src/weapon.h wpn_h2_cam_t (40 B)
  tick: the tick of the cycle the event plays on (the clip's frames spread over the cycle)."""
import json
import struct
import sys
import tempfile
from pathlib import Path

HERE = Path(__file__).resolve().parent
sys.path.insert(0, str(HERE))

BS = chr(92)
CRUSHERS = {
    "waterworks": BS.join(("scenarios", "objects", "multi", "waterworks", "main_crusher",
                           "main_crusher")),
}
CLIP = "device:position"
SOUND_TAG_BASE = 0x4F5B0000      # apart from h2_gate 0x4F590000, mp_banshee_audio 0x4F5A0000
SOUND_BLOCK = "h2crusher"
MAX_RATE = 11025
AICA_SAMPLES = 65534             # the longest sound the sound chip plays
GRAPH_REFS_AT = 0x118            # 12 B rows: u32, group tag, datum
GRAPH_REF_BYTES = 12
ANIMATION_BYTES = 108
ANIMATION_FRAMES = 0x14          # u16
SOUND_EVENTS, EFFECT_EVENTS = 0x54, 0x5C
SOUND_EVENT_BYTES, EFFECT_EVENT_BYTES = 8, 12
SND_PLAYBACK = 6                 # snd! u16: row of the gestalt's playback block
PLAYBACK_BLOCK, PLAYBACK_BYTES, PLAYBACK_GAIN = 0x00, 56, 0x10
WOBBLE_FUNCTION, WOBBLE_WEIGHT = 0x9C, 0xA4   # jpt!: s16 function (1: zero), f32 weight
WOBBLE_ZERO = 1
FULL_VOLUME = 255.0
EVENT_HEAD = struct.Struct("<4sIII")
SOUND_ROW = struct.Struct("<IIIfff")
CAMERA_ROW = struct.Struct("<9f2B2x")      # src/weapon.h wpn_h2_cam_t
SHAKE_ROW = struct.Struct("<II")
assert SOUND_ROW.size == 24 and CAMERA_ROW.size == 40


def _graph_refs(mp, graph_at: int) -> list:
    """the graph's tag references from GRAPH_REFS_AT: [(group, tag name)]"""
    out = []
    at = graph_at + GRAPH_REFS_AT
    while True:
        group = bytes(mp.m[at + 4:at + 8])[::-1].decode("latin-1")
        if group not in ("snd!", "effe"):
            break
        out.append((group, mp.ref_name(mp.u32(at + 8))))
        at += GRAPH_REF_BYTES
    return out


def _clip(mp, graph_at: int):
    """-> (file offset of the device:position row, frame count)"""
    count, first = mp.block(graph_at, 0x2C)
    for k in range(count):
        row = first + ANIMATION_BYTES * k
        if mp.sid(mp.u32(row)) == CLIP:
            return row, struct.unpack_from("<H", mp.m, row + ANIMATION_FRAMES)[0]
    raise ValueError(f"no {CLIP} clip in the graph")


def _event_rows(mp, clip_at: int, rel: int, size: int):
    count, first = mp.block(clip_at, rel)
    return [struct.unpack_from("<HH", mp.m, first + size * k) for k in range(count)]


def playback(mp, snd_name: str):
    """-> (minimum distance wu, maximum distance wu, gain dB) of a sound's own playback row"""
    gestalt = next(t for t in mp.tags if t[0] == "ugh!")
    base = mp.off(gestalt[2])
    count, rows = mp.block(base, PLAYBACK_BLOCK)
    index, = struct.unpack_from("<H", mp.m, mp.tag_offset("snd!", snd_name) + SND_PLAYBACK)
    if index >= count:
        raise ValueError(f"{snd_name}: playback row {index} of {count}")
    at = rows + PLAYBACK_BYTES * index
    low, high = struct.unpack_from("<2f", mp.m, at)
    gain, = struct.unpack_from("<f", mp.m, at + PLAYBACK_GAIN)
    return low, high, gain


def sounds(mp, machine: str) -> list:
    """the machine's clip sound events: [dict(index, frame, name, low, high, gain_db)]"""
    import h2_prop_motion
    _model, graph = h2_prop_motion._graph(mp, "mach", machine)
    graph_at = mp.tag_offset("jmad", graph)
    refs = _graph_refs(mp, graph_at)
    clip_at, _frames = _clip(mp, graph_at)
    out = []
    for index, frame in _event_rows(mp, clip_at, SOUND_EVENTS, SOUND_EVENT_BYTES):
        name = [n for g, n in refs if g == "snd!"][index]
        low, high, gain = playback(mp, name)
        out.append(dict(index=index, frame=frame, name=name, low=low, high=high, gain_db=gain))
    return out


def shake(mp, machine: str):
    """the machine's clip effect event: dict(frame, camera (wpn_h2_cam_t bytes), reach, effect),
    or None"""
    import h2_prop_motion
    import h2_weapon
    _model, graph = h2_prop_motion._graph(mp, "mach", machine)
    graph_at = mp.tag_offset("jmad", graph)
    refs = _graph_refs(mp, graph_at)
    clip_at, _frames = _clip(mp, graph_at)
    rows = _event_rows(mp, clip_at, EFFECT_EVENTS, EFFECT_EVENT_BYTES)
    if not rows:
        return None
    index, frame = rows[0]
    effect = [n for g, n in refs if g == "effe"][index]
    jpt = mp.off(mp.tag("jpt!", _damage_name(mp, effect))[2])
    cam = h2_weapon.read_camera(mp.m, jpt)
    function, = struct.unpack_from("<h", mp.m, jpt + WOBBLE_FUNCTION)
    weight, = struct.unpack_from("<f", mp.m, jpt + WOBBLE_WEIGHT)
    if weight != 0.0 and function != WOBBLE_ZERO:
        raise ValueError(f"{effect}: wobble function {function} at weight {weight}")
    scale = 1.0 - weight if weight != 0.0 else 1.0
    camera = CAMERA_ROW.pack(cam["impulse_seconds"], cam["impulse_rotation"], cam["pushback"],
                             cam["jitter_lo"], cam["jitter_hi"], cam["shake_seconds"],
                             cam["shake_translation"] * scale, cam["shake_rotation"] * scale,
                             cam["radius"], cam["fade"], cam["falloff"])
    return dict(frame=frame, camera=camera, reach=cam["radius"], effect=effect, scale=scale,
                seconds=cam["shake_seconds"], translation=cam["shake_translation"] * scale)


def _damage_name(mp, effect: str) -> str:
    """the damage effect (jpt!) an effect tag names (one, though its events may repeat it)"""
    for t in mp.tags:
        if t[0] == "effe" and t[4] == effect:
            body = bytes(mp.m[mp.off(t[2]):mp.off(t[2]) + t[3]])
            names = set()
            at = body.find(b"!tpj")
            while at >= 0:
                datum, = struct.unpack_from("<I", body, at + 4)
                if body[at + 4:at + 8] != b"!tpj":   # a reference repeats its group tag before it
                    names.add(datum)
                at = body.find(b"!tpj", at + 1)
            if len(names) != 1:
                raise ValueError(f"{effect}: {len(names)} damage effects, one expected")
            return mp.ref_name(names.pop())
    raise ValueError(f"no effect {effect}")


def events(mp, machine: str, ticks: int) -> dict:
    """the clip's events on the cycle of `ticks`: dict(sounds, shake), each with its tick"""
    import h2_prop_motion
    _model, graph = h2_prop_motion._graph(mp, "mach", machine)
    _clip_at, frames = _clip(mp, mp.tag_offset("jmad", graph))

    def tick_of(frame):
        return int(round(frame * ticks / (frames - 1)))

    out = dict(sounds=[], shake=None)
    for s in sounds(mp, machine):
        volume = min(FULL_VOLUME, FULL_VOLUME * 10.0 ** (s["gain_db"] / 20.0))
        out["sounds"].append(dict(s, tick=tick_of(s["frame"]), tag=SOUND_TAG_BASE + s["index"],
                                  volume=round(volume, 1)))
    sk = shake(mp, machine)
    if sk is not None:
        out["shake"] = dict(sk, tick=tick_of(sk["frame"]))
    return out


def table(rows) -> bytes:
    """the events table of [(model tag, events)] (events: events()), or b"" when there is none"""
    sound_rows, shake_rows = b"", b""
    n_sound = n_shake = 0
    for tag, ev in rows:
        for s in ev["sounds"]:
            sound_rows += SOUND_ROW.pack(tag, s["tick"], s["tag"], s["volume"], s["low"], s["high"])
            n_sound += 1
        if ev["shake"] is not None:
            shake_rows += SHAKE_ROW.pack(tag, ev["shake"]["tick"]) + ev["shake"]["camera"]
            n_shake += 1
    if not n_sound and not n_shake:
        return b""
    return EVENT_HEAD.pack(b"DCEV", 1, n_sound, n_shake) + sound_rows + shake_rows


def report(ev: dict) -> dict:
    return dict(sounds={s["name"].split(BS)[-1]: dict(tick=s["tick"], low=s["low"], high=s["high"],
                                                      volume=s["volume"]) for s in ev["sounds"]},
                shake=None if ev["shake"] is None else dict(
                    tick=ev["shake"]["tick"], reach=ev["shake"]["reach"],
                    seconds=ev["shake"]["seconds"], translation=ev["shake"]["translation"]))


# ---------------------------------------------------------------------------- the sounds
def bake_clip(mp, name: str, tmp: Path) -> dict:
    """the first permutation of `name`, mono, AICA ADPCM at the highest rate the chip's sample
    limit allows (at most MAX_RATE): dict(data, size, rate, samples, seconds)"""
    import ambient_bank as ab
    import h2snd
    rate, enc, comp, perms = h2snd.read_leaf(mp, name)
    if rate is None or comp != h2snd.XBOX_ADPCM or enc not in (0, 1) or not perms:
        raise ValueError(f"{name}: encoding {enc} compression {comp} rate {rate}")
    channels = 2 if enc == 1 else 1
    out_rate = MAX_RATE
    while True:
        pcm = ab.decode_chain([perms[0][1]], 1, rate, channels, h2snd.ffmpeg_path(), out_rate,
                              tmp, "h2crush")
        if len(pcm) <= AICA_SAMPLES:
            break
        out_rate = min(out_rate - 1, out_rate * AICA_SAMPLES // len(pcm))
    data = ab.adpcm(pcm, out_rate, h2snd.kos_wav2adpcm(), tmp, "h2crush")
    return dict(data=data, size=len(data), rate=out_rate, samples=len(pcm),
                seconds=round(len(pcm) / out_rate, 3))


def arenas_of(host: str) -> list:
    import h2map
    import mp_maps
    return [a for a in CRUSHERS if mp_maps.MP_H2_HOSTED.get(a) == host
            and a in mp_maps.MP_H2_OBJECTS and h2map.find_map(a + ".map") is not None]


def export(host: str, plan_only: bool = False):
    import halotags as ht
    import h2map
    map_dir = ht.ROOT / "assets_build" / host
    stale = [map_dir / "sfx" / "play_blocks_h2crusher.json",
             map_dir / "h2crusher" / "clips.dat", map_dir / "h2crusher" / "h2crusher.json"]
    arenas = arenas_of(host)
    if not arenas:
        if not plan_only:
            for f in stale:
                f.unlink(missing_ok=True)
        print(f"h2_crusher {host}: no crusher arena: no crusher sounds")
        return None
    if len(arenas) > 1:
        raise ValueError(f"h2_crusher {host}: one block name, {len(arenas)} arenas")
    arena = arenas[0]
    mp = h2map.H2Map(h2map.find_map(arena + ".map"))
    try:
        ev = events(mp, CRUSHERS[arena], 1)
        entries, data, rep = [], bytearray(), dict(map=host, arena=arena, clips={})
        for s in ev["sounds"]:
            with tempfile.TemporaryDirectory() as t:
                clip = bake_clip(mp, s["name"], Path(t))
            while len(data) % 32:
                data.append(0)
            entries.append(dict(tag=s["tag"], file="h2crusher/clips.dat", offset=len(data),
                                size=clip["size"], rate=clip["rate"], channels=1,
                                samples=clip["samples"]))
            data += clip["data"]
            rep["clips"][s["name"].split(BS)[-1]] = dict(
                bytes=clip["size"], aica_bytes=(clip["size"] + 31) // 32 * 32,
                seconds=clip["seconds"], rate=clip["rate"])
    finally:
        mp.close()
    rep["aica_bytes"] = sum(c["aica_bytes"] for c in rep["clips"].values())
    state = "planned only" if plan_only else "written"
    print(f"h2_crusher {host}: {arena} {len(entries)} sounds, "
          f"{rep['aica_bytes']} B of AICA ({state})")
    if not plan_only:
        (map_dir / "h2crusher").mkdir(parents=True, exist_ok=True)
        (map_dir / "sfx").mkdir(parents=True, exist_ok=True)
        (map_dir / "h2crusher" / "clips.dat").write_bytes(bytes(data))
        blocks = [dict(name=SOUND_BLOCK, bsps=[arena], entries=entries)]
        (map_dir / "sfx" / "play_blocks_h2crusher.json").write_text(
            json.dumps({"blocks": blocks}, indent=1), encoding="utf-8")
        (map_dir / "h2crusher" / "h2crusher.json").write_text(
            json.dumps(rep, indent=1), encoding="utf-8")
    return rep


def main(argv=None):
    import argparse
    import bake_limits
    ap = argparse.ArgumentParser(description=__doc__,
                                 formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--map", required=True, help="the host map folder (assets_build/<map>)")
    ap.add_argument("--plan", action="store_true",
                    help="bake and print the numbers; writes nothing")
    a = ap.parse_args(argv)
    bake_limits.apply()
    export(a.map, a.plan)


if __name__ == "__main__":
    main()
