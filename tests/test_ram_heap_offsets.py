"""F-RAM-PROBES-HEAP, F-RAM-CAMPAIGN-SNAPSHOT-HEAP (2026-11-27): resident bytes given back in the campaign ELF, pinned in source."""
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


def read(rel):
    return (ROOT / rel).read_text(encoding="utf-8")


class RamHeapOffsets(unittest.TestCase):
    def test_env_probes_are_heap_slots_in_every_image(self):
        s = read("src/level.c")
        self.assertIn("env_probe_t *probe; } env_probes[ENV_PROBES];", s)
        self.assertNotIn("env_probe_t probe; } env_probes", s)            # 16 x 4,120 B static BSS is gone
        self.assertIn("malloc(sizeof(env_probe_t))", s)
        i = s.index("static void env_probes_forget(void) {")
        self.assertIn("free(env_probes[i].probe);", s[i:i + 500])
        j = s.index("static void unload_assets(void) {")
        self.assertIn("env_probes_forget();", s[j:j + 900])               # the blocks leave the heap with the map, before the next map's big blocks

    def test_census_row_is_verbose_only(self):
        self.assertIn('printf("ENV PROBES: %d of %d slots, %d B heap\\n"', read("src/level.c"))   # N per map, once per unload (#481)
        self.assertIn('"ENV PROBES"', read("src/serial_tier.h"))          # a QUIET release image does not send it

    def test_opening_probe_snapshot_is_a_heap_block(self):
        s = read("src/campaign.c")
        self.assertNotIn("static campaign_snapshot_t probe;", s)          # 23,100 B of BSS
        self.assertIn("campaign_snapshot_t *probe = malloc(sizeof *probe);", s)
        i = s.index("campaign_snapshot_t *probe = malloc(sizeof *probe);")
        self.assertIn("free(probe);", s[i:i + 400])                       # freed on the one return path, before the level loads
        self.assertNotIn("DIRECTORY_CONSOLE_SETUP", s[s.index("static uint32_t opening_bsp_on"):i])


if __name__ == "__main__":
    unittest.main()
