"""tools/recommended_refresh.py: her saved profile -> the shipped Recommended Settings file (envelope ours, content hers), read only on her folder."""
import json
import sys
import tempfile
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))
import recommended_refresh as rr  # noqa: E402


def profile(vid, name, **extra):
    return {"id": vid, "name": name, "created_utc": "2026-11-08T17:58:30+00:00", "schema": 3, "baseline": "b", "source_fingerprint": "b",
            "actors": [], "placements": [{"kind": "scenery", "block_index": 1, "model_tag": 2, "pos": [0, 0, 0], "offset": [-0.9, 0.0, 0.0]}],
            "spawns": [{"id": 4, "encounter": "e", "squad": "s", "disabled": True}], **extra}


class Refresh(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.TemporaryDirectory()
        self.addCleanup(self.tmp.cleanup)
        self.live = Path(self.tmp.name)
        (self.live / "versions").mkdir()
        (self.live / "versions" / "v1.json").write_text(json.dumps(profile("v1", "Saved 2026-11-08 12:58")), encoding="utf-8")
        (self.live / "project.json").write_text(json.dumps({"build_version_id": "v1", "working_version_id": "v1", "schema": 3, "versions": []}), encoding="utf-8")
        (self.live / "working.json").write_text(json.dumps(profile("v1", "Saved 2026-11-08 12:58", spawns=[])), encoding="utf-8")   # a newer, unsaved working copy: ignored

    def test_the_saved_version_is_the_source_and_only_the_envelope_changes(self):
        raw, vid, which = rr.source_of(self.live)
        self.assertEqual((vid, which), ("v1", "versions/v1.json"))
        out = rr.shipped_profile(raw, "a10", vid)
        self.assertEqual(out["name"], "Recommended Settings")
        self.assertEqual(out["id"][14], "5")
        self.assertNotEqual(out["id"], "v1")
        self.assertEqual({k: v for k, v in out.items() if k not in ("id", "name")}, {k: v for k, v in raw.items() if k not in ("id", "name")})   # content untouched, disabled spawn kept
        self.assertTrue(out["spawns"][0]["disabled"])

    def test_the_id_is_derived_per_map_and_version(self):
        raw, vid, _ = rr.source_of(self.live)
        self.assertEqual(rr.shipped_profile(raw, "a10", vid)["id"], rr.shipped_profile(raw, "a10", vid)["id"])
        self.assertNotEqual(rr.shipped_profile(raw, "a10", vid)["id"], rr.shipped_profile(raw, "a30", vid)["id"])
        self.assertNotEqual(rr.shipped_profile(raw, "a10", vid)["id"], rr.shipped_profile(raw, "a10", "v2")["id"])

    def test_without_a_saved_version_the_working_copy_is_used_and_a_missing_folder_is_skipped(self):
        (self.live / "versions" / "v1.json").unlink()
        raw, vid, which = rr.source_of(self.live)
        self.assertEqual(which, "working.json")
        self.assertIsNone(rr.source_of(self.live / "nowhere"))

    def test_the_live_folder_is_never_written(self):
        before = {p: p.read_bytes() for p in self.live.rglob("*") if p.is_file()}
        rr.source_of(self.live)
        self.assertEqual({p: p.read_bytes() for p in self.live.rglob("*") if p.is_file()}, before)


if __name__ == "__main__":
    unittest.main()
