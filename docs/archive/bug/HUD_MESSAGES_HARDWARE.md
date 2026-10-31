# HUD messages on real hardware (dc-halo-40, 2026-10-23)

Her tester ran v0.3.0 b97 (commit 281ba47, 2026-10-22) on a console: the "what to do" text, "Checkpoint..." and the tutorial / objective text did not show.
Nothing was booted for this; everything below is from the code, the built a10 data and the OpenCE source. What only a console can confirm is marked.

## Wired or not (OpenCE comparison)

Wired, at b97 and at HEAD, the same code: `git diff 281ba47 HEAD -- src/hud_game.c` touches no message function (only `hud_off`, a timer entry, the discio include), and the
`src/hud_layout.c` message code, the `campaign.c` help ops and the level.c call sites are unchanged. So every symptom of the message layer that exists at HEAD existed at b97.

- Checkpoint: OpenCE `interface/hud.c:871-880` (`hud_autosave`: `checkpoint_begin_index` / `checkpoint_end_index` into the item messages, the checkpoint sound). Port: `level.c autosave_frame` ->
  `hud_game_autosave` -> `hud_game_item` (items string 44 "Checkpoint... ", 45 "Checkpoint... done" in a10, read back from the built tags.pak by `tests/test_hud_message_diag.py`).
- Tutorial / objective banners: `show_hud_help_text`, `hud_set_help_text` (`hs.c`, `hud_messaging.c:610, 629`) -> `campaign.c` CAMP_HELP_SHOW / CAMP_HELP_TEXT -> `level.c draw_weapon_effects`
  -> `hud_game_help_message` -> `draw_messages` (the level's hmt tag; a10 holds tutorial_introduction_1, tutorial_looking_1, tutorial_action_1, ...: all present in the built data).
- State prompts (swap weapon, enter / exit vehicle, touch device): `hud.c:471, 580`, `draw_messages` (default hmt).
- Placement and colour read from a10's hudg: top left corner, offset (0, 60), colour 0x8075baff, text colour alpha 0.5, up 2 s + fade 2 s: all sane. HUD MARGIN default 2 puts it at (24, 78).

## What is wrong at HEAD (and was at b97)

1. FOUND, FIXED (`4a_MSGLEN`): a message run was held in `dc_run_t.text[40]` and a drawn line in `char buf[48]`, so every run longer than 39 characters was cut mid-word:
   61 messages over the ten maps (a10 `ladder_1` "Look up and move forward to climb ladders" lost its last letter, `tutorial_looking_choose_*`, `tutorial_looking_targeted_3`, the a30 / a50 / b30 /
   c10 / d20 / d40 objectives up to 139 characters). Not "no text at all", but unreadable objectives. All platforms.
2. NOT FOUND in the code: a reason for NO text at all that differs between an emulator and a console. The data, the strings, the colour and the position are fine on the host. What differs on a console
   is the PVR's behaviour on overflow, below.

## Hypotheses for "nothing shows only on hardware", ranked (the lead's A / B / C)

The b97 defaults (Balanced, `src/menu.c` at 281ba47): 640x480, **ANTI-ALIASING 2X** (`level_pvr_fsaa`: 16 primitive bins for OP and TR, one 2 MiB vertex buffer), OBJECT SHADOWS 16 + LIGHT LIMBS
(no modifier list), DRAW DISTANCE 40 %, DETAIL 16 wu, HUD MARGIN 2 (messages at x 24, y 78).

- **(C) Never wired: ELIMINATED.** Wired end to end at b97 and HEAD (above), the data holds every string (built a10 tags.pak read on the host), position and colour are sane. Only the length bug below is a
  code fault in the message layer, and it cuts text, it does not hide it.
- **(B) Late HUD primitives dropped by the TA: the leading hypothesis (hardware only, UNCONFIRMED).** For: the messages are the last text of the frame, in the TR list after `draw_list(1)`; under AA 2X the
  bins hold 16 primitives (`PERF_NOTES.md` "missing / flickering triangles in busy views (16-primitive bins overflowing)") and the first-person view of a10's start is full of translucent polygons (cryo glass,
  detail passes, fog) across exactly the top-left tiles the message sits in (below the shield / health bar); the TA vertex buffer is one 2 MiB region for all lists in submission order, the world is budgeted
  `LIST_VERTEX_BUDGET` 30000 per list = 1.92 MB (the shadows note says "about 1.92 of 2 MiB") and the HUD (pips, text, fades) is not charged to it; an emulator does not run out of either, a console does, and
  the last submitted polygons are the first lost. Against / unknown: the bars and crosshair are drawn just before the messages, so they would be lost next; a bin overflow is spatial, so they could survive.
  The lead is asking whether they showed. `4a_MSGDIAG` prints the TA buffer use at 94 %+; `4a_MSGFIRST` puts the messages first in the list (helps both causes: earlier submission takes bin slots and buffer first).
- **(A) Font atlas missing or failed to upload: UNLIKELY, but it was silent.** `hud_init()` runs right after the video setup at the emptiest pool (two 64 KB ARGB4444 atlases), and its result was IGNORED
  at `level.c:17177`: a failed `make_atlas` freed both atlases and every `hud_text` / `hud_small_text` then draws nothing, with no message. If it happened, ALL HUD text would be missing: the pause menu over the
  world, CONNECT CONTROLLER, the VERBOSE rows, the credits; the main menus use their own pictures, so those would still show. The font file itself (`font_load`) is also the menus' source. If the tester saw the
  pause menu's text, (A) is out. `4a_MSGDIAG` prints `HUD: font atlas N NOT made (font ..., VRAM .. KB free)` and the VERBOSE row says `atlas ok / NO`.
- Message tag not loaded (silent before; now printed), HUD MARGIN 0 / overscan (partial loss only), clocks (every call site uses the same tick expression), controller / VMU gates (none): all low.

Elements that share the path with the messages: every HUD piece is drawn by `hud_game_frame` into the same TR list through `pvr_dr_target` (meters, numbers, crosshair, motion sensor, nav arrows,
damage arrows; `sink_draw`) or `hud_text` (messages, the VERBOSE rows, CONNECT CONTROLLER, the pause menu over the world); the screen effects (letterbox, fades, chapter titles) are drawn after the
messages in the same list. If the bars and the crosshair showed and the messages did not: (B) by bin overflow in those tiles, or the message tags (the diagnostics tell). If the pause menu text was missing
too: (A). If the letterbox / fade failed too in cutscenes: the tail of the list.

## Diagnostics (`4a_MSGDIAG`, for the next real boot)

Serial lines (on a change, never per frame): `HUD: message tags level hmt ok, default hmt ok, items ok, ...; N of 64 blobs; font atlases ok`, `HUD: tag N name not loaded: why`,
`MSG help queued 'name'`, `MSG help shown 'name' at x,y (runs, drawn)`, `MSG help DROPPED 'name': not in the level hmt ...`, `MSG item queued #N 'text' (tick T)`,
`MSG item shown ...`, `MSG item DROPPED ... expired before it was drawn (start, now)`, `MSG item #N DROPPED: why`, `MSG DROPPED: the HUD globals tag ...`,
and every two seconds, when the last frame used 94 % or more of the TA vertex buffer: `HUD: TA vertex buffer U of T KB used last frame (TR budget left L): ... may be dropped`.
VERBOSE (DEBUG INFO 2), last row: `MSG help q / shown, item q / shown, dropped, tags miss (bit mask), atlas, glyph quads this frame, VTX KB, last message`.
Reading it: queued but never shown = a drop line says why; shown but not seen = the glyph quads were submitted and the PVR lost them (hypothesis 1: look at the VTX line); never queued = a script
or the autosave never asked (a wiring fault, then the log has no `queued`).

## Fixes

- `4a_MSGLEN`: run buffers 160 (the longest run is 139).
- `4a_MSGFIRST` (a mitigation for hypothesis 1, unproven): `hud_game_messages_first()` draws the message layer at the head of the TR list (one frame stale, 33 ms) and `hud_game_frame` skips
  its own draw for that frame. The picture is the same: the PVR sorts translucent polygons by depth and the text is the nearest (z 2000). `HUD_MESSAGES_FIRST 0` restores the old order.
  Cost: none measurable (the same draw, earlier). Needs a boot: look for the message text, and for the world's translucents losing their tail instead (sky / glass / fog planes at the end of a busy list).
