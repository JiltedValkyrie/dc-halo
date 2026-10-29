"""FIREFIGHT / OUTPOST buy terminal (Halo: DCE DEPARTURE, src/ff_terminal.h): the rules on the host, and the level.c wiring pins."""
import unittest

import test_firefight
from test_firefight import read


class TerminalHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_rules(self):
        self.assertIn("ff_terminal_test: ok", self.run_c(["tests/ff_terminal_test.c"]))


class TerminalWiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        rows = level[level.index("static uint32_t firefight_ring_rows("):]
        rows = rows[:rows.index("\n}\n")]
        self.assertIn("else ff_term.weapons |= 1u << order[s];", rows)   # weapons are sold, never on the floor ...
        self.assertIn("if (ff_range.on) tags[s] = d->model_tag;", rows)   # ... except on the SHOOTING RANGE (no terminal there)
        self.assertIn("ff_term.on = term < mcount && !ff_range.on;", rows)
        self.assertIn("find_tag(table, mcount, FFT_MODEL_NAME)", rows)
        self.assertIn("if(p->ff_terminal) continue;", level)   # no object collision: no body, shot or sight line stops on it
        self.assertIn("if (pl->ff_terminal && fade > FFT_ALPHA) fade = FFT_ALPHA;", level)
        self.assertIn("fft_between_waves(ff.dir.state == FF_DIR_PRE, ff.dir.state == FF_DIR_BREAK)", level)   # the marker and the pause
        self.assertIn("fft_in_reach(ff_term.pos, feet, player_vehicle < 0)", level)   # on foot only
        self.assertIn("const uint32_t kept = ff.loot_supply > ff_term.loot_spent ? ff.loot_supply - ff_term.loot_spent : 0u;", level)
        self.assertIn('table["ff-terminal"] = [T + "ff_terminal_model.py", *m]', read("tools/assets/build_map.py"))


class TerminalReview(unittest.TestCase):
    """The review of the BUY TERMINAL patch (2026-10-27)."""

    def test_level(self):
        level = read("src/level.c")
        self.assertIn("return fft_menu_bits(input, st && (st->buttons & CONT_START));", level)   # START closes, never buys
        self.assertNotIn("firefight_terminal_modal", level)   # tester report b8: the menu never pauses (co-op)
        opened = level[level.index("static int firefight_terminal_open(void) {"):]
        self.assertIn("fft_open(&ff_term_menu, 0);", opened[:opened.index("\n}\n")])
        self.assertIn("p->scale = p->ff_terminal ? FFT_SCALE : 1.0f;", level)   # half width and height
        self.assertIn("draw_floor_glow(ff_term.pos, FFL_FLOOR_HALF, ffl_scale(FFT_MARKER_RGB, FFL_FLOOR_LEVEL))", level)   # the health packs' green glow
        self.assertIn("const unsigned input = firefight_terminal_menu_input(&have_input);", level[level.index("static void firefight_terminal_frame("):])
        start = level[level.index("static void firefight_terminal_start("):]
        start = start[:start.index("\n}\n")]
        self.assertEqual(start.count("if (ff_range.on) return;"), 2)   # the range's start stays (ox / oy are its targets' centre)
        self.assertIn("start->pos[0] = a->ring[best][0]; start->pos[1] = a->ring[best][1]; start->pos[2] = a->ring[best][2] + 0.05f;", start)
        buy = level[level.index("static void firefight_terminal_buy(void) {"):]
        buy = buy[:buy.index("\n}\n")]
        self.assertLess(buy.index("weapon_take(&weapon, k,"), buy.index("fft_spend(&outpost.supply"))   # the spend after the take
        self.assertIn("ff_spawn_reserve = it->item == FFT_V_WARTHOG ? 1 : 2;", buy)   # a spare placement only
        wave_end = level[level.index("static void firefight_wave_end("):]
        self.assertIn("vehicle_destroy(&vehicles, vi);\n            ff_term.veh_serial[k] = 0;", wave_end[:wave_end.index("\n}\n")])   # bought wrecks cleared
        self.assertIn("ff.dir.state != FF_DIR_VICTORY", level[level.index("static void firefight_terminal_offer("):][:600])
        self.assertIn("printf(\"FIREFIGHT terminal: its model did not load: no terminal this run\\n\");", level)   # no goto fail for the terminal

    def test_apply_repairs_by_id(self):
        """tools/assets/ff_terminal_model.py apply() on a scratch donor and host: the copy, a second run, and the repair after --only models / bitmaps / tags."""
        import importlib, struct, sys, tempfile
        from pathlib import Path
        sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
        ft = importlib.import_module("ff_terminal_model")
        cm = ft.cm
        blob = bytearray(96 + 16)   # a DCMD v2 blob: one shader (its tag at +0, its base bitmap at +8), nothing else
        blob[:4] = b"DCMD"
        struct.pack_into("<8H", blob, 4, 0, 0, 0, 0, 1, 0, 0, 2)
        struct.pack_into("<9I", blob, 36, 0, 0, 0, 0, 96, 0, 0, 0, 0)
        struct.pack_into("<I", blob, 96, 0)
        struct.pack_into("<I", blob, 96 + 8, 1)
        bmp = (1, 0, 4, 4, 4, 1, 0, 1, b"\x07" * 32, 0)
        with tempfile.TemporaryDirectory() as tmp:
            donor, host = Path(tmp) / "donor", Path(tmp) / "host"
            donor.mkdir(); host.mkdir()
            (donor / "tagindex.bin").write_bytes(cm.write_tagindex([(b"ihcs", "bank shader", 0), (ft.BITM, "bank map", 0), (ft.MODE, ft.MODEL, 0)]))
            (donor / "models.pak").write_bytes(cm.write_models([(2, bytes(blob))]))
            (donor / "bitmaps.pak").write_bytes(cm.write_bitmaps([bmp]))
            host_tags = [(b"lacs", "host thing", 0), (ft.BITM, "host map", 0)]
            host_bitmap = (1, 0, 4, 4, 4, 1, 0, 1, b"\x01" * 32, 0)

            def fresh(what):
                if what in ("all", "tags"):
                    (host / "tagindex.bin").write_bytes(cm.write_tagindex(host_tags))
                if what in ("all", "models"):
                    (host / "models.pak").write_bytes(cm.write_models([]))
                if what in ("all", "bitmaps"):
                    (host / "bitmaps.pak").write_bytes(cm.write_bitmaps([host_bitmap]))

            def check(label):
                tags = cm.read_tagindex((host / "tagindex.bin").read_bytes())
                models = cm.read_models((host / "models.pak").read_bytes())
                bitmaps = cm.read_bitmaps((host / "bitmaps.pak").read_bytes())
                names = [n for _c, n, _f in tags]
                self.assertEqual(names.count(ft.MODEL), 1, label)
                self.assertEqual(names.count("bank map"), 1, label)   # never a duplicate row
                mtag = names.index(ft.MODEL)
                self.assertEqual([t for t, _b in models], [mtag], label)   # one model row, under its own id
                ids = [r[0] for r in bitmaps]
                self.assertEqual(len(ids), len(set(ids)), label)   # one row an id
                for t in ids:
                    self.assertEqual(tags[t][0], ft.BITM, label)   # no dangling bitmap id
                b = dict(models)[mtag]
                self.assertEqual(tags[struct.unpack_from("<I", b, 96 + 8)[0]][1], "bank map", label)   # the blob names the host's id of its map
                return mtag

            fresh("all")
            self.assertTrue(ft.apply(host, donor)["copied"])
            first = check("first copy")
            self.assertFalse(ft.apply(host, donor)["copied"])   # whole: nothing to do
            check("second run")
            fresh("models")
            self.assertTrue(ft.apply(host, donor)["repaired"])
            self.assertEqual(check("after --only models"), first)
            fresh("bitmaps")
            self.assertTrue(ft.apply(host, donor)["repaired"])
            check("after --only bitmaps")
            fresh("tags")   # the regenerated tagindex lacks the copy; models.pak and bitmaps.pak still hold the old rows
            self.assertTrue(ft.apply(host, donor)["copied"])
            check("after --only tags")


if __name__ == "__main__":
    unittest.main()
