#!/usr/bin/env python3
"""MULTIPLAYER audio step (F15.a announcer): convert_audio.py with the match announcer's clips in the sfx pak, mono.

OpenCE game/game_engine_multiplayer_sounds.c plays matg multiplayer_information[0].sounds (44 rows). 41 of them are CE's announcer, tags under
sound\\dialog\\multiplayer1\\ (sound class `scripted effect`, 22050 Hz STEREO on the Xbox maps). convert_audio.category() sends every sound\\dialog\\ tag to the
dialog pak, which the MP maps do not convert (--categories sfx,aivox: dialog.bin is 0 bytes), so no announcer line was ever baked, and the engine cannot play a
stereo clip (sfx_areas.py entry_flags: channels > 1 is SFX_ENTRY_UNPLAYABLE). This wrapper, for MP maps only (build_map.py steps()):
  - category(): sound\\dialog\\multiplayer1\\* -> "sfx" (so sfx_areas.py reaches them from the matg like hill_move and countdown_timer);
  - pak_channels(): those clips and sound\\sfx\\ui\\teleporter_activate (also stereo) are encoded MONO (ffmpeg L+R downmix, convert_one's out_channels), 11025 Hz
    (clip_rate: no tier for `scripted effect`, a clip with two source channels keeps the base rate).
convert_audio.py stays untouched (a gallery / campaign input); every other sound keeps its pak and channels. Same pattern as mp_bitmaps.py / mp_cc.py."""
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
sys.path.insert(0, str(ROOT / "tools" / "audio"))
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import convert_audio as ca  # noqa: E402

ANNOUNCER_DIR = "sound\\dialog\\multiplayer1\\"
MONO_EXTRA = ("sound\\sfx\\ui\\teleporter_activate",)   # matg row 27, a stereo game event clip


def is_announcer(name):
    return name.lower().startswith(ANNOUNCER_DIR)


def wants_mono(name):
    n = name.lower()
    return is_announcer(n) or n in MONO_EXTRA


def true_samples(counted, compression):
    """sfx_quality.source_samples counts an Xbox IMA block (compression 1) as 64 samples; ffmpeg decodes 65. hill_move (66240 counted, 67275 decoded) was fitted to 21809 Hz,
    came out at 66540 samples, over the AICA counter, and sfx_areas.py refused it. MP bake only: sfx_quality.py is a campaign bake input."""
    return counted * 65 // 64 if compression == 1 else counted


def patch_audio(mod):
    """Apply to convert_audio (or a stand-in) and return the undo. category() is called with the sound just before pak_channels() for the same permutation (the job loop of main()), so the pair share `last`."""
    old_category, old_channels = mod.category, mod.pak_channels
    last = [""]

    def category(name, sound_class=None):
        last[0] = name
        return "sfx" if is_announcer(name) else old_category(name, sound_class)

    def pak_channels(pak, source_channels, enc):
        return 1 if pak == "sfx" and wants_mono(last[0]) else old_channels(pak, source_channels, enc)

    mod.category, mod.pak_channels = category, pak_channels
    sfxq = getattr(mod, "sfxq", None)
    old_samples = sfxq.source_samples if sfxq else None
    if sfxq:
        sfxq.source_samples = lambda raw, compression, channels: true_samples(old_samples(raw, compression, channels), compression)

    def undo():
        mod.category, mod.pak_channels = old_category, old_channels
        if sfxq:
            sfxq.source_samples = old_samples
    return undo


def main():
    """convert_audio + the announcer patch, then the skull fanfare (#450: the achievement toast plays in a match too; fanfare_audio.apply, 14,553 B in the sfx pak + a tagindex row by name)."""
    import argparse
    import fanfare_audio
    from halotags import audio_dir
    peek = argparse.ArgumentParser(add_help=False)
    peek.add_argument("--map", default="a10")
    peek.add_argument("--out")
    p, _ = peek.parse_known_args()
    undo = patch_audio(ca)
    try:
        ca.bake_limits.apply()
        ca.main()
    finally:
        undo()
    out = Path(p.out) if p.out else audio_dir(p.map)
    entry = fanfare_audio.apply(out, ROOT / "assets_build" / p.map / "tagindex.bin")
    print(f"fanfare: tag {entry['tag']} {entry['size']} B at sfx.bin +{entry['offset']} ({fanfare_audio.NAME})")


if __name__ == "__main__":
    main()
