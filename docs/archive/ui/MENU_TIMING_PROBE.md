# Menu timing probe

CODED 2026-11-04. Diagnostic only; no image, boot or measured runtime result.

`EXTRA_CFLAGS=-DMENU_TIMING_PROBE=1` on both main.c and scene.c enables probe.
Default OFF. Use fresh output objects; changing EXTRA_CFLAGS alone has no stamp.
OFF: no diagnostic state, timers, logging or evaluated arguments.
ON: 96 B state (compile assertion <=104 B, Lead budget <=128 B), VRAM 0 B,
AICA 0 B, no allocation. Scoped SH-4 MP/OpenCE compile: main text +2,360 B,
scene text +572 B, total +2,932 B code; data unchanged. Main static frame
5,220 -> 5,384 B (+164 B), scene_render 368 B unchanged; library call stack not
included. Diagnostic total resident code+state +3,028 B, not a 96 B total-RAM claim.
Both OFF stripped objects byte-identical to baseline d0b2f39d; no probe or
timer_us_gettime64 symbol in either OFF object. Existing scene texture initializer
warning occurs in baseline, OFF and ON; no new warning.

One `MENU TIME` row after 30 completed frames on same numeric page, at most
10 rows per process. Page change, level launch and wide-mode test discard partial
window. No per-frame print. Timer reads stop after cap. Other scene_render callers
do not sample. Serial output occurs after measured interval, but perturbs subsequent
audio/GPU scheduling; diagnostic timing alone cannot establish release FPS.

Row values: integer mean guest-timer microseconds, not host wall time. `wall`
includes timer overhead and excludes printf plus loop-tail checks. It equals five exclusive sums before
rounding: controls (poll/capture), logic (menu update, VMU, settings, story and music
selection), audio (audio_update only), ui (draw_menu plus glow/wash state), scene
(scene_render). Nested wait/upload/prep/submit partition scene function; never add
nested values to wall. Upload includes CPU staging copy and texture upload when
needed; cached path still measures its checks. Submit includes scene_begin,
geometry, overlays and scene_finish. Wait means pvr_wait_ready wall time, not GPU
execution. Scheduler/emulator/serial stalls remain included; no CPU-cycle claim.

No OpenCE behavior change: existing call order, arguments, rendering, menu input,
audio and game launch preserved; only timestamps around current frontend calls.
OpenCE interface behavior requires no adaptation for this diagnostic.

Portable tests: `python -m unittest tests.test_menu_timing_probe` cover reset on
page transition/launch/wide, exclusive/nested sums, serial-gap exclusion, 10-row
cap, zero clock reads outside title scope/after cap, and no OFF argument evaluation.
Parity source review PASS: diagnostic state and boundaries. Scoped suite: 39
checks pass, eight missing-asset checks skipped (fonts/a10/a30 unavailable here).
GCC checks run under Linux; privacy check runs on Windows because worktree Git
metadata names Windows paths. Runtime remains unmeasured; no image built or booted.
