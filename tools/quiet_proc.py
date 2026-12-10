"""Silent child processes for a window program (#322, hardware report: a Build opened a very large number of terminal windows for a split second and took the focus away).

pythonw.exe (the launcher window, the map editor) has NO console. Every console program it starts (powershell, python, git, winget, taskkill, ...) without
CREATE_NO_WINDOW gets a console window of its own, which flashes and takes the focus. A child created WITH the flag runs on a console without a window, and its
own console children inherit that one: so one flag on the top-level launches silences the whole build tree (build-game.ps1, make, gcc, python bake workers, ffmpeg).

    import quiet_proc
    quiet_proc.install()     # once, at the start of the window program; before any child is started

install() makes subprocess.Popen (so run / call / check_output too) add CREATE_NO_WINDOW to every child's creationflags. It does nothing on a process that HAS a console
(a terminal: `dc-halo.bat build` keeps its visible output) and off Windows. A caller that asks for DETACHED_PROCESS or CREATE_NEW_CONSOLE keeps its own choice. No STARTUPINFO
hide: that would also hide the first window of a GUI child (the emulator the Play button starts). Standard library only (the launcher loads it by path)."""
import os
import subprocess

CREATE_NO_WINDOW = 0x08000000
DETACHED_PROCESS = 0x00000008
CREATE_NEW_CONSOLE = 0x00000010
_original = None


def has_console():
    """True when this process owns a console window (a terminal run); False for pythonw and for a process started without one."""
    if os.name != "nt":
        return True
    import ctypes
    return bool(ctypes.windll.kernel32.GetConsoleWindow())


def flags(requested=0):
    """The creationflags a child gets: the caller's, plus CREATE_NO_WINDOW unless it chose its own console."""
    return requested if requested & (DETACHED_PROCESS | CREATE_NEW_CONSOLE) else requested | CREATE_NO_WINDOW


def install(force=False):
    """Patch subprocess.Popen for this process. True when it was patched now; False when not needed (a console exists, not Windows) or already done. force: tests."""
    global _original
    if _original is not None or (os.name != "nt" and not force) or (not force and has_console()):
        return False
    _original = subprocess.Popen.__init__

    def quiet_init(self, *args, **kwargs):
        if len(args) < 14:   # creationflags is the 14th positional parameter of Popen: a caller that gave it positionally is left alone
            kwargs["creationflags"] = flags(kwargs.get("creationflags", 0))
        _original(self, *args, **kwargs)
    subprocess.Popen.__init__ = quiet_init
    return True


def uninstall():
    global _original
    if _original is not None:
        subprocess.Popen.__init__ = _original
        _original = None
