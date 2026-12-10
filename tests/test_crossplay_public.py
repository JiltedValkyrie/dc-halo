"""The console game list (plain HTTP, the format of src/net/crossplay_warthog.h): provider, reader, HTTP framing, the real plain fetch against local servers,
and the source rules that keep CROSSPLAY OFF and the signed DCE path as they were. The older TLS fetch (src/net/crossplay_fetch.c, in no image since the list went
to plain HTTP) keeps its own checks against local servers. No public host is contacted."""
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
FIXTURE = ROOT / "tests/fixtures/warthog_games.txt"          # 40 synthetic games in the console list's format
OLD_FIXTURE = ROOT / "tests/fixtures/crossplay_games_f24.txt"   # the older 24-field list, read only by the TLS fetch's own check
CORE = ["crossplay_catalog.c", "crossplay_warthog.c", "crossplay_limits.c", "opence_content.c", "crossplay_http.c", "crossplay_official.c", "crossplay_provider.c"]
DB = dict(NONE=0, NETWORK=1, VERIFY=2, CLOCK=5, PROTOCOL=7, CA=12, ENTROPY=4, DNS=13)


def src(name):
    return (ROOT / name).read_text(encoding="utf8")


# MinGW (the Windows host gcc) has no netdb.h. The header only needs struct addrinfo, getaddrinfo's EAI_* codes and AF_* / SOCK_*, which winsock provides.
NETDB_ON_WINSOCK = "/* host harness only (written into the test's temp dir): netdb.h on winsock for MinGW */\n#include <winsock2.h>\n#include <ws2tcpip.h>\n"


def netdb_shim_flags(folder):
    """The -I that maps <netdb.h> to winsock in `folder` on Windows (the file lives in the test's temp dir, nothing committed); [] elsewhere."""
    if os.name != "nt":
        return []
    (Path(folder) / "netdb.h").write_text(NETDB_ON_WINSOCK, encoding="utf-8")
    return ["-I", str(folder)]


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
                self.assertIn("state=2 error=0 total=40 pages=5 partial=0", out.stdout)
                counts = [int(n) for n in re.findall(r"reason\[\d+\]=(\d+)", out.stdout)]
                self.assertEqual(sum(counts), 40)


class Rules(unittest.TestCase):
    def test_no_certificate_goes_on_the_disc(self):
        """The list is plain HTTP: nothing packages or reads XPLISTCA.DER (the packaging tool and its seam are gone)."""
        self.assertFalse((ROOT / "tools/net/prepare_crossplay_ca.py").exists())
        for name in ("Makefile", "mk/mp.mk", "src/net/crossplay_provider.h", "src/net/crossplay_provider_kos.c", "src/net/crossplay_provider.c"):
            text = src(name)
            self.assertNotIn("XPLISTCA", text, name)
            self.assertNotIn("prepare_crossplay_ca", text, name)
            self.assertNotIn("crossplay_platform_ca", text, name)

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

    def test_list_is_plain_http_by_name(self):
        """The list in the image: one host name in one place, no TLS, no seed, no certificate, no clock; fetched no faster than every 5 s."""
        head = src("src/net/crossplay_warthog.h")
        self.assertEqual(len(re.findall(r"#define WARTHOG_LIST_HOST ", head)), 1)
        host = re.search(r'#define WARTHOG_LIST_HOST "([^"]+)"', head).group(1)
        self.assertRegex(host, r"^[a-z0-9.-]*[a-z][a-z0-9.-]*$")   # a name, never an address
        self.assertIn('#define WARTHOG_LIST_PATH "/v1/console/games"', head)
        for name in ("src/net/crossplay_plain.c", "src/net/crossplay_warthog.c", "src/net/crossplay_provider.c", "src/net/crossplay_provider_kos.c", "src/net/menu_net.c"):
            self.assertNotIn(host, src(name), name)
        plain = src("src/net/crossplay_plain.c").split("*/", 1)[1]   # the code, past the header comment
        # the session's last good address: only ever what the NAME resolved to, kept in RAM, tried after the name
        self.assertIn("last_good = found.sin_addr; have_last_good = 1;", plain)
        self.assertEqual(len(re.findall(r"(?<![a-z_])last_good = ", plain)), 1)
        self.assertRegex(plain, r"r = have_last_good \? getaddrinfo\(f->host, port, &hints, &addresses\) : net_dns_lookup\(getaddrinfo, f->host")
        for bad in ("fopen", "vmu", "inet_pton"):
            self.assertNotIn(bad, plain)
        for bad in ("mbedtls", "Authorization", "Cookie", "f->seed", "f->ca_size", "f->ca,", "time(NULL)", "inet_addr", "inet_aton"):
            self.assertNotIn(bad, plain)
        provider = src("src/net/crossplay_provider.c")
        self.assertIn("j, job_cancelled, job_ms, NULL,\n        WARTHOG_LIST_HOST, WARTHOG_LIST_PATH, WARTHOG_LIST_PORT,\n        NULL, 0, job_sink, j", provider)
        for bad in ("crossplay_platform_seed", "crossplay_platform_ca", "CROSSPLAY_LIST_HOST", "crossplay_catalog_feed"):
            self.assertNotIn(bad, provider)
        self.assertIn("malloc(WARTHOG_GAMES_MAX * sizeof *job->rows)", provider)
        head = src("src/net/crossplay_provider.h")
        self.assertIn("#define CROSSPLAY_REFRESH_MS 5000u", head)
        # the page fetches by itself (5 s, a modem 30 s); nothing greys out by age; a pin makes no row by itself
        self.assertIn("#define CROSSPLAY_AUTO_MS CROSSPLAY_REFRESH_MS", head)
        self.assertIn("#define CROSSPLAY_AUTO_MODEM_MS 30000u", head)
        self.assertIn("#define CROSSPLAY_RETRY_MS 15000u", head)   # Chupathingy's browser: RETRY_INTERVAL
        self.assertIn("#define CROSSPLAY_KEEP_MS 90000u", head)    # and LIST_STALE: the last good list through failures
        self.assertNotIn("CROSSPLAY_FRESH_MS", head)
        for word in ("CROSSPLAY_FRESH_MS", "DB_STALE", "official_fallback", "first->capacity = 2"):
            self.assertNotIn(word, provider)
        kos = src("src/net/crossplay_provider_kos.c")
        self.assertEqual(kos.count('printf("XPREASON '), 1)
        self.assertLess(kos.index("#if defined(SERIAL_VERBOSE) && SERIAL_VERBOSE"), kos.index('printf("XPREASON '))   # PARITYTEST images only
        self.assertIn("if (sig == last_sig && ++quiet < 24u) return;", kos)   # not a row every fetch
        self.assertIn("{ return crossplay_http_get(f, stats); }", src("src/net/crossplay_provider_kos.c"))
        make = src("mk/mp.mk")
        self.assertIn("build/mp/crossplay_warthog.o build/mp/crossplay_plain.o", make)
        self.assertNotIn("crossplay_fetch", make)   # the TLS fetch is in no image

    def test_no_private_identity(self):
        for name in ("src/net/crossplay_fetch.c", "src/net/crossplay_plain.c", "src/net/crossplay_warthog.c", "src/net/crossplay_provider.c", "src/net/crossplay_provider_kos.c"):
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
        for name in ("src/net/crossplay_catalog.c", "src/net/crossplay_warthog.c"):
            self.assertNotIn("bloodgulch", src(name), "limits live in the table")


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
GAME = b"a" * 64 + b"\tHost\tbloodgulch\t2\tSlayer\t1\t2\t42\teu\topen\n"
LIST = b"warthog-list 1 1\n" + GAME + b"end\n"


def framed(body):
    return b"HTTP/1.1 200 OK\r\nContent-Length: %d\r\n\r\n" % len(body) + body


class PlainServer:
    """The same plain HTTP reply to `count` connections on 127.0.0.1, one after the other (the console game list's transport)."""
    def __init__(self, reply, drip=0, count=1, port=0):
        self.reply, self.drip, self.count = reply, drip, count
        self.sock = socket.create_server(("127.0.0.1", port))
        self.port = self.sock.getsockname()[1]
        self.request = b""
        self.thread = threading.Thread(target=self.serve, daemon=True)
        self.thread.start()

    def serve(self):
        try:
            for _ in range(self.count):
                self.one()
        except OSError:
            pass
        finally:
            self.sock.close()

    def one(self):
        conn, _ = self.sock.accept()
        with conn:
            request = b""
            while b"\r\n\r\n" not in request:
                chunk = conn.recv(1024)
                if not chunk:
                    return
                request += chunk
            self.request = request
            if self.drip:
                for i in range(0, len(self.reply), 256):
                    conn.sendall(self.reply[i:i + 256])
                    time.sleep(256 / self.drip)
            else:
                conn.sendall(self.reply)


class PlainHttp(unittest.TestCase):
    """src/net/crossplay_plain.c + crossplay_warthog.c through real sockets (tests/crossplay_plain_host.c) against a local plain server. finish: 0 the list stands,
    3 cut short (no "end" / a line count that is not the header's), 4 not this format."""
    @classmethod
    def setUpClass(cls):
        cls.tmp = tempfile.TemporaryDirectory(prefix="crossplay-plain-")
        cls.exe = None

    @classmethod
    def tearDownClass(cls):
        cls.tmp.cleanup()

    def fetch(self, reply, drip=0, flags=("-O1", "-g", "-fsanitize=address,undefined")):
        if not CC:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_posix(self, CC)
        cls = type(self)
        if cls.exe is None:
            exe = Path(cls.tmp.name) / "plain.exe"
            subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, "-DDCE_CHUPATHINGY_POC=1",
                            "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_plain_host.c"),
                            *[str(ROOT / "src/net" / c) for c in ("crossplay_plain.c", "crossplay_warthog.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")],
                            "-o", str(exe)], capture_output=True, text=True, check=True, timeout=240)
            cls.exe = exe
        self.srv = PlainServer(reply, drip)
        out = host_cc.run([str(cls.exe), "localhost", str(self.srv.port), "/v1/console/games"], capture_output=True, text=True, timeout=90)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        return out.stdout

    def test_dns_failing_after_the_first_success_uses_the_last_good_address(self):
        """Her setup (b11 serial 2026-11-19): the refetches died in getaddrinfo after the first one had resolved. The name resolves once, then never: the
        second and third fetch still reach the server at the address the NAME gave, with the Host header still the name, and ask the resolver once each (no retry wait)."""
        if not CC:
            self.skipTest("requires host C compiler")
        host_cc.skip_unless_posix(self, CC)
        flags = ["-O1", "-g", "-fsanitize=address,undefined", "-DDNS_GOOD=1", "-Dgetaddrinfo=flaky_getaddrinfo"]
        exe = Path(self.tmp.name) / "plain-dns.exe"
        subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, "-DDCE_CHUPATHINGY_POC=1",
                        "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_plain_host.c"),
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_plain.c", "crossplay_warthog.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")],
                        "-o", str(exe)], capture_output=True, text=True, check=True, timeout=240)
        srv = PlainServer(framed(LIST), count=3)
        out = host_cc.run([str(exe), "localhost", str(srv.port), "/v1/console/games", "3"], capture_output=True, text=True, timeout=90)
        self.assertEqual(out.returncode, 0, out.stdout + out.stderr)
        lines = out.stdout.splitlines()
        self.assertIn("error=0 http=200 bytes=%d finish=0 lines=1 kept=1 dns_fallback=0" % len(LIST), lines[0])
        for line in lines[1:3]:
            self.assertIn("error=0 http=200 bytes=%d finish=0 lines=1 kept=1 dns_fallback=1" % len(LIST), line)
        self.assertEqual(lines[3], "dns_calls=3")   # one lookup a fetch once an address is known: no retry wait
        self.assertTrue(srv.request.decode().startswith("GET /v1/console/games HTTP/1.1\r\nHost: localhost\r\n"))
        # never an address without a lookup by name that worked: a resolver that never answers fails the fetch
        flags[3] = "-DDNS_GOOD=0"
        none = Path(self.tmp.name) / "plain-nodns.exe"
        subprocess.run([host_cc.cc_for(flags, CC, posix=True), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, "-DDCE_CHUPATHINGY_POC=1",
                        "-I", str(ROOT / "src"), "-I", str(ROOT / "src/net"), str(ROOT / "tests/crossplay_plain_host.c"),
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_plain.c", "crossplay_warthog.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")],
                        "-o", str(none)], capture_output=True, text=True, check=True, timeout=240)
        out = host_cc.run([str(none), "localhost", "9", "/v1/console/games"], capture_output=True, text=True, timeout=90)
        self.assertIn("error=%d http=0 bytes=0" % DB["DNS"], out.stdout)   # its own error number, for the serial row
        self.assertIn("dns_fallback=0", out.stdout)

    def test_good(self):
        out = self.fetch(framed(LIST))
        self.assertIn("error=0 http=200 bytes=%d finish=0 lines=1 kept=1" % len(LIST), out)
        req = self.srv.request.decode()
        self.assertTrue(req.startswith("GET /v1/console/games HTTP/1.1\r\nHost: localhost\r\n"), req)
        self.assertEqual(sorted(l.split(":")[0] for l in req.split("\r\n")[1:] if l), ["Accept-Encoding", "Host", "User-Agent"])

    def test_connect_retries_while_the_link_comes_up(self):
        """#462 (her b17, Flycast BBA: the re-opened link's first connect failed at once, XPLIST error=1 ms_dns=0 ms_total=0): nothing listens at first (an immediate connect
        failure), the server comes up about 0.6 s later: the fetch tries again on the lookup's schedule (250 / 500 / 1000 ms) and the list loads."""
        self.fetch(framed(LIST))   # builds the host driver
        probe = socket.create_server(("127.0.0.1", 0))
        port = probe.getsockname()[1]
        probe.close()
        done = []
        worker = threading.Thread(target=lambda: done.append(host_cc.run([str(type(self).exe), "localhost", str(port), "/v1/console/games"], capture_output=True, text=True, timeout=60)))
        worker.start()
        time.sleep(0.6)
        self.srv = PlainServer(framed(LIST), port=port)
        worker.join(60)
        self.assertEqual(len(done), 1)
        self.assertIn("error=0 http=200 bytes=%d finish=0 lines=1 kept=1" % len(LIST), done[0].stdout)

    def test_chunked_and_slow(self):
        body = b"HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n%x\r\n" % len(LIST) + LIST + b"\r\n0\r\n\r\n"
        self.assertIn("error=0 http=200 bytes=%d finish=0 lines=1 kept=1" % len(LIST), self.fetch(body))
        whole = FIXTURE.read_bytes()
        out = self.fetch(framed(whole), drip=6000)   # MODELLED slow line, not a phone line
        self.assertIn("error=0 ", out)
        self.assertIn("finish=0 lines=40 ", out)

    def test_a_list_without_its_end_is_refused(self):
        self.assertIn("error=0 http=200 bytes=%d finish=3 " % (len(LIST) - 4), self.fetch(framed(LIST[:-4])))
        self.assertIn("finish=3 ", self.fetch(framed(b"warthog-list 1 2\n" + GAME + b"end\n")))   # a line short
        self.assertIn("finish=4 ", self.fetch(framed(b"<html>not the list</html>\n")))
        self.assertIn("finish=4 ", self.fetch(framed(b"warthog-list 2 0\nend\n")))
        self.assertIn("finish=0 lines=0 kept=0", self.fetch(framed(b"warthog-list 1 0\nend\n")))   # no games is an answer

    def test_http_failures(self):
        self.assertIn("error=%d " % DB["NETWORK"], self.fetch(b"HTTP/1.1 503 No\r\nContent-Length: 0\r\n\r\n"))
        self.assertIn("error=%d " % DB["NETWORK"], self.fetch(b"HTTP/1.1 302 Found\r\nLocation: http://elsewhere.invalid/\r\nContent-Length: 0\r\n\r\n"))   # no redirects
        self.assertIn("error=%d " % DB["PROTOCOL"], self.fetch(b"HTTP/1.1 200 OK\r\nContent-Encoding: gzip\r\nContent-Length: 1\r\n\r\nx"))
        self.assertIn("error=%d " % DB["NETWORK"], self.fetch(b"HTTP/1.1 200 OK\r\nContent-Length: 500\r\n\r\ncut"))   # closed before the framed end
        self.assertIn("error=%d " % DB["PROTOCOL"], self.fetch(framed(b"\n" * 17000)))   # over the body limit


class DnsRetry(unittest.TestCase):
    """src/net/net_dns_retry.h with a mocked getaddrinfo (tests/net_dns_retry_test.c): fails N times then resolves, bounded, cancel stops the wait."""
    def test_lookup_retries_then_resolves(self):
        if not CC:
            self.skipTest("requires host C compiler")
        variants = (("plain", ["-O2"]), ("sanitize", ["-O1", "-g", "-fsanitize=address,undefined"]))
        for name, flags in variants:
            with self.subTest(variant=name), tempfile.TemporaryDirectory(prefix="net-dns-retry-") as tmp:
                if name == "sanitize" and not host_cc.sanitizer_supported():
                    # no ASan / UBSan runtime on this machine (MinGW has none): this variant is skipped, the plain variant above still runs.
                    # On a Windows host with only the launcher's toolchain the sanitizer coverage of this test is lost (Visual Studio's clang runs it where installed).
                    self.skipTest(host_cc.ASAN_REASON)
                exe = Path(tmp) / "dns.exe"
                subprocess.run([host_cc.cc_for(flags, CC), "-std=gnu11", "-Wall", "-Wextra", "-Werror", *flags, *netdb_shim_flags(tmp), "-I", str(ROOT / "src"),
                                str(ROOT / "tests/net_dns_retry_test.c"), "-o", str(exe)], check=True, timeout=120)
                run = host_cc.run([str(exe)], capture_output=True, text=True, timeout=60)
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
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_fetch.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")],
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
        body = OLD_FIXTURE.read_bytes()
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
        # the same POSIX compiler and runner as setUpClass (the fetch is sockets and netdb; the objects it links are its ELF objects)
        subprocess.run([host_cc.cc_for(self.flags, CC, posix=True), "-std=gnu11", *self.flags, "-DDNS_FLAKY=2", "-Dgetaddrinfo=flaky_getaddrinfo", str(ROOT / "tests/crossplay_fetch_host.c"),
                        *[str(ROOT / "src/net" / c) for c in ("crossplay_fetch.c", "crossplay_http.c", "crossplay_catalog.c", "crossplay_limits.c", "opence_content.c")],
                        *[str(self.lib / (n + ".o")) for n in self.names], "-o", str(exe)], check=True, timeout=240)
        srv = Server(self.dir / "good.pem", self.dir / "srv.key", OK, 0)
        out = host_cc.run([str(exe), "localhost", str(srv.port), "/v1/games.txt?fields=24&coop=1", str(self.dir / "ca.der")],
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
