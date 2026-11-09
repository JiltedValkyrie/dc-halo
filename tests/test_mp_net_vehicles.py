"""Vehicles in a network match: pure logic only. A host pass is not gameplay proof."""
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class NetVehicles(unittest.TestCase):
    def test_c(self):
        cc = shutil.which(os.environ.get("CC", "gcc"))
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/sh4zam")) / "include"
        with tempfile.TemporaryDirectory(prefix="mp-nv-") as temp:
            exe = Path(temp) / "t"
            subprocess.run([cc, "-std=gnu11", "-O1", "-Wall", "-Wextra", "-Werror", "-Wno-unused-function",
                            "-Wno-missing-field-initializers", "-Isrc", f"-I{sh4zam}",
                            "tests/mp_net_vehicles_test.c", "src/net/mp_net_vehicles.c", "-lm", "-o", str(exe)], cwd=ROOT, check=True)
            subprocess.run([str(exe)], check=True, timeout=30)


class Glue(unittest.TestCase):
    """Source pins on the level glue. Not gameplay proof."""
    level = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def body(self, sig):
        start = self.level.index(sig)
        return self.level[start:self.level.index("\n}\n", start)]

    def test_host_owns_seats(self):
        seat = self.body("static int mp_level_remote_seat(")
        for text in ("vehicle_examine_player_for", "vehicle_enter_actor", "vehicle_actor_try_exit", "pressed & NET_INPUT_ACTION"):
            self.assertIn(text, seat)
        self.assertIn("if (mp_level_remote_seat(r, o, p, &action)) return;", self.body("static void mp_level_remote_tick("))
        self.assertIn("mp_level_guest() && !mp_nv_wire_exit", self.body("static void vehicle_player_request_exit(void) {"))

    def test_guest_drives_through_input(self):
        ctl = self.body("static void mp_level_vehicle_ctl(void) {")
        self.assertIn("v->driver == slot + 1", ctl)
        self.assertIn("mp_level_vehicle_ctl();", self.body("static void vehicles_frame("))
        guest = self.body("MP_NV_SMALL static void mp_level_vehicles_guest(")
        self.assertIn("vi != own && vehicles.v[vi].created", guest)
        self.assertIn("vehicle_traces_frame = (uint32_t)traces", guest)

    def test_splat_and_gun_credit(self):
        damage = self.body("static void mp_level_on_damage(")
        self.assertIn("attacker = mp_nv_splat_by", damage)
        self.assertIn("else if (mp_mode == 2 && v >= 0 && (unsigned)v < NET_MAX_PLAYERS) r->online.nv_empty_hit[v]", damage)   # #205 (Parity): an offline match has no online tail
        runover = self.body("static void vehicle_runover_frame(void) {")
        self.assertIn("mp_nv_splat_attacker(v->driver", runover)
        self.assertIn("mp_nv_runover = mp_mode != 0;", runover)   # #205: a local match credits the driver too (physics.c:1153-1170)
        self.assertNotIn("mp_nv_runover = mp_mode == 2;", runover)
        self.assertIn("remote_gun = mp_level_remote_gun(ai, desired, &held)", self.body("static void vehicle_guns_frame(float dt) {"))
        self.assertIn("NET_SNAP_KILLED_BY_VEHICLE", self.body("static void mp_level_died("))

    def test_bots_flip(self):
        """#207 (DEPARTURE): a flipped vehicle is a bot goal row; the bot flips it only by the player's own test (players.c :4161-4168, :1962-1991)."""
        rows = self.body("__attribute__((noinline)) static int mp_level_bot_flips(")
        for text in ("v->up[2] > VEHICLE_FLIP_MIN_UP_Z", "VEH_F_UPEND", "v->driver >= 0", "vehicle_type_simulated(", "it->kind = MP_ITEM_FLIP", "mp_bots_item_forget(r->bot, MP_LEVEL_BOTS, n + k)"):
            self.assertIn(text, rows)
        act = self.body("__attribute__((noinline)) static void mp_level_bot_flip_act(")
        self.assertIn("vehicle_examine_player_for(", act)
        self.assertIn("offer.result == VEH_ACT_FLIP_VEHICLE && vehicle_flip(", act)
        tick = self.level
        self.assertLess(tick.index("w.item_count = mp_level_bot_flips(r, spots, base, n);"), tick.index("mp_bots_think(r->bot + base, bots, &w, r->self + base"))
        self.assertLess(tick.index("mp_bots_think(r->bot + base, bots, &w, r->self + base"), tick.index("mp_level_bot_flip_act(r, spots, base, n);"))

    def test_every_vehicle_online(self):
        """F-NET-VEH-ALL: both ends take the set from the ticket; a guest keeps its AI guard through populate_actors."""
        self.assertIn("net_limit_vehicle_set(tf)", self.body("static void mp_vehicles_filter(void) {"))
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        start = ai.index("void ai_apply_actor(")
        self.assertIn("a->ai_flags |= mp_keep;", ai[start:ai.index("\n}\n", start)])
        self.assertIn('"ghost_mp", "scorpion_mp"', (ROOT / "tools/assets/convert_vehicle_collision.py").read_text(encoding="utf-8"))

    def test_vehicle_respawn(self):
        """#203: OpenCE game_engine.c :4833-4930, host only, once a game second; empty and > 2 wu from the first-look home, or dead; then the reconcile makes it again."""
        rule = self.body("MP_NV_SMALL static void mp_vehicles_respawn(void) {")
        for text in ("r->match.game.v.vehicle_respawn", "r->match.game.tick / 30 == r->veh_sec", "v->flags & VEH_F_DEAD", "> 4.0f && !vehicle_occupied(v)",
                     "memcpy(r->veh_home[pi], v->com, 12)", "vehicle_destroy(&vehicles, vi);", "shz_vec3_magnitude_sqr("):
            self.assertIn(text, rule)
        frame = self.body("static void vehicles_frame(")
        guest, hook, rec = frame.index("mp_level_vehicles_guest(dt, focus); return;"), frame.index("if (mp_mode) mp_vehicles_respawn();"), frame.index("vehicles_reconcile();")
        self.assertLess(guest, hook)   # a guest never runs it (:4838)
        self.assertLess(hook, rec)     # the reconcile makes the placement again the same frame

    def test_guest_never_simulates_unowned(self):
        self.assertIn("mp_level_vehicles_guest(dt, focus); return;", self.body("static void vehicles_frame("))


if __name__ == "__main__":
    unittest.main()
