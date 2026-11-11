"""#268 (her b2 boot: ROOM + LAMPS and MAX lit nothing in a cutscene, fine in play): a light's device inputs read its machine's real state in a baked scene too.
OpenCE has no cutscene case: a device exports its state to its lights every tick (object_types.c device_export_function_values, devices.c); no power group = on
(devices.c devices_init). A baked scene binds every machine row on every map, a10 too (her 2026-11-10 lift, docs/EXECUTIVEACTIONS.md 2026-11-10 corrected entry)."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


def fn_body(head):
    i = LEVEL.index(head)
    return LEVEL[i:LEVEL.index("\n}\n", i)]


class CineLampsLive(unittest.TestCase):
    def test_device_pick(self):
        b = fn_body("static const device_t *dyn_light_device(const placement_t *pl, int live) {")
        self.assertIn("static const device_t rest = { .power = 1.0f, .power_group = -1, .position_group = -1 };", b)   # no power group = on
        self.assertIn("if (live) return pl->device >= 0 && pl->device < DEVICE_NAMES ? &devices.dev[pl->device] : NULL;", b)   # play: unchanged
        self.assertIn("if (pl->kind != 5) return NULL;", b)   # not a machine: no device, as in play
        self.assertIn("const int d = pl->device >= 0 ? pl->device : pl->script_name;", b)
        self.assertIn("return d >= 0 && d < DEVICE_NAMES && devices.dev[d].valid ? &devices.dev[d] : &rest;", b)

    def test_frame_update_uses_it(self):
        b = fn_body("static void dyn_frame_update(void) {")
        self.assertEqual(b.count("dyn_light_device(pl, live)"), 1)
        self.assertIn("if (dev) device_function_inputs(dev, &din);", b)

    def test_every_map_binds_in_a_baked_scene(self):
        self.assertIn("if(campaign_mode && cinema_mode) {", LEVEL)
        self.assertNotIn("cinema_mode && map_current()!=MAP_A10) {", LEVEL)


if __name__ == "__main__":
    unittest.main()
