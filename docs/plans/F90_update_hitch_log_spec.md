# Spec: serial breakdown of update frames over 200 ms (junior, 2026-10-31, proposal)

Owner of src: senior. Serial output only. No gameplay change, no visible effect.

## Why

Hitch rows only say "update 625". Gameplay hitches of 660 and 538 ms on a10a start (b11 log) show a stationary camera and normal draw counts, so the cost is inside update and the log cannot say which part.

## What

When one frame's update step exceeds 200 ms and the frame is gameplay (not a load frame), print one line after the existing Hitch row:

`HITCHUPD <frame ms>: script <ms> actors <ms> ai <ms> sfx <ms> voice <ms> music <ms> disc <ms> (<opens> opens, <reads> reads, <KB> KB) save <ms> lazy <ms> other <ms>`

- Use the same tick counter the Hitch row uses; one timestamp at the start and end of each update sub-step (script, actors, AI, sfx/voice/music poll, autosave or checkpoint write, lazy tag/model/sfx loads).
- `disc` and the opens/reads/KB come from the existing LOADTIME disc counters (take a delta over the frame).
- `lazy` row names the first lazy load tag seen in the frame (tag path), if any.
- Cost when quiet: the timestamps only; print only above 200 ms, at most 1 line per second.
- Debug-info tier only is acceptable; it must not change order of work.

## Check

A host test pins the format string and the 200 ms gate (no print under the gate).

## Add-on logging fixes (low priority, after the slim and voice fixes; lead accepted 2026-10-31)

1. Reset the first-frame / Hitch clock at every level start.
2. One serial row when level_view is entered and when it is left, with the reason (menu start, quit to menu, retry, death, status code). No code action beyond logging; the second a10b load in the b11 log is most likely the player backing out to the menu.

## Also found (same log): frame timer not reset on aborted load

Hitch #1 at 81385 ms follows two a10b loads of about 40.5 s each (log lines 1161-1262 and 1300-1401). The first of the two prints no Hitch row. So the first-frame timer was not reset when the first load was thrown away (cleanup at line 1280) and the map loaded again. Suggest: reset the frame clock at the end of every load, not only the first load that reaches a frame.
