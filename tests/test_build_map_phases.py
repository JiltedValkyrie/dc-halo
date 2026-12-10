"""build_map.py phases (her order 2026-11-05, docs/archive/build/BUILD_PHASES.md): several campaign maps bake by step type, every map finishing a phase before the next starts.
The dependency table below is what the phase order must keep; the scheduling tests run build_batches with a fake build()."""
import sys
import threading
import time
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools"))
import build_map as bm   # noqa: E402

# step -> the steps (of the same map) that must have run before it
DEPS = {
    "object-lights": ["bsp", "bitmaps"], "dynamic-lights": ["placements"], "planar-fog": ["bsp"], "chunk-vis": ["bsp"], "bsp-chunks": ["bsp"],
    "footsteps": ["collision", "audio"], "matfx": ["bitmaps", "footsteps"], "vehfx": ["matfx"],
    "dialogue": ["audio"], "stitch-music": ["audio"], "discography-arena": ["dialogue"], "weapon-audio": ["weapons", "audio"], "ambient": ["audio"],
    "vehicle-audio": ["audio", "ambient", "vehicles", "attachments"],
    "vehicle-paths": ["campaign", "collision"], "campaign-runtime": ["campaign", "audio", "dialogue"],
    "cinematics": ["campaign", "vehicle-paths", "campaign-runtime", "anims", "models", "placements", "audio", "dialogue"],
    "aivox": ["cinematics", "audio"], "outpost-voices": ["audio"], "h2-ambience": ["ambient"],
    "sfx": ["audio", "ambient", "footsteps", "vehicle-audio", "weapon-audio", "aivox", "outpost-voices", "h2-ambience", "campaign-runtime", "cinematics"],
    "sfx-use": ["weapons", "collision", "vehicles", "campaign-runtime", "sfx"],
    "cutscene-cards": ["placements", "campaign-runtime", "cinematics", "impostors"],
    "ff-terminal": ["bitmaps", "models", "preferred-models"],
    "cross-quads": ["models"], "attachments": ["placements", "bitmaps", "vehicles"], "vehicles": ["models", "bitmaps", "bsp", "anims"],
    "anims": ["models"], "vehicle-collision": ["vehicles"], "credits-audio": ["audio"],
}


def phased(order):
    return sorted(order, key=lambda s: (bm.PHASES.index(bm.step_phase(s)), order.index(s)))


class PhaseTable(unittest.TestCase):
    def test_every_phase_name_is_known(self):
        self.assertEqual(set(bm.PHASES), set(bm.PHASE.values()) | {"P0"})

    def test_listed_steps_exist_in_some_map(self):
        import mp_maps
        every = set()
        for name in [*bm.BUILDABLE, *mp_maps.MP_MAPS]:
            every |= set(bm.steps(name))
        self.assertEqual([], sorted(set(bm.PHASE) - every))

    def test_dependencies_hold_before_and_after_for_the_nine_maps(self):
        for name in bm.BUILDABLE:
            order = list(bm.steps(name))
            new = phased(order)
            for label, seq in (("table", order), ("phased", new)):
                pos = {s: i for i, s in enumerate(seq)}
                broken = [(s, d) for s, ds in DEPS.items() if s in pos for d in ds if d in pos and pos[d] > pos[s]]
                self.assertEqual([], broken, f"{name} {label}")

    def test_lights_sound_cards_chunk_vis_groups(self):
        for name in bm.BUILDABLE:
            seq = phased(list(bm.steps(name)))
            pos = {s: i for i, s in enumerate(seq)}
            lights = [pos[s] for s in ("object-lights", "dynamic-lights", "planar-fog")]
            self.assertEqual(max(lights) - min(lights), 2, name)   # together
            self.assertEqual(seq[-1], "chunk-vis", name)
            self.assertLess(pos["cinematics"], pos["aivox"], name)
            self.assertLess(pos["cinematics"], pos["cutscene-cards"], name)
            self.assertLess(pos["audio"], pos["campaign-runtime"], name)

    def test_unlisted_step_is_core(self):
        self.assertEqual("P0", bm.step_phase("bsp"))
        self.assertEqual("P0", bm.step_phase("a-step-nobody-listed"))


class Scheduling(unittest.TestCase):
    def setUp(self):
        self.calls, self.lock, self.live, self.peak, self.jobs = [], threading.Lock(), 0, 0, []
        self.saved = (bm.build, bm.phase_environment)
        self.fail = {}

        def fake_build(name, only=None, skip_audio=False, rebake_impostors=False, phase=None, skip=()):
            with self.lock:
                self.live += 1
                self.peak = max(self.peak, self.live)
                self.calls.append((phase, name))
                self.jobs.append((name, only, tuple(skip)))
            time.sleep(0.02)
            with self.lock:
                self.live -= 1
            if (phase, name) in self.fail:
                bm.LAST_STEP[name] = self.fail[(phase, name)]
                raise RuntimeError("boom")
        bm.build = fake_build
        bm.phase_environment = lambda width, original: None

    def tearDown(self):
        bm.build, bm.phase_environment = self.saved

    def test_every_map_finishes_a_phase_before_the_next(self):
        names = ["a30", "a50", "b30", "b40"]
        bm.build_batches(names)
        phases = [p for p, _ in self.calls]
        self.assertEqual(sorted(phases, key=bm.PHASES.index), phases)
        for phase in bm.PHASES:
            self.assertEqual(sorted(names), sorted(n for p, n in self.calls if p == phase), phase)

    def test_chunk_vis_phase_is_one_map_at_a_time_in_order(self):
        names = ["a30", "a50", "b30"]
        bm.build_batches(names)
        self.assertEqual(names, [n for p, n in self.calls if p == "P4"])

    def test_audio_phases_cap_at_the_audio_width(self):
        names = ["a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"]
        for phase in bm.AUDIO_PHASES:
            self.peak = 0
            bm.run_phase(names, phase, 9, {})
            self.assertLessEqual(self.peak, bm.AUDIO_PHASE_WIDTH, phase)
        self.peak = 0
        bm.run_phase(names, "P1", 9, {})
        self.assertGreater(self.peak, bm.AUDIO_PHASE_WIDTH)

    def test_a_failed_map_stops_the_bake_before_the_next_phase(self):
        names = ["a30", "a50", "b30"]
        self.fail[("P1", "a50")] = "dynamic-lights"
        with self.assertRaises(SystemExit) as raised:
            bm.build_batches(names)
        self.assertIn("a50 (dynamic-lights)", str(raised.exception))
        self.assertEqual(sorted(names), sorted(n for p, n in self.calls if p == "P1"))   # the other maps finished the phase
        self.assertEqual([], [c for c in self.calls if bm.PHASES.index(c[0]) > bm.PHASES.index("P1")])

    def test_one_map_keeps_the_table_order(self):
        bm.build_batches(["a30"])
        self.assertEqual([(None, "a30")], self.calls)

    def test_multiplayer_maps_keep_the_table_order(self):
        import mp_maps
        mp = sorted(mp_maps.MP_MAPS)[0]
        bm.build_batches(["a30", "a50", mp])
        self.assertIn((None, mp), self.calls)
        self.assertNotIn(("P0", mp), self.calls)
        self.assertIn(("P0", "a30"), self.calls)


    def test_a_hosted_arena_runs_as_its_own_job_beside_its_host(self):
        # #315 sharding 1: bloodgulch's nav and zanzibar's nav were one 1,351 s job (b10 MEASURED); every step still runs exactly once
        import mp_maps
        bm.build_batches(["ratrace", "bloodgulch", "hangemhigh"])
        jobs = {(n, frozenset(o) if o else None, s) for n, o, s in self.jobs}
        self.assertIn(("bloodgulch", None, ("netgame-zanzibar", "mp-nav-zanzibar", "netgame-burial_mounds", "mp-nav-burial_mounds")), jobs)
        self.assertIn(("bloodgulch", frozenset({"netgame-zanzibar", "mp-nav-zanzibar"}), ()), jobs)
        self.assertEqual(6, sum(1 for n, o, s in jobs if n == "hangemhigh" and o))   # midship, lockout, cyclotron, foundation, colossus, ascension
        self.assertIn(("ratrace", None, ()), jobs)
        self.assertEqual(self.jobs[0][0], "bloodgulch")   # the hosts first
        self.assertGreater(self.peak, 1)
        for host in ("bloodgulch", "hangemhigh"):
            table = set(mp_maps.mp_step_commands(host))
            mine = [(o, s) for n, o, s in self.jobs if n == host]
            ran = [x for o, s in mine if not o for x in table - set(s)] + [x for o, s in mine if o for x in o]
            self.assertEqual(sorted(ran), sorted(table), host)   # each MP step once: vehicles-zanzibar stays with its host
        self.assertIn("vehicles-zanzibar", [x for n, o, s in self.jobs if n == "bloodgulch" and not o for x in set(mp_maps.mp_step_commands("bloodgulch")) - set(s)])

    def test_the_arena_jobs_keep_the_thread_budget(self):
        import bake_limits
        saved = bake_limits.budget
        bake_limits.budget = lambda logical=None, reserve=None: 2   # #314: two threads in all
        try:
            bm.build_batches(["bloodgulch", "hangemhigh"])
        finally:
            bake_limits.budget = saved
        self.assertLessEqual(self.peak, 2)
        self.assertEqual(10, len(self.jobs))   # 2 hosts + 8 arenas, two at a time

    def test_an_only_list_without_the_arena_steps_makes_no_arena_job(self):
        bm.build_batches(["bloodgulch"], only={"mp-nav"})
        self.assertEqual([("bloodgulch", {"mp-nav"}, ())], self.jobs)


class BuildFilter(unittest.TestCase):
    def phase_counts(self, lock):
        """Steps run per phase, with chunk_vis_locked answering `lock` (#310: None = no lock for the map, [] = every BSP covered, a list = the
        BSPs the lock does not cover)."""
        ran = []
        saved = (bm.run, bm.run_exclusive, bm.record_bake, bm.check_cs_patch, bm.steps, bm.chunk_vis_locked)
        table = {s: ["x"] for s in ("bsp", "object-lights", "audio", "campaign", "sfx", "chunk-vis", "models")}
        try:
            bm.run = lambda command, env=None: ran.append("run")
            bm.run_exclusive = lambda command: ran.append(("excl", tuple(command)))
            bm.record_bake = lambda *a: None
            bm.check_cs_patch = lambda name: ()
            bm.steps = lambda name: dict(table)
            bm.chunk_vis_locked = lambda name: lock
            out, excl = [], []
            for phase in bm.PHASES:
                ran.clear()
                bm.build("a30", None, False, False, phase)
                out.append((phase, len(ran)))
                excl += [r[1] for r in ran if isinstance(r, tuple)]
        finally:
            bm.run, bm.run_exclusive, bm.record_bake, bm.check_cs_patch, bm.steps, bm.chunk_vis_locked = saved
        return out, excl

    def test_build_runs_only_the_steps_of_its_phase_in_table_order(self):
        # an unlocked map (no chunk-vis lock): P4 runs its producer once, as before #310
        out, excl = self.phase_counts(None)
        self.assertEqual([("P0", 2), ("P1", 1), ("P2a", 1), ("P2b", 1), ("P2c", 1), ("P3", 0), ("P4", 1)], out)
        self.assertEqual([("x",)], excl)

    def test_a_locked_map_skips_the_chunk_vis_producer_and_a_partial_lock_bakes_only_the_rest(self):
        # #310: the lock covers every BSP -> P4 runs nothing; the other phases are unchanged
        out, excl = self.phase_counts([])
        self.assertEqual([("P0", 2), ("P1", 1), ("P2a", 1), ("P2b", 1), ("P2c", 1), ("P3", 0), ("P4", 0)], out)
        self.assertEqual([], excl)
        out, excl = self.phase_counts(["a30_b"])   # one outdoor BSP the lock does not cover: only that one, by --bsp
        self.assertEqual(("P4", 1), out[-1])
        self.assertEqual([("x", "--bsp", "a30_b")], excl)


if __name__ == "__main__":
    unittest.main()
