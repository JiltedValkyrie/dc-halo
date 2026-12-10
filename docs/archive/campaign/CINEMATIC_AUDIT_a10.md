# a10 Pillar of Autumn: cinematic + triggered sequence audit, light pass (Scholar, 2026-11-01)

a10 plays end to end on hardware boots (b22). Light pass: tables + tracker only, no web. F78 / F82 FROZEN: not touched. Port: docs/cutscenes/a10_{x10,x20,x20_handover,x30}.md, assets_build/a10/campaign/runtime_audit.json (no skipped list: full HSC adaptation, 2 limitations), DIALOGUE_CENSUS a10 194 lines staged.

| Scene | Lore beats | Port | Verdict |
| --- | --- | --- | --- |
| x10 opening (3:43, baked) | Autumn exits slipspace at Halo, bridge: Keyes / Cortana "Covenant followed", fighter launch, Chief thaw order | 1154 rows, 42 voice, 696 CONFIRMED, 42 DEPARTURE, 68 HYPOTHESIS; 14 MISSING = unit_set_emotion x~9 (Keyes / Cortana faces stay neutral: OpenCE units.c:4089), sound_class_set_gain device_machinery; frame rate F53 fixed (cards) | OK minus faces |
| x20 cryo wake (2:26) + handover (0:06) | tech "freezing", Chief steps out, shield test, Johnson intercom | 276 + 15 rows, 40 + 1 voice; 15 MISSING = emotions | OK minus faces |
| in-level tutorial / bridge | look, move, shield, Keyes briefing with Cortana, "Hold on it's gonna be bumpy" transfer | tutorial_* threads, dialog_flavor_captain / _cortana, fast_setup; cryotube clips render-only (limitation 1) | OK (booted) |
| x30 escape pod (1:24) | pod launch, Halo ring reveal, crash | 411 rows, 17 voice; 5 MISSING = screen filters (b1) | OK minus filters |

Triggered sequences (all compiled, booted): containment slam, crossfire, cafeteria, airlocks, lifepod_1 launches (x3) + blasts, intercom flavour (flavor_intercom, flavor_boarding, flavor_watchit), rumble, title_escape / title_training, music_a10_01..07. NPC arrival waits real (F98).

Known open rows touching a10 (not this audit): F69 x10 OOM a10b, F79 a10d -> a10e BSP hold (CODED), F58 a10b load after session, F75 visor colour, F116 RAM trims, F128 heap leak (release blocker), F67 banding.

## MISSING ranked
1. Faces: unit_set_emotion ignored in x10 / x20 (Keyes grim, Cortana smirk): cosmetic, players notice in close-ups. Cost: facial permutation swap per emotion (Senior) or PARK.
2. Screen filters x30 (b1).
Nothing else level-specific; a10 is the reference the other maps are checked against.
