"""#286 (c40 e59_a destroys ban_plat2_a with the player aboard): OpenCE hs_object_destroy (hs/hs_library_external.c:479-492) deletes nothing that is or
contains the player (object_is_or_contains_player, a silent error); the port refuses the same destroy, so the vehicle and her seat stay. Source pins."""
from pathlib import Path
import unittest

ROOT = Path(__file__).resolve().parents[1]
LEVEL = (ROOT / "src/level.c").read_text(encoding="utf-8")
CAMPAIGN = (ROOT / "src/campaign.c").read_text(encoding="utf-8")


class ScriptDestroyKeepsThePlayersVehicle(unittest.TestCase):
    def test_the_destroy_of_her_vehicle_is_refused(self):
        i = LEVEL.index("if(e.type==CAMP_OBJECT && e.aux==CAMP_OBJECT_DESTROY && player_vehicle>=0 && vehicles.v[player_vehicle].created &&")
        block = LEVEL[i:LEVEL.index("else if(e.type==CAMP_OBJECT) {", i)]
        self.assertIn("vehicle_defs.placements[vehicles.v[player_vehicle].placement].name_index==(int)e.arg", block)
        self.assertIn("campaign_object_keep(&campaign,e.arg);", block)
        self.assertNotIn("apply_scripted_objects", block)   # nothing is deleted
        self.assertNotIn("vehicle_player_leave", block)    # she stays seated (OpenCE)

    def test_keep_sets_the_object_alive(self):
        i = CAMPAIGN.index("void campaign_object_keep(campaign_t *c, uint32_t name) {")
        body = CAMPAIGN[i:CAMPAIGN.index("}", i)]
        self.assertIn("bit_set(c->state.object_touched,name,1);", body)
        self.assertIn("bit_set(c->state.object_alive,name,1);", body)


if __name__ == "__main__":
    unittest.main()
