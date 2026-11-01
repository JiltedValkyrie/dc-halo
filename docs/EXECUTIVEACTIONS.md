# Executive actions

Lead final calls when Parity, Senior, Scholar, Junior no agree. One entry per call. Newest on top.

Format: date | question | sides (who say what) | CALL | why | tracker row.

## 2026-11-01 | Disc 2 in-level scripted voices silent (Scholar all-level audit)

- Question: c10 73, c20 33 (Spark narration), c40 75, d20 36, d40 83 scripted dialog lines silent; cutscene voices are staged.
- Sides: Scholar: cross-map #1 MISSING. Senior: cost not known yet.
- CALL (Lead): priority AFTER a50 and b30 beat blockers, BEFORE flavour. Senior first reports per-map RAM/AICA/disc MB for streaming scripted dialog like cutscene voice (stream from disc, not resident). Disc cuts (rate, voice count) only in gdrom profile; GDemu/emulator full quality. Core story lines (Spark narration c20, Cortana plan c40, Foehammer d40) first, ambient last.
- REVISION (Senior read of src/map.c:134, build_map.py:71, staged dialog.bin): disc 2 dialog IS staged and indexed on all maps; "silent" came from stale tools/assets/dialogue_census.py:29 (a10..b40 only). Cost 0 new. Open: voice poll may drop silently when no stream is free (level.c:30447-30480, shares 4 stream channels with music). Boot check by Parity (c20 Spark, c40 Cortana). No streaming work needed.
- Disc size: disc 2 is 36.9 MB over CD-R (405000 sectors), 61.8 MB over release limit. Lever = music map_mono default ON (her ruling, F-DISCPROFILE, ~-61 MB) lands in the rebake window; voice-rate cut saves max 8 MB (gdrom only). GDemu/emulator unaffected.
- Also: d40 Echo 419 fly-in (Pelican sim), c40 EMP shield drain: Senior cost, Parity check OpenCE, then Lead call. Not before a50/b30.

## 2026-11-01 | b30 audio loss and b30 AI Banshee/Ghost (Scholar b30 audit)

- Question: b30 voices + ambient bed lost at runtime (she parked it earlier: "not a priority"); beach_banshee / beach_ghost encounters never created.
- Sides: Scholar: biggest player hit, OpenCE data true. Senior: cost unknown yet.
- CALL (Lead): she parked audio when she could still test around it; goal now is full beatable story with Keyes radio and voices. Senior root-causes b30 AICA loss AFTER a50 fixes, inside the existing 1788 KB budget (floor/yield planner), no new resident. AI Banshee/Ghost pilots on b30: Senior gives RAM/CPU numbers first; do it if it fits, vehicle AI already exists (F140). Park with reason if not.
- Tracker: F145, F142.

## 2026-11-01 | Standing orders while user away (from her)

- Lead has executive authority on blockers until she returns.
- Numbered image ONLY on a minor version bump (e.g. v0.5.0 -> v0.6.0). No increment images (storage).
- Parity may boot Flycast now and then for one specific check. No other session boots.
- CORRECTION (her, later same day): Parity MAY get test images, built by Lead, filename must carry `-PARITYTEST`, Recycle Bin when Parity is done. Other images still only on minor bump.
- No prompting her. Blocker or question for her: Lead take executive action, log it here, move on. Never wait for her return.
- Work lands on feature/campaign. Nothing merges to main until she boots and approves.
