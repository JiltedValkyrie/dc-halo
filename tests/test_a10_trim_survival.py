"""P0 RAM piece (a10 actor + body graph trim, `convert_anims.py --a10-trim`): what an a10 scene, script or AI actor plays must survive the trim.

Host data only (assets_build/a10: anims_whole.pak = the untrimmed bake (--no-a10-trim), anims.pak = the shipped trimmed one; tests skip when absent).
Why the baked cutscenes are safe: their clips are copied into campaign/cinematic_anims.pak (cinematic_anims.json lists them with graph + name) and played from a separate
blob (level.c model_t.cinema_blob), never from the graph the trim shrinks; custom animations are their own pak row (CUSTOM_KEY | antr) appended to the graph at load.
What the trim must keep in the BASE graphs (all by clip name, DCN2 table order is renumbered but names are stable):
  * every stand / alert / crouch idle, move and turn clip (convert_anims.CINEMATIC_SEATS x CINEMATIC_ACTIONS: the baked recorded movement; rule 5),
  * the cryo tube seat clips of the Chief ('ct-driver': the step-out of the cryotube in a10a),
  * the Chief's clips the nine other maps' lean body also keeps (their intersection),
  * every trimmed clip name is a name of the reference graph (nothing invented), and the non graph rows keep their keys."""
import json
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
A10 = ROOT / "assets_build" / "a10"
REF, TRIM = A10 / "anims_whole.pak", A10 / "anims.pak"   # whole = `convert_anims.py --map a10 --no-a10-trim --out-name anims_whole.pak`; the shipped (trimmed) pak
OTHERS = ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40")
GRAPH_KEY = 0x80000000
# 2026-11-15: the held skull's first-person arm set (weaponsallp, 5 clips) is written by tools/assets/skull_model.py (#331b, 04cd92ea) into the
# TRIMMED anims.pak only; anims_whole.pak (convert_anims --no-a10-trim) has no such graph. Known, not a trim loss.
TRIM_ONLY = {0x0F000001: "first-person arm set (held skull, #331b)"}
CINEMATIC_SEATS = ("stand", "alert", "crouch")
CINEMATIC_ACTIONS = ("idle", "move-front", "move-back", "move-left", "move-right", "turn-left", "turn-right")


def rows(path):
    b = path.read_bytes()
    n = struct.unpack_from("<I", b, 4)[0]
    return b, {struct.unpack_from("<I", b, 8 + 12 * i)[0]: (struct.unpack_from("<I", b, 12 + 12 * i)[0], struct.unpack_from("<I", b, 16 + 12 * i)[0]) for i in range(n)}


def clip_names(b, off, size):
    blob = b[off:off + size]
    nodes, count = struct.unpack_from("<HH", blob, 4)
    table = 64 + ((nodes * 2 + 3) & ~3)
    return [struct.unpack_from("<32s", blob, table + 48 * i)[0].split(b"\0")[0].decode("latin-1") for i in range(count)]


def graphs(path):
    b, r = rows(path)
    return {k & 0x0FFFFFFF: clip_names(b, *r[k]) for k in r if k & 0xF0000000 == GRAPH_KEY and r[k][1] > 64}


def movement(name):
    parts = name.split("%")[0].split(" ")
    return len(parts) >= 3 and parts[0] in CINEMATIC_SEATS and parts[-1] in CINEMATIC_ACTIONS


@unittest.skipUnless(REF.is_file() and TRIM.is_file(), "needs the two baked copies of a10's anims.pak (convert_anims.py --map a10 [--a10-trim] --out-name ...)")
class A10TrimSurvival(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.ref, cls.trim = graphs(REF), graphs(TRIM)

    def test_the_same_graphs_and_only_known_names(self):
        self.assertEqual(sorted(self.ref), sorted(k for k in self.trim if k not in TRIM_ONLY))
        for at, names in self.trim.items():
            if at in TRIM_ONLY: continue
            self.assertTrue(set(names) <= set(self.ref[at]), f"graph {at}: a name the reference does not have")

    def test_recorded_movement_clips_survive_in_every_trimmed_graph(self):
        checked = 0
        for at, names in self.trim.items():
            if at in TRIM_ONLY: continue
            if len(names) == len(self.ref[at]) or len(self.ref[at]) == 195:
                continue   # not trimmed; the Chief's body graph (195 clips) is trimmed lean on every map: his baked-scene movement plays from the scene's own copies (cinematic_anims.pak)
            want = [n for n in self.ref[at] if movement(n)]
            missing = [n for n in want if n not in names]
            self.assertEqual([], missing, f"graph {at} lost recorded-movement clips")
            checked += 1
        self.assertGreaterEqual(checked, 4)   # marine, captain, elite, grunt

    def test_the_cryo_seat_clips_of_the_chief_survive(self):
        cryo = [n for at, names in self.ref.items() for n in names if "ct-driver" in n.lower()]
        self.assertTrue(cryo, "no ct-driver clips in a10's graphs?")
        kept = {n for names in self.trim.values() for n in names}
        self.assertEqual([], [n for n in cryo if n not in kept])

    def test_the_chief_keeps_what_every_other_maps_lean_body_keeps(self):
        body = [at for at, names in self.ref.items() if len(names) == 195]   # the whole cyborg graph (195 clips)
        self.assertEqual(1, len(body))
        common = None
        for m in OTHERS:
            p = ROOT / "assets_build" / m / "anims.pak"
            if not p.is_file():
                continue
            b, r = rows(p)
            for k in r:
                if k & 0xF0000000 == GRAPH_KEY and r[k][1] > 64:
                    names = clip_names(b, *r[k])
                    if {"stand landing-dead", "stand airborne-dead", "s-kill front gut"} <= set(names) and "alert unarmed idle%1" in names:   # the Chief graph of that map
                        if len(names) < 195 and set(names) <= set(self.ref[body[0]]):
                            core = {n for n in names if n.split(" ")[0] in ("stand", "alert", "crouch", "s-ping", "s-kill", "h-ping", "h-kill")}   # not the vehicle seats: a10 has no Banshee (B-driver)
                            common = core if common is None else common & core
        self.assertTrue(common, "no other map's lean Chief graph found")
        self.assertEqual([], sorted(common - set(self.trim[body[0]])))

    def test_cutscene_clips_live_in_their_own_pak(self):
        scenes = json.loads((A10 / "campaign" / "cinematic_anims.json").read_text(encoding="utf-8"))
        pak = (A10 / "campaign" / "cinematic_anims.pak").stat().st_size
        self.assertGreater(pak, 0)
        self.assertGreater(sum(s["bytes"] for s in scenes), 0)
        self.assertTrue(all(c["frames"] > 0 for s in scenes for c in s["clips"]))   # every scene clip has its own data

    # scholar's F116 list: the in-level scripted clips and the x30 throw scene. Each is a scene copy (cinematic_anims.json), still a base-graph clip, or not an anims.pak clip at all
    # (a custom row / another antr): the trim may only ever remove a base-graph clip that is NOT on this list AND not copied into the scene catalog.
    NAMED = ("pilot_fidget01", "pilot_fidget02", "pilot_fidget03", "inspect_console_a", "inspect_console_b", "how_did_they", "well_thats_it_then", "pchair-driver unarmed idle%0",
             "pchair-driver unarmed idle%2", "ct-driver unarmed idle", "cryo_assistant", "cryo_technician", "give_weapon", "clip02-grabedandthrown", "clip01-throwandshoot", "aye_aye_sir")

    def test_the_named_in_level_clips_survive(self):
        scenes = json.loads((A10 / "campaign" / "cinematic_anims.json").read_text(encoding="utf-8"))
        catalog = {c["name"].lower() for s in scenes for c in s["clips"]}
        ref = {n.lower() for v in self.ref.values() for n in v}
        trim = {n.lower() for v in self.trim.values() for n in v}
        lost = [n for n in self.NAMED if n.lower() in ref and n.lower() not in trim and n.lower() not in catalog]
        self.assertEqual([], lost)   # a base-graph clip dropped by the trim must at least live in the scene catalog
        for n in ("pilot_fidget01", "pilot_fidget02", "pilot_fidget03"):
            self.assertIn(n, trim)   # the pilot's fidgets are kept in the base graph as well (script plays, not only the baked scene)
        for n in ("clip02-grabedandthrown", "clip01-throwandshoot", "aye_aye_sir"):
            self.assertIn(n, catalog)   # the x30 throw scene is baked in cinematic_anims.pak, not in the trimmed graph

    def test_the_saving_is_the_measured_one(self):
        ref_total = sum(sz for _, sz in rows(REF)[1].values())
        trim_total = sum(sz for _, sz in rows(TRIM)[1].values())
        self.assertGreater(ref_total - trim_total, 1_000_000)   # 1.1 MB: marine 224, captain 48, elite 286, grunt 151, Chief 423 KB


if __name__ == "__main__":
    unittest.main()


class CryoSeatOnlyWhereThereIsACryoTube(unittest.TestCase):
    """F117: the Chief keeps the CT-driver clips (41 KB) only on a map with a cryotube machine (level.c campaign_cryo_model: a10 only); the nine others drop them."""

    def test_source_gate(self):
        src = (ROOT / "tools/assets/convert_anims.py").read_text(encoding="utf-8")
        self.assertIn("(CRYO_SEAT if CRYO_MAP else None)", src)
        self.assertIn('t.path.lower().endswith("devices\\\\cryotube\\\\cryotube")', src)   # the converter's source text has two backslashes per separator

    def test_only_a10_has_the_cryotube_model(self):
        for m in ("a30", "a50", "b30", "b40", "c10", "c20", "c40", "d20", "d40"):
            p = ROOT / "assets_build" / m / "models.json"
            if p.is_file():
                self.assertFalse([r for r in json.loads(p.read_text(encoding="utf-8")) if r["name"].lower().endswith("devices\\cryotube\\cryotube")], m)
