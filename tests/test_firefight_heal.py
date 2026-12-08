"""FIREFIGHT / OUTPOST bots, shields and packs (her boot 2026-10-25: "Ally shields don't come back? Do they not pick up health? If they are in the Warthog they don't try to get health packs
and come back."). (A) the bots take the cyborg's resistance (gameplay.c actor_body via gameplay_set_spartan_actors), so their shields recharge as OpenCE's object_damage_update recharges any
unit; (B) the walk to a pack (src/firefight_heal.h ffhl_foot, Halo: DCE DEPARTURE: in OpenCE only a player on foot takes one); (C) getting out of a Warthog seat for one and boarding again
(ffhl_seat, firefight_hog.h heal). tests/firefight_heal_test.c runs the decisions; this file pins the wiring."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(path):
    return (ROOT / path).read_text(encoding="utf-8").replace("\r\n", "\n")


def body(text, signature):
    start = text.index(signature)
    return text[start:text.index("\n}\n", start)]


class Host(unittest.TestCase):
    def test_decisions(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("needs a compiler")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([cc, "-std=c11", "-fasm", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/firefight_heal_test.c"), "-o", str(exe)], check=True)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout)
        self.assertIn("firefight_heal_test: ok", out.stdout)


class Wiring(unittest.TestCase):
    def test_shields(self):
        """(A) The bots' actors take the player's cyborg body: maxima, shield stun, recharge, materials. Only in FIREFIGHT (the hook answers 0 elsewhere)."""
        g = read("src/gameplay.c")
        ab = body(g, "static const wpn_body_t *actor_body(const gameplay_actor_t *a) {")
        self.assertIn("if (spartan_actor_fn && spartan_actor_fn(a)) { const wpn_body_t *c = wpn_player_body(); if (c) return c; }", ab)
        link = body(g, "int gameplay_set_actor_variant(gameplay_t *g, int slot, int index) {")
        self.assertIn("if (spartan_actor_fn && spartan_actor_fn(a)) { const wpn_body_t *c = wpn_player_body(); if (c) { body = c->max_body; shield = c->max_shield; } }", link)
        vit = body(g, "static void tick_actor_vitality(gameplay_t *g, gameplay_actor_t *a, int slot) {")
        self.assertIn("const wpn_body_t *b = actor_body(a);", vit)   # the recharge reads the (overridden) body
        level = read("src/level.c")
        self.assertIn("static int firefight_spartan_actor(const gameplay_actor_t *a) { return firefight_mode && ff_is_bot_id(a->id); }", level)
        self.assertIn("gameplay_set_spartan_actors(firefight_spartan_actor);", level)

    def test_walk(self):
        drive = read("src/firefight_allies_drive.h")
        fn = body(drive, "static inline void ffa_bot_pickup(gameplay_t *g, ffa_t *a, unsigned slot, gameplay_actor_t *act, const ffa_bot_view_t *v, ffa_bot_plan_t *plan, float dt) {")
        self.assertIn("const int can_walk = plan->want == FFA_WANT_FOLLOW || plan->want == FFA_WANT_RETREAT;", fn)
        self.assertIn("ffhl_foot(&a->heal[slot - 1], &hb, packs, GP_MAX_PICKUPS, a->player_pos, plan->follow_wu + FFA_LEASH_EXTRA_WU, can_walk, dt);", fn)
        self.assertLess(fn.index("const int can_walk"), fn.index("ffhl_foot("))   # the plan is read before the walk is decided (v2)
        self.assertIn("ffa_bot_pickup(g, a, i + 1, act, &view, &plan, dt);", drive)
        allies = read("src/firefight_allies.h")
        self.assertIn("ffhl_t heal[FFA_BOTS];", allies)
        self.assertIn("for (unsigned i = 0; i < FFA_BOTS; i++) ffhl_init(&a->heal[i]);", allies)

    def test_seat(self):
        hog = read("src/firefight_hog.h")
        self.assertIn("b->order == FFB_DRIVE_GET_OUT || b->reviver || b->heal ||", hog)
        self.assertIn("b->reviver || b->heal || out->bot[i].act == FFH_BOARD", hog)
        level = read("src/level.c")
        self.assertIn("const int may_leave = ff_allies.orders[i].stance != FFB_STANCE_HOLD && reviver != (int)i;", level)
        self.assertIn("o->heal = (uint8_t)ffhl_seat(&ff_allies.heal[i], &hb, packs, GP_MAX_PICKUPS, v->com, hog_speed, may_leave, heal_dt);", level)
        self.assertIn("|| reviver == (int)i || ff_allies.heal[i].from_seat) continue;", level)   # the prize Ghost does not take a bot walking to its pack
        self.assertIn("} else o->heal = ff_allies.heal[i].from_seat;", level)

    def test_no_player_text(self):
        """No new player-facing text: the behaviour shows, nothing is printed on screen."""
        heal = read("src/firefight_heal.h")
        self.assertNotIn("printf", heal)
        self.assertNotIn("\"", heal.split("#include <stdint.h>")[1])


if __name__ == "__main__":
    unittest.main()
