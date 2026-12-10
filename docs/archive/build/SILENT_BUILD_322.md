# #322: a Build opens no terminal windows (2026-11-13, Senior)

hardware report: during a launcher Build a very large number of terminal windows open for a split second and close, and move the focus away.

## Cause (by code, MEASURED below)

The launcher window runs under `pythonw.exe` (dc-halo.exe starts `pythonw launcher\launcher.py`, launcher/exe/stub.c): the process has NO console. Every console program
it starts without `CREATE_NO_WINDOW` gets a console window of its own: on Windows 11 a Terminal window (`OpenConsole.exe` / `WindowsTerminal.exe`), shown, focus taken.
`launcher.run_streaming` (the Build) used a plain `subprocess.Popen`, and so did every other child the window starts. A child created WITH the flag runs on a console with no
window and its console children inherit it: the flag on the top-level launches silences the whole tree.

No `DETACHED_PROCESS`, `CREATE_NEW_CONSOLE`, `shell=True`, `os.system`, `Start-Process` or `cmd /c start` exists in launcher/ or the build-path tools (test pins it).

## Every spawn on the build path and its flags

| Where | Started by | Flags before | Now |
|---|---|---|---|
| launcher/launcher.py `_run_step` / `run_streaming` (every Build step: powershell build-game.ps1 / -Command, python h2_cortana / h2_maps / extract-* / stage_discs / release_build) | the window (pythonw, no console) | none: a console window per step | quiet_proc.install(): CREATE_NO_WINDOW |
| launcher.py setup / install actions: `winget`, `pip install`, `setup_build_venv.py`, `build_launcher_exe.py`, `setup-repos.ps1`, KOS / toolchain `powershell -File`, MSYS2 `bash -lc` (lines 714-1088) | the window | none | quiet_proc.install() |
| launcher.py git checks (`git_run`, `new_requirements`) and the build Python's import checks (`build_env_ready`, one `python -c import X` per module) | the window | none: a window EACH | quiet_proc.install() |
| launcher.py `stop_tree` (`taskkill /F /T`) | the Stop button | none | quiet_proc.install() |
| launcher.py CLI `cmd_build` / `cmd_install` in a terminal | the terminal's console | inherits it | unchanged: install() does nothing when a console exists |
| launcher.py Play: Flycast / Demul (`subprocess.Popen`, 1558 / 1588) | the window | none (a GUI program: its window is the point); the `--console` copy already had CREATE_NO_WINDOW (1561) | install() adds the flag: it has no effect on a GUI exe |
| controller.py: `subprocess.Popen([python, launcher.py])` (window restart), `os.startfile(folder)` | the window | none / ShellExecute | the restart gets the flag; startfile opens Explorer on purpose |
| Under a Build step (build-game.ps1 -> make -> MSYS2 recipes, kos-cc / gcc, mkdcdisc; python bake workers: build_map.py, convert_*.py, bake_*.py, ffmpeg, wav2adpcm, git; multiprocessing in convert_video) | the step's windowless console | inherit | inherit (no new console: no DETACHED / NEW_CONSOLE anywhere). Explicit flags that exist: step_stamps / convert_bitmaps / release_build / build_launcher_exe use CREATE_NO_WINDOW only (test pins every `creationflags=`) |
| dc-halo.exe stub (launcher/exe/stub.c) | the double click | pythonw (no console); the python.exe fallback is CREATE_NO_WINDOW | unchanged |
| tools/mapeditor (its own window program, Bake cards) | pythonw | none | NOT in this patch: call `quiet_proc.install()` at its start (Junior's lane) |

AST inventory (launcher/ + tools/ minus mapeditor / net / flycast-kit / cc_shim): 60 `subprocess.run/Popen/call/check_*` calls in 33 files; 16 + 1 in the window (launcher.py,
controller.py); 5 carry an explicit creationflags (all CREATE_NO_WINDOW).

## The fix

`tools/quiet_proc.py` (stdlib only): `install()` patches `subprocess.Popen.__init__` to add CREATE_NO_WINDOW to every child (`run` / `call` / `check_output` build a Popen).
`launcher.cmd_gui` calls it before the controller and the view exist (not when GUI_HIDDEN: tests). It does nothing when the process has a console (a terminal run keeps its
visible output), a caller's own DETACHED_PROCESS / CREATE_NEW_CONSOLE stays, and there is NO STARTUPINFO hide (it would hide the first window of a GUI child: the emulator).
The Build's output still goes to the BUILD log (run_streaming reads the step's pipe).

## Measurement (tools/window_watch.py + window_watch_probe.py)

The probe is a window program (pythonw, no console) on a PRIVATE desktop (CreateDesktopW), so nothing shows on the real one. It runs the launcher's own `run_streaming` on
a short step (powershell with python, cmd and git children) and, directly from the window process, 3 x `launcher.git_run` and 3 x `python -c import` (the kind of check the window runs).
The watcher polls every 2 ms: windows on the desktop (EnumDesktopWindows), new processes (Toolhelp snapshot; `openconsole.exe` / `windowsterminal.exe` = a terminal window,
`conhost.exe` alone = the headless host of a console with no window), and with `--real` foreground changes (GetForegroundWindow).

| run | seconds | terminal windows (OpenConsole) | conhost (headless or not) | foreground changes |
|---|---|---|---|---|
| before (unpatched Popen), one step + 6 window-side children | 1.5 | **7** | 7 | not measured (private desktop) |
| after (`--quiet`: install() first), same | 0.6 | **0** | 7 | not measured |
| after, on the real desktop (`probe --quiet --real`) | 0.5 | **0** | 7 | **0**, 0 new windows |

A real Build runs several steps (build_steps: 4 prepare steps and 1-6 more) and each window-side check is one more window: the "very large number" is that sum. The EnumDesktopWindows column stayed 0 in every run: on Windows 11 the
terminal window is hosted by Windows Terminal outside the private desktop, so the process count (OpenConsole) is the measure that sees it.
Honest note: the unpatched runs (4 of them) may have shown a terminal window on the real desktop for a moment; none were run after the fix.

Test: tests/test_quiet_proc_322.py (install / keep own flags / idempotent / terminal untouched; wiring before the controller; scan for own-console flags, shell windows,
Start-Process, non-hidden creationflags; the patched probe opens 0 terminal windows).
