"""F92 (b11 serial: a10b loaded twice after the x20 scene, no menu, no death): a merged scene's movie event raised at tick 0 of the next level is acknowledged in
level_view's campaign_events, never a status 3 exit that makes level_campaign load the same BSP again. Plus the LEVEL EXIT reason row."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class MergedSceneInPlace(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.src = (ROOT / "src" / "level.c").read_text(encoding="utf-8")

    def test_the_merged_movie_is_acknowledged_before_the_status_3_exit(self):
        body = self.src[self.src.index("static int campaign_events(float dt) {"):]
        body = body[:body.index("\n}\n")]
        merged = body.index("e.type==CAMP_MOVIE && (int)e.arg==scene_merged_done")
        self.assertLess(merged, body.index("if(e.type==CAMP_MOVIE) return 3;"))
        self.assertIn("campaign_ack(&campaign,e.id)", body[merged:merged + 900])

    def test_only_the_merged_scene_is_masked_once(self):
        """Edge cases (lead): a skipped x20 merges nothing; the mark is cleared when it is used (a second, distinct scene at tick 0 still leaves with status 3); a new run starts clear.
        A checkpoint revert keeps the mark on purpose: the handover's event comes at tick 0, before any checkpoint of the level, and a revert to a save before x20 plays x20 again, which sets it anew."""
        body = self.src[self.src.index("static int campaign_events(float dt) {"):]
        body = body[:body.index("\n}\n")]
        merged = body[body.index("e.type==CAMP_MOVIE && (int)e.arg==scene_merged_done"):]
        self.assertLess(merged.index("scene_merged_done=-1;"), merged.index("continue;"))
        self.assertIn("scene_merged_done=scene_skipped ? -1 : cinematic_scene_merged(scene);", self.src)
        driver = self.src[self.src.index("int level_campaign(int action"):]
        self.assertLess(driver.index("scene_merged_done=-1;"), driver.index("for(;;) {"))
        for literal in ('acknowledged in place\\n"', 'status %d (%s)\\n"'):
            self.assertIn(literal, self.src)   # the rows end in \n escapes, not a raw newline (scholar's catch)

    def test_the_driver_names_why_the_level_was_left(self):
        at = self.src.index("status=forced_status ? forced_status : level_view(name,controls,video,1);")
        self.assertIn('printf("LEVEL EXIT:', self.src[at:at + 400])


if __name__ == "__main__":
    unittest.main()
