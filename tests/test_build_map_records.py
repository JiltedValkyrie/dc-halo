import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools" / "assets"))


class RetakeFingerprint(unittest.TestCase):
    def test_only_the_other_maps_files_are_read_again(self):
        import bake_reuse

        before = {"version": 1, "sources": {"a.py": "x"}, "externals": {"b30/anims.pak": "old"}}
        record = {"stamp": bake_reuse.stamp_of(before), "parts": before}
        with mock.patch.object(bake_reuse, "externals_part",
                               return_value={"b30/anims.pak": "new"}):
            taken = bake_reuse.retake_externals(record, "bloodgulch", {}, object())
        self.assertEqual(taken["parts"]["externals"], {"b30/anims.pak": "new"})
        self.assertEqual(taken["parts"]["sources"], before["sources"])
        self.assertNotEqual(taken["stamp"], record["stamp"])
        self.assertEqual(record["parts"]["externals"], {"b30/anims.pak": "old"})

    def test_the_build_keeps_the_hasher_of_the_plan(self):
        import build_map

        hasher = object()
        records = {"bloodgulch": ({"stamp": "plan"}, hasher)}
        with mock.patch.object(build_map, "steps", return_value={"tags": "cmd"}), \
                mock.patch.object(build_map.bake_reuse, "retake_externals",
                                  return_value={"stamp": "retaken"}) as taken:
            build_map.retake_fingerprint(records, "bloodgulch")
        self.assertEqual(records["bloodgulch"], ({"stamp": "retaken"}, hasher))
        taken.assert_called_once_with({"stamp": "plan"}, "bloodgulch", {"tags": "cmd"}, hasher)


if __name__ == "__main__":
    unittest.main()
