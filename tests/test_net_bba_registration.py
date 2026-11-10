"""Actual lazy bring-up function with deterministic KOS lifecycle stubs."""
import os
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))


class BbaRegistration(unittest.TestCase):
    def test_preflight_exceeds_known_buffer_and_stack_floor(self):
        import re
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        limit = int(re.search(r"#define NET_OPEN_MIN_FREE \((\d+) \* 1024\)", source)[1]) * 1024
        self.assertGreater(limit, 65536 + 3200 + 2048 * 8 + 32768 * 2 + 16384)
        self.assertIn("if (net.free_open < NET_OPEN_MIN_FREE)", source)
        self.assertIn("if (err == NET_E_NO_ADAPTER)", source)
        header = (ROOT / "src/net.h").read_text(encoding="utf-8")
        self.assertLess(header.index("NET_E_NOMEM,"), header.index("NET_E_STARTUP"))
        # New startup refusal uses existing default wording; no new visible copy.
        menu = (ROOT / "src/menu_draw.c").read_text(encoding="utf-8")
        self.assertIn('default: return "CONNECTION LOST";', menu)

    def test_registration_retry_and_reopen(self):
        if not CC:
            self.skipTest("requires host compiler")
        source = (ROOT / "src/net/net_kos.c").read_text(encoding="utf-8")
        begin = source.index("static int net_up_bba(void) {")
        end = source.index("\n}\n", begin) + 3
        harness = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
enum { NET_E_NONE, NET_E_NO_ADAPTER, NET_E_DHCP, NET_E_STARTUP, NET_LINK_BBA };
enum { NETIF_RUNNING=1, NETIF_INITIALIZED=2 };
typedef struct netif { int (*if_tx)(struct netif *, const uint8_t *, int, int); uint8_t ip_addr[4], netmask[4], gateway[4];
    unsigned flags; int (*if_stop)(struct netif *), (*if_shutdown)(struct netif *);
} netif_t;
static netif_t device, *net_default_dev;
static int (*net_bba_tx_real)(netif_t *, const uint8_t *, int, int);
static int net_bba_tx(netif_t *s, const uint8_t *d, int l, int b) { (void)s;(void)d;(void)l;(void)b;return 0; }
static netif_t *net_bba_tx_dev;
static struct { struct { uint32_t ip, netmask, gateway; } static_ip; int net_on, type; } net;
static int registrations, init_calls, registered_devices, present, stack_failure, dhcp_failure;
static int stack_initted, stops, shutdowns, resources;
static int stop(netif_t *d) { if(!(d->flags&NETIF_RUNNING)) return -1;stops++;d->flags&=~NETIF_RUNNING;resources-=2;return 0; }
static int shutdown_device(netif_t *d) { if(!(d->flags&NETIF_INITIALIZED)) return -1;shutdowns++;d->flags&=~NETIF_INITIALIZED;resources-=1;return 0; }
static netif_t *net_set_default(netif_t *d) {netif_t *old=net_default_dev;net_default_dev=d;return old;}
static void net_shutdown(void) {
    if(!stack_initted)return; /* actual KOS early return after workqueue OOM */
    if(device.flags&NETIF_RUNNING)device.if_stop(&device);
    if(device.flags&NETIF_INITIALIZED)device.if_shutdown(&device);
    net_default_dev=0;stack_initted=0;
}
static int bba_init(void) {
    registrations++;
    if (!present) return -1;
    if (registered_devices++) return -1; /* duplicate insertion is a failure */
    return 0;
}
static int net_init(uint32_t ip) {
    init_calls++;
    if (!registered_devices || stack_failure==1 || stack_failure==2) return -1; /* detect or allocation failure: KOS owns early cleanup */
    device.if_stop=stop;device.if_shutdown=shutdown_device;
    device.flags=NETIF_INITIALIZED;resources=1;
    if(stack_failure==3) {shutdown_device(&device);return -1;} /* start/link failure: KOS cleans initialized device */
    device.flags|=NETIF_RUNNING;resources+=2;
    net_default_dev=&device;
    device.ip_addr[0]=192; /* saved ISP address must not mask stack failure */
    if(stack_failure==4)return -1; /* workqueue creation fails after activation */
    stack_initted=1;
    device.ip_addr[0]=dhcp_failure?0:(ip?192:10);
    return dhcp_failure?-1:0;
}
static void net_ipv4_parse_address(uint32_t ip, uint8_t *bytes) {
    bytes[0]=(uint8_t)(ip>>24);bytes[1]=(uint8_t)(ip>>16);
    bytes[2]=(uint8_t)(ip>>8);bytes[3]=(uint8_t)ip;
}
/* Native net_shutdown keeps registrations; only activation/address cleared. */
static void close_link(void) {net_shutdown();net.net_on=0;memset(&device,0,sizeof device);}
#define CHECK(x) do { if(!(x)) {printf("failed line %d: %s\n",__LINE__,#x);return 1;} } while(0)
ACTUAL_FUNCTION
int main(void) {
    CHECK(net_up_bba()==NET_E_NO_ADAPTER);
    CHECK(registrations==1 && init_calls==0 && registered_devices==0);
    CHECK(net_up_bba()==NET_E_NO_ADAPTER);
    CHECK(registrations==2 && init_calls==0);
    present=1;
    for(int failure=1;failure<=4;failure++) {
        stack_failure=failure;
        CHECK(net_up_bba()==NET_E_STARTUP); /* never NO_ADAPTER/modem fallback */
        CHECK(registrations==3 && registered_devices==1 && init_calls==failure);
        CHECK(!net_default_dev && !net.net_on && !resources && !device.flags);
        int old_stops=stops,old_shutdowns=shutdowns;
        close_link();CHECK(stops==old_stops && shutdowns==old_shutdowns);
    }
    CHECK(stops==1 && shutdowns==2); /* start failure + partial activation each cleaned once */
    stack_failure=0;dhcp_failure=1;
    CHECK(net_up_bba()==NET_E_STARTUP && net.net_on==0);
    CHECK(registrations==3 && init_calls==5 && !resources && !net_default_dev);
    CHECK(stops==2 && shutdowns==3); /* normal shutdown only; no duplicate callbacks */
    close_link();dhcp_failure=0;
    CHECK(net_up_bba()==NET_E_NONE && net.type==NET_LINK_BBA);
    CHECK(registrations==3 && init_calls==6);
    for(int n=0;n<1000;n++) {
        close_link();CHECK(net_up_bba()==NET_E_NONE);
        CHECK(registrations==3 && registered_devices==1);
    }
    close_link();net.static_ip.ip=0xc0a80102;net.static_ip.netmask=0xffffff00;net.static_ip.gateway=0xc0a80101;
    CHECK(net_up_bba()==NET_E_NONE);
    CHECK(device.netmask[0]==255 && device.netmask[3]==0 && device.gateway[3]==1);
    CHECK(registrations==3 && registered_devices==1 && init_calls==1007);
    close_link();CHECK(!resources);
    puts("BBA registration lifecycle: PASS");return 0;
}
'''.replace("ACTUAL_FUNCTION", source[begin:end])
        with tempfile.TemporaryDirectory(prefix="bba-registration-") as tmp:
            c = Path(tmp) / "test.c"
            c.write_text(harness, encoding="utf-8")
            for mode, flags in (("strict", []), ("fast", ["-ffast-math", "-ffp-contract=fast"]),
                                ("sanitize", ["-fsanitize=address,undefined", "-fno-omit-frame-pointer"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_sanitizer(self, flags, CC)
                    exe = Path(tmp) / (mode + ".exe")
                    subprocess.run([host_cc.cc_for(flags, CC), "-std=c11", "-O2", "-Wall", "-Wextra", "-Werror", *flags,
                                    str(c), "-o", str(exe)], check=True, timeout=60)
                    run = subprocess.run([str(exe)], text=True, capture_output=True, timeout=30)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("BBA registration lifecycle: PASS", run.stdout)
                    print(mode, run.stdout.strip())


if __name__ == "__main__":
    unittest.main()
