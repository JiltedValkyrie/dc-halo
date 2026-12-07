"""FF-NET S0 (Lead 2026-12-04; Junior's ff_net_scope.md sec 6): FIREFIGHT live inside the MP ELF, solo, PARITYTEST MP images only (mk/mp.mk MP_FF -> -DDCE_MP_FF=1 on
build/mp/menu.o and build/mp/level.o). Release MP and campaign objects are byte-identical (the gate's #else keeps HEAD's code).
1. mk/mp.mk: the switch only with MP_SERIAL_VERBOSE 1, own stamp.
2. level.c ff_hosts: under the gate every side finds a host on disc 3 (no c40, d40, b30 map; only the ffc40 / ffmaw copies), simulated from the table text as firefight_host walks it.
3. menu.c: the FIREFIGHT row opens PAGE_FIREFIGHT in the MP ELF (no hop, no OUTPOST hub); CAMPAIGN still hops.
Run: python -m unittest tests.test_ff_net_s0"""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
SRC = ROOT / "src"
GATE = "#if defined(DCE_MP_FF) && DCE_MP_FF"
FOLDERS = {"FF_C40_FOLDER": "ffc40", "FF_MAW_FOLDER": "ffmaw"}


def gated(text, start):
    """(gate-on text, gate-off text) of the gated block that starts at or after `start`"""
    i = text.index(GATE, start)
    e = text.index("\n#else", i)
    f = text.index("\n#endif", e)
    return text[i:e], text[e:f]


def hosts(block):
    rows = {}
    for side, body in re.findall(r"\[(FF_SIDE_\w+)\]\s*=\s*\{(.*?)\},\s*(?:/\*|\n|$)", block):
        rows[side] = [(m, None if f == "NULL" else FOLDERS[f]) for m, f in re.findall(r'\{\s*"(\w+)",\s*(NULL|FF_\w+_FOLDER)\s*\}', body)]
    return rows


def lookup(row, maps, folders):
    """firefight_host: the first host whose map is on the disc (folder NULL) or whose folder copy is there"""
    for m, f in row:
        if (f is None and m in maps) or (f is not None and f in folders):
            return m, f
    return None


class Switch(unittest.TestCase):
    def test_mp_ff_is_paritytest_only(self):
        mp = (ROOT / "mk/mp.mk").read_text(encoding="utf-8")
        self.assertIn("MP_FF ?= 0", mp)
        self.assertIn("MP_FF_NOW = $(if $(filter 1,$(MP_SERIAL_VERBOSE)),$(if $(filter 1,$(MP_FF)),1,0),0)", mp)
        self.assertIn("build/mp/menu.o build/mp/level.o: $(MP_FF_STAMP)", mp)
        self.assertIn("build/mp/menu.o build/mp/level.o: EXTRA_CFLAGS += $(if $(filter 1,$(MP_FF_NOW)),-DDCE_MP_FF=1,)", mp)
        self.assertNotIn("DCE_MP_FF", (ROOT / "Makefile").read_text(encoding="utf-8"))   # the campaign ELF never takes it


class Hosts(unittest.TestCase):
    def setUp(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        on, off = gated(level, level.index('#define FF_C40_FOLDER'))
        tail = level[level.index("#endif", level.index(off)):]
        tail = tail[:tail.index("};")]   # QUARANTINE, shared by both
        self.on, self.off = hosts(on + "\n" + tail), hosts(off + "\n" + tail)
        self.max_on = int(re.search(r"#define FF_HOSTS_MAX (\d+)", on).group(1))

    def test_release_table_unchanged(self):
        self.assertEqual(self.off["FF_SIDE_COVENANT"], [("c40", None), ("d40", None), ("b30", None), ("d40", "ffmaw")])
        self.assertEqual(self.on["FF_SIDE_FLOOD"], self.off["FF_SIDE_FLOOD"])
        self.assertEqual(self.on["FF_SIDE_COVENANT"][:4], self.off["FF_SIDE_COVENANT"])   # ffc40 only appended: a disc with c40 / d40 / b30 picks as before
        self.assertLessEqual(max(len(r) for r in self.on.values()), self.max_on)

    def test_disc_3_ffc40_only_hosts_every_side(self):
        for side, row in self.on.items():
            self.assertEqual(lookup(row, set(), {"ffc40"}), ("c40", "ffc40"), side)
        self.assertIsNone(lookup(self.off["FF_SIDE_COVENANT"], set(), {"ffc40"}))   # why the gate: release COVENANT has no host there

    def test_disc_3_both_copies_gives_c40_and_d40_rows(self):
        got = {side: lookup(row, set(), {"ffc40", "ffmaw"}) for side, row in self.on.items()}
        self.assertEqual(got["FF_SIDE_FLOOD"], ("c40", "ffc40"))
        self.assertEqual(got["FF_SIDE_COVENANT"], ("d40", "ffmaw"))

    def test_campaign_discs_pick_as_before(self):
        for maps, folders in (({"c40", "d40", "b30"}, set()), ({"b30"}, {"ffc40", "ffmaw"}), (set(), {"ffmaw"})):
            for side in self.off:
                self.assertEqual(lookup(self.on[side], maps, folders), lookup(self.off[side], maps, folders), (side, maps, folders))


class Menu(unittest.TestCase):
    def test_firefight_row_stays_in_the_mp_elf(self):
        menu = (SRC / "menu.c").read_text(encoding="utf-8").replace("\r\n", "\n")
        on, off = gated(menu, menu.rindex(GATE, 0, menu.index("FIREFIGHT runs in this ELF, solo")))
        self.assertIn("if (id == MAIN_CAMPAIGN && !m->campaign_active) {", on)
        self.assertNotIn("MAIN_FIREFIGHT", on)
        self.assertIn("(id == MAIN_CAMPAIGN || id == MAIN_FIREFIGHT) && !m->campaign_active", off)
        on, off = gated(menu, menu.index("if (FIREFIGHT_MODE && id == MAIN_FIREFIGHT)"))
        self.assertIn("m->page = PAGE_FIREFIGHT;", on)
        self.assertIn("PAGE_OP_PROFILE", off)
        on, off = gated(menu, menu.index("(m->page == PAGE_FF_SCORES || m->page == PAGE_FF_CODEX)"))
        self.assertIn("PAGE_MAIN;", on)
        self.assertNotIn("PAGE_OUTPOST", on)

    def test_row_once_a_run(self):
        level = (SRC / "level.c").read_text(encoding="utf-8")
        i = level.index(GATE, level.index("int level_firefight(const controls_t"))   # the gate's block in level_firefight (no #else)
        on = level[i:level.index("\n#endif", i)]
        self.assertNotIn("#else", on)
        self.assertIn('printf("FIREFIGHT MP ELF (FF-NET S0, solo test): host %s%s%s\\n"', on)


class Disc3(unittest.TestCase):
    """tools/disc3_ff.py: release disc 3 + /cd/ffc40 for the PARITYTEST gdrom MP image (Lead 2026-12-04: ffc40 only, no ffmaw: over the 392,850 line)"""

    def test_ffc40_from_c40(self):
        import sys
        import tempfile
        sys.path[:0] = [str(ROOT / "tools"), str(ROOT / "tools" / "assets")]
        import disc3_ff
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "c40"
            for name in ("models.pak", "map.bin", "bsp/c40_a.dcb", "campaign/c40.dccp"):
                (src / name).parent.mkdir(parents=True, exist_ok=True)
                (src / name).write_bytes(b"x" * 64)
            dest = Path(tmp) / "disc3"
            dest.mkdir()
            self.assertGreater(disc3_ff.add_ffc40(dest, src), 0)
            got = {p.relative_to(dest).as_posix() for p in dest.rglob("*") if p.is_file()}
            self.assertIn("ffc40/models.pak", got)
            self.assertIn("ffc40/bsp/c40_a.dcb", got)   # the arena BSP (FIREFIGHT_FLOOD_BSPS)
            self.assertNotIn("ffc40/campaign/c40.dccp", got)   # FIREFIGHT files only, nothing of the campaign
            self.assertFalse(any(p.startswith("ffmaw") for p in got))
            with self.assertRaises(SystemExit):
                disc3_ff.add_ffc40(dest, Path(tmp) / "none")

    def test_wrapper_not_stage_discs_and_paritytest_only(self):
        text = (ROOT / "tools/disc3_ff.py").read_text(encoding="utf-8")
        self.assertIn('stage_discs.main(["--mp-stage", str(dest), "--release"])', text)
        self.assertNotIn("FIREFIGHT_HOST_FOLDER", text)   # no ffmaw
        ps1 = (ROOT / "tools/build-game.ps1").read_text(encoding="utf-8")
        self.assertIn("""if ($MpRelease -and ($MakeArgs -contains "MP_FF=1") -and $mpName -match 'PARITYTEST') { $mpStage = @((Join-Path $root "tools\\disc3_ff.py"), $mpDest) }""", ps1)
        sys_path = [str(ROOT / "tools" / "assets")]
        import sys
        sys.path[:0] = sys_path
        import bake_reuse
        closure = bake_reuse.script_closure(["tools/assets/build_map.py"], ROOT)
        self.assertNotIn("tools/stage_discs.py", closure)   # a gate / staging script: step_stamps.NOT_INPUTS keeps it out (it was the trap this wrapper avoided)
        self.assertNotIn("tools/disc3_ff.py", closure)   # outside every map's bake fingerprint


if __name__ == "__main__":
    unittest.main()
