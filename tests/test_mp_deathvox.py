"""F15.y (her order 2026-11-03): MULTIPLAYER death voices. tools/assets/mp_deathvox.py (the MP maps' aivox step; aivox.py and h2snd.py untouched),
src/mp_deathvox.h (tests/mp_deathvox_test.c) and its level.c wiring (MP ELF only). OpenCE units/unit_dialogue.c:733-809, objects/damage.c:1309-1316, :2133-2145."""
import os
import re
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))
sys.path.insert(0, str(ROOT / "tools" / "audio"))
sys.path.insert(0, str(ROOT))   # `tests` is a namespace package of the repo root: the shard runner starts in tests/
from tests import test_mp_engine as tme  # noqa: E402  (the host compiler and SH4ZAM lookup only: no test class imported)

import aivox  # noqa: E402
import build_map  # noqa: E402
import mp_deathvox as dv  # noqa: E402
import mp_maps  # noqa: E402


def snd(ms=2000, channels=1, cls=aivox.UNIT_DIALOG):
    return dict(cls=cls, ms=ms, channels=channels, versions=[], chunked=0, path="")


def entries(tag, n, size=4000, rate=11025):
    return [dict(tag=tag, perm=f"p{k}", size=size + k, rate=rate, channels=1, samples=(size + k) * 2, offset=0, pak="aivox", data=b"\1" * (size + k)) for k in range(n)]


class MpDeathVoxHost(unittest.TestCase):
    def run_c(self, flags):
        inc = tme.sh4zam_include()
        if not tme.CC or not inc:
            self.skipTest("needs a host compiler and SH4ZAM")
        with tempfile.TemporaryDirectory() as tmp:
            exe = Path(tmp) / "t.exe"
            subprocess.run([tme.CC, "-std=c11", "-fasm", "-O2", *flags, "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src"), "-I", str(inc),
                            str(ROOT / "tests" / "mp_deathvox_test.c"), "-lm", "-o", str(exe)], check=True)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
        self.assertIn("mp_deathvox: 0 failures", run.stdout)

    def test_rules_strict(self):
        self.run_c([])

    def test_rules_dc_math_flags(self):
        self.run_c(["-ffast-math", "-ffp-contract=fast", "-fno-math-errno"])


class MpDeathVoxBake(unittest.TestCase):
    def test_mp_maps_only_and_the_campaign_tools_untouched(self):
        for name in mp_maps.MP_MAPS:
            t = build_map.steps(name)
            self.assertEqual(t["aivox"], ["tools/assets/mp_deathvox.py", "--map", name])
            self.assertEqual(t["audio"][t["audio"].index("--categories") + 1], "sfx,aivox", name)   # the player unit's class 19 sounds -> the aivox pak
            self.assertLess(list(t).index("audio"), list(t).index("aivox"))
            self.assertLess(list(t).index("aivox"), list(t).index("sfx"))   # the blocks before sfx_areas merges them
        for name in build_map.BUILDABLE:
            t = build_map.steps(name)
            self.assertEqual(t["aivox"][0], "tools/assets/aivox.py", name)
        for tool in ("aivox.py", "h2snd.py"):
            self.assertNotIn("mp_deathvox", (ROOT / "tools/assets" / tool).read_text(encoding="utf-8"), tool)

    def test_male_full_set(self):   # her order: every permutation (deathquiet 7, deathviolent 16)
        slots = {14: 235, 15: 236, 16: 236, 18: 236, 19: 236}
        v = dv.male_voice(slots, {235: snd(2315), 236: snd(2566)}, {235: entries(235, 7), 236: entries(236, 16)})
        self.assertEqual([s["voc"] for s in v["slots"]], [14, 15, 16, 18, 19])
        self.assertTrue(all(s["exact"] for s in v["slots"]))
        self.assertEqual({t: len(e) for t, e in v["tags"].items()}, {235: 7, 236: 16})
        self.assertEqual(v["slots"][0]["ticks"], 2315 * 30 // 1000)
        self.assertEqual(v["name"], dv.MALE_BLOCK)
        self.assertIsNone(dv.male_voice(slots, {235: snd(), 236: snd()}, {}))   # audio converted without the aivox category
        self.assertIsNone(dv.male_voice(slots, {235: snd(channels=2), 236: snd(cls="weapon fire")}, {235: entries(235, 1), 236: entries(236, 1)}))
        v = dv.male_voice({15: 236}, {236: snd()}, {236: entries(236, 3)})   # quiet falls back to violent (dialogue_vocalization_lookup[14] = 15)
        self.assertEqual([(s["voc"], s["exact"]) for s in v["slots"]], [(14, False), (15, True), (16, False), (18, False), (19, False)])

    def fake_bank(self):
        return {r"20_cry\dth_slnt": [(str(k), f"q{k}") for k in range(1, 7)],
                r"20_cry\dth": [(str(k), f"v{k}") for k in (1, 10, 11, 2, 3, 4)] + [("dthhd1", "x")],
                r"20_cry\dth_mjr": [(str(k), f"m{k}") for k in range(1, 5)],
                r"20_cry\dth_fall": [("1", "f1"), ("2", "f2"), ("3", "f3"), ("dthslnt1", "x")]}

    def test_female_pick(self):   # Scholar 11-03: quiet dth_slnt x3, violent dth x3 + dth_mjr x1, falling dth_fall x1 = 8 clips
        got = dv.female_pick(self.fake_bank())
        self.assertEqual([p for _l, _lab, p in got["quiet"]], ["q1", "q2", "q3"])
        self.assertEqual([p for _l, _lab, p in got["violent"]], ["v1", "v2", "v3", "m1"])
        self.assertEqual([p for _l, _lab, p in got["falling"]], ["f3"])
        self.assertEqual(sum(len(v) for v in got.values()), 8)
        bank = self.fake_bank()
        bank[r"20_cry\dth_fall"] = [("1", "f1")]
        with self.assertRaises(dv.DeathVoxError):
            dv.female_pick(bank)

    def model(self, female=True):
        male = dv.male_voice({14: 235, 15: 236, 16: 236, 18: 236, 19: 236}, {235: snd(), 236: snd()}, {235: entries(235, 7), 236: entries(236, 16)})
        clips = {"quiet": [(b"\2" * 9000, 18000, 22050)] * 3, "violent": [(b"\3" * 12000, 24000, 22050)] * 4, "falling": [(b"\4" * 9000, 18000, 22050)]}
        return dv.model_of([male, dv.female_voice(clips) if female else None], ["bloodgulch"])

    def test_dcav_and_blocks(self):
        model = self.model()
        data = aivox.pack_dcav(model)
        d = aivox.read_dcav(data)
        self.assertEqual([v["name"] for v in d["voices"]], [dv.MALE_BLOCK, dv.FEMALE_BLOCK])
        self.assertEqual(d["variants"], [])   # no actor binds a voice: voice_event's aivox path stays silent in a match
        self.assertFalse(any(v["ally"] for v in d["voices"]))
        fem = d["slots"][d["voices"][1]["first"]:d["voices"][1]["first"] + d["voices"][1]["count"]]
        self.assertEqual([(s["voc"], s["tag"] - dv.FEMALE_TAG_BASE) for s in fem], [(14, 0), (15, 1), (16, 2), (18, 1), (19, 1)])
        self.assertEqual(fem[0]["ticks"], 18000 * 30 // 22050)
        self.assertLess(dv.FEMALE_TAG_BASE + 3, 0x4F560000)   # apart from h2snd's OUTPOST tags
        blocks, clips = aivox.play_blocks_json(model, "aivox/clips.dat")
        self.assertEqual([b["name"] for b in blocks["blocks"]], [dv.MALE_BLOCK, dv.FEMALE_BLOCK])   # no _c chatter block: deaths are involuntary
        self.assertTrue(all(b["bsps"] == ["bloodgulch"] for b in blocks["blocks"]))   # counted in every area (sfx_areas tier plan)
        self.assertEqual({e["rate"] for e in blocks["blocks"][1]["entries"]}, {22050})
        self.assertEqual(len(clips), sum(e["size"] for b in blocks["blocks"] for e in b["entries"]))
        rep = dv.report_of(model)
        self.assertEqual([r["clips"] for r in rep["voices"]], [23, 8])
        self.assertEqual(rep["aica_bytes_per_bsp"], sum((e["size"] + 31) // 32 * 32 for b in blocks["blocks"] for e in b["entries"]))
        d = aivox.read_dcav(aivox.pack_dcav(self.model(female=False)))
        self.assertEqual([v["name"] for v in d["voices"]], [dv.MALE_BLOCK])   # no Halo 2 map: male only
        for name in (dv.MALE_BLOCK, dv.FEMALE_BLOCK):
            self.assertTrue(aivox.NAME_OK.match(name))
        hdr = (ROOT / "src/mp_deathvox.h").read_text(encoding="utf-8")
        self.assertIn(f'#define MP_DV_BLOCK_MALE "{dv.MALE_BLOCK}"', hdr)
        self.assertIn(f'#define MP_DV_BLOCK_FEMALE "{dv.FEMALE_BLOCK}"', hdr)


class MpDeathVoxWiring(unittest.TestCase):
    def setUp(self):
        self.lv = (ROOT / "src/level.c").read_text(encoding="utf-8")

    def mp_only(self, at):
        """`at` sits inside an open `#if DCE_MULTIPLAYER` (not its #else): the preprocessor stack at that line."""
        stack = []
        for line in self.lv[:self.lv.index(at)].split("\n"):
            if line.startswith("#if"):
                stack.append(line.strip())
            elif line.startswith("#else") and stack:
                stack[-1] = "#else of " + stack[-1]
            elif line.startswith("#endif") and stack:
                stack.pop()
        self.assertIn("#if DCE_MULTIPLAYER", stack, at[:60])

    def test_level_wiring(self):
        lv = self.lv
        for at in ("static void mp_deathvox_actor(const gameplay_actor_t *a);", "static void mp_deathvox_actor(const gameplay_actor_t *a) {",
                   "static void mp_deathvox_play(int p, int voc, const float at[3], int own) {", "static void mp_deathvox_sample(const mp_run_t *r) {",
                   '#include "mp_deathvox.h"', "static mp_dv_track_t mp_dv;", "if(mp_mode) { if(kind==GP_EVENT_ACTOR_DEAD"):
            self.mp_only(at)
        ve = lv[lv.index("static void voice_event(unsigned kind,uint32_t id,const float target[3]) {"):]
        ve = ve[:ve.index("\n}\n")]
        self.assertLess(ve.index("if(mp_mode)"), ve.index("aivox_die("))   # a match bot never reaches the campaign speech machine
        self.assertIn("!(a->death_flags&GP_HITF_SILENT)) mp_deathvox_actor(a); return; }", ve)
        died = lv[lv.index("static void mp_level_died(mp_run_t *r, int p) {"):]
        died = died[:died.index("\n}\n")]
        self.assertIn("if (p == 0) mp_deathvox_play(0, mp_dv_voc(gameplay.player.hit_ownerless, 0, 0, mp_dv_severe(&mp_dv, 0)), cam, 1);", died)
        step = lv[lv.index("static void mp_level_step(mp_run_t *r) {"):]
        step = step[:step.index("\n}\n")]
        self.assertLess(step.index("mp_level_died(r, p);"), step.index("mp_deathvox_sample(r);"))   # the death reads the record before this tick's sample
        self.assertLess(step.index("    if (m->game.over) {"), step.index("mp_deathvox_sample(r);"))
        self.assertIn("mp_dv_reset_all(&mp_dv);", lv)
        self.assertIn("        r->ready = 1;\n        mp_deathvox_report();\n", lv)   # one serial row a match (Parity 11-03)
        self.assertEqual(lv.count("MP DEATHVOX:"), 1)
        self.assertEqual(lv.count("mp_player_female(p)"), 1)   # the body's voice: Senior's gender bit (mp_loadout_female_mask)


if __name__ == "__main__":
    unittest.main()
