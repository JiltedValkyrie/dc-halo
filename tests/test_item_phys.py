"""F124 item physics (src/item_phys.h, OpenCE items/items.c item_update): the C rule on analytic worlds (tests/item_phys_test.c: floor, gentle and steep slopes, a wall, no floor),
and the level.c wiring: every dropped pickup (model_tag 0) ticks once a game tick after gameplay_update, a drop leaves the hand height with unit_drop_item's speed along the aim,
the persistent row follows the pickup; the placed pickups (their drawn model is the placement row) not created at rest (OpenCE weapon_place / equipment_place flag bit 0, .pl byte 29
bit 5) are lifted 0.05 wu and drop onto their floors, crates and tables once at the load, after add_object_collision (pickups_settle_placed, tests/pickup_settle_test.c over the real
a10 / a30 BSPs and a crate fixture) and keep the scenario position's persistent id."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src" / "level.c").read_text(encoding="utf-8", errors="replace")
HEADER = (ROOT / "src" / "item_phys.h").read_text(encoding="utf-8", errors="replace")


class ItemPhysRule(unittest.TestCase):
    def test_host(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ip.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), str(ROOT / "tests/item_phys_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("item phys ok", run.stdout)

    def test_opence_constants(self):
        for c in ("#define ITEM_GRAVITY 0.0035651792f", "#define ITEM_REST_NZ 0.7071f", "#define ITEM_REST_SPEED 0.05f", "#define ITEM_LIFT 0.05f", "#define ITEM_BOUNCE 1.4f"):
            self.assertIn(c, HEADER)


BSP = {"a30": ("a30_a", "a30_b"), "a10": ("a10a", "a10b", "a10c", "a10d", "a10e", "a10f", "a10g")}


class PlacedSettle(unittest.TestCase):
    def test_real_maps(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        if not cc:
            self.skipTest("host C compiler unavailable")
        args = []
        for m, bsps in BSP.items():
            for b in bsps:
                dcc, pl = ROOT / "assets_build" / m / "bsp" / (b + ".dcc"), ROOT / "assets_build" / m / "bsp" / (b + ".pl")
                if dcc.exists() and pl.exists():
                    args += [str(dcc), str(pl)]
        if not args:
            self.skipTest("a10 / a30 BSPs not built")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "ps.exe"
            subprocess.run([cc, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Dmemalign(a,n)=malloc(n)", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"),
                            str(ROOT / "tests/pickup_settle_test.c"), str(ROOT / "src/collision.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)] + args, capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("pickup settle ok", run.stdout)

    def test_rule_matches_the_test(self):
        body = LEVEL[LEVEL.index("static void pickups_settle_placed(void) {"):]
        body = body[:body.index("\n}\n")]
        test =(ROOT / "tests" / "pickup_settle_test.c").read_text(encoding="utf-8")
        for c in ("#define PICKUP_SETTLE_DROP 2.0f", "#define PICKUP_SETTLE_SLIDE 1.0f", "#define PICKUP_PLACE_LIFT 0.05f", "#define PL_AT_REST 0x20u"):
            self.assertIn(c, LEVEL)
            self.assertIn(c, test)
        self.assertIn("if (drop <= 0.0f || drop > PICKUP_SETTLE_DROP || dx * dx + dy * dy > PICKUP_SETTLE_SLIDE * PICKUP_SETTLE_SLIDE || s.ticks > ITEM_MAX_FALL_TICKS)", body)
        self.assertIn("if (drop <= 0.0f || drop > PICKUP_SETTLE_DROP || dx * dx + dy * dy > PICKUP_SETTLE_SLIDE * PICKUP_SETTLE_SLIDE || s.ticks > ITEM_MAX_FALL_TICKS)", test)
        self.assertIn("if ((p->kind != 3 && p->kind != 4) || p->at_rest) continue;", body)
        self.assertIn("float pos[3] = { p->pos[0], p->pos[1], p->pos[2] + PICKUP_PLACE_LIFT };", body)
        self.assertIn("p->at_rest = (uint8_t)((p->kind == 3 || p->kind == 4) && (r[29] & PL_AT_REST));", LEVEL)
        self.assertLess(body.index("memcpy(pickup_settled[pickup_settled_count++].pos, p->pos, 12);"), body.index("memcpy(p->pos, pos, 12);"))
        self.assertIn("placement_visibility(p);", body)

    def test_ids_hash_the_scenario_position(self):
        self.assertIn("const uint8_t *bytes=(const uint8_t *)pickup_original_pos(i,placements[i].pos);", LEVEL)   # pickup_placement_id (the id helper populate_pickups and the save share)
        call = LEVEL.index("        add_object_collision();\n        pickups_settle_placed();")   # crates and tables are solid before the drop
        self.assertLess(LEVEL.index("assign_script_names(placement_count);"), call)
        self.assertEqual(LEVEL.count("pickups_settle_placed();"), 1)

    def test_exporter_writes_the_at_rest_bit(self):
        import sys
        sys.path[:0] = [str(ROOT / "tools" / "assets")]
        import convert_placements as pl
        import cutscene_profiles as cp
        self.assertEqual(cp.PL_AT_REST, 0x20)
        self.assertEqual(cp.pl_flags_byte(1, 2, True, True), 1 | 2 << 2 | 0x10 | 0x20)
        self.assertEqual(cp.pl_flags_byte(0, 0), 0)
        self.assertEqual(pl.AT_REST_FIELD, {"weapon": "flags", "equipment": "misc flags"})
        src = (ROOT / "tools" / "assets" / "convert_placements.py").read_text(encoding="utf-8")
        self.assertIn('r.get("pl_hidden", False), r.get("at_rest", False), r.get("pl_nodraw", False)),', src)   # the draw-off bit (0x40) follows the at-rest bit


class Wiring(unittest.TestCase):
    def test_ticked_after_gameplay_update(self):
        at = LEVEL.index("PROFILE_JOB(FP_AI, gameplay_update(&gameplay,dt,feet,&combat_world));")
        self.assertLess(at, LEVEL.index("pickups_physics_frame();", at))
        self.assertLess(LEVEL.index("pickups_physics_frame();", at) - at, 200)

    def test_only_drops_move_and_the_save_follows(self):
        body = LEVEL[LEVEL.index("static void pickups_physics_frame(void) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if (p->model_tag || (p->kind == GP_PICKUP_SKULL", body)   # placed pickups (model_tag != 0) are drawn from their placement row
        self.assertIn("if (!p->occupied) { item_phys_slot(&pickup_phys[i], &pickup_phys_id[i], 0, 0, NULL); continue; }", body)   # F-PICKUP-STALE-PHYS: an empty slot forgets its drop
        self.assertLess(body.index("if (!p->occupied)"), body.index("if (p->model_tag"))
        reset = LEVEL[LEVEL.index("static void pickups_physics_reset(void) {"):]
        reset = reset[:reset.index("\n}\n")]
        self.assertIn("memset(pickup_phys_id, 0, sizeof(pickup_phys_id));", reset)
        self.assertIn("gameplay_init(&gameplay,difficulty,7);pickups_physics_reset();", LEVEL)   # a level start
        self.assertIn("actor_death_reset(0);   /* M4", LEVEL)
        revert = LEVEL[LEVEL.index("actor_death_reset(0);   /* M4"):]
        self.assertLess(revert.index("pickups_physics_reset();"), 200)                # a revert
        self.assertIn("memcpy(gameplay.pickup_save[k].pos, p->pos, 12);", body)
        self.assertIn("if (steps > 4u) steps = 4u;", body)

    def test_drops_leave_the_hand(self):
        self.assertIn("#define PICKUP_DROP_SPEED 0.0333f", LEVEL)
        drop = LEVEL[LEVEL.index("static void drop_weapon(unsigned kind"):]
        drop = drop[:drop.index("\n}\n")]
        self.assertIn("pickup_launch.vel[k]=aim_fwd[k]*PICKUP_DROP_SPEED;", drop)
        self.assertLess(drop.index("pickup_launch.id=id;"), drop.index("gameplay_spawn_weapon_pickup"))
        now = LEVEL[LEVEL.index("static void drop_weapon_now(const weapon_drop_t *w) {"):]
        self.assertLess(now.index("pos[2] += PICKUP_DROP_HEIGHT;"), now.index("gameplay_spawn_weapon_pickup"))


if __name__ == "__main__":
    unittest.main()
