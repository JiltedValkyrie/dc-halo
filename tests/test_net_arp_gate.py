"""#462: the BBA bring-up waits for the gateway's ARP entry before it reports UP (net_arp_gate), with deterministic KOS ARP stubs."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
SOURCE = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")


class ArpGateSource(unittest.TestCase):
    def test_gate_runs_for_the_bba_only_before_the_punch(self):
        main = SOURCE[SOURCE.index("static void *net_up_main(void *arg) {"):]
        main = main[:main.index("\n}\n")]
        self.assertIn("if (!err && net.type == NET_LINK_BBA) net_arp_gate(net_default_dev);", main)
        self.assertLess(main.index("net_arp_gate("), main.index("net_up_socket()"))
        self.assertLess(main.index("net_up_bba()"), main.index("net_arp_gate("))
        self.assertLess(SOURCE.index("static void net_arp_gate("), SOURCE.index("static int net_up_socket(void) {"))   # defined before the punch's caller
        self.assertLess(main.index("net_arp_gate("), main.index("net.t_up"))   # the link-up time includes the wait

    def test_gate_is_bounded_and_uses_the_exported_kos_arp_calls(self):
        gate = SOURCE[SOURCE.index("static void net_arp_gate("):]
        gate = gate[:gate.index("\n}\n")]
        self.assertIn("net_arp_lookup(dev, dev->gateway, mac, NULL, NULL, 0)", gate)
        self.assertIn("net_arp_query(dev, dev->gateway)", gate)
        self.assertIn("NET_ARP_WAIT_MS", gate)
        self.assertIn("thd_sleep(NET_ARP_STEP_MS)", gate)
        self.assertIn("if (!dev || !dev->gateway[0]) return;", gate)
        self.assertIn("#define NET_ARP_WAIT_MS 6000u", SOURCE)   # inside the list's 30 s budget and below the 90 s open patience
        self.assertNotIn("(uint16_t *)", gate)   # alignment: no cast of a byte array to a wider pointer
        self.assertNotIn("(uint32_t *)", gate)


class ArpGateRun(unittest.TestCase):
    def run_gate(self, scenario):
        if not CC:
            self.skipTest("requires host compiler")
        begin = SOURCE.index("static void net_arp_gate(netif_t *dev) {")
        end = SOURCE.index("\n}\n", begin) + 3
        harness = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#define NET_ARP_WAIT_MS 6000u
#define NET_ARP_ASK_MS 500u
#define NET_ARP_STEP_MS 50u
typedef struct { uint8_t gateway[4]; } netif_t;
typedef struct { int unused; } ip_hdr_t;
static uint32_t clock_ms;
static uint32_t net_link_ms(void) { return clock_ms; }
static void thd_sleep(int ms) { clock_ms += (uint32_t)ms; }
/* A KOS ARP cache for one IP: the first lookup makes a zero entry (-2); while it is zero every lookup is -1 (net_arp.c:127-131); a who-has the "wire" answers fills it. */
static int entry_made, entry_filled, queries, lookups;
static uint32_t answer_after_ms;   /* a who-has sent at or after this time is answered (it fills the entry) */
static int net_arp_lookup(netif_t *n, const uint8_t ip[4], uint8_t mac[6], const ip_hdr_t *p, const uint8_t *d, int s) {
    (void)n; (void)ip; (void)p; (void)d; (void)s; lookups++;
    if (entry_filled) { memset(mac, 0xAB, 6); return 0; }
    if (!entry_made) { entry_made = 1; queries++; return -2; }   /* KOS sends the first who-has itself (lost on a restarted adapter in the failing case) */
    return -1;
}
static int net_arp_query(netif_t *n, const uint8_t ip[4]) {
    (void)n; (void)ip; queries++;
    if (clock_ms >= answer_after_ms) entry_filled = 1;
    return 0;
}
#define CHECK(x) do { if(!(x)) {printf("failed line %d: %s (clock %u queries %d lookups %d)\n",__LINE__,#x,(unsigned)clock_ms,queries,lookups);return 1;} } while(0)
ACTUAL_FUNCTION
int main(void) {
    netif_t dev = { { 192, 168, 1, 1 } };
SCENARIO
    return 0;
}
'''.replace("ACTUAL_FUNCTION", SOURCE[begin:end]).replace("SCENARIO", scenario)
        with tempfile.TemporaryDirectory() as tmp:
            src = Path(tmp) / "gate.c"
            exe = Path(tmp) / "gate.exe"
            src.write_text(harness, encoding="utf-8")
            for flags in ([],):
                built = subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags, str(src), "-o", str(exe)],
                                       capture_output=True, text=True)
                self.assertEqual(built.returncode, 0, built.stderr)
            out = subprocess.run([str(exe)], capture_output=True, text=True)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        return out.stdout

    def test_reply_arrives_at_the_first_ask(self):
        out = self.run_gate("answer_after_ms = 0; net_arp_gate(&dev); CHECK(entry_filled); CHECK(clock_ms >= 500 && clock_ms < 650); CHECK(queries == 2);")
        self.assertIn("NET arp: gateway ok after", out)

    def test_zero_entry_poisoned_until_a_late_ask_is_answered(self):
        # her b21 case: the first who-has is lost; the adapter hears again only 2 s later. Without the gate every send meets -1 for 5 s.
        out = self.run_gate("answer_after_ms = 2000; net_arp_gate(&dev); CHECK(entry_filled); CHECK(clock_ms >= 2000 && clock_ms < 2600); CHECK(queries >= 4);")
        self.assertIn("NET arp: gateway ok after", out)

    def test_known_gateway_costs_no_wait(self):
        out = self.run_gate("entry_made = 1; entry_filled = 1; net_arp_gate(&dev); CHECK(clock_ms == 0 && lookups == 1 && queries == 0);")
        self.assertIn("NET arp: gateway ok after 0 ms", out)

    def test_no_answer_is_bounded_and_goes_on(self):
        out = self.run_gate("answer_after_ms = 0xFFFFFFFFu; net_arp_gate(&dev); CHECK(!entry_filled); CHECK(clock_ms >= 6000 && clock_ms < 6100);")
        self.assertIn("NET arp: gateway no answer after", out)

    def test_no_gateway_set_does_nothing(self):
        out = self.run_gate("dev.gateway[0] = 0; net_arp_gate(&dev); CHECK(lookups == 0 && queries == 0 && clock_ms == 0);")
        self.assertEqual(out.strip(), "")


if __name__ == "__main__":
    unittest.main()
