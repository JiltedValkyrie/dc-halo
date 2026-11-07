"""Native stock map table: agrees with the bake list and the runtime map list. Facts only, no retail data."""
from pathlib import Path
import re
import sys
import unittest

from tools.net import opence_stage as stage

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools/assets"))
import mp_maps  # noqa: E402

ROW = re.compile(r'\{"(\w+)","([^"]+)",\{((?:0x[0-9a-f]{2},?){32})\},(\d+),(\d),(\d),(\d)\},')


def rows():
    return [m.groups() for m in ROW.finditer((ROOT / "src/net/copyleft/opence_stock_maps.inc").read_text())]


class StockMaps(unittest.TestCase):
    def test_same_order_as_bake_and_runtime(self):
        names = [r[0] for r in rows()]
        self.assertEqual(names, list(mp_maps.MP_MAPS))
        self.assertEqual(tuple(names), stage.STOCK_MAPS)
        map_c = (ROOT / "src/map.c").read_text()
        table = map_c[map_c.index("static const map_mp_t mp_maps"):]
        self.assertEqual(re.findall(r'\{ \{ "(\w+)"', table)[:13], names)
        self.assertEqual([int(r[3]) for r in rows()], list(range(13)))

    def test_scenarios_and_digests(self):
        digests = set()
        for name, scenario, digest, _, *_ in rows():
            self.assertEqual(scenario, f"levels\\\\test\\\\{name}\\\\{name}")
            digests.add(digest)
        self.assertEqual(len(digests), 13)
        header = (ROOT / "src/net/copyleft/opence_content.h").read_text()
        self.assertIn("#define OPENCE_STOCK_MAPS 13u", header)

    def test_audited_flags(self):
        flags = {r[0]: tuple(int(x) for x in r[4:]) for r in rows()}
        self.assertEqual({k for k, v in flags.items() if v[0]}, {"bloodgulch", "sidewinder"})
        self.assertEqual({k for k, v in flags.items() if v[1]}, {"carousel"})
        self.assertEqual({k for k, v in flags.items() if v[2]}, {"ratrace"})

    def test_custom_map_has_no_stage(self):
        for name in ("deathisland", "custom_pack", "midship", "a10", "../bloodgulch"):
            with self.assertRaises(ValueError):
                stage.build(ROOT / "no-such-stage", name, ROOT / "no.map", ROOT / "no.json")


if __name__ == "__main__":
    unittest.main()
