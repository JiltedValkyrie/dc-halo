"""A cutscene object runs only the emitters of its OWN object tag (F-CINE-HELD-FIRE; OpenCE objects.c:3416-3514 attachments_new): the owner_kind 4 templates of export_attachments.py are keyed by
MODEL tag, and the scenery rifle's looping `fire bullet` (primary scale none = always on) shares model 106 with the weapon rifle, the held rifles and the scenery shotgun. The baker marks an actor whose
own tag has no pctl / effe attachment (CREATE value[7] bit 32) and level.c att_cinematic skips it; the runtime flag is asserted in tests/test_cinematic.py (emitter fixture, host gcc)."""
import json
import struct
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace as NS

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


def tag(*classes):
    return NS(node={"attachments": [{"type": None if c is None else NS(cls=c)} for c in classes]})


class OwnEmitters(unittest.TestCase):
    def setUp(self):
        import build_cinematics as bc
        self.bc = bc

    def test_a_tag_with_a_particle_or_effect_attachment_has_emitters(self):
        self.assertTrue(self.bc.own_emitters(tag("effe")))
        self.assertTrue(self.bc.own_emitters(tag("ligh", "pctl")))

    def test_the_weapons_own_lights_are_not_emitters(self):
        self.assertFalse(self.bc.own_emitters(tag("ligh", "ligh")))   # weapons\assault rifle: muzzle flash + flashlight_marine
        self.assertFalse(self.bc.own_emitters(tag()))                 # cinematics\scenery\shotgun: none
        self.assertFalse(self.bc.own_emitters(tag(None)))             # an empty attachment slot

    def test_the_flag_is_the_runtime_bit(self):
        header = (ROOT / "src/cinematic.h").read_text(encoding="utf-8")
        self.assertIn(f"#define CINEMATIC_NO_EMITTER {self.bc.NO_EMITTER}u", header)
        self.assertEqual(self.bc.NO_EMITTER & (15 | 16), 0)   # clear of the kind (4 bits) and the non-speaking bit


class BakedScenes(unittest.TestCase):
    """Real bake: only once cinematics.bin is rebaked with the flag (skipped on an old bake)."""
    def rows(self, name):
        path = ROOT / "assets_build" / name / "campaign" / "cinematics.bin"
        if not path.is_file():
            self.skipTest(f"{name} not built")
        data = path.read_bytes()
        _, _, scenes, events, size, _ = struct.unpack_from("<4s5I", data, 0)
        base = 24 + 16 * scenes
        return [struct.unpack_from("<4I8f", data, base + size * i) for i in range(events)]

    def test_every_held_weapon_is_flagged_when_the_bake_carries_the_flag(self):
        for name in ("c10", "d40"):
            held = [r for r in self.rows(name) if r[1] == 3 and r[2] >= 0x8000]
            if not held:
                continue
            flagged = [int(r[11]) & 32 for r in held]
            if not any(flagged):
                self.skipTest(f"{name} cinematics.bin predates the flag (rebake)")
            self.assertTrue(all(flagged), f"{name}: a held rifle without the flag runs the scenery rifle's fire bullet")

    def test_the_scenery_rifle_template_that_the_flag_guards_exists(self):
        path = ROOT / "assets_build" / "c10" / "attachments.json"
        if not path.is_file():
            self.skipTest("c10 not built")
        rows = json.loads(path.read_text(encoding="utf-8"))["bsps"]
        ids = {r["id"] for bsp in rows.values() for r in bsp["rows"]}
        self.assertIn("cinematic:cinematics" + chr(92) + "scenery" + chr(92) + "assault rifle" + chr(92) + "assault", ids)



class TeleportDeviceInputs(unittest.TestCase):
    """#96 (her b21 c10 end: no teleport effect): the teleport machines (cinematics\effects\teleportation\teleportation [short], device a in = b in = position) gate
    their effe on the `teleport on` function of the device position. A scene actor that is a campaign device feeds its device inputs, not the rest constants (0: never on);
    only where cinema_devices runs the machines (never a10)."""
    def setUp(self):
        self.src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")

    def body(self, head):
        at = self.src.index(head)
        return self.src[at:self.src.index("\n}\n", at)]

    def test_a_scene_machine_reads_its_device(self):
        cine = self.body("static void att_cinematic(")
        self.assertIn("cinema_devices && object < DEVICE_NAMES && devices.dev[object].valid ? (int)object : -1", cine)
        self.assertIn("att_run_dev(att_cine0 + slot, dt, rate, ticks, dev);", cine)
        run = self.body("static void att_run_dev(uint32_t i, float dt, float rate, uint32_t ticks, int cine_dev) {")
        self.assertIn("cine_dev >= 0 && d->in_mode[q] ? att_device_input(&devices.dev[cine_dev], d, q) : d->in_const[q]", run)

    def test_the_level_placements_keep_their_rule(self):
        inc = self.body("static float att_incoming(const placement_t *pl, const fx_inst_def_t *d, int k) {")
        self.assertIn("if (!campaign_mode || cinema_mode || pl->device < 0 || pl->device >= DEVICE_NAMES) return 0.0f;", inc)
        self.assertIn("static void att_run(uint32_t i, float dt, float rate, uint32_t ticks) { att_run_dev(i, dt, rate, ticks, -1); }", self.src)


if __name__ == "__main__":
    unittest.main()
