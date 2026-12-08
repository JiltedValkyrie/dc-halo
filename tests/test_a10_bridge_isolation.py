"""The a30 energy bridge (torpedo_bridge machine, bridge_always) must not re-trigger anything on the FROZEN a10 command display (tag 1704, F78/F82; AGENTS.md).
Source pins on src/level.c for the draw paths they share, plus a host run (tests/a10_display_iso_test.c) of the texanim values both draws read. Skipped without the baked paks.
Narrowed 2026-11-04 (her order: only the two displays stay identical): the only a10 data read here is the display model (tag 1704) texanim section; no other a10 row is pinned.
The whole display lock is tests/test_a10_displays_locked.py."""
import hashlib
import re
import shutil
import struct
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
GALLERY_UI = (ROOT / "src" / "gallery_ui.h").read_text(encoding="utf-8")
DISPLAY, BRIDGE = ("a10", 1704), ("a30", 1924)
# sha256[:16] of the "D ..." lines the harness prints for the a10 display (5 device positions x 6 tick counts: values A..D and the record's transform, raw float bits)
DISPLAY_VALUES_SHA = "47f61d60b5b8b333"


def section(map_name, tag):
    pak = ROOT / "assets_build" / map_name / "models.pak"
    if not pak.exists():
        return None
    d = pak.read_bytes()
    for i in range(struct.unpack_from("<I", d, 4)[0]):
        t, off, size = struct.unpack_from("<III", d, 8 + 12 * i)
        if t == tag:
            blob = d[off:off + size]
            at, n = struct.unpack_from("<II", blob, 96)
            fns, _, recs = struct.unpack_from("<BBH", blob, at)
            return blob[at:at + 32 + fns * 64 + recs * 80]
    return None


def fn_body(name):
    i = LEVEL.index(f"static void {name}(")
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class SharedPathSource(unittest.TestCase):
    def test_bridge_always_is_the_torpedo_bridge_alone(self):
        """The only assignment: by the machine's own tag name. Every other use reads the flag, so the display (tag 1704) can never take a bridge branch."""
        assigns = re.findall(r"[\w\[\]\->.]*bridge_always\s*=[^=][^;]*;", LEVEL)
        self.assertEqual(len(assigns), 1, assigns)
        self.assertIn('strstr(dn, "torpedo_bridge\\\\torpedo_bridge")', assigns[0])
        uses = [l.strip() for l in LEVEL.splitlines() if "bridge_always" in l and "uint8_t bridge_always" not in l and "bridge_always =" not in l]
        self.assertEqual(len(uses), 5, uses)   # the F122 bind block's comment, device pose, reach (13686), the F122 row print, energy_deck's own assignment (#143: the scene bind binds every machine row now) (the blue deck's three sites read energy_deck)

    def test_energy_deck_is_the_two_bridge_machines_alone(self):
        """#59: the blue deck (no facing fade, no hue tint, bridge_blue_tint) is the a30 torpedo bridge and the c10 bridge machine, by tag name; the display (tag 1704) takes neither."""
        assigns = re.findall(r"[\w\[\]\->.]*energy_deck\s*=[^=][^;]*;", LEVEL)
        self.assertEqual(assigns, [r'models[p->model].energy_deck = models[p->model].bridge_always || (dn && !strcmp(dn, "levels\\c10\\devices\\bridge\\bridge"));'])
        uses = [l.strip() for l in LEVEL.splitlines() if "energy_deck" in l and "uint8_t energy_deck" not in l and "energy_deck =" not in l]
        self.assertEqual(len(uses), 3, uses)   # the draw_tint pick, the hue tint skip, the facing fade skip

    def test_f122_scene_bind_touches_no_draw_state(self):
        """#143 widened the F122 bind to every machine row (Parity A-wide 2026-11-08); #268 binds a10's movies too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry). The bind writes only device rows."""
        at = LEVEL.index("if(campaign_mode && cinema_mode) {")
        block = LEVEL[at:LEVEL.index("if(campaign_mode && !cinema_mode) {", at)]
        self.assertEqual(re.findall(r"\b(?:cinema_devices|device_functions_live|texanim_|ta_layer|draw_)\w*", block), [])   # touches none of the shared draw state
        self.assertEqual(re.findall(r"([\w>\-.]+)\s*=(?!=)", block.replace("!=", "").replace("<=", "").replace(">=", "")), ["bound", "fresh", "i", "p", "p->device"])   # its only writes: the counts, the loop index, the row pointer, the row's device (+ devices_bind of an unbound device: frame and flag, no position)

    def test_the_energy_row_print_only_reads(self):
        b = fn_body("draw_models")
        at = b.index("if (m->bridge_always && !translucent) {")
        row = b[at:b.index("if (m->tier.far_pixels", at)]
        self.assertIn("static int bridge_row = -9;", row)
        self.assertEqual(re.findall(r"\b(\w+)\s*=[^=]", row.replace("static int bridge_row = -9;", "")), ["step", "bridge_row"])   # a local and its own print latch

    def test_layer_loop_leaves_no_state_behind(self):
        """ta_layer_rec / ta_layer_holo are written only inside the extra-layer loop and reset right after its draw; no continue / break between set and reset."""
        self.assertEqual(LEVEL.count("ta_layer_rec = &L->rec;"), 1)
        i = LEVEL.index("ta_layer_rec = &L->rec;")
        j = LEVEL.index("ta_layer_rec = NULL; ta_layer_holo = 0;", i)
        self.assertNotRegex(LEVEL[i:j], r"\b(continue|break|return)\b")
        self.assertEqual(LEVEL.count("ta_layer_holo = "), 3)   # decl-less: set (holo / device), the BAND / READOUT off reset, the loop reset

    def test_per_part_screen_flags_are_reset_after_every_drawn_part(self):
        i = LEVEL.index("draw_holo_screen = (draw_unlit && !cinema_mode && shader_is_holo(m, shader)) || viewer_holo;")
        j = LEVEL.index("draw_unlit = 0; draw_holo_screen = 0; draw_sd_screen = 0; holo_flip_active = 0;", i)
        span = LEVEL[i:j]
        loop = span.index("for (unsigned li = 0;")
        end = span.index("ta_layer_rec = NULL; ta_layer_holo = 0;", loop)
        self.assertNotRegex(span[:loop] + span[end:], r"\b(continue|break|return)\b")   # the layer loop's own exits come before it sets anything

    def test_display_has_no_layer_table_so_the_bridge_layer_pass_never_reaches_it(self):
        self.assertIn("if (ta_layers_on && m->ta_layer && translucent && (texanim_device_driven(&m->ta_hdr) || draw_holo_screen || TA_LAYER_ALWAYS(&m->ta_layer[0])))", LEVEL)   # NULL table: no pass
        self.assertIn("ta_layers_multiplied_drop(m, name);   /* F78 */", LEVEL)

    def test_shared_bridge_knobs_the_display_also_reads_are_pinned(self):
        """RISK, measured: the display's texanim header has a DEVICE input (position), so texanim_device_driven() is true for it and texanim_object / texanim_part scale its values by
        GH_B_ENERGY and its base layer's gain by the BRIDGE pulse (GH_B_SPEED / AMOUNT / PHASE, FLOW, TINT). Retuning these defaults for the bridge changes the a10 display."""
        for row in ('{ "ENERGY", 2.30f, 0.1f, 0.0f, 3.0f, GS_NUMBER }', '{ "SPEED", 1.20f, 0.1f, 0.0f, 4.0f, GS_NUMBER }', '{ "AMOUNT", 0.35f, 0.05f, 0.0f, 1.0f, GS_NUMBER }',
                    '{ "FLOW", 0.0f, 0.05f, -2.0f, 2.0f, GS_NUMBER }', '{ "PHASE", 0.35f, 0.05f, 0.0f, 1.0f, GS_WRAPS }', '{ "TINT", 1.0f, 0.1f, 0.0f, 1.0f, GS_NUMBER },   /* 0: the texture'):
            self.assertIn(row, GALLERY_UI)
        self.assertIn("ta_values[i] *= sh4der_knobs()[GH_B_ENERGY];", LEVEL)
        self.assertIn("t->gain *= 1.0f - h[GH_B_AMOUNT] * 0.5f * (1.0f - shz_cosf(6.2831853f * (turns + h[GH_B_PHASE])));", LEVEL)


@unittest.skipUnless(shutil.which("gcc") and section(*DISPLAY) and section(*BRIDGE), "gcc or the baked a10 / a30 models.pak unavailable")
class HostValues(unittest.TestCase):
    def test_display_values_do_not_depend_on_the_bridge_row_and_are_pinned(self):
        with tempfile.TemporaryDirectory() as tmp:
            d, b, exe = Path(tmp) / "display.bin", Path(tmp) / "bridge.bin", Path(tmp) / "iso.exe"
            d.write_bytes(section(*DISPLAY))
            b.write_bytes(section(*BRIDGE))
            subprocess.run(["gcc", "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/a10_display_iso_test.c"), str(ROOT / "src/objfunc.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe), str(d), str(b)], capture_output=True, text=True, cwd=tmp)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertTrue(run.stdout.rstrip().endswith("iso: ok"), run.stdout)
        lines = [l for l in run.stdout.splitlines() if l.startswith("D ")]
        self.assertEqual(len(lines), 30)
        self.assertEqual(hashlib.sha256("\n".join(lines).encode()).hexdigest()[:16], DISPLAY_VALUES_SHA)


if __name__ == "__main__":
    unittest.main()
