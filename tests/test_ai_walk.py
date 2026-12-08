"""AI movement harness (WP7): real gameplay.c + ai.c + collision.c over the real a10a BSP, portals and ai.bin (tests/ai_walk_test.c).

The numbers it prints are the before/after table of docs/PERF_NOTES.md "AI movement (WP7)". The assertions here are guards on the fixed
behaviour (they were measured against the pre-fix baseline recorded there); run `python tests/test_ai_walk.py -v` and read the KEY lines
with `AI_WALK_PRINT=1`. Every guard runs twice: with the old mover (the fallback) and with OpenCE's biped mover (src/actor_mover.c, the game's default;
docs/PERF_NOTES.md "Actors on OpenCE's mover"); tests/ai_walk_maps.py prints the old / new numbers over every BSP of every map that has an ai.bin."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[1]
BSP = ROOT / "assets_build/a10/bsp"
AIBIN = ROOT / "assets_build/a10/campaign/ai.bin"


def run_harness(extra=(), mover="bip", props=None, env_extra=None):
    """Compile and run the harness; returns {key: float}. Raises SkipTest without a compiler or the built a10 assets.
    mover: "bip" = the actors on OpenCE's biped mover (src/actor_mover.c, the game's default when the BSP has a .dcm), "old" = coll_slide_height + coll_ground (the fallback).
    props: the AI_PROPS spec "objcoll.pak|objfeat.pak|scenery.txt" (tests/ai_walk_test.c): the BSP's placed scenery is in the world (K2-C3)."""
    compiler = shutil.which(os.environ.get("CC", "gcc"))
    if not compiler and os.name == "nt":
        candidate = Path("C:/msys64/mingw64/bin/gcc.exe")
        if candidate.exists():
            compiler = str(candidate)
    if not compiler:
        raise unittest.SkipTest("host C compiler missing")
    for need in (BSP / "a10a.dcc", BSP / "a10a.dcb", BSP / "a10a.dcv", BSP / "a10a.dcm", AIBIN):
        if not need.exists():
            raise unittest.SkipTest("built a10 assets missing: %s" % need)
    env = os.environ.copy()
    env["PATH"] = str(Path(compiler).parent) + os.pathsep + env.get("PATH", "")
    env["AI_MOVER"] = mover
    if env_extra:
        env.update(env_extra)
    if props:
        env["AI_PROPS"] = props
    with tempfile.TemporaryDirectory() as temp:
        binary = Path(temp) / ("ai_walk" + (".exe" if os.name == "nt" else ""))
        subprocess.run([compiler, "-std=gnu17", "-O2", "-Wall", "-Wextra", "-Werror", "-Isrc", "-Ithird_party/SH4DER-PVR/third_party/sh4zam/include",
                        "-Dmemalign(a,n)=malloc(n)", "tests/ai_walk_test.c", "src/ai.c", "src/ai_nav.c", "src/campaign.c", "src/gameplay.c",
                        "src/weapon.c", "src/collision.c", "src/actor_mover.c", "src/bipmove.c", "src/objcoll.c", "-lm", "-o", str(binary)], cwd=ROOT, env=env, check=True)
        out = subprocess.run([str(binary), str(BSP / "a10a.dcc"), str(BSP / "a10a.dcb"), str(BSP / "a10a.dcv"), str(AIBIN), *extra],
                             cwd=ROOT, env=env, capture_output=True, text=True)
    if os.environ.get("AI_WALK_PRINT"):
        print(out.stdout)
    if out.returncode != 0:
        raise AssertionError("ai_walk_test failed (%d):\n%s\n%s" % (out.returncode, out.stdout, out.stderr))
    values = {}
    for line in out.stdout.splitlines():
        parts = line.split()
        if len(parts) == 2:
            try:
                values[parts[0]] = float(parts[1])
            except ValueError:
                pass
    return values


class AiWalkGuards:
    """The WP7 guards, run once per mover: MOVER "bip" (OpenCE's biped mover, the game's default) and "old" (coll_slide_height + coll_ground, the fallback when a BSP has no .dcm
    or the mover refused to load). Both must keep every guard; the numbers that differ are class attributes with the measured values in their comments."""
    MOVER = "bip"
    HELD_MIN = {"fight": 100, "fightgrunt": 100, "fighthold": 100}   # shot_<phase>_held_n, see test_held_units_face_the_target_they_shoot
    # thwarted moves per 100 wu walked (F-AI-SPEED 2026-11-07: per move the rate scales with the walk speed, a 2.2x faster move is 2.2x likelier to meet a wall; per wu it is
    # the same wall). Limits = the old 1.0 wu/s speeds' bip measurement plus ~10%: 114.9 / 92.8 / 96.0; the OpenCE speeds measure 84.6 / 80.2 / 81.6
    WALKS_THWARTED_MAX, FIGHT_THWARTED_MAX, FIGHTGRUNT_THWARTED_MAX = 125.0, 105.0, 105.0
    WALKS_ARRIVED_MIN = 50          # single-cluster walks that arrive, of 60
    FIGHT_ARRIVED_MIN = 50          # shooting marine legs that arrive, of 61
    WALK_ARRIVED_MIN = 0            # all walk legs that arrive, of 77 (no WP7 guard: the old mover made 68)

    @classmethod
    def setUpClass(cls):
        cls.m = run_harness(mover=cls.MOVER)

    def test_harness_ran_over_real_data(self):
        m = self.m
        self.assertGreaterEqual(m["leg_count"], 10)
        self.assertGreaterEqual(m["fight_leg_count"], 10)
        self.assertGreaterEqual(m["enc_runs"], 3)
        self.assertGreater(m["fight_shots"], 0)           # the engaged legs really shoot while walking

    # The numbers below are guards on the WP7 behaviour; the pre-fix baseline is in docs/PERF_NOTES.md ("AI movement (WP7)"):
    # moved ratio 0.23 / 0.30, yaw max 135 / 180 deg a tick, 1197 fight ticks with a yaw jump over 30 deg.

    def test_every_actor_moves_every_tick(self):
        # OpenCE actors.c:4200-4243: 30 Hz for every actor (the baseline moved a quarter of the ticks: 7.5 Hz hops)
        self.assertGreater(self.m["walk_moved_ratio"], 0.9)
        self.assertGreater(self.m["fight_moved_ratio"], 0.9)
        self.assertLess(self.m["walk_longest_still"], 200)

    def test_turning_is_rate_limited(self):
        # bipeds.c:3417-3450: moving_turning_speed per tick (300 deg/s = 10 deg), no snaps from sense() or the goal
        for key in ("walk", "walkm", "walks", "fight", "fightgrunt"):
            self.assertLessEqual(self.m[key + "_yaw_max_deg"], 10.01, key)
            self.assertEqual(self.m[key + "_yaw_ticks_gt30"], 0, key)

    def test_airborne_ends_land(self):
        # #46 (F-AI-SPEED airborne finding): a leg that ends in the air lands within 2 s on the settle pass alone. The a10a cases (4 walk legs at the OpenCE speeds) are
        # coasts off small lips and two bodies on a 45 degree corner facet beside a wall (normal k 0.577: unsupported, OpenCE bipeds.c physics), 32-34 ticks to slide off.
        if self.MOVER != "bip":
            self.skipTest("the settle pass is the biped mover's")
        for key in ("walk", "walks", "fight", "fightgrunt"):
            self.assertEqual(self.m[key + "_end_unlanded"], 0, key)
        self.assertLess(self.m["coast_drop_max"], 0.25)   # measured 0.136 wu: a coast, never a fall

    def test_walk_clip_follows_the_throttle(self):
        # level.c reads a->moving: the legs show idle only on the ticks the unit has no throttle (a turn in place at the facing gate). The old
        # rule (a->state == GP_MOVE) is reported next to it: a shot sets GP_ATTACK, the baseline showed idle legs for 674 of 4766 travelling ticks
        # of the arrived shooting legs, WP7 for 82 of 5487.
        self.assertLess(self.m["fight_ok_not_moving"], 0.05 * self.m["fight_ok_travel_ticks"])

    def test_portal_legs_arrive_without_rubbing(self):
        self.assertEqual(self.m["walkm_arrived"], self.m["walkm_legs"])
        self.assertLess(self.m["walkm_thwarted_per_100_moves"], 1.0)

    def test_wall_rubbing_does_not_get_worse(self):
        # single-cluster legs between positions with a wall between them cannot be walked (no pathfinding surface); the unit must at least stop
        # pushing at the wall: thwarted moves (a move that made under half its step) per 100 moves, baseline 29.9 walking in one cluster,
        # 44.0 shooting marine, 36.2 shooting grunt (the baseline's moves are 4 ticks long, so the real drop is 4 times these). Guarded per 100 wu since F-AI-SPEED (class limits)
        self.assertLess(self.m["walks_thwarted_per_100_wu"], self.WALKS_THWARTED_MAX)
        self.assertLess(self.m["fight_thwarted_per_100_wu"], self.FIGHT_THWARTED_MAX)
        self.assertLess(self.m["fightgrunt_thwarted_per_100_wu"], self.FIGHTGRUNT_THWARTED_MAX)
        self.assertGreaterEqual(self.m["walks_arrived"], self.WALKS_ARRIVED_MIN)
        self.assertGreaterEqual(self.m["fight_arrived"], self.FIGHT_ARRIVED_MIN)
        self.assertGreaterEqual(self.m["walk_arrived"], self.WALK_ARRIVED_MIN)

    # WP7b: the body yaw against the direction to the player at the moment of every shot (docs/PERF_NOTES.md "AI movement (WP7b)").
    # Baseline before the fix (shots with the body more than 45 / 90 / 135 degrees off the player; n shots):
    #   held   (GP_AI_HOLD) fight 56/13/0 of 225, fightgrunt 41/14/0 of 200, fighthold 507/311/128 of 752, enc 1258/956/496 of 1639
    #   moving (a->moving)  fight 280/194/92 of 421, fightgrunt 187/130/62 of 287, fighthold 263/193/89 of 401, enc 102/91/83 of 182
    def shot_share(self, phase, category, over):
        n = self.m["shot_%s_%s_n" % (phase, category)]
        self.assertGreater(n, 0, (phase, category))
        return self.m["shot_%s_%s_gt%d" % (phase, category, over)] / n

    def test_held_units_face_the_target_they_shoot(self):
        # A unit at its firing position turns to its target (action_fight.c:100-122 priority 5/7, bipeds.c:3417-3516). enc: the player jumps to
        # another spot every 5 s, so a few shots fall inside the turn.
        for phase in ("fight", "fightgrunt", "fighthold"):
            n = self.m["shot_%s_held_n" % phase]
            self.assertGreaterEqual(n, self.HELD_MIN[phase], phase)
            if n == 0:
                continue   # nothing to judge (the mover reaches the firing position, the leg ends there): fighthold holds after arriving and carries the facing guard
            self.assertLess(self.shot_share(phase, "held", 45), 0.02, phase)
            self.assertLess(self.shot_share(phase, "held", 90), 0.01, phase)
        self.assertGreater(self.m["shot_enc_held_n"], 1000)
        self.assertLess(self.shot_share("enc", "held", 45), 0.03)
        self.assertLess(self.shot_share("enc", "held", 90), 0.02)

    def test_moving_units_aim_with_a_candidate_facing(self):
        # A moving engaged unit keeps one of the four candidate facings of its movement (actor_moving.c:2842-2917). What stays over 90 degrees is a
        # unit that was already walking away from the player when it saw him: the hysteresis (:2913-2916) keeps the candidate it faces, as OpenCE.
        for phase in ("fight", "fightgrunt", "fighthold"):
            self.assertLess(self.shot_share(phase, "moving", 90), 0.15, phase)
            self.assertLess(self.shot_share(phase, "moving", 135), 0.10, phase)
        self.assertLess(self.shot_share("enc", "moving", 90), 0.10)
        # all four directions are used (backing away and strafing really happen)
        for k in (1, 2, 3):
            self.assertGreater(self.m["shot_fight_moving_dir%d" % k], 0, k)
        self.assertGreater(self.m["shot_enc_moving_dir1"], 0)

    def test_encounters_do_not_flip_flop(self):
        self.assertLessEqual(self.m["enc_position_switches"], 6)
        self.assertEqual(self.m["enc_reversals"], 0)
        self.assertGreater(self.m["enc_hold_ticks"], 30000)


class AiWalkOldMover(AiWalkGuards, unittest.TestCase):
    """The FALLBACK mover (a BSP with no .dcm, a stale one, a short heap). K2 deleted its step-up redo (an invention: OpenCE has no step code), so it rubs walls more again: the
    removal analysis measured walks 15.1 / fight 14.9 thwarted moves per 100 (was 10.x / 9.x with the redo; the WP7 limits 12 / 14). The limits are the measured values plus a margin,
    not the WP7 ones: the game runs on OpenCE's mover wherever the .dcm loads (every shipped BSP) and these numbers are only the floor of the degraded case."""
    MOVER = "old"
    # per 100 wu (F-AI-SPEED): the old speeds measured 537 / 524 / 343 (15.0 / 14.8 / 7.8 per 100 moves under the old 17 / 17 / 9), the same ~13% margin; OpenCE speeds 477 / 505 / 272
    WALKS_THWARTED_MAX = 600.0
    FIGHT_THWARTED_MAX = 590.0
    FIGHTGRUNT_THWARTED_MAX = 385.0
    # #395 (near-duplicate planes read at the crossing): 50 -> 49. One a10a leg (A -55.90 2.12 -> B -58.09 -2.13) no longer arrives: B is behind a real wall (point and sphere
    # rays from where it stops hit the same +x face with and without the fix); before, this mover reached B lifted 0.47 off the floor. Another leg went from 16 blocked to 1. OpenCE's mover: unchanged
    WALKS_ARRIVED_MIN = 49

    def test_harness_ran_the_old_mover(self):
        self.assertEqual(self.m["mover_bip"], 0)


class AiWalkBipMover(AiWalkGuards, unittest.TestCase):
    """The actors on OpenCE's biped mover (docs/PERF_NOTES.md "Actors on OpenCE's mover"). Re-baselined against the old mover's numbers on a10a (the table is in the notes):
    arrivals went UP (walk legs 68 -> 75 of 77, single-cluster walks 51 -> 58 of 60, shooting marine 53 -> 61 of 61, shooting grunt 53 -> 57) because the exact sphere no longer
    embeds in walls (the old ring sampling let the body rest inside them, and the step-up redo carried it over sills it then could not leave), thwarted moves per 100 moves
    stayed under the WP7 limits (walks 10.4 of 12, fight 7.2 of 14, grunt 6.6 of 8) and the shooting marine leg holds fewer shots at a wall (shot_fight_held_n 233 -> 76:
    the 8 legs that used to end stuck at a wall, holding and shooting, now arrive and end the leg). K1b (the probe follows a slope and stops at a drop, the body is
    not seeded with a wall plane): the shooting legs no longer end short of their firing position either, shot_fight_held_n 76 -> 0 and shot_fightgrunt_held_n 20: the facing guard of
    a held unit is carried by fighthold (it holds 100 ticks after arriving, 613 shots) and the encounters. Probe reach along the heading (2026-10-21, docs/PERF_NOTES.md
    "Probe reach along the heading"): the last grunt leg that ended short (cryo bay, stuck on a pod base) now arrives, so shot_fightgrunt_held_n 20 -> 0 for the same reason."""
    MOVER = "bip"
    HELD_MIN = {"fight": 0, "fightgrunt": 0, "fighthold": 100}   # K1b: 233 -> 0 and 209 -> 20; probe reach along the heading: 20 -> 0, see the class docstring
    WALKS_ARRIVED_MIN = 55
    FIGHT_ARRIVED_MIN = 58
    WALK_ARRIVED_MIN = 72

    def test_the_harness_really_ran_the_new_mover(self):
        self.assertEqual(self.m["mover_bip"], 1)
        self.assertGreater(self.m["step_calls"], 10000)          # the actor steps went through amove_step (16474 at the OpenCE speeds: the legs arrive in half the ticks; 36503 at 1.0 wu/s)
        self.assertGreater(self.m["probe_calls"], 100)           # and the steering probes through amove_probe
        # a reset is a body that appears or was moved by somebody else: one per leg (every leg spawns its actor), never one per tick
        self.assertLess(self.m["mover_resets"], 0.05 * self.m["step_calls"])

    def test_the_new_mover_arrives_at_least_as_often_as_the_old_one(self):
        old = run_harness(mover="old")
        for key in ("walk_arrived", "walks_arrived", "fight_arrived", "walkm_arrived"):
            self.assertGreaterEqual(self.m[key], old[key], key)
        self.assertLessEqual(self.m["enc_stuck_ticks"], old["enc_stuck_ticks"] + 20)


def a10a_props(temp):
    """The AI_PROPS spec for a10a (the scenery rows of placements.json that are in that BSP, as tests/test_prop_walks.py writes them), or SkipTest."""
    import json
    root = ROOT / "assets_build/a10"
    need = [root / "campaign/objcoll.pak", root / "campaign/objfeat.pak", root / "placements.json"]
    if not all(p.exists() for p in need):
        raise unittest.SkipTest("built a10 scenery collision missing (campaign/objcoll.pak, objfeat.pak, placements.json)")
    rows = json.loads(need[2].read_text())
    scenery = Path(temp) / "a10a_scenery.txt"
    scenery.write_text("".join("%d %f %f %f %f %f %f\n" % (e["model_tag"], *e["pos"], *e["rot"]) for e in rows
                               if "a10a" in e["bsps"] and e["model_tag"] is not None and not e.get("pl_disabled") and e["kind_id"] in (0, 6, 7)))
    return "%s|%s|%s" % (need[0], need[1], scenery)


class AiWalkOnProps(unittest.TestCase):
    """K2-C3 (review B: the walks were BSP only, so the actors' prop blocking K2-C2 fixed could not be seen here): the same legs and encounters of a10a with its placed scenery in the
    world. On OpenCE's mover the props are features of collision_move_pill (K2-C2); the fallback sweeps them with objcoll_trace. The guards are the ones the BSP-only walks have, and
    they must hold WITH props: the actors still arrive, the encounters do not stall behind a rock, and the mover is not worse than the fallback it replaced."""

    @classmethod
    def setUpClass(cls):
        with tempfile.TemporaryDirectory() as temp:
            props = a10a_props(temp)
            cls.bare = run_harness(mover="bip")
            cls.bip = run_harness(mover="bip", props=props)
            cls.old = run_harness(mover="old", props=props)

    def test_the_props_are_really_in_the_world(self):
        self.assertGreaterEqual(self.bip["props_placed"], 8)         # a10a places 12 scenery rows with a coll tag (oxy tanks, computer banks, crates)
        self.assertEqual(self.bip["props_placed"], self.old["props_placed"])
        self.assertEqual(self.bare["props_placed"], 0)
        self.assertEqual(self.bip["mover_bip"], 1)
        self.assertEqual(self.old["mover_bip"], 0)
        differs = [k for k in ("walk_arrived", "walks_arrived", "fight_arrived", "enc_stuck_ticks", "enc_blocked") if self.bip[k] != self.bare[k]]
        self.assertTrue(differs, "the props change nothing for the actors: the harness does not see them")

    def test_actors_on_the_mover_with_props_arrive_as_often_as_on_the_fallback(self):
        for key in ("walk_arrived", "walks_arrived", "fight_arrived", "walkm_arrived"):
            self.assertGreaterEqual(self.bip[key], self.old[key], key)
        self.assertLessEqual(self.bip["enc_stuck_ticks"], self.old["enc_stuck_ticks"] + 20)

    def test_actors_rub_props_less_than_the_fallback_and_still_walk(self):
        # K2-C2 measured the actors blocked 1.2% against 15.9% (HEAD) on prop-touching walks. The AI has no prop-aware path (OpenCE's pathfinding surfaces avoid obstacles, the port steers
        # through portal centroids), so with props BOTH movers lose legs and stall encounters (a10a measured, bip / old: walk legs 65 / 56 of 77 where bare they are 77 / 67; encounter stuck
        # ticks 3090 / 3150 where bare they are 60): that is the guard's baseline, the movers are compared with each other and with absolute floors a few legs under the measurement
        # per 100 wu (F-AI-SPEED): bip / old 201.8 / 503.7 walks, 183.4 / 701.4 fight; the old 1.0 wu/s speeds' bip 354.2 / 179.9 under the limits
        self.assertLess(self.bip["walks_thwarted_per_100_wu"], self.old["walks_thwarted_per_100_wu"])
        self.assertLess(self.bip["fight_thwarted_per_100_wu"], self.old["fight_thwarted_per_100_wu"])
        self.assertLess(self.bip["walks_thwarted_per_100_wu"], 400.0)
        self.assertLess(self.bip["fight_thwarted_per_100_wu"], 210.0)
        self.assertGreaterEqual(self.bip["walk_arrived"], 60)       # measured 65
        self.assertGreaterEqual(self.bip["walks_arrived"], 54)      # measured 58
        self.assertGreaterEqual(self.bip["fight_arrived"], 46)      # measured 51
        # every actor still moves every tick (0.958). 2026-10-21 0.898: the cluster of a unit is now looked up at body height (ai.c cluster_of; at the feet it was -1 on
        # the floor plane: no route, straight at the target), so the legs follow the portal route and turn in place at its corners (the facing gate); the longest still
        # run went 18 -> 14 ticks, no stall. F-AI-SPEED (OpenCE speeds, 2.2x): the 12 legs that never arrive (the same legs at 1.0 wu/s: no prop-aware path) reach the prop in half
        # the ticks and press it for the rest of the leg, so the all-leg ratio is 0.799 (0.898 at 1.0 wu/s); the arrived legs stand still LESS: 172 ticks where 1.0 wu/s had 272
        self.assertGreater(self.bip["walk_moved_ratio"], 0.75)
        self.assertLessEqual(self.bip["walk_ok_not_moving"], 300)
        self.assertLessEqual(self.bip["walk_longest_still"], 20)

    def test_the_mover_with_props_is_never_called_for_a_reset_storm(self):
        self.assertLess(self.bip["mover_resets"], 0.05 * self.bip["step_calls"])
        self.assertEqual(self.bip["fell_kills"], self.bare["fell_kills"])    # a prop does not make a unit fall to its death


if __name__ == "__main__":
    unittest.main()
