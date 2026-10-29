"""Her ruling 2026-10-28 (a10 airlock section): a resting "lifepod device" is drawn as its baked impostor card in campaign gameplay; every other
machine stays a mesh, and a launching pod (off its bind pose) is locked to the mesh by draw_models. Source pins."""
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8", errors="replace").replace("\r\n", "\n")


def body(sig):
    start = LEVEL.index(sig)
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class MachineCardTests(unittest.TestCase):
    def test_only_the_lifepod_device_in_gameplay(self):
        rule = body("static int machine_card(const model_t *m) {")
        for term in ("campaign_mode && !cinema_mode", '!strcmp(slash + 1, "lifepod device")'):
            self.assertIn(term, rule)

    def test_other_machines_stay_meshes(self):
        self.assertIn("if (p->kind == 5) { p->representation = machine_card(&models[p->model]) ? 2 : 1; models[p->model].machine = 1; }", LEVEL)

    def test_a_moving_machine_is_never_a_card(self):
        draw = body("static void draw_models(int translucent) {")
        self.assertIn("posed_device,   /* the card is baked closed: an open or moving machine is never a card */", draw)


if __name__ == "__main__":
    unittest.main()
