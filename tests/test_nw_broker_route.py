"""Review #238 (PR #161) E8: an image built with XP_OWN_BROKER_HOST lists and looks up only that broker."""
import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]


class OwnBrokerOnly(unittest.TestCase):
    def test_own_broker_image_lists_one_host(self):
        src = (ROOT / "src/net/xp_route_kos.c").read_text(encoding="utf8")
        block = re.search(r"#ifdef XP_OWN_BROKER_HOST(.*?)#else(.*?)#endif", src, re.S)
        own, public = block.group(1), block.group(2)
        self.assertIn("{XP_OWN_BROKER_HOST}", own)
        self.assertNotIn("broker.emqx.io", own)
        self.assertNotIn("test.mosquitto.org", own)
        for host in ("mqtt.chupathingy.org", "broker.emqx.io", "test.mosquitto.org"):
            self.assertIn(host, public)   # without an own broker the human flow lists the same three as before
        self.assertIn("sizeof brokers / sizeof *brokers", src)   # one lookup per listed host

    def test_no_broker_is_said_after_every_listed_broker_failed(self):
        tun = (ROOT / "src/net/xp_tunnel.c").read_text(encoding="utf8")
        self.assertIn("XP_FAIL_NO_BROKER", tun[tun.index("static void signal_update"):])


if __name__ == "__main__":
    unittest.main()
