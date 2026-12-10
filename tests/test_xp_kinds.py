"""Her 11-22 hotspot serials (#462 / #467): the list's kinds histogram and candidate rows, the join row, the VPN refusal text, the address class, the REFRESH wiring."""
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


def src(name):
    return (ROOT / name).read_text(encoding="utf-8")


class ListKinds(unittest.TestCase):
    def test_reader_counts_versions_hosting_protocol(self):
        if not CC:
            self.skipTest("requires host compiler")
        with tempfile.TemporaryDirectory(prefix="xp-kinds-") as tmp:
            exe = Path(tmp) / "kinds.exe"
            files = [ROOT / "tests/crossplay_kinds_test.c"] + [ROOT / "src/net" / f for f in ("crossplay_warthog.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")]
            built = subprocess.run([host_cc.cc_for([], CC), "-std=gnu11", "-O1", "-g", "-Wall", "-Wextra", "-Werror", "-I", str(ROOT / "src/net"), "-I", str(ROOT / "src"),
                                    *[str(f) for f in files], "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("crossplay_kinds: 0 failures", run.stdout)

    def test_report_rows_are_counts_and_classes_only(self):
        kos = src("src/net/crossplay_provider_kos.c")
        self.assertIn('printf("XPKINDS ver=");', kos)
        self.assertIn('printf("XPCAND n=%u"', kos)
        self.assertIn("shown < 8u", kos)   # at most 8 candidates a row
        row = kos[kos.index('printf("XPCAND'):kos.index('printf("\\n");', kos.index('printf("XPCAND'))]
        for bad in ("invite", "->name", ".name", "ip", "addr"):
            self.assertNotIn(bad, row.replace("pinned", ""), bad)   # a map, a version, two words and a flag: no name, no invite, no address
        self.assertIn("crossplay_provider_list(&listed)", kos)

    def test_join_row_has_no_address_and_no_invite(self):
        net = src("src/net/menu_net.c")
        row = net[net.index('printf("XPJOIN name='):]   # #484's XPJOIN pending / refused rows carry no row data
        row = row[:row.index("#endif")]
        self.assertIn('XPJOIN name=\\"%s\\" map=%s v%u host=%s proto=%s players=%u/%u pinned=%u official=%u\\n"', row)
        for bad in ("invite,", ".invite)", "ip", "addr"):
            self.assertNotIn(bad, row.replace("crossplay_official_pin(picked.invite)", ""), bad)
        self.assertLess(net.index("crossplay_provider_select(row,&picked)"), net.index('printf("XPJOIN name='))
        self.assertLess(net.index('printf("XPJOIN name='), net.index("crossplay_provider_release();"))   # before the join takes the link over


class VpnRefusal(unittest.TestCase):
    def test_codes_8_and_9_map_to_the_vpn_reason(self):
        net = src("src/net/menu_net.c")
        self.assertIn("native->failure == OPENCE_LOBBY_REFUSED ? join_reason_native(native->rejection)", net)   # the map moved to join_reasons.h (F-MP-JOIN-REASONS-L8)
        self.assertIn("case 8: case 9: return MENU_NATIVE_NO_VPN;", src("src/net/join_reasons.h"))
        self.assertIn("case 0: case 1: return MENU_NATIVE_VERSION;", src("src/net/join_reasons.h"))
        self.assertIn("MENU_NATIVE_NO_VPN,", src("src/menu.h"))   # no longer the last member
        draw = src("src/menu_draw.c")
        self.assertIn('v->reason == MENU_NATIVE_NO_VPN ? "This server doesn\'t allow VPNs." :', draw)
        self.assertIn("case MENU_NATIVE_NO_VPN: case MENU_NATIVE_PASSWORD: case MENU_NATIVE_NOT_OPEN: case MENU_NATIVE_DISCORD: case MENU_NATIVE_ADDRESS_FULL: st = \"HOST REFUSED THE CONNECTION\"; break;", draw)

    def test_every_language_has_the_sentence(self):
        text = "This server doesn't allow VPNs."
        for lang in ("en", "de", "el", "fr", "it", "ja", "pt", "ru"):
            rows = json.loads(src(f"src/lang_{lang}.json"))["strings"]
            hit = [r for r in rows if r["text"] == text]
            self.assertEqual(len(hit), 1, lang)
            if lang != "en":
                self.assertTrue(hit[0]["tr"] and hit[0]["tr"] != text, lang)
        self.assertIn("src/menu_draw.c", [r for r in json.loads(src("src/lang_en.json"))["strings"] if r["text"] == text][0]["files"])


class AddressClass(unittest.TestCase):
    def test_classes(self):
        if not CC:
            self.skipTest("requires host compiler")
        text = src("src/net/xp_tunnel.c")
        begin = text.index("unsigned xp_address_class(uint32_t ip) {")
        end = text.index("\n}\n", text.index("const char *xp_address_class_name(unsigned address_class) {")) + 3
        harness = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { XP_ADDR_NONE, XP_ADDR_PRIVATE, XP_ADDR_CARRIER, XP_ADDR_PUBLIC, XP_ADDR_OTHER };
ACTUAL
static uint32_t ip(int a, int b, int c, int d) { uint8_t x[4] = { (uint8_t)a, (uint8_t)b, (uint8_t)c, (uint8_t)d }; uint32_t v; memcpy(&v, x, 4); return v; }   /* network order bytes */
#define CHECK(x) do { if (!(x)) { printf("failed line %d: %s\n", __LINE__, #x); return 1; } } while (0)
int main(void) {
    CHECK(xp_address_class(0) == XP_ADDR_NONE);
    CHECK(xp_address_class(ip(192, 168, 43, 5)) == XP_ADDR_PRIVATE && xp_address_class(ip(10, 0, 0, 1)) == XP_ADDR_PRIVATE);
    CHECK(xp_address_class(ip(172, 16, 0, 1)) == XP_ADDR_PRIVATE && xp_address_class(ip(172, 31, 255, 1)) == XP_ADDR_PRIVATE);
    CHECK(xp_address_class(ip(172, 15, 0, 1)) == XP_ADDR_PUBLIC && xp_address_class(ip(172, 32, 0, 1)) == XP_ADDR_PUBLIC);
    CHECK(xp_address_class(ip(100, 64, 0, 1)) == XP_ADDR_CARRIER && xp_address_class(ip(100, 127, 255, 255)) == XP_ADDR_CARRIER);
    CHECK(xp_address_class(ip(100, 63, 0, 1)) == XP_ADDR_PUBLIC && xp_address_class(ip(100, 128, 0, 1)) == XP_ADDR_PUBLIC);
    CHECK(xp_address_class(ip(8, 8, 8, 8)) == XP_ADDR_PUBLIC && xp_address_class(ip(81, 2, 3, 4)) == XP_ADDR_PUBLIC);
    CHECK(xp_address_class(ip(127, 0, 0, 1)) == XP_ADDR_OTHER && xp_address_class(ip(169, 254, 1, 1)) == XP_ADDR_OTHER && xp_address_class(ip(224, 0, 0, 1)) == XP_ADDR_OTHER);
    CHECK(!strcmp(xp_address_class_name(XP_ADDR_CARRIER), "carrier") && !strcmp(xp_address_class_name(XP_ADDR_PUBLIC), "public"));
    CHECK(!strcmp(xp_address_class_name(99), "other"));
    return 0;
}
'''.replace("ACTUAL", text[begin:end])
        with tempfile.TemporaryDirectory(prefix="xp-addr-") as tmp:
            c = Path(tmp) / "a.c"
            exe = Path(tmp) / "a.exe"
            c.write_text(harness, encoding="utf-8")
            built = subprocess.run([host_cc.cc_for([], CC), "-std=c11", "-O1", "-Wall", "-Wextra", "-Werror", str(c), "-o", str(exe)], capture_output=True, text=True)
            self.assertEqual(built.returncode, 0, built.stderr)
            run = subprocess.run([str(exe)], capture_output=True, text=True)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_the_rows_carry_classes_not_numbers(self):
        route = src("src/net/xp_route_kos.c")
        self.assertIn("lan=%s mapped=%s", route)
        self.assertIn("xp_address_class_name(r->tunnel.lan_class), xp_address_class_name(r->tunnel.mapped_class)", route)
        tunnel = src("src/net/xp_tunnel.c")
        self.assertIn("if (io->local_ip) t->lan_class = (uint8_t)xp_address_class(io->local_ip(ctx));", tunnel)
        self.assertIn("if (!t->mapped_class) t->mapped_class = (uint8_t)xp_address_class(s->stun[i].address.ip);", tunnel)
        header = src("src/net/xp_tunnel.h")
        self.assertLess(header.index("lan_class, mapped_class"), header.index("uint8_t stream["))   # inside the part xp_begin zeroes


class RefreshWhileLoading(unittest.TestCase):
    def test_a_on_refresh_while_the_list_loads_is_silent(self):
        menu = src("src/menu.c")
        at = menu.index("if (m->mp_row == 0) {")
        block = menu[at:menu.index("return mp_browser_join(m, (unsigned)m->mp_row - 1, 0);", at)]
        self.assertIn("if (v && v->state == DB_LOADING) return MENU_SILENT;", block)
        self.assertLess(block.index("DB_LOADING"), block.index("menu_directory_refresh(m)"))


if __name__ == "__main__":
    unittest.main()
