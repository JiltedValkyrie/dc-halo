"""Public game list: provider, HTTP framing, real TLS path against local servers, and
the source rules that keep CROSSPLAY OFF and the signed DCE path as they were. No
public host is contacted."""
from concurrent.futures import ThreadPoolExecutor
import os
from pathlib import Path
import re
import shutil
import socket
import ssl
import subprocess
import tempfile
import threading
import time
import unittest
from tests import host_cc

ROOT = Path(__file__).resolve().parents[1]
CC = shutil.which(os.environ.get("CC", "gcc"))
OPENSSL = shutil.which("openssl")
TLS = ROOT / "build/directory-deps/mbedtls"
FIXTURE = ROOT / "tests/fixtures/crossplay_games_f24.txt"
CORE = ["crossplay_catalog.c", "crossplay_limits.c", "crossplay_http.c", "crossplay_official.c", "crossplay_provider.c"]
DB = dict(NONE=0, NETWORK=1, VERIFY=2, CLOCK=5, PROTOCOL=7, CA=12, ENTROPY=4)


def src(name):
    return (ROOT / name).read_text(encoding="utf8")


class Provider(unittest.TestCase):
    pin = []   # the mock disc has no XPPINS.CFG unless a test section names one (fake invites)
    def test_official_row(self):
        if not CC:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_posix(self, CC)
        with tempfile.TemporaryDirectory(prefix="crossplay-official-") as tmp:
            self.pin = ['-DOFFICIAL_TEST=1']
            run = host_cc.run([str(self.build(tmp, "official", ["-O1", "-g", "-fsanitize=address,undefined"]))], capture_output=True, text=True, timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)

    def test_modem_official_pins(self):
        """Modem profile, three pins from the disc file: crossplay on joins those servers only (owner 2026-11-09)."""
        if not CC:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_posix(self, CC)
        with tempfile.TemporaryDirectory(prefix="crossplay-modem-pins-") as tmp:
            self.pin = ["-DMODEM_PINS_TEST=1", "-DDCE_XP_MODEM_PROFILE=1"]
            run = host_cc.run([str(self.build(tmp, "modem-pins", ["-O1", "-g", "-fsanitize=address,undefined"]))],
                                 capture_output=True, text=True, timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("crossplay_provider: 0 failures", run.stdout)

    def test_modem_no_pins_file(self):
        """Modem profile, no XPPINS.CFG: a modem joins nothing with crossplay on; broadband lists and joins every v42 server."""
        if not CC:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_posix(self, CC)
        with tempfile.TemporaryDirectory(prefix="crossplay-modem-nopins-") as tmp:
            self.pin = ["-DMODEM_NOPINS_TEST=1", "-DDCE_XP_MODEM_PROFILE=1"]
            run = host_cc.run([str(self.build(tmp, "modem-nopins", ["-O1", "-g", "-fsanitize=address,undefined"]))],
                                 capture_output=True, text=True, timeout=120)
            self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
            self.assertIn("crossplay_provider: 0 failures", run.stdout)

    def build(self, tmp, mode, flags):
        exe = Path(tmp) / (mode + ".exe")
        subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, "-DDCE_CHUPATHINGY_POC=1", *self.pin,
                        "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_provider_test.c"),
                        *[str(ROOT / "src/net" / c) for c in CORE], "-lpthread", "-o", str(exe)],
                       capture_output=True, text=True, check=True, timeout=120)
        return exe

    def test_provider_and_http(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="crossplay-provider-") as tmp:
            for mode, flags in (("strict", ["-O2"]), ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined"])):
                with self.subTest(mode=mode):
                    host_cc.skip_unless_posix(self, CC)
                    run = host_cc.run([str(self.build(tmp, mode, flags))], capture_output=True, text=True, timeout=120)
                    self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                    self.assertIn("crossplay_provider: 0 failures", run.stdout)

    def test_replay_fixture(self):
        if not CC:
            self.skipTest("requires host C compiler")
        lists = [FIXTURE]
        if os.environ.get("CROSSPLAY_CAPTURED_LIST"):
            lists.append(Path(os.environ["CROSSPLAY_CAPTURED_LIST"]))
        host_cc.skip_unless_posix(self, CC)
        with tempfile.TemporaryDirectory(prefix="crossplay-replay-") as tmp:
            exe = self.build(tmp, "replay", ["-O1", "-g", "-fsanitize=address,undefined"])
            for path in lists:
                out = host_cc.run([str(exe), str(path)], capture_output=True, text=True, timeout=60)
                self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
                self.assertIn("state=2 error=0 total=73 pages=10 partial=0", out.stdout)
                counts = [int(n) for n in re.findall(r"reason\[\d+\]=(\d+)", out.stdout)]
                self.assertEqual(sum(counts), 73)


class Rules(unittest.TestCase):
    def test_anchor_pinned_and_fits(self):
        import sys
        sys.path.insert(0, str(ROOT / "tools/net"))
        import prepare_crossplay_ca
        self.assertLessEqual(len(prepare_crossplay_ca.anchor()), 2048)

    def test_signed_path_has_no_public_policy(self):
        fetch = src("src/net/directory_fetch.c")
        self.assertNotIn("crossplay", fetch.lower())
        http = src("src/net/directory_http.c")
        self.assertNotIn("crossplay", http.lower())

    def test_public_path_has_no_fallback(self):
        text = src("src/net/crossplay_fetch.c")
        self.assertIn("MBEDTLS_SSL_VERIFY_REQUIRED", text)
        self.assertIn("mbedtls_ssl_set_hostname", text)
        for bad in ("VERIFY_NONE", "VERIFY_OPTIONAL", "mbedtls_ssl_conf_verify", "Authorization", "clock_unknown"):
            self.assertNotIn(bad, text)

    def test_no_private_identity(self):
        for name in ("src/net/crossplay_fetch.c", "src/net/crossplay_provider.c", "src/net/crossplay_provider_kos.c"):
            text = src(name)
            for bad in ("directory_platform_identity", "HALONETK", "enroll", "directory_console"):
                self.assertNotIn(bad, text, name)

    def test_off_never_reaches_provider(self):
        text = src("src/net/menu_net.c")
        # every provider start sits behind the runtime switch inside the build guard
        self.assertEqual(text.count("crossplay_provider_refresh("), 2)
        self.assertIn("if (menu_mp_crossplay_on(m)) {\n        const directory_browser_view_t *xv", text)
        self.assertIn("if(action==1&&menu_mp_crossplay_on(m)){crossplay_provider_refresh();return;}", text)
        make = src("mk/mp.mk")
        block = make[make.index("ifeq ($(MP_CHUPATHINGY),1)\nMP_ONLY_OBJS"):]
        self.assertIn("crossplay_provider.o", block[:block.index("endif")])

    def test_route_is_only_door(self):
        text = src("src/net/menu_net.c")
        self.assertIn("crossplay_route_join(m,&picked)", text)
        catalog = src("src/net/crossplay_catalog.c")
        self.assertNotIn("bloodgulch", catalog, "limits live in the table")


def make_certs(tmp):
    def run(*a):
        subprocess.run([OPENSSL, *a], check=True, capture_output=True, cwd=tmp)
    run("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "ca.key")
    run("req", "-x509", "-new", "-key", "ca.key", "-subj", "/CN=Test Root", "-days", "30", "-out", "ca.pem")
    run("x509", "-in", "ca.pem", "-outform", "DER", "-out", "ca.der")
    run("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "other.key")
    run("req", "-x509", "-new", "-key", "other.key", "-subj", "/CN=Other Root", "-days", "30", "-out", "other.pem")
    run("x509", "-in", "other.pem", "-outform", "DER", "-out", "other.der")
    run("ecparam", "-name", "prime256v1", "-genkey", "-noout", "-out", "srv.key")
    (Path(tmp) / "ext.cnf").write_text("basicConstraints=CA:FALSE\nsubjectAltName=DNS:localhost\n")
    (Path(tmp) / "ext2.cnf").write_text("basicConstraints=CA:FALSE\nsubjectAltName=DNS:elsewhere.invalid\n")
    run("req", "-new", "-key", "srv.key", "-subj", "/CN=localhost", "-out", "srv.csr")
    run("x509", "-req", "-in", "srv.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "5",
        "-extfile", "ext.cnf", "-out", "good.pem")
    run("x509", "-req", "-in", "srv.csr", "-CA", "ca.pem", "-CAkey", "ca.key", "-CAcreateserial", "-days", "5",
        "-extfile", "ext2.cnf", "-out", "wronghost.pem")
    (Path(tmp) / "index.txt").write_text("")
    (Path(tmp) / "serial").write_text("1000\n")
    (Path(tmp) / "ca.cnf").write_text(
        "[ca]\ndefault_ca=d\n[d]\nnew_certs_dir=.\ndatabase=index.txt\nserial=serial\ndefault_md=sha256\n"
        "policy=p\nx509_extensions=e\n[p]\ncommonName=supplied\n[e]\nbasicConstraints=CA:FALSE\nsubjectAltName=DNS:localhost\n")
    run("ca", "-config", "ca.cnf", "-batch", "-notext", "-cert", "ca.pem", "-keyfile", "ca.key", "-in", "srv.csr",
        "-startdate", "20200101000000Z", "-enddate", "20200102000000Z", "-out", "expired.pem")


class Server:
    def __init__(self, cert, key, reply, drip=0):
        self.drip = drip
        self.ctx = ssl.SSLContext(ssl.PROTOCOL_TLS_SERVER)
        self.ctx.load_cert_chain(cert, key)
        self.reply = reply
        self.sock = socket.create_server(("127.0.0.1", 0))
        self.port = self.sock.getsockname()[1]
        self.request = b""
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            conn, _ = self.sock.accept()
            with self.ctx.wrap_socket(conn, server_side=True) as tls:
                while b"\r\n\r\n" not in self.request:
                    chunk = tls.recv(1024)
                    if not chunk:
                        return
                    self.request += chunk
                if self.drip:  # modelled slow line: bytes per second in 256 byte writes
                    for i in range(0, len(self.reply), 256):
                        tls.sendall(self.reply[i:i + 256])
                        time.sleep(256 / self.drip)
                else:
                    tls.sendall(self.reply)
        except (OSError, ssl.SSLError):
            pass
        finally:
            self.sock.close()


ROW = b"a" * 64 + b"\tHost\tbloodgulch\t2\t1\t2\t1\t42\n"
OK = b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(ROW) + ROW


class DnsRetry(unittest.TestCase):
    """src/net/net_dns_retry.h with a mocked getaddrinfo (tests/net_dns_retry_test.c): fails N times then resolves, bounded, cancel stops the wait."""
    def test_lookup_retries_then_resolves(self):
        if not CC:
            self.skipTest("requires host C compiler")
        with tempfile.TemporaryDirectory(prefix="net-dns-retry-") as tmp:
            for flags in (["-O2"], ["-O1", "-g", "-fsanitize=address,undefined"]):
                exe = Path(tmp) / "dns.exe"
                subprocess.run([CC, "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, "-I", str(ROOT / "src"),
                                str(ROOT / "tests/net_dns_retry_test.c"), "-o", str(exe)], check=True, timeout=120)
                run = subprocess.run([str(exe)], capture_output=True, text=True, timeout=60)
                self.assertEqual(run.returncode, 0, run.stdout + run.stderr)
                self.assertIn("net_dns_retry: 0 failures", run.stdout)


@unittest.skipUnless(CC and OPENSSL and (TLS / "library/ssl_tls.c").exists(), "requires host compiler, openssl and prepared mbedtls")
class RealTls(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="crossplay-tls-")
        cls.dir = Path(cls.tmp.name)
        make_certs(cls.tmp.name)
        mk = src("mk/directory.mk")
        names = re.search(r"DIRECTORY_TLS_NAMES = (.*)", mk).group(1).split()
        lib = cls.dir / "tls"
        lib.mkdir()
        flags = ["-O1", "-w", "-I", str(TLS / "include"), "-I", str(TLS / "library"), "-I", str(ROOT / "src/net"), "-I", str(ROOT / "src"),
                 '-DMBEDTLS_CONFIG_FILE="directory_tls_profile.h"', "-DDCE_CHUPATHINGY_POC=1"]
        def one(n):
            subprocess.run([host_cc.cc_for(flags, CC, posix=True), *flags, "-c", str(TLS / "library" / (n + ".c")), "-o", str(lib / (n + ".o"))], check=True, timeout=240)
        with ThreadPoolExecutor(4) as pool:
            list(pool.map(one, names))
        cls.flags, cls.lib, cls.names = flags, lib, names
        cls.exe = cls.dir / "fetch.exe"
        subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=gnu11", *flags, str(ROOT / "tests/crossplay_fetch_host.c"),
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_fetch.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c")],
                        *[str(lib / (n + ".o")) for n in names], "-o", str(cls.exe)], check=True, timeout=240)

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def fetch(self, cert="good.pem", ca="ca.der", reply=OK, mode="", drip=0):
        srv = Server(self.dir / cert, self.dir / "srv.key", reply, drip)
        args = [str(self.exe), "localhost", str(srv.port), "/v1/games.txt?fields=24&coop=1", str(self.dir / ca)]
        if mode:
            args.append(mode)
        out = host_cc.run(args, capture_output=True, text=True, timeout=90)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.srv = srv
        return out.stdout

    def err(self, name):
        return "error=%d " % DB[name]

    def test_good(self):
        out = self.fetch()
        self.assertIn(self.err("NONE"), out)
        self.assertIn("kept=1", out)
        req = self.srv.request.decode()
        self.assertTrue(req.startswith("GET /v1/games.txt?fields=24&coop=1 HTTP/1.1\r\nHost: localhost\r\n"), req)
        self.assertEqual(sorted(l.split(":")[0] for l in req.split("\r\n")[1:] if l), ["Accept-Encoding", "Host", "User-Agent"])

    def test_modelled_modem_read(self):
        """MODELLED, not a phone line: the 73 row list at 3000 bytes a second."""
        body = FIXTURE.read_bytes()
        reply = b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(body) + body
        out = self.fetch(reply=reply, drip=3000)
        print("MODELLED 3000 B/s:", out.strip())
        self.assertIn(self.err("NONE"), out)
        self.assertIn("kept=73", out)

    def test_chunked(self):
        body = b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n%x\r\n" % len(ROW) + ROW + b"\r\n0\r\n\r\n"
        self.assertIn(self.err("NONE"), self.fetch(reply=body))

    def test_dns_retry_on_fresh_link(self):
        """DNS timing (hardware 2026-11-10): right after a link reopen the list's lookup failed once and the list was lost
        (XPLIST error=1 http=0 tls=9 ms_dns=0). Here the lookup fails twice, then resolves: the list still loads."""
        exe = self.dir / "fetch-dns.exe"
        subprocess.run([CC, "-std=gnu11", *self.flags, "-DDNS_FLAKY=2", "-Dgetaddrinfo=flaky_getaddrinfo", str(ROOT / "tests/crossplay_fetch_host.c"),
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_fetch.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c")],
                        *[str(self.lib / (n + ".o")) for n in self.names], "-o", str(exe)], check=True, timeout=240)
        srv = Server(self.dir / "good.pem", self.dir / "srv.key", OK, 0)
        out = subprocess.run([str(exe), "localhost", str(srv.port), "/v1/games.txt?fields=24&coop=1", str(self.dir / "ca.der")],
                             capture_output=True, text=True, timeout=90)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        self.assertIn(self.err("NONE"), out.stdout)
        self.assertIn("kept=1", out.stdout)
        self.assertIn("dns_calls=3 ", out.stdout)

    def test_wrong_anchor(self):
        self.assertIn(self.err("VERIFY"), self.fetch(ca="other.der"))

    def test_wrong_host(self):
        self.assertIn(self.err("VERIFY"), self.fetch(cert="wronghost.pem"))

    def test_expired_is_clock(self):
        self.assertIn(self.err("CLOCK"), self.fetch(cert="expired.pem"))

    def test_missing_ca(self):
        self.assertIn(self.err("CA"), self.fetch(ca="absent.der"))

    def test_entropy_and_clock(self):
        self.assertIn(self.err("ENTROPY"), self.fetch(mode="noseed"))
        self.assertIn(self.err("CLOCK"), self.fetch(mode="noclock"))

    def test_http_failures(self):
        self.assertIn(self.err("NETWORK"), self.fetch(reply=b"HTTP/1.1 503 No\r\nContent-Length: 0\r\n\r\n"))
        self.assertIn(self.err("PROTOCOL"), self.fetch(reply=b"HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 1\r\n\r\nx"))
        self.assertIn(self.err("NETWORK"), self.fetch(reply=b"HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\ncut"))


if __name__ == "__main__":
    unittest.main()
