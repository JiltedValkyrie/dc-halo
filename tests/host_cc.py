"""The host C compiler(s) the native (OpenCE / net / directory) tests compile their own harness with, per platform.

The default compiler is whatever CC / gcc / cc the machine has. A SANITIZER variant (-fsanitize=address,undefined) needs a compiler with the sanitizer runtime:
  Linux / macOS: the default compiler when it links one, else clang.
  Windows: MSYS2's MinGW gcc has none, so Visual Studio's own LLVM clang (VC\\Tools\\Llvm\\x64\\bin\\clang.exe, target x86_64-pc-windows-msvc, ASan + UBSan runtime in the
  MSVC tools) is used, found with vswhere; its MSVC / SDK environment (INCLUDE, LIB, PATH) comes from VsDevCmd.bat and is merged into this process once, so the compiler and the
  produced exe (which loads clang_rt.asan_dynamic-x86_64.dll) work from any shell. A small shim (cc_for) hands the gcc-style command line to that clang, dropping what the MSVC
  driver does not know (-lm, -lpthread, -Wl,...).
POSIX harnesses (sockets, poll, pthread, GNU ld --wrap / --gc-sections): on Windows the machine's WSL distro gcc when WSL is installed (wsl.exe --exec gcc; paths
  D:/x -> /mnt/d/x; the produced Linux exe is run through wsl.exe by host_cc.run); otherwise the test is skipped with POSIX_REASON (MSYS2's MinGW has no sys/socket.h).
  The native gcc / clang elsewhere.
Test switch HALO_TEST_LAUNCHER_ONLY=1: hides the WSL distro and Visual Studio's clang, the way a Windows machine that has only the launcher's Setup looks (MSYS2 MINGW64
  gcc). Every variant that then needs them skips with its named reason; the plain variants that need only gcc still run.
A variant is skipped only where no compiler on the platform can build it, with the reason; the plain (strict / fast math) variants always run. No assertion is changed."""
import atexit
import os
import re
import shutil
import subprocess
import sys
import tempfile
import threading
import unittest
from pathlib import Path

_cache = {}
SANITIZE = "-fsanitize"
SANITIZER_REASON = "no compiler on this machine links the AddressSanitizer / UBSan runtime (needs gcc or clang with libasan, or Visual Studio's LLVM clang on Windows)"
POSIX_REASON = "requires a POSIX C toolchain (sockets, poll and pthread headers): gcc or clang on Linux / macOS; MSYS2's MINGW64 gcc does not have them"
ASAN_REASON = "requires the address sanitizer runtime (not in MinGW): this variant is skipped; the plain variant runs"
NO_COMPILER_REASON ="requires a host C compiler: the launcher's Setup installs MSYS2 with mingw64 gcc (put its bin folder on PATH, or set CC)"
LAUNCHER_ONLY_ENV = "HALO_TEST_LAUNCHER_ONLY"   # test switch, see the module docstring
GC_REASON = "no linker on this machine drops the unused runtime code the harness relies on (--gc-sections)"
_VS_ENV_KEYS = ("INCLUDE", "LIB", "LIBPATH", "UCRTVersion", "UniversalCRTSdkDir", "VCINSTALLDIR", "VCToolsInstallDir", "VSINSTALLDIR", "WindowsSdkDir", "WindowsSDKVersion",
                "WindowsSdkBinPath", "WindowsLibPath", "Platform")
_DROP_FOR_MSVC_CLANG = ("-lm", "-lpthread", "-pthread", "-ldl")
# what the MSVC-target clang needs where gcc needs nothing: the CRT "deprecated" warnings (fopen / strcpy under -Werror) off, POSIX names kept, sh4zam's thread-local model
# off (its default wants pthread.h; the harnesses are single threaded), and clang-only warnings under -Werror off (GNU _Alignof(expression), gcc's `optimize` attribute, a
# set-but-unused local in sh4zam's software memcpy): gcc raises none of them
_MSVC_CLANG_ADD = ["-D_CRT_SECURE_NO_WARNINGS", "-D_CRT_NONSTDC_NO_DEPRECATE", "-DSHZ_TLS_MODEL=0", "-Wno-gnu-alignof-expression", "-Wno-unknown-attributes", "-Wno-unused-but-set-variable"]
_shim_dir = None
_shim_lock = threading.RLock()   # tests compile from thread pools: one shim, written once


def default_cc():
    """CC / gcc / cc on PATH; on Windows else the MSYS2 MINGW64 gcc the launcher's Setup installs (MSYS2_ROOT, default C:/msys64); None when there is none."""
    found = shutil.which(os.environ.get("CC", "gcc")) or shutil.which("cc")
    if found or os.name != "nt":
        return found
    msys = Path(os.environ.get("MSYS2_ROOT") or "C:/msys64") / "mingw64" / "bin" / "gcc.exe"
    return str(msys) if msys.is_file() else None


def _run(cmd, **kw):
    return subprocess.run(cmd, capture_output=True, timeout=kw.pop("timeout", 120), **kw)


def _probe(cc, key, source, flags):
    if (cc, key) in _cache:
        return _cache[(cc, key)]
    ok = False
    if cc:
        with tempfile.TemporaryDirectory(prefix="host-cc-", ignore_cleanup_errors=True) as tmp:
            src, exe = Path(tmp) / "probe.c", Path(tmp) / "probe.exe"
            src.write_text(source, encoding="utf-8")
            try:
                ok = _run([cc, *flags, str(src), "-o", str(exe)]).returncode == 0 and _run([str(exe)], timeout=60).returncode == 0
            except (OSError, subprocess.SubprocessError):
                ok = False
    _cache[(cc, key)] = ok
    return ok


# ---- Windows: Visual Studio's LLVM clang -------------------------------------------------------------------------------------------------------------------------------

def launcher_only():
    """True under HALO_TEST_LAUNCHER_ONLY=1: no WSL distro and no Visual Studio clang are probed (a machine with only the launcher's setup)."""
    return os.environ.get(LAUNCHER_ONLY_ENV) == "1"


def _visual_studio_clang():
    """(clang.exe, VsDevCmd.bat) of an installed Visual Studio that has the LLVM x64 tools, else (None, None)."""
    if os.name != "nt" or launcher_only():
        return None, None
    roots = []
    vswhere = Path(os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")) / "Microsoft Visual Studio/Installer/vswhere.exe"
    if vswhere.is_file():
        try:
            out = _run([str(vswhere), "-all", "-products", "*", "-property", "installationPath"], text=True, errors="replace").stdout
            roots += [Path(line.strip()) for line in out.splitlines() if line.strip()]
        except (OSError, subprocess.SubprocessError):
            pass
    for base in (os.environ.get("ProgramFiles", "C:/Program Files"), os.environ.get("ProgramFiles(x86)", "C:/Program Files (x86)")):
        for year in ("2022", "2019"):
            for edition in ("Community", "Professional", "Enterprise", "BuildTools"):
                roots.append(Path(base) / "Microsoft Visual Studio" / year / edition)
    for root in roots:
        clang = root / "VC/Tools/Llvm/x64/bin/clang.exe"
        devcmd = root / "Common7/Tools/VsDevCmd.bat"
        if clang.is_file() and devcmd.is_file():
            return str(clang), str(devcmd)
    return None, None


def _activate_visual_studio_environment(devcmd):
    """Merge VsDevCmd's INCLUDE / LIB / ... into os.environ (once) and append its PATH entries (the ASan runtime DLL dir): MinGW gcc stays first on PATH."""
    if _cache.get(("vsenv", devcmd)):
        return
    _cache[("vsenv", devcmd)] = True
    dump = _run(["cmd", "/c", f'call "{devcmd}" -arch=x64 -no_logo >nul 2>&1 && set'], text=True, errors="replace").stdout
    env = {}
    for line in dump.splitlines():
        if "=" in line:
            key, _, value = line.partition("=")
            env[key.strip()] = value
    for key in _VS_ENV_KEYS:
        if key in env:
            os.environ[key] = env[key]
    have = [p.lower() for p in os.environ.get("PATH", "").split(os.pathsep)]
    extra = [p for p in env.get("Path", env.get("PATH", "")).split(os.pathsep) if p and p.lower() not in have]
    os.environ["PATH"] = os.environ.get("PATH", "") + os.pathsep + os.pathsep.join(extra)


_SHIM_COMMON = (
    "import ctypes, subprocess, sys\n"
    "def hold(name):   # machine-wide named mutex, released when this process ends: 10 shards share one WSL and one VS toolchain\n"
    "    k = ctypes.windll.kernel32\n"
    "    k.CreateMutexW.restype = ctypes.c_void_p\n"
    "    k.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]\n"
    "    handle = k.CreateMutexW(None, False, name)\n"
    "    k.WaitForSingleObject(handle, 0xFFFFFFFF)\n"
    "    return handle\n"
    "def run(cmd):   # tool output may be in the console code page (cp932): hand it on as ASCII so a UTF-8 reader never fails on it\n"
    "    r = subprocess.run(cmd, capture_output=True)\n"
    "    for data, out in ((r.stdout, sys.stdout), (r.stderr, sys.stderr)):\n"
    "        out.write(data.decode('mbcs', 'replace').encode('ascii', 'backslashreplace').decode('ascii'))\n"
    "        out.flush()\n"
    "    return r.returncode\n")


def text_of(done):
    """stdout + stderr of a finished subprocess (bytes or str), readable whatever code page the tool wrote."""
    parts = []
    for data in (done.stdout, done.stderr):
        if isinstance(data, bytes):
            data = data.decode("mbcs" if os.name == "nt" else "utf-8", "replace")
        parts.append(data or "")
    return "".join(parts)


def _shim(clang):
    """A .cmd that runs `clang` on the gcc-style command line minus the options the MSVC driver does not know (needs this Python)."""
    global _shim_dir
    with _shim_lock:
        if _shim_dir is None:
            _shim_dir = tempfile.TemporaryDirectory(prefix="host-cc-shim-")
            atexit.register(_shim_dir.cleanup)
        folder = Path(_shim_dir.name)
        script, cmd = folder / "cc_shim.py", folder / "cc-san.cmd"
        if not cmd.exists():
            script.write_text(
                _SHIM_COMMON +
                f"DROP = {_DROP_FOR_MSVC_CLANG!r}\n"
                "args = [a for a in sys.argv[1:] if a not in DROP and not a.startswith('-Wl,')]\n"
                "hold('Local\\\\dc-halo-vs-clang')   # one VS clang at a time across the shards\n"
                f"sys.exit(run([{clang!r}] + args + {_MSVC_CLANG_ADD!r}))   # after args: -Wall / -Wextra must not switch the -Wno-... back on\n", encoding="utf-8")
            cmd.write_text(f'@"{sys.executable}" "{script}" %*\r\n', encoding="utf-8")
    return str(cmd)


def sanitizer_cc():
    """A compiler (path or shim) that builds -fsanitize=address,undefined programs that run, else None. Cached."""
    if ("san", "cc") in _cache:
        return _cache[("san", "cc")]
    found = None
    default = default_cc()
    flags = ["-O1", "-g", "-fsanitize=address,undefined"]
    source = "int main(void) { return 0; }\n"
    if os.name == "nt":
        clang, devcmd = _visual_studio_clang()
        if clang:
            _activate_visual_studio_environment(devcmd)
            shim = _shim(clang)
            if _probe(shim, "sanitizer", source, flags):
                found = shim
    else:
        for candidate in (default, shutil.which("clang")):
            if candidate and _probe(candidate, "sanitizer", source, flags):
                found = candidate
                break
    _cache[("san", "cc")] = found
    return found


def cc_for(flags, default=None, posix=False):
    """The compiler to build with `flags`: the sanitizer-capable one when they ask for -fsanitize, else `default` (CC when not given). posix=True: the harness needs sockets / poll / pthread,
    so the POSIX compiler (on Windows the WSL gcc, which has the sanitizers too)."""
    default = default or default_cc()
    # a missing compiler or runtime is a named skip raised here (inside a subTest it skips that variant only), never a compile error on the MinGW gcc
    if posix:
        cc = posix_cc(default)   # None on Windows without WSL: MinGW has no sys/socket.h
        if not cc:
            raise unittest.SkipTest(POSIX_REASON)
        return cc
    if any(SANITIZE in str(f) for f in flags):
        cc = sanitizer_cc()
        if not cc:
            raise unittest.SkipTest(SANITIZER_REASON)
        return cc
    if not default:
        raise unittest.SkipTest(NO_COMPILER_REASON)
    return default


def sanitizer_supported(cc=None):
    return sanitizer_cc() is not None


def skip_unless_sanitizer(case, flags=(), cc=None):
    """Skip `case` (a TestCase; inside a subTest only that variant) when `flags` ask for a sanitizer no compiler here can build."""
    if any(SANITIZE in str(f) for f in flags) and not sanitizer_supported():
        case.skipTest(SANITIZER_REASON)


def runnable(case, variants, cc=None):
    """Yield the (name, flags, ...) variants the platform can build; a variant that needs an unavailable sanitizer is reported as a skipped subTest (with the reason)."""
    for variant in variants:
        flags = variant[1]
        if any(SANITIZE in str(f) for f in flags) and not sanitizer_supported():
            with case.subTest(variant=variant[0]):
                case.skipTest(SANITIZER_REASON)
            continue
        yield variant


def skip_variant(case, name, reason=SANITIZER_REASON):
    """Record variant `name` as a skipped subTest (for a hand-written loop that then `continue`s)."""
    with case.subTest(variant=name):
        case.skipTest(reason)


# ---- POSIX: native, or on Windows the WSL distro's gcc ----------------------------------------------------------------------------------------------------------------------

_wsl_probe_lock = threading.Lock()   # the probe runs once, from one thread at a time (the native tests call it from their thread pools)


def _wsl():
    """wsl.exe when a distro with gcc answers, else None (Windows only). The probe is one wsl.exe launch under the same machine-wide mutex as the test's own
    launches (_wsl_launch): WSL1 drops concurrent launches, so an unguarded probe from a pool thread read as 'no WSL' and the POSIX builds fell back to MinGW."""
    if os.name != "nt" or launcher_only():
        return None
    with _wsl_probe_lock:
        if ("wsl", "path") in _cache:
            return _cache[("wsl", "path")]
        found = shutil.which("wsl.exe") or shutil.which("wsl")
        if found:
            try:
                with _wsl_launch():
                    ok = _run([found, "--exec", "gcc", "--version"]).returncode == 0
            except (OSError, subprocess.SubprocessError):
                ok = False
            found = found if ok else None
        _cache[("wsl", "path")] = found
        return found


def _wsl_path(text):
    """A Windows path inside an argument -> the WSL path (a drive path, back or forward slashes -> /mnt/d/x); other text unchanged."""
    text = str(text)
    if re.search(r"[A-Za-z]:[\\/]", text):
        text = re.sub(r"([A-Za-z]):[\\/]", lambda m: "/mnt/" + m.group(1).lower() + "/", text).replace("\\", "/")
    return text


_WSL_SHIM = (
    _SHIM_COMMON +
    "import re\n"
    "def conv(a):\n"
    "    if re.search(r'[A-Za-z]:[\\\\/]', a):\n"
    "        a = re.sub(r'([A-Za-z]):[\\\\/]', lambda m: '/mnt/' + m.group(1).lower() + '/', a).replace('\\\\', '/')\n"
    "    return a\n"
    "hold('Local\\\\dc-halo-wsl')   # WSL1 drops concurrent wsl.exe launches (exit 1 / -1, no output): one at a time, across every shard\n"
    "sys.exit(run([{wsl!r}, '--exec', 'gcc'] + [conv(a) for a in sys.argv[1:]]))\n")


class _wsl_launch:
    """The same machine-wide WSL mutex around a wsl.exe launch made by the test itself (running a built ELF)."""
    def __enter__(self):
        import ctypes
        self.k = ctypes.windll.kernel32
        self.k.CreateMutexW.restype = ctypes.c_void_p
        self.k.WaitForSingleObject.argtypes = [ctypes.c_void_p, ctypes.c_uint32]
        self.k.ReleaseMutex.argtypes = [ctypes.c_void_p]
        self.k.CloseHandle.argtypes = [ctypes.c_void_p]
        self.handle = self.k.CreateMutexW(None, False, "Local\\dc-halo-wsl")
        self.k.WaitForSingleObject(self.handle, 0xFFFFFFFF)
        return self

    def __exit__(self, *exc):
        self.k.ReleaseMutex(self.handle)
        self.k.CloseHandle(self.handle)


def posix_cc(default=None):
    """A compiler for POSIX harnesses: the default one off Windows, the WSL gcc shim on Windows; None when there is none."""
    default = default or default_cc()
    if os.name != "nt":
        return default
    wsl = _wsl()
    if not wsl:
        return None
    global _shim_dir
    with _shim_lock:
        if _shim_dir is None:
            _shim_dir = tempfile.TemporaryDirectory(prefix="host-cc-shim-")
            atexit.register(_shim_dir.cleanup)
        folder = Path(_shim_dir.name)
        script, cmd = folder / "wsl_gcc.py", folder / "wsl-gcc.cmd"
        if not cmd.exists():
            script.write_text(_WSL_SHIM.format(wsl=wsl), encoding="utf-8")
            cmd.write_text(f'@"{sys.executable}" "{script}" %*\r\n', encoding="utf-8")
    return str(cmd)


def run(cmd, **kw):
    """subprocess.run, but a Linux executable (ELF, built by posix_cc on Windows) is run through wsl.exe with its path arguments converted."""
    exe = Path(str(cmd[0]))
    if os.name == "nt" and exe.is_file():
        try:
            with open(exe, "rb") as f:
                elf = f.read(4) == b"\x7fELF"
        except OSError:
            elf = False
        if elf and _wsl():
            cmd = [_wsl(), "--exec", *[_wsl_path(a) for a in cmd]]
            with _wsl_launch():
                return subprocess.run(cmd, **kw)
    return subprocess.run(cmd, **kw)


def posix_supported(cc=None):
    """True when a POSIX compiler exists (native, or the WSL gcc on Windows) that builds a program with sockets / poll / pthread and runs it."""
    cc = posix_cc(cc)
    if not cc:
        return False
    if (cc, "posix") in _cache:
        return _cache[(cc, "posix")]
    ok = False
    with tempfile.TemporaryDirectory(prefix="host-cc-posix-", ignore_cleanup_errors=True) as tmp:
        src, exe = Path(tmp) / "p.c", Path(tmp) / "p.exe"
        src.write_text("#include <arpa/inet.h>\n#include <poll.h>\n#include <pthread.h>\n#include <sys/socket.h>\nint main(void) { return 0; }\n", encoding="utf-8")
        try:
            ok = _run([cc, str(src), "-o", str(exe), "-lpthread"]).returncode == 0 and run([str(exe)], capture_output=True, timeout=60).returncode == 0
        except (OSError, subprocess.SubprocessError):
            ok = False
    _cache[(cc, "posix")] = ok
    return ok


def skip_unless_posix(case, cc=None):
    if not posix_supported(cc):
        case.skipTest(POSIX_REASON)


# ---- linker ------------------------------------------------------------------------------------------------------------------------------------------------------------

def gc_sections_cc(cc=None):
    """A compiler whose linker drops undefined references from discarded -ffunction-sections code (GNU ld on Linux, lld-link via Visual Studio's clang on Windows;
    MinGW ld reports them), else None."""
    key = ("gc", "cc")
    if key in _cache:
        return _cache[key]
    source_a = "extern int missing(void);\nint unused_user(void) { return missing(); }\n"
    source_b = "int unused_user(void);\nint kept(void) { return 1; }\nint main(void) { return kept() - 1; }\n"
    candidates = [cc or default_cc()]
    if os.name == "nt":
        candidates.append(posix_cc())   # GNU ld on the WSL distro drops them
        clang, devcmd = _visual_studio_clang()
        if clang:
            _activate_visual_studio_environment(devcmd)
            candidates.append(_shim(clang))
    found = None
    for candidate in candidates:
        if not candidate:
            continue
        with tempfile.TemporaryDirectory(prefix="host-cc-gc-", ignore_cleanup_errors=True) as tmp:
            a, b, exe = Path(tmp) / "a.c", Path(tmp) / "b.c", Path(tmp) / "gc.exe"
            a.write_text(source_a, encoding="utf-8")
            b.write_text(source_b, encoding="utf-8")
            try:
                if _run([candidate, "-O1", "-ffunction-sections", "-fdata-sections", str(a), str(b), "-Wl,--gc-sections", "-o", str(exe)]).returncode == 0:
                    found = candidate
                    break
            except (OSError, subprocess.SubprocessError):
                pass
    _cache[key] = found
    return found


def skip_unless_gc_sections(case, cc=None):
    if gc_sections_cc(cc) is None:
        case.skipTest(GC_REASON)


# ---- tools -------------------------------------------------------------------------------------------------------------------------------------------------------------

def find_patch():
    """GNU patch: on PATH, else next to this machine's MSYS2 / Git for Windows (a Python subprocess does not get their usr/bin); None when there is none."""
    found = shutil.which("patch")
    if found:
        return found
    for candidate in ("C:/msys64/usr/bin/patch.exe", "C:/Program Files/Git/usr/bin/patch.exe", "C:/Program Files (x86)/Git/usr/bin/patch.exe"):
        if Path(candidate).is_file():
            return candidate
    return None


def unload_library(lib):
    """Release a ctypes.CDLL so its file can be deleted (Windows keeps a loaded DLL locked: tearDownClass raised PermissionError on the temp dir). Safe to call twice."""
    handle = getattr(lib, "_handle", None)
    if not handle:
        return
    try:
        import _ctypes
        if os.name == "nt":
            _ctypes.FreeLibrary(handle)
        else:
            _ctypes.dlclose(handle)
    except OSError:
        pass
    lib._handle = 0
