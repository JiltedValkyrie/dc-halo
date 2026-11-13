"""Window watcher for #322: counts the top-level windows a command opens, and the focus it takes, while it runs.

    python tools/window_watch.py probe [--quiet]            runs tools/window_watch_probe.py (a short real build step through launcher.run_streaming)
                                                            as a window program (pythonw: no console) on a PRIVATE desktop, so nothing shows on yours
    python tools/window_watch.py run [--real] -- CMD ...    any command the same way; --real: on the desktop you are using (only for a run that should show nothing)

The private desktop (CreateDesktopW) has its own window list: EnumDesktopWindows sees every window the run creates there, visible or not, polled every few ms.
A console window of a child that was started without CREATE_NO_WINDOW is a ConsoleWindowClass / PseudoConsoleWindow window: that is what flashed. --real also
counts changes of the foreground window (GetForegroundWindow), which only the input desktop has. Prints one JSON line. Windows only, standard library only."""
import ctypes
import json
import subprocess
import sys
import time
from ctypes import wintypes
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
user32, kernel32 = ctypes.windll.user32, ctypes.windll.kernel32
DESKTOP_NAME = "dcwatch322"
GENERIC_ALL = 0x10000000
POLL_SECONDS = 0.002


class STARTUPINFOW(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("lpReserved", wintypes.LPWSTR), ("lpDesktop", wintypes.LPWSTR), ("lpTitle", wintypes.LPWSTR), ("dwX", wintypes.DWORD),
                ("dwY", wintypes.DWORD), ("dwXSize", wintypes.DWORD), ("dwYSize", wintypes.DWORD), ("dwXCountChars", wintypes.DWORD),
                ("dwYCountChars", wintypes.DWORD), ("dwFillAttribute", wintypes.DWORD), ("dwFlags", wintypes.DWORD), ("wShowWindow", wintypes.WORD),
                ("cbReserved2", wintypes.WORD), ("lpReserved2", ctypes.c_void_p), ("hStdInput", wintypes.HANDLE), ("hStdOutput", wintypes.HANDLE),
                ("hStdError", wintypes.HANDLE)]


class PROCESS_INFORMATION(ctypes.Structure):
    _fields_ = [("hProcess", wintypes.HANDLE), ("hThread", wintypes.HANDLE), ("dwProcessId", wintypes.DWORD), ("dwThreadId", wintypes.DWORD)]


ENUM = ctypes.WINFUNCTYPE(wintypes.BOOL, wintypes.HWND, wintypes.LPARAM)
user32.CreateDesktopW.restype = wintypes.HANDLE
user32.EnumDesktopWindows.argtypes = [wintypes.HANDLE, ENUM, wintypes.LPARAM]
user32.CloseDesktop.argtypes = [wintypes.HANDLE]
kernel32.CreateProcessW.argtypes = [wintypes.LPCWSTR, wintypes.LPWSTR, ctypes.c_void_p, ctypes.c_void_p, wintypes.BOOL, wintypes.DWORD, ctypes.c_void_p,
                                    wintypes.LPCWSTR, ctypes.POINTER(STARTUPINFOW), ctypes.POINTER(PROCESS_INFORMATION)]


def window_info(hwnd):
    cls = ctypes.create_unicode_buffer(256)
    user32.GetClassNameW(hwnd, cls, 256)
    return {"class": cls.value, "visible": bool(user32.IsWindowVisible(hwnd))}


def snapshot(desktop):
    found = {}

    def each(hwnd, _):
        found[int(hwnd or 0)] = window_info(hwnd)
        return True
    callback = ENUM(each)
    if desktop:
        user32.EnumDesktopWindows(desktop, callback, 0)
    else:
        user32.EnumWindows(callback, 0)
    return found


class PROCESSENTRY32W(ctypes.Structure):
    _fields_ = [("dwSize", wintypes.DWORD), ("cntUsage", wintypes.DWORD), ("th32ProcessID", wintypes.DWORD), ("th32DefaultHeapID", ctypes.c_size_t),
                ("th32ModuleID", wintypes.DWORD), ("cntThreads", wintypes.DWORD), ("th32ParentProcessID", wintypes.DWORD), ("pcPriClassBase", wintypes.LONG),
                ("dwFlags", wintypes.DWORD), ("szExeFile", wintypes.WCHAR * 260)]


CONSOLE_HOSTS = ("conhost.exe", "openconsole.exe", "windowsterminal.exe", "wt.exe")   # what a console window of a console child is hosted by (Windows 10 conhost; Windows 11 may delegate to Terminal)


def processes():
    """{pid: exe name lower} of every process now (Toolhelp snapshot, no window, no WMI)."""
    kernel32.CreateToolhelp32Snapshot.restype = wintypes.HANDLE
    snap = kernel32.CreateToolhelp32Snapshot(0x2, 0)
    found = {}
    entry = PROCESSENTRY32W()
    entry.dwSize = ctypes.sizeof(entry)
    ok = kernel32.Process32FirstW(snap, ctypes.byref(entry))
    while ok:
        found[entry.th32ProcessID] = entry.szExeFile.lower()
        ok = kernel32.Process32NextW(snap, ctypes.byref(entry))
    kernel32.CloseHandle(snap)
    return found


def pythonw():
    exe = Path(sys.executable)
    w = exe.with_name("pythonw.exe")
    return str(w if w.is_file() else exe)


def watch(argv, real=False, timeout=240.0):
    """Start argv as a console-less program on a private desktop (or this one), poll its windows; the report dict."""
    desktop = None if real else user32.CreateDesktopW(DESKTOP_NAME, None, None, 0, GENERIC_ALL, None)
    if not real and not desktop:
        raise OSError("CreateDesktopW failed: " + str(ctypes.get_last_error()))
    si = STARTUPINFOW()
    si.cb = ctypes.sizeof(si)
    if not real:
        si.lpDesktop = "WinSta0\\" + DESKTOP_NAME
    pi = PROCESS_INFORMATION()
    cmd = ctypes.create_unicode_buffer(subprocess.list2cmdline(argv))
    before = snapshot(desktop)
    known = set(processes())
    created = {}
    foreground = [user32.GetForegroundWindow()] if real else []
    if not kernel32.CreateProcessW(None, cmd, None, None, False, 0, None, str(ROOT), ctypes.byref(si), ctypes.byref(pi)):   # creationflags 0: as the exe stub starts pythonw
        raise OSError("CreateProcessW failed: " + str(ctypes.get_last_error()))
    seen, switches, start = {}, 0, time.time()
    while kernel32.WaitForSingleObject(pi.hProcess, 0) == 0x102 and time.time() - start < timeout:
        for hwnd, info in snapshot(desktop).items():
            if hwnd not in before and hwnd not in seen:
                seen[hwnd] = dict(info, at=round(time.time() - start, 3))
            elif hwnd in seen and info["visible"]:
                seen[hwnd]["visible"] = True
        for pid, name in processes().items():
            if pid not in known:
                known.add(pid)
                created[name] = created.get(name, 0) + 1
        if real:
            now = user32.GetForegroundWindow()
            if now != foreground[-1]:
                foreground.append(now)
                switches += 1
        time.sleep(POLL_SECONDS)
    code = wintypes.DWORD()
    kernel32.GetExitCodeProcess(pi.hProcess, ctypes.byref(code))
    if desktop:
        user32.CloseDesktop(desktop)
    consoles = [w for w in seen.values() if "Console" in w["class"]]
    return {"exit": code.value, "seconds": round(time.time() - start, 1), "new_windows": len(seen), "visible_windows": sum(w["visible"] for w in seen.values()),
            "console_windows": len(consoles), "visible_console_windows": sum(w["visible"] for w in consoles), "foreground_changes": switches if real else None,
            "classes": sorted({w["class"] for w in seen.values()}), "processes_started": created,
            "console_host_processes": sum(n for name, n in created.items() if name in CONSOLE_HOSTS),
            "terminal_windows": sum(n for name, n in created.items() if name in ("openconsole.exe", "windowsterminal.exe"))}   # conhost.exe alone is the headless host of a console with no window


def main(argv):
    real = "--real" in argv
    if argv and argv[0] == "probe":
        target = [pythonw(), str(ROOT / "tools" / "window_watch_probe.py")] + (["--quiet"] if "--quiet" in argv else [])
    elif argv and argv[0] == "run" and "--" in argv:
        target = argv[argv.index("--") + 1:]
    else:
        print(__doc__)
        return 2
    report = watch(target, real)
    report["mode"] = ("quiet" if "--quiet" in argv else "unpatched") if argv[0] == "probe" else "run"
    print(json.dumps(report))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
