"""Disc profile: the size cuts of the bake, and which mode they apply in (AGENTS.md "Disc profiles", docs/BUILD.md "Disc profile").

GDemu and the emulators keep full quality; only PLAY_MODE `gdrom` (two CD-Rs) may cut for disc space. The cuts are named options read from DISC_CUTS
(environment or config/config.local, a comma list). Unset means DEFAULT_ON (map_mono, her 2026-11-01 ruling); an empty value means none.

  map_mono      ALL modes. Map music (the missions' music.bin) is baked mono (L+R downmix, played centred) instead of stereo. Title/menu music,
                the root songs and every other pak are untouched.
  music_rates   gdrom only. The root songs and the menu music that are above 22050 Hz are baked at 22050 Hz (stereo kept). Map music keeps its rate
                (an 11025 Hz map music cut was ruled out 2026-11-01: too dull).
  voice_rates   gdrom only. Dialogue at 16000 Hz and cutscene voice at 33000 Hz at the most.

A cut that is not allowed in the current PLAY_MODE is ignored (never silently applied). `signature()` names what is active ("full" when nothing is);
the audio bake keeps it in audio_manifest.json (key `profile`, only when it is not "full", so a default bake is byte-identical to one made before this
module existed) and the song tools keep it in assets_build/menu/profile_record.json; tools/verify_build_inputs.py refuses an image whose outputs were
baked with another signature. Reducing a rate resamples with soxr when ffmpeg has it (a sinc filter with its own low pass), else swr with a 64 tap filter."""
import json
import os
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
ALL_MODES = ("map_mono",)
GDROM_ONLY = ("music_rates", "voice_rates")
KNOWN = ALL_MODES + GDROM_ONLY
DEFAULT_ON = ("map_mono",)   # her 2026-11-01 ruling: map music is mono in every play mode (title / menu music, the Halo 2 theme and the root songs stay stereo: only convert_audio reads this cut)
PLAY_MODES = ("emulator", "gdemu", "gdrom", "build")   # "build" (launcher: Just build) makes the emulator's single full quality image: play_mode() returns "emulator" for it
SONG_RATE_MAX = 22050     # musicstream.c RATES: 22050 / 32000 / 44100
DIALOGUE_RATE = 16000
CUTSCENE_RATE = 33000
RECORD = "profile_record.json"


def config_value(name, root=ROOT):
    if os.environ.get(name) is not None:
        return os.environ[name]
    path = Path(root) / "config" / "config.local"
    if path.is_file():
        for line in path.read_text(encoding="utf-8", errors="replace").splitlines():
            if "=" in line and not line.lstrip().startswith("#"):
                key, value = line.split("=", 1)
                if key.strip() == name:
                    return value.strip()
    return None


def play_mode(root=ROOT):
    """PLAY_MODE; anything else (unset, a typo) is the emulator, as launcher.py reads it."""
    value = (config_value("PLAY_MODE", root) or "").strip().lower()
    return value if value in PLAY_MODES and value != "build" else "emulator"   # build only = the emulator's image, same cuts, same bake record


def cuts(root=ROOT):
    """The active cuts: frozenset of names. Unknown names are an error; gdrom-only names outside gdrom are dropped."""
    raw = config_value("DISC_CUTS", root)
    names = set(DEFAULT_ON) if raw is None else {n.strip() for n in raw.split(",") if n.strip()}
    unknown = names - set(KNOWN)
    if unknown:
        raise ValueError(f"DISC_CUTS names {', '.join(sorted(unknown))}: known cuts are {', '.join(KNOWN)}")
    if play_mode(root) != "gdrom":
        names -= set(GDROM_ONLY)
    return frozenset(names)


def signature(active=None, root=ROOT):
    active = cuts(root) if active is None else active
    return "+".join(sorted(active)) or "full"


def map_music_mono(active=None):
    return "map_mono" in (cuts() if active is None else active)


def voice_rates(dialog_rate, cutscene_rate, active=None):
    if "voice_rates" in (cuts() if active is None else active):
        return min(dialog_rate, DIALOGUE_RATE), min(cutscene_rate, CUTSCENE_RATE)
    return dialog_rate, cutscene_rate


def song_rate(rate, active=None):
    """The rate a root song / the menu music is baked at (a DCM file; dcmfile.RATES are 22050, 32000, 44100)."""
    return min(rate, SONG_RATE_MAX) if "music_rates" in (cuts() if active is None else active) else rate


def encoding_extra(encoding, active=None):
    """The encoding dict of audio_manifest.json with the active cuts applied. Default (nothing active): the dict itself, unchanged, so the manifest
    is byte-identical. Cuts add the key music_mono and lower dialog_rate / cutscene_rate."""
    active = cuts() if active is None else active
    if not active:
        return encoding
    out = dict(encoding)
    if "map_mono" in active:
        out["music_mono"] = True
    out["dialog_rate"], out["cutscene_rate"] = voice_rates(out["dialog_rate"], out["cutscene_rate"], active)
    if "aivox_rate" in out:
        out["aivox_rate"] = min(out["aivox_rate"], out["dialog_rate"])
    out["profile"] = signature(active)
    return out


def resample_args(out_rate, source_rate, ffmpeg_has_soxr=True, active=None):
    """ffmpeg arguments that put the audio at out_rate: the plain `-ar` unless a cut is active and lowers the rate (a default bake is unchanged), else
    a sinc resampler with its own low pass (soxr, or swr with a 64 tap filter) so the cut aliases nothing."""
    if out_rate >= source_rate or not (cuts() if active is None else active):
        return ["-ar", str(out_rate)]
    if ffmpeg_has_soxr:
        return ["-af", f"aresample=resampler=soxr:precision=28:osr={out_rate}"]
    return ["-af", f"aresample=filter_size=64:cutoff=0.94:osr={out_rate}"]


def ffmpeg_has_soxr(ffmpeg):
    import subprocess
    try:
        out = subprocess.run([str(ffmpeg), "-hide_banner", "-version"], capture_output=True, text=True, timeout=30).stdout
    except (OSError, subprocess.SubprocessError):
        return False
    return "--enable-libsoxr" in out


# ------------------------------------------------------------------------------------------------ records (PC only, never staged)
def record_path(folder):
    return Path(folder) / RECORD


def read_record(folder):
    try:
        return json.loads(record_path(folder).read_text(encoding="utf-8"))
    except (OSError, ValueError):
        return {}


def write_record(folder, key, sig=None):
    """Keep what `key` ("songs") was baked with. Nothing is written for "full" unless a record already exists (a default bake leaves no new file)."""
    sig = signature() if sig is None else sig
    path = record_path(folder)
    if sig == "full" and not path.is_file():
        return False
    rec = read_record(folder)
    rec[key] = sig
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(rec, indent=1, sort_keys=True) + "\n", encoding="utf-8")
    return True


def baked_signature(folder, key):
    """What the outputs under `folder` were baked with; a missing record is "full" (every bake before this module)."""
    return read_record(folder).get(key, "full")
