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
        sh4zam = Path(os.environ.get("SH4ZAM", ROOT / "third_party/SH4DER-PVR/third_party/sh4zam")) / "include"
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
        """#207 (a bot feature): a flipped vehicle is a bot goal row; the bot flips it only by the player's own test (players.c :4161-4168, :1962-1991)."""
        rows = self.body("__attribute__((noinline)) static int mp_level_bot_flips(")
        for text in ("v->up[2] > VEHICLE_FLIP_MIN_UP_Z", "VEH_F_UPEND", "v->driver >= 0", "vehicle_type_simulated(", "it->kind = ride ? MP_ITEM_RIDE : MP_ITEM_FLIP", "mp_bots_item_forget(r->bot, MP_LEVEL_BOTS, n + k)"):
            self.assertIn(text, rows)
        act = self.body("__attribute__((noinline)) static void mp_level_bot_flip_act(")
        self.assertIn("vehicle_examine_player_for(", act)
        self.assertIn("offer.result == VEH_ACT_FLIP_VEHICLE && vehicle_flip(", act)
        tick = self.level
        self.assertLess(tick.index("w.item_count = mp_level_bot_flips(r, spots, base, n);"), tick.index("mp_bots_think(r->bot + base, bots, &w, r->self + base"))
        self.assertLess(tick.index("mp_bots_think(r->bot + base, bots, &w, r->self + base"), tick.index("mp_level_bot_flip_act(r, spots, base, n);"))
    def test_bots_ride(self):
        """#209 (a bot feature): an upright vehicle with a free seat is the flip row as MP_ITEM_RIDE; the bot boards by the player's own press (the seat rule, units.c:2993),
        drives with a guest's pad (mp_nv_control), guns with its brain's aim, and its seat clips tick in every match."""
        rows = self.body("__attribute__((noinline)) static int mp_level_bot_flips(")
        self.assertIn("const unsigned free = up ? mp_level_bot_rideable(v) : 0u;\n        const int ride = free != 0, none = up && !ride;", rows)
        self.assertIn("it->kind = ride ? MP_ITEM_RIDE : MP_ITEM_FLIP;", rows)
        self.assertIn("if (none) mp_bots_item_forget(r->bot, MP_LEVEL_BOTS, n + k);", rows)
        ride = self.body("static unsigned mp_level_bot_rideable(const vehicle_t *v) {")
        for text in ("v->up[2] <= VEHICLE_FLIP_MIN_UP_Z", "VEH_F_DEAD | VEH_F_UPEND", "DCVH_VEHICLE_TURRET", "!v->rider[s]"):
            self.assertIn(text, ride)
        self.assertNotIn("ALIEN_FIGHTER", ride)
        board = self.body("static void mp_level_bot_board(")
        for text in ("mp_level_seat_rule(vi, b + 1, &rule);", "vehicle_examine_player_for(", "offer.result == VEH_ACT_ENTER_VEHICLE", "vehicle_enter_actor(", "a->ai_flags |= GP_AI_SEATED;", "items_unreach"):
            self.assertIn(text, board)
        self.assertIn("if (r->bot_item[n + row].kind == MP_ITEM_RIDE) { mp_level_bot_board(r, b, row, n + row, centre); continue; }",
                      self.body("__attribute__((noinline)) static void mp_level_bot_flip_act("))
        ctl = self.body("static void mp_level_vehicle_ctl(void) {")
        self.assertLess(ctl.index("mp_bot_drive(v->com, v->forward, &r->out[p - 1], scout, &pad);"), ctl.index("if (mp_mode != 2 || r->online.ticket.role != NET_ROLE_HOST) return;"))
        self.assertIn("mp_nv_control(&pad, scout, &vehicle_ctl[vi]);", ctl)
        gun = self.body("MP_NV_SMALL static int mp_level_remote_gun(")
        self.assertLess(gun.index("*held = o->aim && o->fire ? 1u : 0u;"), gun.index("if (mp_mode != 2) return 0;"))
        seated = self.body("static void mp_level_bot_seated(")
        for text in ("vehicle_actor_try_exit(s)", "MP_STUCK_BLOCKED", "r->trig[b].held = 0;"):
            self.assertIn(text, seated)
        self.assertNotIn("mp_fire_as_actor(", seated)   # Lead 2026-11-15 trim: no passenger fire yet
        self.assertIn("if ((a->ai_flags & GP_AI_SEATED) && actor_vehicle[s]) { mp_level_bot_seated(r, p, s, a, o); return; }", self.body("static void mp_level_bot_act("))
        self.assertIn("for (int p = 1; p < (int)r->match.game.count; p++) {", self.body("MP_NV_SMALL static void mp_level_seats_tick("))
        self.assertIn("if (vehicle_ready) mp_level_seats_tick(r, mp_mode == 2);", self.level)
        guest = self.body("MP_NV_SMALL static void mp_level_vehicles_apply(")   # Parity 2026-11-15: a guest seats the host's bots from the wire as it seats the humans
        self.assertIn("for (unsigned w = 0; w < (unsigned)r->match.game.count; w++) {", guest)
        self.assertNotIn("w < tk->humans", guest)
        self.assertIn("for (unsigned p = 1; p < (unsigned)r->match.game.count && !found; p++) {", self.body("MP_NV_SMALL static void mp_level_guest_turrets("))

    def test_bot_personas_ride(self):
        """#229: the ride row carries its free seats; the bot boards its persona's seat, a driver waits for a mate, a mate's horn calls a bot (mp_bot_style.h mp_bot_seat_row)."""
        rows = self.body("__attribute__((noinline)) static int mp_level_bot_flips(")
        self.assertIn("it->wpn = ride ? (uint8_t)free : MP_PREF_NONE;", rows)
        self.assertIn("free |= mp_level_seat_kind(v, s);", self.body("static unsigned mp_level_bot_rideable(const vehicle_t *v) {"))
        board = self.body("static void mp_level_bot_board(")
        self.assertIn("if (seat >= 0 && !mp_bot_seat_fits(pref, mp_level_seat_kind(v, seat))) {", board)
        horns = self.body("MP_NV_SMALL static void mp_level_bot_horns(")
        for text in ("mp_horn_live(k)", "!sp->horn", "mp_enemies(&r->match.game, b + 1, dp)", "r->flip_claim[k] = (int8_t)(best + 1);"):
            self.assertIn(text, horns)
        self.assertLess(self.level.index("w.item_count = mp_level_bot_flips(r, spots, base, n);"), self.level.index("mp_level_bot_horns(r, spots, base, n);"))
        self.assertLess(self.level.index("mp_level_bot_horns(r, spots, base, n);"), self.level.index("mp_bots_think(r->bot + base, bots, &w, r->self + base"))
        ctl = self.body("static void mp_level_vehicle_ctl(void) {")
        self.assertLess(ctl.index("mp_horn_tick[player_vehicle] = (uint16_t)(gameplay.tick + 1u);"), ctl.index("if (mp_mode != 2 || r->online.ticket.role != NET_ROLE_HOST) return;"))
        self.assertIn("sf->hold = (uint8_t)(sp && sp->wait_s && c >= 0 && c != b", self.level)
        self.assertIn("if (driver ? r->bot[b].stuck_why == MP_STUCK_BLOCKED : r->ride_ticks[b] >= MP_LEVEL_RIDE_ALONE_TICKS) {", self.body("static void mp_level_bot_seated("))   # #229: the wait never trips the alone exit

    def test_splat_credit_in_local_matches_too(self):
        """Issue #100 (Flycast, offline Blood Gulch): the driver's run-over killed the bot with attacker none, so no kill was scored. The driver owns it in a local
        match (mp_mode 1) as on the host (2); the empty-vehicle note writes the online tail, which only a network match allocates."""
        self.assertIn("mp_nv_runover = mp_mode != 0;", self.body("static void vehicle_runover_frame(void) {"))
        damage = self.body("static void mp_level_on_damage(")
        self.assertIn("else if (mp_mode == 2 && v >= 0", damage)
        self.assertNotIn("mp_nv_runover = mp_mode == 2;", self.level)

    def test_every_vehicle_online(self):
        """F-NET-VEH-ALL: both ends take the set from the ticket; a guest keeps its AI guard through populate_actors."""
        self.assertIn("net_limit_vehicle_set(tf)", self.body("static void mp_vehicles_filter(void) {"))
        ai = (ROOT / "src/ai.c").read_text(encoding="utf-8")
        start = ai.index("void ai_apply_actor(")
        self.assertIn("a->ai_flags |= mp_keep;", ai[start:ai.index("\n}\n", start)])
        self.assertIn('"ghost_mp", "scorpion_mp"', (ROOT / "tools/assets/convert_vehicle_collision.py").read_text(encoding="utf-8"))

    def test_guest_never_simulates_unowned(self):
        self.assertIn("mp_level_vehicles_guest(dt, focus); return;", self.body("static void vehicles_frame("))


if __name__ == "__main__":
    unittest.main()
