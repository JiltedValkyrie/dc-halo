# Work assignments by role (2026-10-31)

Branch: `feature/campaign-wiring` (Lead names it; sessions never switch). Source of truth for rows: [FEATURE_GAPS.md](../../plans/FEATURE_GAPS.md). Roles: see AGENTS.md "Roles". Every piece: owner implements, Scholar argues OpenCE, Junior or Senior reviews code, Lead signs off the direction first and commits last. Budget veto (RAM, VRAM, CPU) is the Lead's.

Goal: the whole Halo CE campaign playable start to finish at the highest fidelity the Dreamcast allows. Core first, extras degrade first.

## dc-halo-senior (AI, scripted triggers and events, wiring, graphical tweaks)

1. F21 perception stage 2: after the user boots, decide the default of `ENEMY EYES FROM TAGS`; wire OpenCE actor vision/hearing rows into the enemy think loop with CPU numbers.
2. F34 / F22: d40 trench Banshees verify, the 13 not-automatic vehicles no script creates, vehicle knock-back, rocket first-person offset.
3. F23 / F24: speech arbitration beyond friend-died / killed-by-player, inside the AICA step budget.
4. F37: a50 prison door energy fade, scripted-effect scorch probing.
5. Script-trigger audit: for each of the ten maps, list OpenCE scenario script calls with no DC handler and wire them (output: a table appended to FEATURE_GAPS.md).

## dc-halo-scholar (OpenCE expert, arguer, reviewer of fidelity)

1. Argue every Senior and Junior piece against OpenCE function and tag; reject anything with no source trace.
2. Campaign walk-through audit per map: encounter order, squad spawns, music cues, objective text, cutscene triggers vs OpenCE scenario; list gaps as new tracker rows.
3. F41 HUD parity: zoom only for weapons with zoom levels (OpenCE); close or document each departure.
4. Chief colour and glint targets: only original-Xbox stills count (PC captures withdrawn).
5. Push back on cuts: for each cut in the tracker, state whether the campaign stays fully playable, and what could be squeezed back.

## dc-halo-junior (QA, helper work, SH4DER-DC and performance ideas)

1. QA: run the full suite as shards after every landed piece; report failures with the owner.
2. F62 T&R collision cost (36 ms): keep the swept-box prefix; look for further exact wins (no prune). Every idea goes to Senior and Scholar review before the Lead.
3. F68 first-person reserve and retry list: build only after the user's RAM STEP rows from a boot; prepare the patch behind that gate.
4. F39 BSP "no contiguous block" on a50, c20, d20, b30, b40: extend the BSP arena by the waste numbers (a30 0.03 MB, d20 1.43 MB), propose per map.
5. SH4DER-DC faked-shader looks: proposals only, as a sheet render for the user (no new visible look goes in without her say-so); performance ideas with timings.

## dc-halo-lead

Sign off direction, hold the budgets, build b12 from a clean tip, wait for the user's boot of b11, merge approved pieces to `main` and push.

## Gates that wait for the user

Boot b11 and send serial rows (BSP ARENA, MODEL SLIM, RAM STEP, MOVER / RAM PRIORITY, PERCEPTION); screen filters; alternate-swap music crossfade; perception default; clean Xbox captures.
