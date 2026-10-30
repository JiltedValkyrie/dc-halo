"""The save key is the package's LAYOUT id (convert_campaign.py layout_trailer, src/campaign.c campaign_load), not the file hash: a re-encoded sound (a new clip length) must not
refuse every save, and a change to anything a save indexes (spawns, tracks, instructions, doors, globals ...) must. The audit of what a duration can touch: it is only the float
operand of a sound_time predicate (conversation lines, sound_impulse_time) and of a sleep_until timeout; no branch, wait target or table index is computed from it."""
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import convert_campaign as cc  # noqa: E402


def parts(code_value=30.0, pred_value=45.0, spawns=1, globals_=(0.0,), opcode=1):
    volumes = [struct.pack("<32s15f", b"v", *([0.0] * 15))]
    code = [[opcode, 0, 0, 0, code_value], [2, 0, 0, 0, 0.0]]
    pred = [[1, 0, pred_value]]
    spawn_rows = [struct.pack(cc.SPAWN_ROW, *([0] * 9), *([0.0] * 4), 0, *([0.0] * 24), 0) for _ in range(spawns)]
    return [volumes, [], [], spawn_rows, [], [struct.pack("<3I32s", 0, 2, 0, b"t")], code, pred, [struct.pack("<f", g) for g in globals_]]


def build(durations, **kw):
    p = parts(**kw)
    code, pred = p[6], p[7]
    if durations:
        code[0][4] = cc.Dur(code[0][4])
        pred[0][2] = cc.Dur(pred[0][2])
    p[6] = [struct.pack("<4If", *i) for i in code]
    p[7] = [struct.pack("<2If", *i) for i in pred]
    return cc.pack_package(p, [], 0, layout={6: cc.neutral_rows("<4If", code), 7: cc.neutral_rows("<2If", pred)})


def ids(package):
    return package[-4:], package[12:16]   # layout id, file hash


class Synthetic(unittest.TestCase):
    def test_a_changed_duration_keeps_the_id_and_changes_the_hash(self):
        a, b = build(True, code_value=30.0, pred_value=45.0), build(True, code_value=61.0, pred_value=90.0)
        self.assertEqual(ids(a)[0], ids(b)[0])
        self.assertNotEqual(ids(a)[1], ids(b)[1])

    def test_a_plain_constant_is_not_a_duration(self):
        a, b = build(False, code_value=30.0), build(False, code_value=31.0)
        self.assertNotEqual(ids(a)[0], ids(b)[0])

    def test_structure_changes_the_id(self):
        base = ids(build(True))[0]
        self.assertNotEqual(base, ids(build(True, opcode=3))[0])          # an instruction moved / changed
        self.assertNotEqual(base, ids(build(True, spawns=2))[0])          # an extra spawn
        self.assertNotEqual(base, ids(build(True, globals_=(0.0, 1.0)))[0])
        self.assertNotEqual(base, ids(build(True, globals_=(5.0,)))[0])

    def test_read_package_accepts_the_trailer(self):
        import tempfile
        with tempfile.TemporaryDirectory() as tmp:
            path = Path(tmp) / "x.dccp"
            path.write_bytes(build(True))
            self.assertEqual(1, len(cc.read_package(path)["spawns"]))


class Wiring(unittest.TestCase):
    def test_runtime_reads_it(self):
        src = (ROOT / "src/campaign.c").read_text(encoding="utf-8", errors="replace")
        self.assertIn("c->package_id=trailer_bytes ? trailer : h.hash;", src)
        self.assertIn("Campaign: layout id %08lx, package hash %08lx", src)


class RealMaps(unittest.TestCase):
    def test_two_compiles_agree(self):
        import campaign_maps
        done = 0
        for name in ("c10", "a30"):
            directory = ROOT / "assets_build" / name
            if not (directory / "campaign/inventory.json").exists():
                continue
            module = campaign_maps.load(name)
            out = []
            for _ in range(2):
                report = {}
                cc.package(directory, None, module, dry_run=True, report=report)
                out.append(report["files"][f"{name}.dccp"])
            self.assertEqual(out[0], out[1], name)
            self.assertEqual(len(out[0]), struct.unpack_from(cc.HEADER, out[0], 0)[2] + 4)
            done += 1
        if not done:
            self.skipTest("no built campaign map")

    def test_longer_clips_keep_the_id_of_a_real_map(self):
        import campaign_maps
        directory = ROOT / "assets_build" / "c10"
        if not (directory / "campaign/inventory.json").exists() or not (directory / "audio_manifest.json").exists() and not any(directory.parent.glob("audio*/audio_manifest.json")):
            self.skipTest("c10 not built")
        module = campaign_maps.load("c10")
        base = {}
        cc.package(directory, None, module, dry_run=True, report=base)
        original = cc.scripted_sound_durations
        try:
            cc.scripted_sound_durations = lambda manifest, name: {k: v + 7 for k, v in original(manifest, name).items()}
            longer = {}
            cc.package(directory, None, module, dry_run=True, report=longer)
        finally:
            cc.scripted_sound_durations = original
        a, b = base["files"]["c10.dccp"], longer["files"]["c10.dccp"]
        self.assertEqual(a[-4:], b[-4:])
        self.assertNotEqual(a[12:16], b[12:16])   # the package hash did see the longer clips


if __name__ == "__main__":
    unittest.main()
