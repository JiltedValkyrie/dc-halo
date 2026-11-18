"""#206 (her b6 PARITYTEST log: the announcer line cut by the KOS one-shot round robin): the spoken MULTIPLAYER lines own one AICA channel. Source pins, not a boot proof."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SFX = (ROOT / "src" / "sfx.c").read_text(encoding="utf-8")
SFXH = (ROOT / "src" / "sfx.h").read_text(encoding="utf-8")
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")


def body(text, head):
    fn = text[text.index(head):]
    return fn[:fn.index("\n}")]


class AnnouncerChannel(unittest.TestCase):
    def test_voice_takes_an_owned_channel_once(self):
        b = body(SFX, "int sfx_play_voice(uint32_t tag_index, int volume, int pan) {")
        self.assertIn("if (voice_chan < 0) voice_chan = hw_chn_alloc();", b)
        self.assertIn("if (voice_chan < 0) {   /* no channel left to own: the round robin, as before (a serial row once: the line can be cut) */", b)   # no channel to own: the round robin, as before
        self.assertIn("play_on = voice_chan;", b)
        self.assertIn("play_on = -1;", b)

    def test_play_goes_to_the_owned_channel(self):
        self.assertIn("const int chan = play_on >= 0 ? hw_play_on(play_on, slots[id].handle, volume, pan) : hw_play(slots[id].handle, volume, pan);", SFX)
        self.assertIn("d.chn = chan; d.idx = h; d.vol = vol; d.pan = pan;", body(SFX, "static int hw_play_on("))

    def test_channel_given_back(self):
        for head in ("void sfx_silence(void) {", "void sfx_shutdown(void) {"):
            self.assertIn("voice_release();", body(SFX, head), head)
        rel = body(SFX, "static void voice_release(void) {")
        self.assertIn("hw_chn_free(voice_chan);", rel)
        self.assertIn("voice_chan = -1;", rel)

    def test_mp_only(self):
        for needle in ("static int voice_chan = -1, play_on = -1;", "int sfx_play_voice(uint32_t tag_index, int volume, int pan) {", "taken += voice_chan >= 0;"):
            at = SFX.index(needle)
            self.assertEqual(SFX.rfind("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER", 0, at), SFX.rfind("#if", 0, at), needle)
        at = SFXH.index("int sfx_play_voice(")
        self.assertEqual(SFXH.rfind("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER", 0, at), SFXH.rfind("#if", 0, at))

    def test_only_spoken_lines_use_it(self):
        self.assertIn("#define MP_SOUND_SPOKEN(s) ((s) != MP_SOUND_TELEPORTER_ACTIVATE && (s) != MP_SOUND_COUNTDOWN_FOR_RESPAWN && (s) != MP_SOUND_PLAYER_RESPAWN && (s) != MP_SOUND_TING)", LEVEL)
        start = body(LEVEL, "static void mp_level_sound_start(mp_run_t *r, int sound) {")
        self.assertEqual(len(re.findall(r"MP_SOUND_SPOKEN\(sound\) \? sfx_play_voice\(t, 255, 128\) : sfx_play\(t, 255, 128\)", start)), 2)   # release and SERIAL_VERBOSE
        self.assertIn("if (MP_SOUND_SPOKEN(sound)) sfx_watch_channel(", start)

    def test_the_channel_is_reserved_at_match_start_427(self):   # her b5 play: the first line could find every channel used by the loops and fall back to the cut-able round robin
        self.assertIn("void sfx_voice_reserve(void) {", SFX)
        self.assertIn("SFX #427: no channel for the announcer", SFX)
        at = SFXH.index("void sfx_voice_reserve(")
        self.assertEqual(SFXH.rfind("#if defined(DCE_MULTIPLAYER) && DCE_MULTIPLAYER", 0, at), SFXH.rfind("#if", 0, at))
        sounds = LEVEL[:LEVEL.index("static const int resident[] = { MP_SOUND_COUNTDOWN_FOR_RESPAWN")]
        self.assertTrue(sounds.rstrip().endswith("sfx_voice_reserve();   /* #427: the announcer's channel first (before the vehicle loops / one-shots can use every channel) */") or "sfx_voice_reserve();" in sounds[-400:])


if __name__ == "__main__":
    unittest.main()
