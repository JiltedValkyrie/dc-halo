# c20 The Library: cinematic + triggered sequence audit (Scholar, 2026-11-01)

Read only, no boot. Lore: [Halopedia The Library](https://www.halopedia.org/The_Library_(level)). Port: docs/cutscenes/c20_{insertion,extraction}.md, assets_build/c20/campaign/runtime_audit.json (skipped NONE; 150 threads, 28 spawner threads), DIALOGUE_CENSUS (c20 disc 2, NO voice stream, 33 scripted lines).

| Scene | Lore | Port | Verdict |
| --- | --- | --- | --- |
| cutscene_insertion (SKIPPABLE: `mission` wraps `cinematic_intro` in cinematic_skip_start, 2026-11-02) | fly-through, Spark + Chief teleport in, "Index must be collected" | 45 rows, 9 cams, 1 voice staged, 64 CONFIRMED 8 DEPARTURE | OK |
| cutscene_extraction (Index room) | platform lowers, Index rises, Spark takes it, teleport, "The Flood is spreading!" | 77 rows, 17 cams, 4 voice staged, 93 CONFIRMED 12 DEPARTURE | OK |

Triggered: Spark per-floor monologue = 33 scripted dialog tags (monitor1_x, monitor2_x, monitor3_1 threads compiled) STAGED + indexed (CORRECTED 11-01; census stale). Boot check HEAR. Flood waves via ai_spawn_actor x49 (28 *_spawner threads): COMPILED real (Parity 11-01: op 27 in c20.dccp, level.c:30837 script_spawn_actor -> campaign_dynamic_spawn_actor, OpenCE ai_script.c:3013). Limitation text campaign_maps/c20.py:38 stale (tools edit, Lead batch). Cap: all runtime rows alive = no unit, log "ai_spawn_actor ... no unit made". Doors / lifts / Sentinel escorts: section1-6, platforms, door counters compiled. Titles 6.

## MISSING ranked
1. (corrected) Spark narration staged; boot HEAR check per floor, stream-drop hypothesis level.c:30447-30480.
2. Spawner waves compiled; boot: watch "no unit made" log line (row cap).
