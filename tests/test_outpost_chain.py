"""OUTPOST M3: the contract chain (src/outpost_chain.h) against the baked pieces, and the chain tail of HALOPOST (outpost_save.h; its round trip is tests/outpost_save_test.c). Halo: DCE DEPARTURE, not OpenCE."""
import re
import struct
import sys
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tests"))
import test_firefight  # noqa: E402


def read(path):
    return (ROOT / path).read_text(encoding="utf-8")


class Chain(test_firefight.FirefightHost):
    def test_host(self):
        self.assertIn("outpost_chain_test: ok", self.run_c(["tests/outpost_chain_test.c"]))

    def test_files_agree_with_the_table(self):
        """The arenas files (no numpy needed): every file contract piece of the table is in <map>.bin under its contract number, with the table's map and bsp (the name is the place)."""
        table = {}
        for m in re.finditer(r'\{ "([A-Z0-9 ]+)", "([A-Z0-9 ,]+)", "(\w+)", (?:"(\w+)"|NULL), OPC_(\w+), (\d), (\d), ([^,]+), ([^,]+), ([^}]+) \}', read("src/outpost_chain.h")):
            table[len(table) + 1] = (m.group(3), m.group(4), m.group(2))
        self.assertEqual(len(table), 27)
        found = {}
        for path in sorted((ROOT / "tools/assets/outpost_arenas").glob("*.bin")):
            data = path.read_bytes()
            self.assertEqual(data[:4], b"DFAR")
            version, count = struct.unpack_from("<HH", data, 4)
            entry = 20 if version == 2 else 12   # #410 version 2: + the walk graph's offset and length
            for i in range(count):
                contract = data[8 + entry * i]
                off, length = struct.unpack_from("<II", data, 8 + entry * i + 4)
                rec = data[off:off + length]
                text = lambda b: b.split(b"\0")[0].decode()
                found[contract] = (text(rec[0:8]), text(rec[8:32]), text(rec[32:60]))
        self.assertEqual(len(found), 19 + 4)   # #413: + the resident ARENA rows 9, 10, 20, 21, whose records carry only their walk graph (ff_nav_resident)
        for n, (m, b, p) in table.items():
            if b is None or n in (9, 10, 20, 21):   # the SIM contracts have no bsp; the free-play four are resident rows
                continue
            self.assertEqual(found.get(n), (m, b, p), f"contract {n}")


class Wiring(unittest.TestCase):
    def test_pins(self):
        header = read("src/outpost_chain.h")
        self.assertNotIn("kos.h", header)
        self.assertIn("#define OPC_CONTRACTS 27", header)
        save = read("src/outpost_save.h")
        self.assertIn("#define OPS_CHAIN_END (OPS_CHAIN_OFF + 4 + 5 * OPS_CHAIN)", save)
        self.assertIn("#define OPS_TRAIN_END (OPS_TRAIN_OFF + OPS_TRAIN_BYTES)", save)
        self.assertIn("#define OPS_USED_BYTES (OPS_LEGEND_OFF + 4)", save)   # #51: the Legendary mask after the training store
        self.assertIn("#define OPS_CHAIN_OFF 400", save)
        self.assertIn("static inline int ops_chain_clear(", save)
        level = read("src/level.c")
        self.assertIn("int level_firefight_contract(const controls_t *controls", level)
        self.assertIn("if (!opc_open(outpost.chain, contract))", level)   # a locked contract is refused
        self.assertIn("firefight_map_index(cc->map, gallery_disc_maps())", level)   # the contract's own level hosts it
        self.assertIn("level_firefight_contract_arena((int)contract_n)", level)
        self.assertIn("ff_step_of(cc->stars, contract_diff)", level)
        self.assertIn("ops_chain_clear(&outpost, ff.contract, score, ff.dir.step)", level)
        self.assertIn("orun_award_unlock(&outpost, score", level)
        self.assertIn("ffr_entry_set_difficulty(&e, ff.dir.step, ff.contract ? (unsigned)ff.contract_level", level)
        self.assertIn("int level_firefight_contract(", read("src/level.h"))
        self.assertIn("if (cc && ffa_team_cap_get() >= 0) ff_match_bots = ffa_team_cap_get() > FFA_BOTS ? FFA_BOTS : ffa_team_cap_get();", level)   # the squad is the ROSTER's seats, not PLAYERS
        self.assertIn("const int rank = ff.contract ? -1 : ffr_insert(ff_record_to, &e);", level)   # a contract run never enters the FIREFIGHT HIGH SCORES
        main = read("src/main.c")
        self.assertIn("disc_prompt_ensure(i)", main)   # START on a contract of the other disc asks for it
        self.assertIn("static uint32_t contracts_present(void)", main)


if __name__ == "__main__":
    unittest.main()
