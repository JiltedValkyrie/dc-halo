"""#454: the senv wall reflection reads the r5g6b5 Forerunner interiors cube only behind DCE_SENV_R565=1 (default off), never another r5g6b5 cube."""
import os
import sys
import unittest
from pathlib import Path
from types import SimpleNamespace as NS

sys.path.insert(0, str(Path(__file__).resolve().parents[1] / "tools" / "assets"))
import env_reflect as er  # noqa: E402


def senv(cube_path, fmt, width=64, kind="bumped cube map", height=None):
    bd = {"type": "cube map", "format": fmt, "width": width, "height": height or width}
    cube = NS(path=cube_path, index=28, node={"bitmap data": [bd]})
    node = {"reflection cube map": NS(tag=cube), "reflection type": kind}
    return NS(cls="senv", tag=NS(node=node), path="levels\\c20\\shaders\\metal flat generic-copper")


FORERUNNER = "levels\\c20\\bitmaps\\cube map forerunner interiors"


class SenvR565(unittest.TestCase):
    def setUp(self):
        self._saved = os.environ.pop("DCE_SENV_R565", None)

    def tearDown(self):
        os.environ.pop("DCE_SENV_R565", None)
        if self._saved is not None:
            os.environ["DCE_SENV_R565"] = self._saved

    def test_default_off_keeps_the_bake(self):
        self.assertIsNone(er.world_env_source(senv(FORERUNNER, "r5g6b5")))

    def test_on_accepts_only_the_interiors_cube(self):
        os.environ["DCE_SENV_R565"] = "1"
        self.assertIsNotNone(er.world_env_source(senv(FORERUNNER, "r5g6b5")))
        self.assertIsNone(er.world_env_source(senv("levels\\a50\\bitmaps\\reflection grunt diffuse", "r5g6b5")))   # a50 / d20 circuits: no glass shares it, a new sphere map for 0.3 % of the triangles
        self.assertIsNone(er.world_env_source(senv(FORERUNNER, "r5g6b5", 64, height=32)))   # not a square cube: still refused
        self.assertIsNotNone(er.world_env_source(senv("levels\\a10\\bitmaps\\any", "dxt1")))   # the accepted formats are unchanged

    def test_models_never_take_it(self):
        os.environ["DCE_SENV_R565"] = "1"
        s = senv(FORERUNNER, "r5g6b5"); s.cls = "soso"
        self.assertIsNone(er.reflection_cube_source(s, "soso"))


if __name__ == "__main__":
    unittest.main()
