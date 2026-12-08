"""Campaign pass (QA): can the compiled campaign reach CAMP_WIN, headless. REACHABILITY ONLY, NOT A BEAT PROOF (Parity review 2026-11-01): the solver teleports the player into volumes of any BSP, walks through closed
doors, writes door positions directly and leaves can_see / ai_status at zero, so a win here can skip the real route (a50: no energy lift, no gravity room). The route mode (volumes in script order, BSP legal,
looks, ai_status, doors by control only) is the beat proof and is still to do (FEATURE_GAPS F-CAMPAIGN-BEAT). tests/campaign_gate_walk_test.c plays each built map's real package (src/campaign.c VM) with a solver that satisfies
the leaves of every thread that waits without a timeout the way the level would (step into the volume, kill the encounter, finish the conversation, move the device); leaves only the level can
answer (can_see, ai_status, allegiance, vehicles) stay at zero (two player parts are modelled by hand: camera_time counts down after camera_set; d40 presses its lit shutdown switches and wrecks their generators). A map that reaches CAMP_WIN that way has a CAMP_WIN event that fires; it does NOT show a player can get there.
This is a reachability proof, not a fidelity proof: the solver visits a trigger volume a second, so a map whose route is gated by volumes only can win faster than a player could.
Proven maps are pinned (WIN_REACHED); the rest carry a named reason (KNOWN_GAP, docs/plans/FEATURE_GAPS.md F-CAMPAIGN-BEAT). A map whose package is not built is
skipped; without a host compiler the test FAILS under CAMPAIGN_STRICT=1 and skips otherwise."""
import json
import os
import shutil
import subprocess
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
BUILD = ROOT / "assets_build"
CC = shutil.which(os.environ.get("CC", "gcc"))
MAPS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")   # a10 has its own harness (test_campaign_integration)
WIN_REACHED = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
# Maps the walk does NOT beat, each with the named reason. Not a claim that the map is broken: the solver answers only some leaves. The test pins the list both ways (a gap map that wins must move to
# WIN_REACHED; a map missing from both lists fails), so a gap cannot hide. Empty since F-CAMPAIGN-BEAT wave 1 (2026-11-04): a30 wins once camera_time follows camera_set (the extraction scenes sleep on
# camera_time - 30), d40 wins once the walker plays the player's part of the Maw shutdown (press each lit switch, wreck its two generators: maw_player) and the end of the game waits for the story beats.
# The d40 countdown itself (the timer value against the route time) stays a boot measurement.
KNOWN_GAP = {}
LOST_ALLOWED = ()
# a50: the beats in the order the story needs them (objective ids of obj_board / obj_rescue / obj_escape): the prison scene (movie 1) between rescue and escape, the extraction scene (movie 0), the win
A50_ORDER = ("objective 0", "objective 1", "movie 1", "objective 2", "movie 0", "win")
# a50 waits that never end in the walk. NOT all are OpenCE-expected (Parity): these must END on a real route and are FAILURES for route mode, only pinned here as the walk's state: mission_area5, mission_gravity_room,
# mission_hangar, mig_marines_area5, mig_marines_area3, dialog_area5_guns, dialog_prison, ini_gravity_wave, ini_muster_wave_spawn, gravity_marines_revive, ini_area4_marine_reins, music_a50_02.
# Parked by design: general_save, ini_hangar_pelican_a, enc_hangar_hunters (sleep -1), traitor_bitch, game_lost_script, ini_area5_random_spawner (loop). A new name here is a new possible soft lock: review it.
# the walk ends at the win, so a thread caught mid-sound (SOUND_TIME) is listed too; the set is deterministic (fixed seed), a change of walker or package moves it
A50_HARD = {
    "general_save": "CONST", "ini_area5_random_spawner": "LIVING GLOBAL", "ini_gravity_wave": "GLOBAL", "enc_grav_mus_hall_rear": "VOLUME", "ini_muster_wave_spawn": "GLOBAL",
    "mission_a50": "VOLUME", "mission_area5": "CAN_SEE", "mission_gravity_room": "AI_STATUS", "mission_hangar": "VOLUME", "traitor_bitch": "ALLEGIANCE_BROKEN", "ini_gun_runner": "AI_STATUS LIVING",
    "mig_marines_area3": "VOLUME AI_STATUS", "music_a50_02": "GLOBAL", "ini_area4_marine_reins": "GLOBAL LIVING", "mig_marines_area5": "AI_STATUS", "dialog_area5_guns": "AI_STATUS",
    "gravity_marines_revive": "GLOBAL", "ini_hangar_pelican_a": "CONST", "dialog_prison": "CAN_SEE AI_STATUS", "game_lost_script": "OBJ_HEALTH", "enc_hangar_hunters": "CONST", "ini_hangar_pelican_b": "SOUND_TIME|VOLUME", "ini_hangar_hall_open": "SOUND_TIME|LIVING",
    "conversation:27": "SOUND_TIME", "conversation:28": "SOUND_TIME", "conversation:29": "SOUND_TIME", "conversation:40": "SOUND_TIME", "music_a50_071": "GLOBAL", "music_a50_072": "GLOBAL",
}


# Parity's must-end helper waits of a50 (not parked by design): after the route win and 9000 more ticks of a quiet world they all END
A50_MUST_END = ("mig_marines_area3", "mig_marines_area5", "dialog_area5_guns", "dialog_prison", "ini_area4_marine_reins", "ini_hangar_hall_open", "music_a50_072")
# the four conversation tracks (F-CONV-TRACKS): the win catches them mid-sound (SOUND_TIME, listed in A50_HARD); after the drain they are finished, no sound wait left
A50_CONV = ("conversation:27", "conversation:28", "conversation:29", "conversation:40")
# loop controllers, they come back to their first wait after a cycle (JUMP to pc 0) or wait on a global no a50 script sets (music_a50_02: global_music_on is a pruned constant): parked by design, OpenCE the same
A50_LOOPS = {"ini_gravity_wave": "GLOBAL", "ini_muster_wave_spawn": "GLOBAL", "gravity_marines_revive": "GLOBAL", "music_a50_02": "GLOBAL", "music_a50_071": "GLOBAL"}   # music_a50_071: no a50 script clears $play_music_a50_071, only its own script reads it (same in OpenCE data)


def leaf_names(row):
    seen = []
    for op in row["ops"]:
        if op not in ("CONST", "EQ", "NE", "LT", "LE", "GT", "GE", "AND", "OR", "NOT", "ADD", "SUB", "MUL", "MAX", "DIV") and op not in seen:
            seen.append(op)
    return " ".join(seen) or "CONST"


@unittest.skipUnless(CC or os.environ.get("CAMPAIGN_STRICT") == "1", "no host compiler (set CAMPAIGN_STRICT=1 to fail instead)")
class GateWalk(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not CC:
            raise AssertionError("CAMPAIGN_STRICT=1 and no host compiler on PATH")
        cls.tmp = tempfile.TemporaryDirectory()
        exe = Path(cls.tmp.name) / "gatewalk.exe"
        subprocess.run([CC, "-std=gnu99", "-O2", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(ROOT / "third_party/SH4DER-PVR/third_party/sh4zam/include"), "-Dmemalign(a,n)=malloc(n)",
                        str(ROOT / "tests/campaign_gate_walk_test.c"), str(ROOT / "src/autosave.c"), "-lm", "-o", str(exe)], check=True, capture_output=True)
        built = [m for m in MAPS if (BUILD / m / "campaign" / f"{m}.dccp").exists()]
        cls.rows = {}
        cls.route = None
        cls.drain = None
        cls.returncode = 0
        cls.stdout = ""
        if built:
            run = subprocess.run([str(exe), str(BUILD), *built], capture_output=True, text=True)
            cls.returncode = run.returncode
            cls.stdout = run.stdout
            for line in run.stdout.splitlines():
                if line.startswith("{"):
                    row = json.loads(line)
                    cls.rows[row["map"]] = row
            if "a50" in built:   # route mode: only the story's own threads, one front at a time, doors by event, looks and ai_status answered
                run = subprocess.run([str(exe), str(BUILD), "a50"], capture_output=True, text=True, env={**os.environ, "WALK_ROUTE": "1"})
                cls.route = json.loads(run.stdout.splitlines()[-1]) if run.stdout.startswith("{") or "{" in run.stdout else None
                run = subprocess.run([str(exe), str(BUILD), "a50"], capture_output=True, text=True,   # after the win the world runs on and the helper threads get time to end
                                     env={**os.environ, "WALK_ROUTE": "1", "WALK_DRAIN": "9000", "WALK_EXTRA": ",".join(A50_MUST_END + A50_CONV + tuple(A50_LOOPS))})
                cls.drain = json.loads(run.stdout.splitlines()[-1]) if "{" in run.stdout else None

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def need(self, m):
        if m not in self.rows:
            self.skipTest(f"{m} package not built")
        return self.rows[m]

    def test_no_violation_and_no_loss_on_any_map(self):
        if not self.rows:
            self.skipTest("no built campaign package")
        self.assertEqual(0, self.returncode, self.stdout)
        for m, row in self.rows.items():
            self.assertNotIn("error", row, row)
            self.assertEqual(0, row["violations"], row)
            if m not in LOST_ALLOWED:
                self.assertEqual(0, row["lost"], (m, "the solver walk loses the map: a game_lost script fired", row["beats"]))

    def test_reached_maps_reach_a_win_event(self):
        for m in WIN_REACHED:
            row = self.need(m)
            self.assertEqual(1, row["won"], (m, "no CAMP_WIN in 45 game minutes: a gate cannot fire or a required event is unreachable", row["beats"], [h["track"] for h in row["hard"]]))
            self.assertEqual("win", row["beats"][-1], m)

    def test_every_map_is_proven_or_a_named_gap(self):
        self.assertEqual(sorted(MAPS), sorted(WIN_REACHED + tuple(KNOWN_GAP)), "each map is in WIN_REACHED or KNOWN_GAP with a reason")
        for m in KNOWN_GAP:
            if m in self.rows:
                self.assertEqual(0, self.rows[m]["won"], (m, "this gap map now wins in the walk: move it to WIN_REACHED", self.rows[m]["beats"]))

    def test_a50_story_beats_come_in_order(self):
        row = self.need("a50")
        beats = row["beats"]
        at = -1
        for want in A50_ORDER:
            self.assertIn(want, beats[at + 1:], ("a50 beat missing or out of order", want, beats))
            at = beats.index(want, at + 1)
        self.assertEqual(1, beats.count("win"), beats)
        self.assertEqual(1, beats.count("movie 0"), "the extraction scene plays once")
        self.assertEqual(1, beats.count("movie 1"), "the prison scene plays once")

    def test_a50_route_mode_walks_the_story_to_the_win(self):
        """Route mode (Parity spec 2026-11-01): one story front at a time (mission_* and the helpers they wait on), doors by proximity (automatic, powered) / control press / script event only, the player looks at
        can_see targets, ai_status from the living units. a50 passes: hunters -> energy lift scene (movie 2) -> BSP 1 BEFORE objective 1 -> BSP 3 + prison scene (movie 1) -> objective 2 -> extraction scene
        (movie 0) -> BSP 2 -> win, and EVERY mission_* thread ends. LOGIC ONLY: it does not prove the player geometry reaches a door, volume or control, and the helper waits it does not drive (mig_marines_*,
        dialog_*, music_*, ini_*_wave: Parity's must-end list) are NOT proven here (Flycast boot)."""
        if self.route is None:
            self.skipTest("a50 package not built")
        beats = self.route["beats"]
        self.assertEqual(1, self.route["won"], self.route["beats"])
        self.assertEqual(["objective 0", "movie 2", "bsp 1", "objective 1", "bsp 3", "movie 1", "objective 2", "movie 0", "bsp 2", "win"], beats)
        self.assertEqual([], self.route["mission_open"], "a mission_* thread did not end on the route")
        self.assertEqual(0, self.route["lost"], self.route)
        self.assertEqual(0, self.route["violations"], self.route)

    def test_a50_helper_waits_end_after_the_route(self):
        """Parity's must-end list (route mode + drain, logic only): the marine migration, the dialogue and the area 4 reinforcement waits END; what is left of the extra threads is the loop controllers."""
        if self.drain is None:
            self.skipTest("a50 package not built")
        self.assertEqual(1, self.drain["won"], self.drain["beats"])
        open_now = {h["track"]: leaf_names({"ops": h["leaves"]}) for h in self.drain["route_open"]}
        for name in A50_MUST_END:
            self.assertNotIn(name, open_now, f"{name} did not end after the route")
        for name, leaf in open_now.items():
            if name in A50_LOOPS:
                self.assertEqual(A50_LOOPS[name], leaf, name)
        for name in A50_CONV:
            self.assertNotIn("SOUND_TIME", open_now.get(name, "").split(), f"{name} still waits on a sound after the route")

    def test_a50_no_new_wait_that_never_ends(self):
        row = self.need("a50")
        got = {h["track"]: leaf_names(h) for h in row["hard"]}
        new = {t: l for t, l in got.items() if l not in A50_HARD.get(t, "").split("|")}
        self.assertEqual({}, new, "a50 has a wait the walk cannot end that is not on the reviewed list (soft lock candidate): review, then add to A50_HARD")

    def test_a50_win_is_reachable_without_the_level_only_leaves(self):
        """The win does not depend on ai_status / can_see / allegiance: none of those threads is on the route (they are all in the reviewed hard list, and the map still wins)."""
        row = self.need("a50")
        self.assertEqual(1, row["won"], row["beats"])
        self.assertLess(row["win_tick"], 30 * 60 * 45, row)


if __name__ == "__main__":
    unittest.main()
