"""Music fades (OpenCE sound_manager.c ~2700-2790): the lsnd's fade in / out duration packed into loop_t.reserved (half seconds, bits 10-15 / 4-9), ramped by src/dialogue.c."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import build_dialogue as bd  # noqa: E402

DIALOGUE = (ROOT / "src" / "dialogue.c").read_text(encoding="utf-8", errors="replace")


class MusicFades(unittest.TestCase):
    def test_fade_bits(self):
        self.assertEqual(0, bd.fade_bits(0.0, 0.0))
        self.assertEqual(16 << 4, bd.fade_bits(0.0, 8.0))              # a10_01: fade out 8 s
        self.assertEqual((4 << 10) | (4 << 4), bd.fade_bits(2.0, 2.0))
        self.assertEqual((63 << 10) | (63 << 4), bd.fade_bits(99.0, 99.0))   # clamped to 31.5 s

    def test_the_manifest_fades_win_over_the_source(self):
        self.assertEqual((1.5, 3.0), bd.lsnd_fades({"map": "none"}, {"tag": 1}, {"fade_in": 1.5, "fade_out": 3.0}))

    def test_a10_gameplay_music_fades_out(self):
        path = ROOT / "assets_build/audio/dialogue_index.bin"
        if not path.exists(): self.skipTest("dialogue index not built")
        d = path.read_bytes()
        magic, ver, ne, nl, es, ls = struct.unpack_from("<4s5I", d)
        off = 24 + ne * es
        fades = []
        for i in range(nl):
            tag, start, loop, stop, gain, res, flags = struct.unpack_from("<IIIIHHI", d, off + i * ls)
            if res >> 4: fades.append(((res >> 10) & 63, (res >> 4) & 63))
        self.assertIn((0, 16), fades)

    def test_the_runtime_ramps_and_delays_the_stop(self):
        self.assertIn("#define LOOP_FADE_MASK 0xFFF0u", DIALOGUE)
        self.assertIn("static void music_stop_slot_now(unsigned k) {", DIALOGUE)
        self.assertIn("if (c->mstopping) { music_stop_slot_now(k); continue; }", DIALOGUE)
        self.assertIn("loop_fade_out(old) > 0.0f", DIALOGUE)
        self.assertIn("channels[k].mfade_rate = 1.0f / loop_fade_in(selected);", DIALOGUE)


class StopsMusic(unittest.TestCase):
    def test_the_flag_reaches_the_runtime(self):   # game_sound.c:758-794
        self.assertIn("#define LOOP_STOPS_MUSIC 8u", DIALOGUE)
        self.assertIn("if (selected && (selected->reserved & LOOP_STOPS_MUSIC))", DIALOGUE)
        src = (ROOT / "tools" / "assets" / "build_dialogue.py").read_text(encoding="utf-8")
        self.assertIn("(8 if int(sound.get(\"flags\", 0)) & 4 else 0)", src)


if __name__ == "__main__":
    unittest.main()
