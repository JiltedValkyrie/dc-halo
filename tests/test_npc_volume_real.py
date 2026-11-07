"""F98 (scholar's a10 audit): volume_test_objects(_all) over ai_actors compiles to the real CAMP_P_ACTORS_VOLUME everywhere, not 'approximated complete';
the live actor positions are their body centres (OpenCE scenario.c:901, the bounding sphere centre). Only an object list that is not an ai reference keeps the old approximation."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class NpcVolumeReal(unittest.TestCase):
    def test_the_converter_no_longer_approximates_ai_actor_arrivals(self):
        src = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8")
        self.assertNotIn("NPC arrival volume approximated complete", src)
        branch = src[src.index('elif name in ("volume_test_objects", "volume_test_objects_all", "volume_test_object"):\n            if self.parse(args[1])[0] not in'):]
        branch = branch[:branch.index('elif name == "structure_bsp_index"')]
        self.assertIn('self.token("actors_volume"', branch)
        self.assertIn('target != "ai_actors" and not self.npc_real', branch)   # the non-ai object list fallback (c20, d40)

    def test_a_list_get_of_players_is_the_player_not_an_ai_reference(self):
        src = (ROOT / "tools" / "assets" / "convert_campaign.py").read_text(encoding="utf-8")
        at = src.index("# F110 (c20 fall_killerz")
        self.assertLess(at, src.index('if target != "ai_actors" and not self.npc_real:'))
        self.assertIn('if index >= 1: self.token("const", value=1 if name == "volume_test_objects_all" else 0)', src[at:at + 1400])   # any / single: FALSE, all over no entries: TRUE

    def test_live_actors_feed_their_body_centre(self):
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = src[src.index("static void campaign_step(float dt,const float player[3]) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("[2]+=gameplay.actors[k].height*0.5f;", body)

    def test_the_player_predicate_uses_the_body_centre_on_foot(self):
        """F109 (scenario.c:901): the player's volume tests read the unit's bounding sphere centre, the crouch aware eye height lower; seated, the seat view stays."""
        src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")
        body = src[src.index("static void campaign_step(float dt,const float player[3]) {"):]
        body = body[:body.index("\n}\n")]
        self.assertIn("if(player_vehicle<0) centre[2]-=coll_eye_over_body_centre(player_head);", body)
        self.assertIn("campaign_update(&campaign,dt,centre);", body)

    def test_any_and_all_keep_opences_empty_list_answers(self):
        src = (ROOT / "src" / "campaign.c").read_text(encoding="utf-8")
        self.assertIn("return all ? (float)(inside==total) : (float)(inside>0);", src)   # hs_library_external.c:890-928: all of none is TRUE, any of none FALSE


if __name__ == "__main__":
    unittest.main()
