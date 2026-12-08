import importlib.util
import os
from pathlib import Path
import shutil
import struct
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
spec = importlib.util.spec_from_file_location("build_dialogue", ROOT / "tools/assets/build_dialogue.py")
module = importlib.util.module_from_spec(spec)
spec.loader.exec_module(module)


# OpenCE snd! mouth data of the fixture's permutations (30 Hz bytes); tag 13 and the rest have none (tests/dialogue_test.c reads tag 12's)
MOUTHS = {(12, "0"): bytes([0, 204])}


def fixture():
    entries = [dict(tag=tag, perm="0", offset=i * 416, size=400, samples=800, rate=8000,
                    channels=1, gain=1, pak="dialog", **({"priority": 4} if tag == 13 else {})) for i, tag in enumerate((12, 13, 14))]   # tag 13: a sound class of priority 4
    entries.append(dict(tag=15, perm="0", offset=1248, size=400, samples=400, rate=8000,
                        channels=2, gain=1, pak="dialog", dialogue_class=True, priority=6))   # a scripted dialogue class sound: pak bit 7, it ducks the others; class priority 6
    return dict(entries=entries, loops=[dict(tag=20, name="levels\\a10\\music\\a10_01",
                tracks=[dict(start=12, loop=13, stop=14, gain=1)]),
                dict(tag=21, name="levels/a10/music/alt", tracks=[dict(start=None, loop=12, stop=None, gain=1, alt_loop=13, alt_stop=14)]),
                # lsnd flag bit 1 "not a loop": the loop sound plays once (a10_cryoexit_foley has no start, the combat stingers may)
                dict(tag=22, name="once/with_start", flags=2, tracks=[dict(start=12, loop=13, stop=None, gain=1)]),
                dict(tag=23, name="once/no_start", flags=2, tracks=[dict(start=None, loop=14, stop=None, gain=1)])])


class DialogueTests(unittest.TestCase):
    def test_a_minus_one_poll_right_after_key_on_is_retried_not_a_stop(self):
        """F93 (b11: voices 1808 / 1816 / 1837 'stopped early at 0-1 ms'): the AICA position is stale until the ARM keys the stream on; one poll a frame, a -1 inside the grace retries, after it the stream stops as before."""
        src = (ROOT / "src" / "dialogue.c").read_text(encoding="utf-8")
        self.assertIn("#define KEYON_GRACE_MS 250u", src)
        grace = src.index("(c->polled = poll_stream(c)) < 0 && now - c->start < KEYON_GRACE_MS")
        stop = src.index("} else if (c->failed || c->polled < 0) {")
        self.assertLess(grace, stop)
        self.assertEqual(src[src.index("void dialogue_poll(void)"):].count("poll_stream(c)"), 1)   # one poll a frame

    def test_index_carries_source_skip_fraction(self):
        data = fixture()
        data["entries"][0]["skip"] = 0.5
        blob = module.build_index(data, dict(dialog=1648), MOUTHS)
        self.assertEqual(struct.unpack_from("<I", blob, 4)[0], 4)   # v4: alternate loops follow the loop table, the mouth curves the alternates
        self.assertEqual(module.ENTRY.unpack_from(blob, 24)[8], 32768)
        data["entries"][0]["skip"] = float("nan")
        with self.assertRaisesRegex(ValueError, "skip"):
            module.build_index(data, dict(dialog=1648), MOUTHS)

    def test_entry_gain_is_the_permutation_gain_times_the_snd_gain_modifier(self):
        """OpenCE sound_manager.c update_channel_for_impulse_sound :2359: properties.gain = permutation gain x definition gain_modifier x scale gain. The dialogue snd!s of the
        maps carry 0.85 and the cutscene foley loops 0.5; the index entry holds the product (dialogue.c multiplies the loop track's gain on top)."""
        data = fixture()
        data["entries"][0]["gain"] = 0.8
        first_tag = data["entries"][0]["tag"]
        plain = module.build_index(data, dict(dialog=1648), MOUTHS)
        scaled = module.build_index(data, dict(dialog=1648), MOUTHS, {first_tag: 0.5})
        rows = lambda blob: {r[0]: r for r in (module.ENTRY.unpack_from(blob, 24 + 32 * i) for i in range(struct.unpack_from("<I", blob, 8)[0]))}   # noqa: E731
        before, after = rows(plain)[first_tag][7], rows(scaled)[first_tag][7]
        self.assertEqual((before, after), (round(0.8 * 256), round(0.4 * 256)))
        for tag, row in rows(scaled).items():
            if tag != first_tag:
                self.assertEqual(row[7], rows(plain)[tag][7])                      # the other sounds keep their modifier 1

    def test_the_modifiers_come_from_the_snd_tags_and_must_not_exceed_one(self):
        import sys
        import types
        from unittest import mock
        node = lambda value: types.SimpleNamespace(cls="snd!", node={"random gain modifier": value})   # noqa: E731
        manifest = dict(map="x", entries=[dict(tag=0, pak="dialog"), dict(tag=1, pak="cutscene"), dict(tag=2, pak="sfx")])
        with mock.patch.dict(sys.modules, {"halotags": types.SimpleNamespace(load_map=lambda name: types.SimpleNamespace(tags=[node(0.85), node((0.5, 0.5)), node(9.0)]))}):
            self.assertEqual(module.source_gain_modifiers(manifest), {0: 0.85, 1: 0.5})   # a range reads its first value; the sfx pak is not an index entry
            manifest["entries"].append(dict(tag=2, pak="music"))
            with self.assertRaisesRegex(ValueError, "outside 0..1"):
                module.source_gain_modifiers(manifest)

    def test_the_sound_class_priority_is_in_pak_bits_4_to_6(self):
        """Piece E (2026-10-22): sound_manager.c sound_preempts_sound ranks by the class priority (sound_classes.c) when the four pooled streams are all busy; the entry's pak
        byte holds it in bits 4-6 beside the pak (0-3) and the dialogue class flag (7)."""
        blob = module.build_index(fixture(), dict(dialog=1648), MOUTHS)
        _, _, entries, _, entry_size, _ = struct.unpack_from("<4s5I", blob)
        paks = {r[0]: r[6] for r in (module.ENTRY.unpack_from(blob, 24 + entry_size * i) for i in range(entries))}
        self.assertEqual({tag: (pak & 15, pak >> 4 & 7, pak >> 7) for tag, pak in paks.items()}, {12: (1, 0, 0), 13: (1, 4, 0), 14: (1, 0, 0), 15: (1, 6, 1)})
        self.assertEqual(module.CLASS_PRIORITY["scripted dialog player"], 6)
        self.assertEqual((module.CLASS_PRIORITY["music"], module.CLASS_PRIORITY["ambient machinery"], module.CLASS_PRIORITY["scripted effect"]), (2, 1, 3))
        import sys
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import vehicle_audio   # the vehicle and machine sounds' table of the same sound_classes.c: no class may differ
        for name, priority in vehicle_audio.SOUND_CLASS_PRIORITY.items():
            self.assertEqual(module.CLASS_PRIORITY[name], priority, name)

    def test_the_priorities_come_from_the_snd_tags(self):
        import sys
        import types
        from unittest import mock
        node = lambda name: types.SimpleNamespace(cls="snd!", node={"sound class": name})   # noqa: E731
        manifest = dict(map="x", entries=[dict(tag=0, pak="dialog"), dict(tag=1, pak="cutscene"), dict(tag=2, pak="sfx")])
        with mock.patch.dict(sys.modules, {"halotags": types.SimpleNamespace(load_map=lambda name: types.SimpleNamespace(tags=[node("scripted_dialog_player"), node("ambient_machinery"), node("music")]))}):
            self.assertEqual(module.source_sound_priorities(manifest), {0: 6, 1: 1})
            manifest["entries"].append(dict(tag=2, pak="music"))
            self.assertEqual(module.source_sound_priorities(manifest)[2], 2)
        with mock.patch.dict(sys.modules, {"halotags": types.SimpleNamespace(load_map=lambda name: types.SimpleNamespace(tags=[node("scripted_nonsense")]))}):
            with self.assertRaisesRegex(ValueError, "no priority"):
                module.source_sound_priorities(dict(map="x", entries=[dict(tag=0, pak="dialog")]))

    def test_not_a_loop_flag_reaches_the_loop_record(self):
        blob = module.build_index(fixture(), dict(dialog=1648), MOUTHS)
        _, _, entries, loops, entry_size, _ = struct.unpack_from("<4s5I", blob)
        rows = {r[0]: r for r in (module.LOOP.unpack_from(blob, 24 + entry_size * entries + 24 * i) for i in range(loops))}
        self.assertEqual([rows[t][5] for t in (20, 21, 22, 23)], [0, 0, 1, 1])   # reserved = once

    def test_mouth_curves_follow_the_alternates_and_each_entry_points_at_its_own(self):
        blob = module.build_index(fixture(), dict(dialog=1648), MOUTHS)
        _, _, entries, loops, entry_size, loop_size = struct.unpack_from("<4s5I", blob)
        self.assertEqual((entry_size, loop_size), (32, 24))
        tail = 24 + entry_size * entries + loop_size * loops + 8 * loops
        self.assertEqual(blob[tail:], bytes([0, 204]))
        rows = {r[0]: r for r in (module.ENTRY.unpack_from(blob, 24 + entry_size * i) for i in range(entries))}
        self.assertEqual((rows[12][9], rows[12][10]), (0, 2))
        self.assertEqual(rows[13][10], 0)   # no curve: no mouth movement

    def test_curves_are_bounded_and_missing_ones_are_empty(self):
        with self.assertRaisesRegex(ValueError, "mouth"):
            module.build_index(fixture(), dict(dialog=1648), {(12, "0"): bytes(8193)})
        blob = module.build_index(fixture(), dict(dialog=1648), {})
        _, _, entries, loops, entry_size, loop_size = struct.unpack_from("<4s5I", blob)
        self.assertEqual(len(blob), 24 + entry_size * entries + loop_size * loops + 8 * loops)

    def test_generator_rejects_bad_ranges_and_missing_loop(self):
        data = fixture()
        with self.assertRaisesRegex(ValueError, "range"):
            module.build_index(data, dict(dialog=400), MOUTHS)
        data["loops"][0]["tracks"][0]["stop"] = 99
        with self.assertRaisesRegex(ValueError, "missing"):
            module.build_index(data, dict(dialog=1648), MOUTHS)

    def test_actual_runtime_lifecycle(self):
        gcc = shutil.which(os.environ.get("CC", "gcc"))
        if not gcc:
            self.skipTest("host gcc unavailable")
        (ROOT / "build").mkdir(exist_ok=True)   # a fresh clone has no build/ (gitignored); the scratch stays off C:
        with tempfile.TemporaryDirectory(dir=ROOT / "build") as tmp:
            tmp = Path(tmp)
            (tmp / "dialogue_index.bin").write_bytes(module.build_index(fixture(), dict(dialog=1648), MOUTHS))
            (tmp / "dialog.bin").write_bytes(b"\x12" * 1248 + b"\xa0\xc0" * 200)
            exe = tmp / "dialogue_test.exe"
            for readahead in ("1", "0"):   # the sector-staged reads (default) and the plain fread of each refill (the kill switch, -DDIALOGUE_READAHEAD=0)
                (tmp / "dialogue_index.bin").write_bytes(module.build_index(fixture(), dict(dialog=1648), MOUTHS))   # the test corrupts its index at the end: a fresh one each run
                subprocess.run([gcc, "-std=gnu17", "-Wall", "-Wextra", "-Werror", f"-DDIALOGUE_READAHEAD={readahead}", "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                                str(ROOT / "tests/dialogue_test.c"), str(ROOT / "src/map.c"), str(ROOT / "src/spatial.c"),
                                str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/source/sw/shz_xmtrx_sw.c"), "-lm", "-o", str(exe)], check=True)   # spatial.c: SH4ZAM
                subprocess.run([str(exe), str(tmp)], check=True)


if __name__ == "__main__":
    unittest.main()
