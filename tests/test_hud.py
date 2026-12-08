"""HUD: host tests of the OpenCE layout walker and aim code against the real a10 tags, and the sprite table exporter."""
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
TAGS = ROOT / "assets_build/a10/tags.pak"
SPRITES = ROOT / "assets_build/a10/hud_sprites.pak"
BITMAPS = ROOT / "assets_build/a10/bitmaps.json"
sys.path.insert(0, str(ROOT / "tools/assets"))


def build_and_run(test, sources, extra=()):
    cc = shutil.which(os.environ.get("CC", "gcc"))
    if not cc:
        raise unittest.SkipTest("host gcc unavailable")
    if not TAGS.exists():
        raise unittest.SkipTest("assets_build/a10/tags.pak missing")
    with tempfile.TemporaryDirectory() as tmp:
        exe = Path(tmp) / "t.exe"
        subprocess.run([cc, "-std=gnu17", "-O2", "-ffast-math", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"),
                        "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / test),
                        *[str(ROOT / "src" / s) for s in sources], "-lm", "-o", str(exe), *extra], check=True)
        run = subprocess.run([str(exe), str(TAGS)], capture_output=True, text=True, cwd=ROOT)
        if run.returncode:
            raise AssertionError(f"{test} exited {run.returncode}:\n{run.stdout}{run.stderr}")
        return run.stdout


class HostTests(unittest.TestCase):
    def test_hud_layout_against_real_tags(self):
        out = build_and_run("hud_test.c", ["hud_layout.c", "hud_sensor.c", "hud_sound.c"])
        self.assertIn("hud_test: ok", out)
        self.assertNotIn("FAIL", out)

    def test_aim_against_real_tags(self):
        self.assertIn("aim_test: ok", build_and_run("aim_test.c", ["aim.c", "gameplay.c", "weapon.c", "collision.c"], extra=["-Dmemalign(a,n)=malloc(n)"]))


class ControlsTests(unittest.TestCase):
    """Control schemes, bindings, chords, tap and hold, menu remap and the settings blob (no tags needed)."""

    def run_c(self, test, sources):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host gcc unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-include", str(ROOT / "tests/host_no_dialogs.h"), "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests" / test),
                            *[str(ROOT / "src" / s) for s in sources], "-o", str(exe)], check=True)
            result = subprocess.run([str(exe)], capture_output=True, text=True, cwd=ROOT, timeout=60)
            self.assertEqual(result.returncode, 0, result.stdout + result.stderr)
            return result.stdout

    def test_controls(self):
        self.assertIn("controls_test: ok", self.run_c("controls_test.c", ["controls.c"]))

    def test_tutorial_ui_input_and_icons(self):
        self.assertIn("controls_ui_test: ok", self.run_c("controls_ui_test.c", []))

    def test_menu_and_remap(self):
        self.run_c("menu_test.c", ["menu.c", "lang.c", "controls.c", "map.c"])

    def test_settings_blob(self):
        self.run_c("settings_test.c", ["settings.c", "menu.c", "lang.c", "controls.c", "map.c"])

    def test_menu_widgets(self):
        self.assertIn("menu_widgets_test: ok", self.run_c("menu_widgets_test.c", ["menu_widgets.c", "lang.c"]))


class HudSoundAssetTests(unittest.TestCase):
    """The five warning-sound tags the HUD plays must be in the sfx build, or the HUD is silent with no error."""
    AREAS = ROOT / "assets_build/a10/sfx/sfx_areas.json"

    def c_tags(self):
        import re
        text = (ROOT / "src/hud_sound.c").read_text()
        m = re.search(r"hud_sound_tags\[HUD_SOUND_COUNT\]\s*=\s*\{([^}]*)\}", text)
        self.assertIsNotNone(m)
        return [int(v) for v in m.group(1).split(",")]

    def test_tags_follow_the_unhi_sounds_block(self):
        # flag bit -> snd! tag of a10's ui\hud\cyborg: charging 1418, damage 1416, low 1420, empty 1422, health low 1424
        self.assertEqual(self.c_tags(), [1418, 1416, 1420, 1422, 1424])

    @unittest.skipUnless(AREAS.exists(), "sfx_areas.json not built")
    def test_tags_are_in_the_common_sfx_group(self):
        groups = json.loads(self.AREAS.read_text())["groups"]
        common = {e["tag"] for e in groups["common"]["entries"]}
        for tag in self.c_tags():
            self.assertIn(tag, common)


class SpriteTableTests(unittest.TestCase):
    def setUp(self):
        if not BITMAPS.exists():
            self.skipTest("bitmaps.json missing")

    def test_plain_bitmap_sequences_get_whole_bitmap_sprites(self):
        import export_hud_sprites as ex
        infos = [{"tag": 7, "name": "ui\\hud\\bitmaps\\a", "sequences": [
            {"first": 2, "count": 1, "sprites": []},
            {"first": 0, "count": 0, "sprites": [{"bitmap": 1, "left": 0.0, "right": 0.5, "top": 0.25, "bottom": 1.0, "reg": [0.1, 0.2]}]}]},
            {"tag": 9, "name": "levels\\a10\\bitmaps\\floor", "sequences": []}]
        data, tags, seqs, sprites, meters = ex.build(infos)
        self.assertEqual((tags, seqs, sprites, meters), (1, 2, 2, 0))   # the level bitmap is not a HUD bitmap
        self.assertEqual(data[:4], b"DCHS")
        count = struct.unpack_from("<III", data, 4)
        self.assertEqual(count, (1, 2, 2))
        o = 16 + 12 + 16
        first = struct.unpack_from("<HHffffff", data, o)
        self.assertEqual(first[0], 2)
        self.assertEqual(first[2:6], (0.0, 0.0, 1.0, 1.0))
        second = struct.unpack_from("<HHffffff", data, o + 28)
        self.assertEqual((second[0], second[3], second[4]), (1, 0.25, 0.5))

    @unittest.skipUnless(SPRITES.exists(), "hud_sprites.pak not exported")
    def test_exported_table_covers_the_hud_sheets(self):
        data = SPRITES.read_bytes()
        self.assertEqual(data[:4], b"DCHS")
        tags, seqs, sprites = struct.unpack_from("<III", data, 4)
        names = {e["tag"]: e["name"] for e in json.loads(BITMAPS.read_text())}
        listed = {struct.unpack_from("<III", data, 16 + i * 12)[0] for i in range(tags)}
        for needed in (1221, 1414, 1415, 1216, 1217, 1218, 1219, 1220, 3099, 3093, 3088, 3100):   # reticles, unit, ammo, numbers, arrows, icons, blip
            self.assertIn(needed, listed, names.get(needed))
        self.assertGreater(sprites, seqs - 1)
        # the meter pip tables ascend in alpha, stay inside the sprite and cover many distinct thresholds
        o = 16 + tags * 12 + seqs * 8 + sprites * 28
        meter_count = struct.unpack_from("<I", data, o)[0]
        self.assertGreater(meter_count, 0)
        o += 4
        pip_base = o + meter_count * 12
        most = 0
        for i in range(meter_count):
            _, first, count = struct.unpack_from("<III", data, o + i * 12)
            pips = [struct.unpack_from("<ffffffHH", data, pip_base + (first + k) * 28) for k in range(count)]
            self.assertEqual([p[6] for p in pips], sorted(p[6] for p in pips))
            for xl0, xr0, y0, xl1, xr1, y1, alpha, coverage in pips:
                self.assertTrue(0 < alpha <= 256 and y0 < y1)   # texel intensity + 1
                self.assertTrue(0 < coverage <= 255)
                self.assertTrue(-0.05 <= min(xl0, xl1) and max(xr0, xr1) <= 1.05 and xl0 < xr0 and xl1 < xr1)
            most = max(most, len({p[6] for p in pips}))
        self.assertGreaterEqual(most, 20)   # a health / shield meter has a threshold per pip, not one fill step

    @unittest.skipUnless(SPRITES.exists(), "hud_sprites.pak not exported")
    def test_ammo_meters_have_a_threshold_per_round(self):
        """The a8y8 meter's intensity byte holds one threshold per round (rifle 4*n, pistol 20*n+10): one bullet per shot."""
        data = SPRITES.read_bytes()
        tags, seqs, sprites = struct.unpack_from("<III", data, 4)
        sheets = {struct.unpack_from("<III", data, 16 + i * 12)[0]: struct.unpack_from("<III", data, 16 + i * 12)[1:] for i in range(tags)}
        seq = [struct.unpack_from("<II", data, 16 + tags * 12 + i * 8) for i in range(seqs)]
        o = 16 + tags * 12 + seqs * 8 + sprites * 28
        meter_count = struct.unpack_from("<I", data, o)[0]
        meters = {struct.unpack_from("<III", data, o + 4 + i * 12)[0]: struct.unpack_from("<III", data, o + 4 + i * 12)[1:] for i in range(meter_count)}
        pip_base = o + 4 + meter_count * 12

        def thresholds(k):
            first, count = meters[seq[sheets[1220][0] + k][0]]
            return sorted({struct.unpack_from("<ffffffHH", data, pip_base + (first + j) * 28)[6] - 1 for j in range(count)})
        self.assertEqual(thresholds(1), [4 * n for n in range(1, 61)])         # assault rifle
        self.assertEqual(thresholds(5), [20 * n + 10 for n in range(12)])     # pistol

    @unittest.skipUnless(SPRITES.exists(), "hud_sprites.pak not exported")
    def test_pip_budget(self):
        """Every pip is four 32 byte vertices on the TA each frame (one header per meter band): bound what a frame can cost.
        The bound is the measured worst case plus a little: a regression that doubles a table fails here."""
        data = SPRITES.read_bytes()
        tags, seqs, sprites = struct.unpack_from("<III", data, 4)
        sheets = [struct.unpack_from("<III", data, 16 + i * 12) for i in range(tags)]
        seq_at = 16 + tags * 12
        seq = [struct.unpack_from("<II", data, seq_at + i * 8) for i in range(seqs)]
        o = seq_at + seqs * 8 + sprites * 28
        meter_count = struct.unpack_from("<I", data, o)[0]
        meters = {}
        for i in range(meter_count):
            sprite, _, count = struct.unpack_from("<III", data, o + 4 + i * 12)
            meters[sprite] = count
            self.assertLessEqual(count, 800)
        total = 0
        for tag, first_seq, seq_count in sheets:
            if tag in (1220, 1415):
                total += sum(meters.get(seq[first_seq + k][0], 0) for k in range(seq_count))
        self.assertGreater(total, 0)
        # worst frame: the densest ammo meter plus shield (1415 sequence 0) and health (sequence 2)
        by_tag = {t: (f, c) for t, f, c in sheets}
        def count_of(tag, k):
            return meters.get(seq[by_tag[tag][0] + k][0], 0)
        ammo = max(count_of(1220, k) for k in range(by_tag[1220][1]))
        frame = ammo + count_of(1415, 0) + count_of(1415, 2)
        self.assertGreater(frame, 0)
        self.assertLessEqual(frame, 1400, "pips per worst-case HUD frame")

    def test_edge_tolerance_loosens_to_a_hard_cap(self):
        import numpy as np
        import export_hud_sprites as ex
        old = ex.MAX_QUADS
        try:
            ex.MAX_QUADS = 2
            a = np.zeros((40, 40), dtype=int)
            for y in range(40):   # one stripe whose left edge wobbles by 3 px: many bands at the first tolerance, one at the retry
                x = 10 + (3 if y % 2 else 0)
                a[y, x:x + 10] = 100
            ex.MAX_QUADS = 10 ** 6
            fine = ex.pips_of(a)
            ex.MAX_QUADS = 2
            loosened = ex.pips_of(a)
            self.assertGreater(len(fine), 2)
            self.assertLess(len(loosened), len(fine))
            # an edge beyond the hard cap is never fitted coarser than HARD_TOLERANCE, even over MAX_QUADS
            b = np.zeros((40, 80), dtype=int)
            for y in range(40):
                x = 5 + (40 if y % 2 else 0)
                b[y, x:x + 10] = 100
            ex.MAX_QUADS = 10 ** 6
            at_cap = ex.pips_of(b, tolerance=ex.HARD_TOLERANCE)
            ex.MAX_QUADS = 1
            self.assertEqual(ex.pips_of(b), at_cap)
            # thresholds are never merged to save quads
            c = np.zeros((6, 30), dtype=int)
            c[:, 2:8] = 50
            c[:, 8:14] = 150
            ex.MAX_QUADS = 1
            self.assertEqual(sorted({p[0] for p in ex.pips_of(c)}), [50, 150])
        finally:
            ex.MAX_QUADS = old
        self.assertEqual(ex.HARD_TOLERANCE, 4.0)

    def test_pips_carry_mean_coverage(self):
        import numpy as np
        import export_hud_sprites as ex
        a = np.zeros((4, 10), dtype=int)
        a[:, 2:6] = 41
        cov = np.zeros((4, 10), dtype=int)
        cov[:, 2:4] = 255
        cov[:, 4:6] = 101
        pips = ex.pips_of(a, coverage=cov)
        self.assertEqual({p[0] for p in pips}, {41})
        self.assertEqual({p[7] for p in pips}, {178})   # (255 + 101) / 2
        self.assertEqual({p[7] for p in ex.pips_of(a)}, {255})

    def test_meter_pips_follow_slanted_stripes(self):
        import numpy as np
        import export_hud_sprites as ex
        a = np.zeros((8, 40), dtype=int)
        for pip in range(4):   # four stripes, 4 wide, leaning 1 px per 2 rows, thresholds 50, 100, 150, 200
            for y in range(8):
                x = pip * 9 + y // 2
                a[y, x:x + 4] = 50 * (pip + 1)
        pips = ex.pips_of(a)
        self.assertEqual(sorted({p[0] for p in pips}), [50, 100, 150, 200])
        self.assertLessEqual(len(pips), 8)   # a stripe is one or two straight bands, not a quad per row
        for p in pips:
            self.assertLess(p[1], p[2])
        # noise next to a threshold joins it
        a[0, 0] = 51
        self.assertEqual(sorted({p[0] for p in ex.pips_of(a)}), [51, 100, 150, 200])

    @unittest.skipUnless(SPRITES.exists(), "hud_sprites.pak not exported")
    def test_crosshairs_are_traced_shapes(self):
        """The reticle sheets (1221 hud_reticles, 1215 hud_reticle_warnings) are flat bands, one class, never a texture to upload:
        hud_game_each_texture skips a sprite with a pip table (docs/archive/feature/HUD.md "Crosshairs as shapes")."""
        data = SPRITES.read_bytes()
        tags, seqs, sprites = struct.unpack_from("<III", data, 4)
        sheets = {struct.unpack_from("<III", data, 16 + i * 12)[0]: struct.unpack_from("<III", data, 16 + i * 12)[1:] for i in range(tags)}
        seq = [struct.unpack_from("<II", data, 16 + tags * 12 + i * 8) for i in range(seqs)]
        o = 16 + tags * 12 + seqs * 8 + sprites * 28
        meter_count = struct.unpack_from("<I", data, o)[0]
        meters = {struct.unpack_from("<III", data, o + 4 + i * 12)[0]: struct.unpack_from("<III", data, o + 4 + i * 12)[1:] for i in range(meter_count)}
        pip_base = o + 4 + meter_count * 12
        for tag in (1221, 1215):
            first_seq, seq_count = sheets[tag]
            for k in range(seq_count):
                first_sprite, count = seq[first_seq + k]
                for s in range(first_sprite, first_sprite + count):
                    self.assertIn(s, meters, f"sheet {tag} sequence {k}")
                    first, n = meters[s]
                    self.assertLessEqual(n, 200)   # TA cost: a crosshair is at most a few hundred vertices
                    self.assertEqual({struct.unpack_from("<ffffffHH", data, pip_base + (first + j) * 28)[6] for j in range(n)}, {1})

    def test_hud_vq_allow_list(self):
        """Big soft HUD sheets are VQ (hud_keep VRAM); thin art (counters, ammo outlines) stays raw; 32 px sheets stay raw (codebook > raw)."""
        import convert_bitmaps as cb
        infos = json.loads(BITMAPS.read_text())
        seen = set()
        for r in infos:
            leaf = r["name"].lower().split("\\")[-1]
            for d in r.get("data", []):
                if not d or d.get("cat") != "interface":
                    continue
                vq = bool(d["flags"] & 2)
                if leaf in cb.VQ_INTERFACE and d["side"] * (d["height"] or d["side"]) >= 64 * 64:
                    self.assertTrue(vq, r["name"])
                    seen.add(leaf)
                else:
                    self.assertFalse(vq, r["name"])
        self.assertEqual(seen, {n for n in cb.VQ_INTERFACE if not cb.skipped_for_kind("ui" + chr(92) + "hud" + chr(92) + n, cb.KIND_CAMPAIGN)})   # the campaign bitmaps.pak leaves the scope masks out (skipped_for_kind)

    def test_prompt_labels_cover_every_button_icon(self):
        """draw_runs prints a label for every icon number expand_icon / expand_action put (controls_input_icon), so no prompt
        needs the hud_msg_icons sheet."""
        import re
        src = (ROOT / "src/hud_game.c").read_text(encoding="utf-8")
        labels = {int(n) for n in re.findall(r"case (\d+): return \"\[", src)}
        direct = re.search(r"case 0: case 1: case 2: case 3: case 6: case 7: case 12: put_icon", src)
        self.assertIsNotNone(direct)
        controls = (ROOT / "src/controls.c").read_text(encoding="utf-8")
        body = controls[controls.index("int controls_input_icon"):]
        body = body[:body.index("\n}\n")]
        icons = {int(n) for n in re.findall(r"return (\d+);", body)} | {0, 1, 2, 3, 6, 7, 12}
        self.assertLessEqual(icons, labels)


if __name__ == "__main__":
    unittest.main()
