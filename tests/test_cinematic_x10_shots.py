"""x10 space opening (ticks 0-1305, BSP 7 a10_space): the compiled cutscene pinned shot by shot against the scenario's own hsc (CE fidelity
plan Phase E). The expected events are derived HERE from scripts.json (x10 -> autumn_glory_1 -> autumn_glory_2, the bomber scripts inline),
not copied from the build, and compared with campaign/cinematics.bin: creates, destroys, camera keys (with OpenCE's whole second transitions),
recordings, teleports, scales and fades. The shots (camera keys of the source):

  S0  60- 240 autumn_glory_1a2  static; glory_halo + 6 bombers created, fade in 90
  S1 240- 340 autumn_glory_1b   180 tick move
  S2 340- 440 autumn_glory_1c   bomber_flight_1 (bombers 1, 2: recording 30)
  S3 440- 690 autumn_glory_1f   glory_halo destroyed at 440 (source tick, no Dreamcast shift); bomber_flight_2 (3, 4, 5)
  S4 690- 840 autumn_glory_2a / 2b  bombers re-created, bomber_flight_3; Keyes, crew, chairs, space_display created
  S5 840- 990 autumn_glory_2c   bomber_flight_6 at 940
  S6 990-1290 autumn_glory_2d   flight_cleanup + bomber_flight_4; space_crew_3 recording 29 at 1040; bomber_flight_5 at 1140
  S7 1290-1305 fade out 15; the bridge crew and display destroyed, x10 fades out 0 and switches to BSP 1

Skipped when the a10 campaign is not built."""
import json
from pathlib import Path
import struct
import sys
import unittest

ROOT = Path(__file__).resolve().parents[1]
CAMPAIGN = ROOT / "assets_build/a10/campaign"
sys.path.insert(0, str(ROOT / "tools/assets"))

NONE = 0xFFFFFFFF
INLINE = {"autumn_glory_1", "autumn_glory_2", "bomber_setup", "bomber_cleanup", "flight_cleanup"} | {f"bomber_flight_{i}" for i in range(1, 7)}


class Hsc:
    """A straight-line reader of the begin blocks above: (tick, call name, [argument values]) with sleeps advancing the tick."""

    def __init__(self, scripts):
        self.nodes = {n["datum"]: n for n in scripts["nodes"]}
        self.scripts = {e["name"]: e for e in scripts["expressions"] if e["category"] == "script"}

    def value(self, datum):
        r = self.nodes[datum]
        if not r["flags"] & 1:
            return None   # a nested call: (player0) and the like, not needed here
        if r.get("text"):
            return r["text"]
        v, kind = r["data"], r["type_id"]
        if kind == 6:
            return struct.unpack("<f", struct.pack("<I", v))[0]
        if kind == 7:
            return struct.unpack("<h", struct.pack("<H", v & 0xFFFF))[0]
        return v & 0xFFFF if v != NONE else -1

    def calls(self, datum):
        r = self.nodes[datum]
        child = self.nodes[r["child"]]
        args, nx = [], child["next"]
        while nx != NONE:
            args.append(nx)
            nx = self.nodes[nx]["next"]
        return child.get("text", ""), args, bool(r["flags"] & 2), r

    def run(self, name, tick, out, stop=None):
        root = self.scripts[name]["root"]
        fn, args, _, _ = self.calls(root)
        assert fn == "begin", name
        for a in args:
            r = self.nodes[a]
            if r["flags"] & 1:
                continue
            fn, sub, is_script, node = self.calls(a)
            if is_script:
                called = self.inventory_scripts[node["index_union"]]["name"]
                if called in INLINE:
                    tick = self.run(called, tick, out)
                else:
                    out.append((tick, called, []))
                continue
            vals = [self.value(s) for s in sub]
            if fn == "sleep":
                tick += vals[0]
                continue
            if stop and fn == stop[0] and vals == stop[1]:
                return tick
            out.append((tick, fn, vals))
        return tick


class X10ShotList(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        if not (CAMPAIGN / "cinematics.bin").exists() or not (CAMPAIGN / "scripts.json").exists():
            raise unittest.SkipTest("a10 campaign not built")
        from build_cinematics import camera_transition_ticks
        cls.inv = json.loads((CAMPAIGN / "inventory.json").read_text(encoding="utf-8"))
        cls.names = [r["name"] for r in cls.inv["object names"]]
        cls.cams = [c["name"] for c in cls.inv["cutscene camera points"]]
        cls.flags = cls.inv["cutscene flags"]
        hsc = Hsc(json.loads((CAMPAIGN / "scripts.json").read_text(encoding="utf-8")))
        hsc.inventory_scripts = cls.inv["scripts"]
        cls.source = []
        cls.end = hsc.run("x10", 0, cls.source, stop=("switch_bsp", [1]))
        data = (CAMPAIGN / "cinematics.bin").read_bytes()
        first, count = struct.unpack_from("<2I", data, 24)
        base = 24 + 16 * struct.unpack_from("<I", data, 8)[0]   # the scene table has as many rows as the header says (a10 has four since the handover scene)
        cls.events = [struct.unpack_from("<4I8f", data, base + i * 48) for i in range(first, first + count)]
        cls.camera_ticks = staticmethod(camera_transition_ticks)
        cls.report = json.loads((CAMPAIGN / "cinematics_report.json").read_text(encoding="utf-8"))

    def expected(self):
        """The compiled rows the hsc asks for: {(op, tick, name, detail)}."""
        from build_cinematics import CAMERA, CREATE, DESTROY, FADE, MOVE, RECORDING, SCALE
        live, out = set(), set()

        def named(i):
            return self.names[i]
        for tick, fn, v in self.source:
            if fn == "object_create_anew":
                out.add((CREATE, tick, named(v[0]), None)); live.add(named(v[0]))
            elif fn == "object_create_anew_containing":
                for n in self.names:
                    if v[0] in n:
                        out.add((CREATE, tick, n, None)); live.add(n)
            elif fn == "object_destroy":
                out.add((DESTROY, tick, named(v[0]), None)); live.discard(named(v[0]))
            elif fn == "object_destroy_containing":
                for n in sorted(live):
                    if v[0] in n:
                        out.add((DESTROY, tick, n, None)); live.discard(n)
            elif fn == "camera_set":
                out.add((CAMERA, tick, self.cams[v[0]], self.camera_ticks(v[1])))
            elif fn in ("fade_in", "fade_out"):
                out.add((FADE, tick, fn == "fade_out", max(0, v[3])))
            elif fn == "recording_play":
                out.add((RECORDING, tick, named(v[0]), v[1]))
            elif fn == "recording_kill":
                out.add((RECORDING, tick, named(v[0]), 0))
            elif fn == "object_teleport" and v[0] is not None:
                out.add((MOVE, tick, named(v[0]), tuple(round(c, 2) for c in self.flags[v[1]]["position"])))
            elif fn == "object_set_scale":
                out.add((SCALE, tick, named(v[0]), round(v[1], 3)))
        return out

    def compiled(self, wanted):
        from build_cinematics import CAMERA, CREATE, DESTROY, FADE, MOVE, RECORDING, SCALE
        names = {n for _, _, n, _ in wanted if isinstance(n, str)}
        out = set()
        for tick, op, arg, aux, *v in self.events:
            if tick > self.end:
                break
            if op == CAMERA and arg < len(self.cams) and self.cams[arg].startswith("autumn_glory"):
                out.add((CAMERA, tick, self.cams[arg], int(v[7])))
            elif op == FADE:
                out.add((FADE, tick, bool(arg), aux))
            elif op in (CREATE, DESTROY) and arg < len(self.names) and self.names[arg] in names:
                out.add((op, tick, self.names[arg], None))
            elif op == RECORDING and arg < len(self.names) and self.names[arg] in names:
                out.add((RECORDING, tick, self.names[arg], int(v[0])))
            elif op == MOVE and arg < len(self.names) and self.names[arg] in names:
                out.add((MOVE, tick, self.names[arg], tuple(round(c, 2) for c in v[:3])))
            elif op == SCALE and arg < len(self.names) and self.names[arg] in names:
                out.add((SCALE, tick, self.names[arg], round(v[0], 3)))
        return out

    def test_source_shot_list(self):
        """The hsc itself (guards the reader): the space opening ends at 1305 and its camera keys are the eight autumn_glory shots."""
        self.assertEqual(self.end, 1305)
        cams = [(t, self.cams[v[0]], v[1]) for t, fn, v in self.source if fn == "camera_set"]
        self.assertEqual(cams, [(60, "autumn_glory_1a2", 0), (240, "autumn_glory_1b", 200), (340, "autumn_glory_1c", 200),
                                (440, "autumn_glory_1f", 375), (690, "autumn_glory_2a", 0), (690, "autumn_glory_2b", 300),
                                (840, "autumn_glory_2c", 300), (990, "autumn_glory_2d", 300)])
        halo = [(t, fn) for t, fn, v in self.source if fn.startswith("object_") and v and v[0] == self.names.index("glory_halo")]
        self.assertEqual(halo, [(60, "object_create_anew"), (440, "object_destroy"), (690, "object_destroy")])
        self.assertFalse([1 for _, fn, _ in self.source if fn == "battle_start"], "x10 never starts the Covenant battle ships")

    def test_compiled_matches_the_hsc(self):
        from build_cinematics import CAMERA
        want = self.expected()
        # DREAMCAST ADAPTATION (build_cinematics compile_scene): the first camera key is also seeded at tick 0, so the 60 black pre-roll
        # ticks render from a valid eye; the source sets no camera before autumn_glory_1.
        first = min((r for r in want if r[0] == CAMERA), key=lambda r: r[1])
        want.add((CAMERA, 0, first[2], 0))
        got = self.compiled(want)
        self.assertEqual(sorted(want - got, key=str), [], "in the hsc, missing from cinematics.bin")
        self.assertEqual(sorted(got - want, key=str), [], "in cinematics.bin, not in the hsc")

    def test_halo_lives_60_to_440(self):
        from build_cinematics import CREATE, DESTROY
        halo = self.names.index("glory_halo")
        rows = [(t, op) for t, op, arg, *_ in self.events if arg == halo and op in (CREATE, DESTROY) and t <= self.end]
        self.assertEqual(rows[:2], [(60, CREATE), (440, DESTROY)])
        self.assertNotIn("halo_first_destroy_tick", self.report["scenes"][0], "the 2026-10-14 Dreamcast shift is gone")

    def test_every_bomber_flight_is_baked(self):
        """recording_play of a bomber (recording 30) has its baked vehicle path (VPATH) on the same tick: the bombers fly, not hang."""
        from build_cinematics import RECORDING, VPATH
        recs = {(t, arg) for t, op, arg, aux, *v in self.events if op == RECORDING and v[0] == 30 and t <= self.end}
        paths = {(t, arg) for t, op, arg, *_ in self.events if op == VPATH and t <= self.end}
        self.assertEqual(len(recs), 12)   # flights 1, 2, 3, 6, 4, 5: 2 + 3 + 3 + 1 + 2 + 1
        self.assertEqual(recs - paths, set())

    def test_space_models_resident_and_cards_only_from_the_profile(self):
        from build_cinematics import CREATE, REPRESENTATION
        models = set(self.report["scenes"][0]["models_by_bsp"]["7"])
        created = {aux for t, op, arg, aux, *_ in self.events if op == CREATE and 60 <= t < self.end and arg < 0x8000}
        self.assertEqual(created - models, set())
        self.assertIn(1689, created)   # the ring, a mesh (no card request)
        cards = {self.names[arg] for t, op, arg, aux, *_ in self.events if op == REPRESENTATION and aux == 2 and t <= self.end}
        chosen = {a["object_name"] for a in self.report["cutscene_profile"].get("actor_overrides", [])
                  if a.get("representation") == "card" and a.get("scene") == "x10"}
        self.assertEqual(cards - chosen, set(), "a card in the space opening that the pinned editor version did not ask for")


if __name__ == "__main__":
    unittest.main()
