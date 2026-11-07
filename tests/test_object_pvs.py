"""F103a: object_pvs_set_object / object_pvs_activate / object_pvs_clear (objects.c:550, :575; players.c:1797-1847) compile to CAMP_OBJECT aux PVS_SET / PVS_CLEAR, the campaign keeps
one activating object in the revert snapshot, and the level's coarse_vis -2 (dormancy) is the player's PVS row OR that object's row; a sight test (-1) never takes it."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class ObjectPvs(unittest.TestCase):
    def test_converter_and_campaign(self):
        cc = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8")
        self.assertIn('elif name in ("object_pvs_set_object", "object_pvs_activate", "object_pvs_clear"):', cc)
        self.assertIn("OBJECT_PVS_SET, OBJECT_PVS_CLEAR = 2, 3", cc)
        h = (ROOT / "src" / "campaign.h").read_text(encoding="utf-8")
        self.assertIn("enum { CAMP_OBJECT_CREATE, CAMP_OBJECT_DESTROY, CAMP_OBJECT_PVS_SET, CAMP_OBJECT_PVS_CLEAR };", h)
        c = (ROOT / "src" / "campaign.c").read_text(encoding="utf-8")
        self.assertIn("in->c>CAMP_OBJECT_PVS_CLEAR)) return 0;", c)
        self.assertIn("c->state.pvs_object=(uint16_t)(event->aux==CAMP_OBJECT_PVS_SET", c)

    def test_level_dormancy_gate(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = src[src.index("static int world_coarse_vis(void *user,int a,int b) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if(a==-2) {", body)
        self.assertIn("if(world_coarse_vis(user,-1,b)) return 1;", body)
        self.assertIn("activating_cluster()", body)


if __name__ == "__main__":
    unittest.main()
