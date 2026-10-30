"""OUTPOST O9 (Halo: DCE DEPARTURE): the base (src/outpost_base.h, tests/outpost_base_test.c) and its level.c wiring: level_outpost_base takes HALOPOST's six levels,
the ARMOURY loadout replaces the fixed one (level 0 = today's), the MED BAY level reaches the bots' skills and the player's revive."""
import unittest

import sys as _sys
from pathlib import Path as _Path
_sys.path.insert(0, str(_Path(__file__).resolve().parent))   # tests/ siblings import each other by module name (python -m unittest tests.X)
import test_firefight
from test_firefight import read


class BaseHost(unittest.TestCase):
    run_c = test_firefight.FirefightHost.run_c

    def test_base(self):
        self.assertIn("outpost_base_test: ok", self.run_c(["tests/outpost_base_test.c"]))


class BaseWiring(unittest.TestCase):
    def test_level(self):
        level = read("src/level.c")
        self.assertIn("void level_outpost_base(const uint8_t levels[6], unsigned armoury_pick);", read("src/level.h"))
        fn = level[level.index("void level_outpost_base(const uint8_t levels[6], unsigned armoury_pick) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("if (!OUTPOST_RELEASE || !levels) return;", fn)   # without OUTPOST: every level 0, today's FIREFIGHT
        self.assertIn("const oba_loadout_t kit = obase_loadout(ff_base, ff_armoury_pick);", level)
        self.assertIn("gameplay.player.grenades = kit.frags;", level)
        self.assertNotIn("gameplay.player.grenades = 2;", level)
        self.assertLess(level.index("ff_base_medbay = (uint8_t)obase_medbay(ff_base);"), level.index("        firefight_resolve_bots();\n"))

    def test_motor_pool(self):
        """69_o9_motorpool: the extras are made once the Warthog stands, a Ghost only where the Ghost waves hold it, the turret only when bought; they do not take a Ghost wave's place."""
        level = read("src/level.c")
        tick = level[level.index("static void firefight_pool_tick(unsigned events) {"):]
        tick = tick[:tick.index("\n}\n")]
        self.assertIn("ff_veh.pool_type[k] = ff_veh.ghost_type >= 0 ? ff_veh.ghost_type : ff_veh.hog_type;", tick)
        self.assertIn("if (!ffvh_hog_respawn(&st, ff_radius(&ff_world)) || (vi >= 0 && st.occupied)) continue;", tick)
        self.assertIn("if (ff_veh.started) firefight_pool_tick(events);", level)
        self.assertIn("firefight_live_vehicles() - firefight_pool_live(), &extra)", level)
        self.assertIn("ff_veh.turret_type < 0 && obase_motor_pool(ff_base).turret; t++)", level)
        self.assertIn("(int)t == ff_veh.turret_type);", level)

    def test_range(self):
        """69_o9_range: no waves on the range, no record, solo; targets braindead or unarmed walkers; level_outpost_range opens only when bought."""
        level = read("src/level.c")
        self.assertIn("if (ff_range.on) { firefight_drops_trim(); firefight_range_tick(dt); if (ff_range.cfg.test_drive) firefight_vehicles_tick(0); return; }", level)
        self.assertIn("if (ff.recorded || !ff_record_to || ff.dir.wave < 1 || ff_range.on) return;", level)
        self.assertIn("unsigned want = FIREFIGHT_BOTS && !ff_range.on ? ff.bots : 0u;", level)
        spawn = level[level.index("static void firefight_range_spawn(unsigned k) {"):]
        spawn = spawn[:spawn.index("\n}\n")]
        for needle in ("a->ai_flags |= GP_AI_BRAINDEAD;", "a->weapon = GP_NO_WEAPON;", "!gameplay_actor_melee_only(a)"):
            self.assertIn(needle, spawn)
        fn = level[level.index("int level_outpost_range(const controls_t *controls, const video_t *video, int music_volume, int side, ffr_table_t *record) {"):]
        fn = fn[:fn.index("\n}\n")]
        self.assertIn("if (!OUTPOST_RELEASE || !cfg.open) return -1;", fn)
        self.assertIn("int level_outpost_range(const controls_t *controls, const video_t *video, int music_volume, int side, ffr_table_t *record);", read("src/level.h"))

    def test_facility_order_is_halopost(self):
        h = read("src/outpost_base.h")
        self.assertIn("enum { OBA_ARMOURY, OBA_BARRACKS, OBA_MOTOR_POOL, OBA_MED_BAY, OBA_COMMS, OBA_RANGE, OBA_FACILITIES };", h)


if __name__ == "__main__":
    unittest.main()
