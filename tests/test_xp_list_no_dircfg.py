"""#423: the crossplay list loads on a disc without DIRDCE.CFG. Since the list went to plain HTTP (2026-11-19) it takes no seed and no clock at all; the local seed + the RTC
are the join route's fallback alone (never the directory's). Source pins: the host cannot link KOS.
Run: python3 -m unittest tests.test_xp_list_no_dircfg"""
from pathlib import Path
import re
import unittest

ROOT = Path(__file__).resolve().parents[1]


def read(p):
    return (ROOT / p).read_text(encoding="utf-8")


class ListWithoutDirectoryConfig(unittest.TestCase):
    def test_refresh_skips_the_setup_gate_without_a_config(self):
        menu = read("src/net/menu_net.c")
        self.assertIn("if (directory_console_disc_configured() && online_begin(m, 1)) return;", menu)
        self.assertNotIn("        if (online_begin(m, 1)) return;\n", menu)
        self.assertIn("int directory_console_disc_configured(void){return disc_configured();}", read("src/net/directory_console_kos.c"))

    def test_the_list_takes_no_seed_and_no_clock(self):
        provider = read("src/net/crossplay_provider.c")
        self.assertNotIn("crossplay_platform_seed", provider)
        self.assertNotIn("crossplay_platform_ca", provider)
        self.assertIn("j, job_cancelled, job_ms, NULL,", provider)   # the fetch's seed callback: none
        plain = read("src/net/crossplay_plain.c")
        for word in ("seed", "utc", "time(NULL)", "mbedtls_"):
            self.assertNotIn(word, plain.split("*/", 1)[1], word)   # past the header comment

    def test_the_weak_seed_is_the_join_routes_alone(self):
        kos = read("src/net/crossplay_provider_kos.c")
        self.assertIn("return error == DB_ERR_ENTROPY ? local_list_seed(out, utc) : error;", kos)
        self.assertIn("#define CROSSPLAY_CLOCK_FLOOR 1767225600u", kos)
        self.assertIn("if (now < (time_t)CROSSPLAY_CLOCK_FLOOR", kos)
        self.assertNotIn("local_list_seed", read("src/net/directory_runtime.c"))
        for f in ("src/net/directory_publish.c", "src/net/directory_relay.c", "src/net/directory_console_kos.c"):
            text = read(f)
            self.assertIn("directory_platform_seed(", text, f)   # the strict VMU seed
            self.assertNotIn("local_list_seed", text, f)
            self.assertNotIn("crossplay_platform_seed", text, f)
        # the join route takes the same seed as the list (strict VMU first, local HKDF only on ENTROPY): a list that cannot be joined is no list (#423)
        route = read("src/net/xp_route_kos.c")
        self.assertIn("crossplay_platform_seed(NULL, r->seed, &utc)", route)
        self.assertNotIn("directory_platform_seed(r->seed", route)
        self.assertIn("crossplay_platform_entropy_note();", route)   # the JOIN press jitter
        self.assertIn("xp_hmac(r->seed, sizeof r->seed, msg, sizeof msg, fresh + 32 * i)", route)   # keyed with the invite
        kos = read("src/net/crossplay_provider_kos.c")
        self.assertIn("#define EDGE_RING 16u", kos)
        self.assertIn("last_dns_ms = (uint32_t)s->ms_dns;", kos)
        # the strict function itself still refuses without a card / seed
        runtime = read("src/net/directory_runtime.c")
        self.assertRegex(runtime, r"if\(!device\)return DB_ERR_ENTROPY;")

    def test_hosting_without_a_directory_config_and_the_closing_wait(self):   # #425
        menu = read("src/net/menu_net.c")
        self.assertIn("if(m->mp_kind==MP_KIND_FIND&&!directory_console_disc_configured())m->mp_kind=MP_KIND_H2H;", menu)
        host = menu[menu.index("int menu_net_host("):menu.index("/* This match places vehicles")]
        self.assertLess(host.index("directory_console_disc_configured"), host.index("host_listed=m->mp_kind==MP_KIND_FIND;"))   # decided before the setup gate
        self.assertIn("const int setup=online_begin(m,2);", host)   # a disc with a DIRDCE.CFG keeps the listed host and its setup
        ui = read("src/menu.c")
        self.assertIn("if (m->mp_net.busy && !m->mp_start_wait) { m->mp_start_wait = 3; mp_host_wait_since = now; return MENU_ACCEPT; }", ui)
        self.assertIn("if (m->mp_start_wait == 3 && menu_net_host_ready) {", ui)   # #483: it presses again once the workers are done (tests/test_mp_host_483.py)


if __name__ == "__main__":
    unittest.main()
