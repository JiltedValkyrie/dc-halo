# F102 / F103 design notes with costs (junior, 2026-10-31, proposal; no code written)

Files named below that senior owns (convert_campaign.py, level.c) are hunks for him after F98.

## F102a: a50 players_unzoom_all in mission_area5

- OpenCE: game/player_control.c:917 players_unzoom_all sets every local player's `zoom_level = NONE`; hs.c:4785 players_unzoom_all_evaluate.
- Port: the zoom lives in a level.c static (`zoom_level`, level.c:467). The zoom sound watcher (level.c ~21593, units.c:5778-5815 unit_update) already plays the zoom out sound when `zoom_level` returns to -1, so forcing -1 gives the OpenCE sound too.
- Change: converter emits one CAMP_PLAYER event (new aux CAMP_PLAYER_UNZOOM, no args) for the op; level_campaign sets `zoom_level = -1`. About 6 lines.
- Cost: RAM 0 resident (a few bytes of code), CPU 0 (one event, once). Bake: a50 campaign rebake. Boot check: zoom a sniper, walk into area 5, the zoom drops with the zoom-out sound.

## F102b: a50 activate_team_nav_point_object over (unit (list_get (ai_actors covenant_area2/gun_runner) 0))

- OpenCE: hs.c:14684 hud_activate_team_nav_point_with_object_evaluate -> hud_nav_points.c:506/:317; the object is the first actor of the ai reference, resolved when the script runs.
- Port: nav points are keyed by CAMP_NAV_OBJECT | scenario object name; the converter rejects any other expression ("something other than a scenario object name"), so the marker is skipped. Event table and the 4 nav slots (CAMPAIGN_MAX_NAV) exist.
- Change: a second reference kind, CAMP_NAV_ACTOR | ai reference (bit 30, say), resolved per frame by the level to the first living actor of that reference (spawn row to gameplay actor position); the converter accepts `(unit (list_get (ai_actors REF) N))` with a constant N. N is 0 here.
- Cost: RAM 0 (same nav slot, one more reference kind), CPU: one lookup per frame while that marker is on (one loop over the spawn rows, only a50). Needs level.c (HUD nav resolve) and convert_campaign.py: senior's.
- Open: OpenCE's list_get index 0 order = actor iteration order; the DC "first living actor of the reference" is the same for a single-actor squad (gun_runner), which this is. Scholar to confirm the squad has one actor.

## F103a: b30 object_pvs_activate x2 (mission_shaftb)

- OpenCE: hs.c:4649 object_pvs_activate_evaluate: while active, the render PVS includes the object's cluster (things seen down the shaft).
- Port: visibility comes from the camera cluster plus portal flood; no object PVS union.
- CORRECTION from the OpenCE trace (2026-10-31): object_pvs_activate does NOT change what is rendered. objects.c:512 object_pvs_set_object stores the object; objects.c:582 objects_get_activating_cluster_index returns that object's cluster; its only caller, game/players.c:1789-1839 players_compute_combined_pvs, ORs that cluster's PVS into the players' combined PVS, which decides which OBJECTS and AI are active (objects.c:1708 players_get_combined_pvs). The two activated objects in b30 are `extraction_pelican` and `extraction_pelican_2` (vehicles), not a shaft. So the effect is: things near the scripted pelican stay awake while it flies; nothing extra is drawn.
- Port: scripted vehicles and the extraction pelican chains are always updated, and an encounter counts as active when an actor wants to be awake (ai.c pvs_until). Cost of coding it: CPU for waking more actors near the pelican, unmeasured, and no visible effect expected. Recommendation (superseded by Scholar's SEND BACK, same day): NOT a departure. The combined PVS also gates AI dormancy (encounters.c:4010-4113), object auto-deactivation (objects.c:1897), effect visibility (effects.c:2303) and new particles (particles.c:360), and the port has PVS dormancy (gameplay.c:4007-4012, ai.c:1714), so actors near the Pelican can go dormant on DC where OpenCE keeps them active. Fix: OR the activating object's cluster into the coarse_vis gate (a level.c/ai.c piece, one extra PVS row OR per frame while active; senior). Not rendering and not sound. Tracker wording ("renders from the named object PVS") is still wrong.
- Old (superseded) estimate, kept for the record: rendering extra clusters = more chunks drawn in the b30 shaft while active; the shaft view is the most expensive b30 spot per the F62 notes, so this can cost frames. Proposal: PARK with this cost on the tracker unless a boot shows pop-in; do not add to a tight map. Needs a measurement of the extra chunk count on b30 (host replay of the cluster flood) before anyone codes it.

### F103a design (OpenCE-faithful, approved direction: lead + Scholar, senior builds)

OpenCE: object_pvs_set_object / _clear (objects.c:512, :575) keep ONE activating object; players_compute_combined_pvs (players.c:1789-1839) ORs the PVS of that object's cluster (objects.c:582-626, the object's own cluster each time, so it follows a flying pelican) into the combined PVS that gates AI dormancy (encounters.c:4010-4113), object auto-deactivation (objects.c:1897), effect visibility (effects.c:2303) and new particles (particles.c:360).

Port pieces (lines are the current tree):
1. `tools/assets/convert_campaign.py` (senior): emit `object_pvs_activate <object name>` as a CAMP_OBJECT event (aux 2, arg = object name index) and `object_pvs_clear` as aux 3; the b30 args are scenario object names (extraction_pelican, extraction_pelican_2); the b30 shaftb and the b40 call take names or NONE (`data` 0xFFFFFFFF = clear, b40's `string_offset 415` argument), so NONE maps to aux 3.
2. `src/level.c` (senior): `static int pvs_act_obj = -1; static int16_t pvs_act_cluster; static float pvs_act_at[3]; static uint32_t pvs_act_epoch;` set by the CAMP_OBJECT handler, cleared on level start and by aux 3; one `pvs_activating_cluster()` that resolves the named object's position (the same resolver the nav points use: vehicle table, then campaign objects) and re-looks the cluster up (`cluster_at`) only when the object moved 0.25 wu or the PVS epoch changed (the `body_cluster` pattern, level.c:22846). About 25 lines.
3. `world_coarse_vis` (level.c:22858): a body index -2 means "the players' combined PVS": return the player's row bit OR the activating cluster's row bit `pvs[act*pvs_words + (cb>>5)] >> (cb&31) & 1`. a == -1 (sight) is unchanged: OpenCE ORs the activating cluster only for activation, never for sight rays.
4. `src/gameplay.c` (free): tick_dormancy line 4009 calls `world->coarse_vis(world->user, -2, slot)` instead of `-1`. The comment at gameplay.h:398 gets one line. Nothing else changes: ai.c:1714 follows `dormant_desire`.
5. Effects visibility and particles (effects.c:2303, particles.c:360): stay a cosmetic departure (no change; they gate on the player's view in the port).
6. Tests: a C test for world_coarse_vis -2 (player row false, activating row true -> visible; a=-1 unchanged), a converter test for the two aux codes and NONE; b30/b40 rebake.

Cost: RAM about 24 B of level statics, 0 assets, 0 VRAM, 0 AICA. CPU: one extra PVS bit test per dormancy refresh per actor (GP_DORMANT_REFRESH ticks), one `cluster_at` only when the object moved 0.25 wu (a flying pelican: about once per 4 frames at pelican speed, only while active, only b30 / b40). Boot check: b30 extraction, the Pelican-area actors do not stall; b40 the same.

## F103b: b30 mission_beach_lz ai_conversation_line reads 999

- Port runs a conversation inside its calling thread, so another thread polling ai_conversation_line never sees progress. OpenCE conversations run on their own (conversation updates in ai/conversations.c).
- Change: campaign.c conversation state keeps a current-line counter that advances as the lines play (the level already knows which line it is on), and the script read returns it instead of 999. About 10 lines in campaign.c plus the level's line-advance hook (level.c, senior's).
- Cost: 1 byte of state per conversation slot; CPU 0. Needs the conversation-line source trace from Scholar first (conversations.c line index semantics).

## Order proposal

F102a (cheapest, safe) then F103b, F102b; F103a parked with its cost.

## F103a gameplay.c / gameplay.h hunk (parked until senior's go)

- `src/gameplay.c` tick_dormancy (~l.4009): `world->coarse_vis(world->user, -1, slot)` becomes `world->coarse_vis(world->user, -2, slot)`; nothing else in that function changes. Sight (gameplay.c:100) keeps `-1`.
- `src/gameplay.h` ~l.398 coarse_vis comment: add "body -2: the players' combined PVS for dormancy (the player's cluster OR the script-activated object's cluster, OpenCE players.c:1789-1839 players_compute_combined_pvs); -1 stays the player for sight".
- Contract for level.c `world_coarse_vis`: `a == -2` behaves as `a == -1` plus the activating-cluster row bit; `b` unchanged.
- Test: the gameplay C test with a fake coarse_vis that returns 0 for -1 and 1 for -2 must show the actor awake.
