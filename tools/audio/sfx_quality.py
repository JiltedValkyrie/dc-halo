#!/usr/bin/env python3
"""Sound effect quality: the per-class sample rate of the sfx pak (docs/AUDIO.md "Sound effect quality").

The sfx pak used to be one rate (11025 Hz, half the retail 22050). AICA sound RAM (1728 KB per campaign BSP) holds what the engine pins at level
load, so a flat +50% does not fit every map: tools/audio/sfx_tiers.json lists upgrade steps (a sound class, a tier: A 16538 Hz, S 22050 Hz) in order
of value, plan_quality keeps every step that still fits a map's per-BSP resident budget and skips the rest, tools/assets/sfx_areas.py records the
outcome in assets_build/<map>/sfx/sfx_quality.json and convert_audio.py reads it back.

Pure functions only (tests/test_sfx_quality.py); no ffmpeg, no map."""
import hashlib
import json
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
TIERS_FILE = HERE / "sfx_tiers.json"
CAPS_FILE = HERE / "sfx_caps.json"   # per-sound rate caps (#111), not part of the tier digest
LOOP_COUNTER = 65534   # the AICA loop / sample counter is 16 bit: a longer clip is unplayable (tools/assets/sfx_areas.py entry_flags)
SLACK = 16             # samples: ffmpeg's resampler rounds the output length, keep clear of the counter
QUALITY_FILE = "sfx_quality.json"
MODES = ("record", "max", "off")


def load_tiers(path=None):
    """The tier table with its digest (sha256 of the file's bytes), so a record made for another table is recognised."""
    path = Path(path) if path else TIERS_FILE
    raw = path.read_bytes()
    table = json.loads(raw)
    table["digest"] = hashlib.sha256(raw).hexdigest()[:16]
    for cls, tier in table["steps"]:
        if tier not in table["rates"] or cls not in table["class_names"].values():
            raise ValueError(f"sfx tier step {cls!r} -> {tier!r}: unknown class or tier")
    return table


def cap_key(sound_class, source_rate, source_samples):
    """The class-rates key of a per-sound cap (sfx_caps.json): one permutation by its sound class, source rate and source samples."""
    return f"cap {int(sound_class)} {int(source_rate)} {int(source_samples)}"


def load_caps(map_name, path=None):
    """{cap_key: Hz} of the sfx_caps.json rows that name map_name (none: {})."""
    path = Path(path) if path else CAPS_FILE
    if not path.exists():
        return {}
    rows = json.loads(path.read_text(encoding="utf-8")).get("caps", [])
    return {cap_key(r["cls"], r["src_rate"], r["src_samples"]): int(r["rate"]) for r in rows if map_name in r.get("maps", ())}


def class_name(tiers, sound_class):
    return tiers["class_names"].get(str(sound_class), "")


def step_rates(tiers, steps=None):
    """{class name: Hz} after applying `steps` (default: all of them) in order; a later step for a class replaces an earlier one."""
    rates = {}
    for cls, tier in tiers["steps"] if steps is None else steps:
        rates[cls] = tiers["rates"][tier]
    return rates


def fit_rate(source_rate, source_samples, wanted, floor):
    """The rate for a clip: `wanted` (already capped by the source rate), lowered until the clip is within the AICA counter, never below `floor`
    (the rate the clip had before tiers: a clip that was playable stays playable, one that was too long stays as it was)."""
    if source_samples * wanted / source_rate + SLACK <= LOOP_COUNTER:
        return wanted
    fitting = int((LOOP_COUNTER - SLACK) * source_rate / source_samples)
    return max(floor, min(wanted, fitting))


def clip_rate(tiers, sound_class, source_rate, source_samples, channels, class_rates, base_rate=None):
    """Sample rate of one sfx permutation given {class name: Hz} (step_rates / a map's record).
    base_rate: the B rate (the old --sfx-rate, 11025). A clip with two channels stays at the base rate (the engine cannot play it anyway)."""
    base = tiers["rates"]["B"] if base_rate is None else base_rate
    floor = min(source_rate, base)
    wanted = class_rates.get(class_name(tiers, sound_class))
    cap = class_rates.get(cap_key(sound_class, source_rate, source_samples))   # a per-sound cap the map's record carries (load_caps)
    if channels > 1 or not wanted:
        return min(floor, cap) if cap else floor
    rate = fit_rate(source_rate, source_samples, max(min(source_rate, wanted), floor), floor)
    return min(rate, cap) if cap else rate


def ogg_samples(raw):
    """Exact sample count per channel from the final OggS page's 64-bit granule position (Halo PC Ogg Vorbis).
    Falls back to len(raw) * 2 when no valid OggS granule is found."""
    pos = raw.rfind(b"OggS")
    while pos >= 0:
        if pos + 14 <= len(raw):
            granule = struct.unpack_from("<q", raw, pos + 6)[0]
            if granule > 0:
                return granule
        pos = raw.rfind(b"OggS", 0, pos)
    return max(1, len(raw) * 2)


def source_samples(raw, compression, channels):
    """Samples per channel of a source permutation: Xbox IMA ADPCM (compression 1) is 64 samples per 36 byte block per channel, 16 bit PCM (0) 2 bytes."""
    if compression == 1:
        return len(raw) // (36 * channels) * 64
    if compression == 3:  # Ogg Vorbis (Halo PC retail): exact granule position from final OggS page
        return ogg_samples(raw)
    return len(raw) // (2 * channels)


# Halo CE Retail PC MP maps (tools/assets/pc_map.PC_MP_MAPS): upgrade hero gunfire, explosions, damage and UI
# cues to S (22050 Hz) / A (16538 Hz) before secondary reload/impact/footstep classes so the heavier PC map
# weapon, vehicle and ambient roster keeps full hero fidelity with zero AICA budget skips.
PC_HERO_STEPS = (
    ("weapon fire", "A"),
    ("weapon fire", "S"),
    ("projectile detonation", "A"),
    ("projectile detonation", "S"),
    ("first person damage", "A"),
    ("first person damage", "S"),
    ("game event", "A"),
    ("game event", "S"),
    ("weapon overheat", "A"),
    ("weapon charge", "A"),
    ("weapon ready", "A"),
    ("weapon empty", "A"),
    ("weapon idle", "A"),
    ("device door", "A"),
    ("device door", "S"),
    ("unit footsteps", "A"),
    ("weapon reload", "A"),
    ("projectile impact", "A"),
    ("particle impacts", "A"),
    ("slow particle impacts", "A"),
    ("object impacts", "A"),
    ("unit footsteps", "S"),
)


def pc_steps(tiers):
    """Hero-first step order for Halo PC MP maps, preserving the exact step set of tiers['steps']."""
    valid = {tuple(s) for s in tiers["steps"]}
    ordered = [list(s) for s in PC_HERO_STEPS if s in valid]
    seen = {tuple(s) for s in ordered}
    for s in tiers["steps"]:
        if tuple(s) not in seen:
            ordered.append(list(s))
    return ordered


def read_record(sfx_dir, tiers):
    """The map's sfx_quality.json when it was made for this tier table, else None."""
    path = Path(sfx_dir) / QUALITY_FILE
    if not path.exists():
        return None
    try:
        record = json.loads(path.read_text(encoding="utf-8"))
    except ValueError:
        return None
    return record if record.get("tiers_digest") == tiers["digest"] else None


def start_rates(tiers, sfx_dir, mode="record"):
    """The class rates convert_audio uses. record: the map's sfx_quality.json, else every step; max: every step; off: none (the flat old rate)."""
    if mode not in MODES:
        raise ValueError(f"sfx quality mode {mode!r}: one of {MODES}")
    if mode == "off":
        return {}
    record = read_record(sfx_dir, tiers) if mode == "record" and sfx_dir else None
    return dict(record["class_rates"]) if record else step_rates(tiers)


def plan_quality(tiers, total_for, line, steps=None):
    """Greedy upgrade plan. total_for({class name: Hz}[, tier]) -> {area: resident bytes}; line: the most any area may hold (budget - margin).
    A total_for that takes the step's tier (R1, docs/archive/audio/AUDIO_TIERS.md) measures A steps on the floor and S steps on the floor plus the
    yielding tiers: S yields to variety, ambient details and chatter. A by-tier total_for is also asked for tier "floor": whether the map is over at the flat rates
    (the A measure may hold yielding blocks that never fail a build, #53).
    Takes the steps in order, keeps a step when every area still fits, skips it otherwise (a later, cheaper step may still fit).
    -> dict(rates, applied, skipped, worst, flat_worst, over); each step row: {class, tier, rate, cost_bytes (growth of the worst area), worst_bytes};
    over: even the flat rates exceed the line."""
    import inspect
    by_tier = len(inspect.signature(total_for).parameters) > 1
    measure = (lambda r, tier: total_for(r, tier)) if by_tier else (lambda r, tier: total_for(r))
    rates = {}
    worst = flat = max(measure(rates, "A").values(), default=0)
    floor_flat = max(measure(rates, "floor").values(), default=0) if by_tier else flat
    out = dict(rates=rates, applied=[], skipped=[], flat_worst=flat, over=floor_flat > line)
    if out["over"]:
        out["worst"] = flat
        return out
    for cls, tier in (tiers["steps"] if steps is None else steps):
        trial = dict(rates)
        trial[cls] = tiers["rates"][tier]
        now = max(measure(trial, tier).values(), default=0)
        before = worst if not by_tier or tier != "S" else max(measure(rates, tier).values(), default=0)   # the growth on the step's own measure
        row = dict(**{"class": cls}, tier=tier, rate=trial[cls], cost_bytes=now - before, worst_bytes=now)
        if now <= line:
            rates = trial
            worst = now if not by_tier or tier != "S" else max(measure(rates, "A").values(), default=0)   # worst: the floor's
            out["applied"].append(row)
        else:
            out["skipped"].append(row)
    out.update(rates=rates, worst=worst)
    return out
