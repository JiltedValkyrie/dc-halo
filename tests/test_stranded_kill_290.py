"""#290 (d20: out of the Covenant ship, standing on nothing, alive): the port's own stranded rule, campaign on foot (src/level.c player_stranded_kill). OpenCE has no such kill (players.c:3030-3052
rescues only a co-op player; a single player's fall death is a script volume, none in d20). The function is level.c-bound (KOS), so these are source pins of its gates and numbers."""
import re
import unittest
from pathlib import Path

LEVEL = (Path(__file__).resolve().parents[1] / "src" / "level.c").read_text(encoding="utf-8")


def body():
    start = LEVEL.index("static void player_stranded_kill(void) {")
    return LEVEL[start:LEVEL.index("\n}\n", start)]


class Stranded(unittest.TestCase):
    def test_the_gates_are_campaign_on_foot_outside_every_cluster_in_the_air(self):
        b = body()
        for gate in ("!campaign_mode", "firefight_mode", "mp_mode", "cinema_mode", "cinematic_on", "!walk_mode", "player_vehicle>=0", "gameplay.player.dead", "!airborne", "player_suspended", "map_lost", "cluster_at(cam)>=0"):   # #407: a held player or a lost map waits for the revert (OpenCE: no kill)
            self.assertIn(gate, b)
        self.assertLess(b.index("stranded_since=UINT32_MAX; return;"), b.index("stranded_since=(uint32_t)gameplay.tick"))   # any gate failing resets the clock

    def test_two_seconds_of_game_ticks_then_the_maximum_damage(self):
        self.assertIn("#define STRANDED_TICKS 60u", LEVEL)            # 60 ticks = 2 s at 30 Hz, OpenCE COOP_STRANDED_TICKS
        b = body()
        self.assertIn("gameplay.tick-stranded_since<STRANDED_TICKS", b)
        self.assertIn("gameplay_damage_player(&gameplay,10000,&combat_world)", b)   # as player_outside_map_kill and firefight_kill_volumes
        self.assertIn("stranded_since=UINT32_MAX;\n    printf(", b)             # the clock is cleared before the kill: one kill, then the death clock

    def test_it_runs_once_a_gameplay_update_after_the_map_discard(self):
        calls = [m.start() for m in re.finditer(r"\n\s+player_stranded_kill\(\);", LEVEL)]
        self.assertEqual(len(calls), 1)
        self.assertLess(LEVEL.index("player_outside_map_kill();"), calls[0])
        self.assertLess(calls[0] - LEVEL.index("player_outside_map_kill();"), 400)

    def test_the_departure_is_documented_with_the_opence_cites(self):
        i = LEVEL.index("#290 (her d20 report")
        text = LEVEL[i:i + 1400]
        for cite in ("players.c:3030-3032", "players.c:3050-3052", "hs/hs.c:2464-2472", "DEPARTURE"):
            self.assertIn(cite, text)


if __name__ == "__main__":
    unittest.main()
