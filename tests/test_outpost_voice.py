"""OUTPOST voices (docs/archive/outpost/OUTPOST.md section 2, O5a / O5b / O5c): tools/assets/h2snd.py (the Halo 2 banks as AICA clips, the DCOV table), src/outpost_voice.c (the budget guard and
the speech rules, tests/outpost_voice_test.c) and the level.c wiring pinned as source text. The real-disc checks skip when the Halo 2 maps, FFmpeg or KOS_BASE are missing.
Run: python -m unittest tests.test_outpost_voice"""
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
import h2snd  # noqa: E402


def source(rel):
    return (ROOT / rel).read_text(encoding="utf-8").replace("\r\n", "\n")


OVER_70000 = {'marine_cross': 81632, 'marine_sassy': 80672, 'marine_tough': 75392, 'sgt_cautious': 79712, 'sgt_gruff': 76000}   # voices over the 70,000 B bank cap on the Rev 2 disc

class Table(unittest.TestCase):
    header = source("src/outpost_voice.h")

    def test_events_follow_the_header_enum(self):
        enum = re.search(r"enum \{ (OV_HURT.*?OV_ALLYDOWN), OV_EVENTS \};", self.header).group(1)
        names = [n.strip().lower()[3:] for n in enum.split(",")]
        self.assertEqual(names, [e[0] for e in h2snd.EVENTS])
        self.assertEqual(h2snd.EVENT_COUNT, 11)

    def test_voices_follow_the_header(self):
        male = [b for b in h2snd.BANKS if b[2] == 0]
        female = [b for b in h2snd.BANKS if b[2] == 1]
        self.assertEqual([b[2] for b in h2snd.BANKS], [0] * 6 + [1] * 2)   # male 0..5, female 6..7: OV_MALE_FIRST / OV_FEMALE_FIRST
        self.assertEqual((len(male), len(female)), (6, 2))
        self.assertIn("OV_MALE_FIRST = 0, OV_MALE_COUNT = 6, OV_FEMALE_FIRST = 6, OV_FEMALE_COUNT = 2, OV_VOICES = 8", self.header)
        self.assertEqual([b[0] for b in female], ["marine_tough", "marine_sassy"])
        self.assertEqual({b[0] for b in male}, {"marine_perez", "marine_aussie", "marine_timid", "marine_cross", "sgt_gruff", "sgt_cautious"})

    def test_never_a_named_character(self):
        banks = {b[0] for b in h2snd.BANKS}
        for named in h2snd.NAMED:
            self.assertNotIn(named, banks)
        self.assertEqual(set(h2snd.NAMED), {"miranda", "cortana", "masterchief", "sgt_johnson", "specops_com"})
        for _, paths, _, _ in h2snd.EVENTS:   # only the combat banks' own leaf groups
            for p in paths:
                self.assertRegex(p, r"^\d\d_[a-z]+\\[a-z_]+$")

    def test_events_have_no_jump_or_reload_and_no_orders(self):
        groups = {p.split("\\")[0] for _, paths, _, _ in h2snd.EVENTS for p in paths}
        self.assertTrue(groups <= {"01_alert", "02_danger", "07_exclaim", "12_respond", "14_vehicle", "16_taunt", "20_cry", "21_yelp"})
        for orders in ("09_order", "10_command", "11_group"):
            self.assertNotIn(orders, groups)

    def test_trimmed_form_is_the_four_groups_of_least_loss(self):
        trimmed = [e[0] for e in h2snd.EVENTS if e[3]]
        self.assertEqual(trimmed, ["hurt", "death", "surprise", "sighted"])   # pain, death, yelp, alert: docs/archive/outpost/OUTPOST.md 2.3 order of loss
        self.assertTrue(all(e[3] <= e[2] for e in h2snd.EVENTS))

    def test_block_names_and_tags(self):
        names, tags = set(), set()
        for vi, (bank, _, _) in enumerate(h2snd.BANKS):
            for form in (h2snd.FULL, h2snd.TRIMMED):
                n = h2snd.block_name(bank, form)
                self.assertRegex(n, r"^[a-z0-9_]{1,15}$")   # sfx_areas.BLOCK_NAME
                self.assertNotIn(n, names)
                names.add(n)
                for ev in range(h2snd.EVENT_COUNT):
                    t = h2snd.event_tag(vi, form, ev)
                    self.assertNotIn(t, tags)
                    tags.add(t)
                    self.assertGreater(t, 0x40000000)   # far above any real snd! tag index
        self.assertEqual(len(names), 16)

    def test_dcov_roundtrip_and_sizes(self):
        voices = [dict(name="marine_perez", gender=0, forms=[dict(block="ov_perez_f", bytes=40000, tags=list(range(1, 12))), dict(block="ov_perez_t", bytes=8000, tags=[5, 6, 7, 8] + [0] * 7)]),
                  dict(name="marine_tough", gender=1, forms=[dict(block="ov_tough_f", bytes=1, tags=[9] * 11), dict(block="", bytes=0, tags=[0] * 11)])]
        data = h2snd.pack_dcov(voices, 8000)
        self.assertEqual(len(data), 20 + 2 * h2snd.VOICE_BYTES)
        self.assertEqual(h2snd.VOICE_BYTES, 148)
        back = h2snd.read_dcov(data)
        self.assertEqual(back["rate"], 8000)
        self.assertEqual(back["voices"], voices)
        with self.assertRaises(ValueError):
            h2snd.read_dcov(data[:-1])
        with self.assertRaises(ValueError):
            h2snd.read_dcov(b"XXXX" + data[4:])
        c = source("src/outpost_voice.c")   # the C reader's constants are the writer's
        self.assertIn("#define HEADER_BYTES 20u", c)
        self.assertIn("#define FORM_BYTES (16u + 4u + 4u * OV_EVENTS)", c)
        self.assertIn("#define VOICE_BYTES (16u + 4u + OV_FORMS * FORM_BYTES)", c)
        self.assertEqual(h2snd.FORMS, 2)


class Choice(unittest.TestCase):
    def rows(self, spec):
        return [(leaf, label, secs, size) for leaf, label, secs, size in spec]

    def test_shortest_first_one_per_leaf(self):
        rows = self.rows([("a", "1", 0.5, 9000), ("a", "2", 0.4, 7000), ("b", "1", 0.9, 16000), ("b", "2", 0.6, 11000), ("c", "1", 0.3, 5000)])
        got = h2snd.choose_clips(rows, 2)
        self.assertEqual([(r[0], r[1]) for r in got], [("a", "2"), ("c", "1")])   # the shortest of each leaf, the two shortest of those
        got = h2snd.choose_clips(rows, 4)
        self.assertEqual({(r[0], r[1]) for r in got}, {("a", "2"), ("b", "2"), ("c", "1"), ("a", "1")})   # a second clip of a leaf only after every leaf gave one

    def test_a_click_is_not_chosen_while_a_longer_clip_exists(self):
        rows = self.rows([("a", "1", 0.05, 900), ("a", "2", 0.4, 7000)])
        self.assertEqual([r[1] for r in h2snd.choose_clips(rows, 1)], ["2"])
        self.assertEqual([r[1] for r in h2snd.choose_clips(self.rows([("a", "1", 0.05, 900)]), 1)], ["1"])   # nothing longer: the click is better than silence

    def test_caps_and_empties(self):
        self.assertEqual(h2snd.choose_clips([], 3), [])
        self.assertEqual(h2snd.choose_clips(self.rows([("a", "1", 0.5, 9000)]), 0), [])
        self.assertEqual(len(h2snd.choose_clips(self.rows([("a", "1", 0.5, 9000)]), 5)), 1)

    def test_deterministic(self):
        rows = self.rows([("a", "1", 0.5, 9000), ("a", "2", 0.5, 9000), ("b", "1", 0.5, 9000)])
        self.assertEqual(h2snd.choose_clips(rows, 2), h2snd.choose_clips(list(rows), 2))
        self.assertEqual([r[0] for r in h2snd.choose_clips(rows, 3)], ["a", "a", "b"])   # equal sizes: the leaf list's order, then the label

    def test_seconds_of_xbox_adpcm(self):
        self.assertAlmostEqual(h2snd.seconds_of(bytes(36 * 500), 32000), 1.0)   # 500 blocks of 64 samples at 32 kHz


def fixture_voices():
    sizes = [(40000, 8000), (30000, 6000), (50000, 9000)]
    names = ["marine_perez", "marine_aussie", "marine_tough"]
    out = []
    for v in range(3):
        out.append(dict(name=names[v], gender=1 if v == 2 else 0, forms=[
            dict(block=f"ov_{names[v][-4:]}_f", bytes=sizes[v][0], tags=[1000 * (v + 1) + e for e in range(11)]),
            dict(block=f"ov_{names[v][-4:]}_t", bytes=sizes[v][1], tags=[1000 * v + 500 + e if e < 4 else 0 for e in range(11)])]))
    return out


class Runtime(unittest.TestCase):
    def test_c_runtime(self):
        compiler = shutil.which(os.environ.get("CC", "gcc"))
        if not compiler:
            self.skipTest("host compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            tmp = Path(tmp)
            good = h2snd.pack_dcov(fixture_voices(), 8000)
            (tmp / "good.bin").write_bytes(good)
            (tmp / "truncated.bin").write_bytes(good[:-5])
            (tmp / "bad.bin").write_bytes(b"XXXX" + good[4:])
            exe = tmp / "outpost_voice_test.exe"
            subprocess.run([compiler, "-std=gnu17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + str(ROOT / "src"), "-I" + str(ROOT / "third_party/sh4zam/include"),
                            str(ROOT / "tests/outpost_voice_test.c"), str(ROOT / "src/outpost_voice.c"), "-o", str(exe)], check=True, cwd=ROOT)
            run = subprocess.run([str(exe), "good.bin", "truncated.bin", "bad.bin"], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("outpost_voice_test: ok", run.stdout)


class Wiring(unittest.TestCase):
    level = source("src/level.c")
    allies = source("src/firefight_allies.h")
    voice = source("src/outpost_voice.h")

    def test_ally_event_values_match(self):
        enum = re.search(r"enum \{ (FFA_E_BOT_DOWN.*?FFA_E_BOT_DEAD) \};", self.allies).group(1)
        ally = [n.strip()[6:] for n in enum.split(",")]
        mine = re.search(r"enum \{ (OV_FFA_BOT_DOWN.*?OV_FFA_BOT_DEAD) \};", self.voice).group(1)
        self.assertEqual([n.strip()[7:] for n in mine.split(",")], ally)   # level.c also _Static_asserts them

    def test_voices_load_last_in_firefight_only(self):
        i = self.level.index("if (firefight_mode && ov_load(map_file(\"sfx/outpost_voice.bin\")) == 0) ov_prepare();")
        vehicle = self.level.index("FIREFIGHT vehicle sound: %s, %lu B of loop and impulse clips (AICA %lu of %lu B resident)")
        foot = self.level.index("footstep_preload_surfaces(mask, FF_FOOT_PERMS)")
        ambient = self.level.index("ambient_init(name, map_file(\"sfx/ambient.bin\")")
        self.assertGreater(i, vehicle)
        self.assertGreater(i, foot)
        self.assertGreater(i, ambient)
        self.assertEqual(self.level.count("ov_load("), 1)
        self.assertEqual(self.level.count("ov_prepare()"), 1)
        self.assertNotIn("ov_set_cast(", self.level)   # the OUTPOST layer (roster, profile) sets the cast: no cast = nothing loads, nothing speaks

    def test_events_are_firefight_only_and_bots_first(self):
        self.assertIn("static void ff_say(unsigned who, unsigned what) {", self.level)
        self.assertIn("if (who == 0) sfx_play(tag, 230, 128);", self.level)
        self.assertIn("else if (who - 1u < FFA_BOTS) world_sound(ff_allies.bot[who - 1u].pos, tag, 220);", self.level)
        self.assertIn("    ff_voice_ally(kind, slot);\n", self.level)
        self.assertIn("    if(firefight_mode) {   /* OUTPOST voices:", self.level)
        self.assertIn("vehicle_player_enter(vi, seat); if (firefight_mode) ff_say(0, OV_VEHICLE); return; }", self.level)   # the player boards: the only trivial call site of the unmapped events
        for line in ("kind==GP_EVENT_ACTOR_HURT) ff_say(", "kind==GP_EVENT_ACTOR_SIGHTED) ff_say(", "kind==GP_EVENT_ACTOR_SCREAM) ff_say(", "kind==GP_EVENT_PLAYER_HURT) ff_say(0,OV_HURT)"):
            self.assertIn(line, self.level)

    def test_build_step_before_sfx_on_the_hosts(self):
        sys.path.insert(0, str(ROOT / "tools"))
        sys.path.insert(0, str(ROOT / "tools" / "assets"))
        import build_map
        for host in build_map.FIREFIGHT_HOSTS:
            table = list(build_map.steps(host))
            self.assertIn("outpost-voices", table, host)
            self.assertLess(table.index("outpost-voices"), table.index("sfx"), host)
        self.assertNotIn("outpost-voices", build_map.steps("a30"))   # the campaign maps that host no FIREFIGHT build nothing
        self.assertEqual(build_map.steps("d40")["outpost-voices"], ["tools/assets/h2snd.py", "--map", "d40"])


class RealDisc(unittest.TestCase):
    """The census and the export on the user's own Halo 2 maps (skipped without them, FFmpeg or KOS_BASE)."""

    def setUp(self):
        if h2snd.missing_maps():
            self.skipTest("Halo 2 maps are not extracted")
        if not shutil.which("ffmpeg") and not os.environ.get("FFMPEG"):
            self.skipTest("FFmpeg missing")
        try:
            h2snd.kos_wav2adpcm()
        except SystemExit:
            self.skipTest("KOS_BASE missing")
        if not Path(h2snd.kos_wav2adpcm()).exists():
            self.skipTest("wav2adpcm is not built")

    def test_every_bank_has_the_four_trimmed_events_and_decodes(self):
        h2map = h2snd.h2map
        opened = {}
        for bank, mapname, _ in h2snd.BANKS:
            mp = opened.setdefault(mapname, h2map.H2Map(h2map.find_map(mapname)))
            have = h2snd.gather(mp, bank)
            for ev in range(4):
                self.assertTrue(have[ev], f"{bank} has no clip for {h2snd.EVENTS[ev][0]}")
            for rows in have.values():
                for _leaf, _label, secs, size, rate, data in rows:
                    self.assertEqual(rate, 32000)
                    self.assertEqual(size % 36, 0)

    def test_export_loads_into_the_sfx_index(self):
        import sfx_areas
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            report = h2snd.export("d40", out, quiet=True)
            self.assertEqual(report["rate"], 8000)
            table = h2snd.read_dcov((out / "sfx" / "outpost_voice.bin").read_bytes())
            self.assertEqual(len(table["voices"]), 8)
            blocks = json.loads((out / "sfx" / "play_blocks_outpost.json").read_text())["blocks"]
            self.assertEqual(len(blocks), 16)
            for b in blocks:
                self.assertEqual(b["bsps"], [])   # no area: the per-BSP residency report never counts them
            play = sfx_areas.PlayGroup()
            sfx_areas.load_play_blocks(out / "sfx" / "play_blocks_outpost.json", out, {}, b"", play)
            self.assertEqual(len(play.blocks), 16)
            # the report: a campaign BSP's play total does not include the voices
            for a in ("x",):
                counted = sum(e["size"] for b in play.blocks if b.get("bsps") is None or a in b["bsps"] for e, _ in play.block_entries(b))
                self.assertEqual(counted, 0)
            over = {}
            for v in table["voices"]:
                full, trimmed = v["forms"]
                self.assertTrue(0 < trimmed["bytes"] < full["bytes"], (v["name"], full["bytes"], trimmed["bytes"]))
                if full["bytes"] >= 70000: over[v["name"]] = full["bytes"]
                self.assertEqual(sum(1 for t in trimmed["tags"] if t), 4)
                for form in (full, trimmed):
                    run = [b for b in play.blocks if b["name"] == form["block"]][0]
                    self.assertEqual(play.block_bytes(run), sum(e["size"] for e in play.entries[run["first"]:run["first"] + run["count"]]))
                    self.assertEqual(form["bytes"], sum(h2snd.aligned(e["size"]) for e in play.entries[run["first"]:run["first"] + run["count"]]))   # the table's bytes are the 32 byte aligned total sfx_preload_block pads to
            self.assertEqual(over, OVER_70000)   # the 70,000 cap: named exceptions only, none may grow
            groups = {"common": dict(entries=[]), "script": dict(entries=[]), "x": dict(entries=[]), "play": play.group()}
            sfx_areas.write_index(out / "idx.bin", groups, {"x": dict(entries=[])}, ["x"], play.blocks)   # contiguous, 32 byte aligned, unique tags
            self.assertTrue((out / "idx.bin").stat().st_size > 0)

    def test_export_without_the_disc_is_silent(self):
        with tempfile.TemporaryDirectory() as tmp:
            out = Path(tmp)
            (out / "sfx").mkdir()
            (out / "sfx" / "outpost_voice.bin").write_bytes(b"old")
            real = h2snd.missing_maps
            try:
                h2snd.missing_maps = lambda: ["single_player_shared.map"]
                self.assertIsNone(h2snd.export("d40", out, quiet=True))
            finally:
                h2snd.missing_maps = real
            self.assertFalse((out / "sfx" / "outpost_voice.bin").exists())   # a stale table is removed: the characters are silent


if __name__ == "__main__":
    unittest.main()
