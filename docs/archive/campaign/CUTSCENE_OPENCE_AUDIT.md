# Cutscene audit: OpenCE source side (Parity, 2026-11-04, Lead order A; read-only, no code)

Scope: what OpenCE does per cutscene step, what src/ does, gaps ranked. Content table and per-scene counts are Scholar's (CUTSCENE_PARITY_TABLE.md, not repeated). My part: OpenCE source for the P0 rows (x70, x20, c10 x50, d20), the X3 verdict, cost guesses. OPENCE = OPENCE_SOURCE (config). C = read in source, H = hypothesis, ADAPT = port adaptation.

## 1. How OpenCE plays a scene (per step)

| Step | OpenCE | port |
|---|---|---|
| Script runs | hs threads; `wake` wakes a sleeping script next update (hs/hs.c:5797 wake_definition); `sleep_until` polls | baked event list (build_cinematics.py) + campaign VM before/after; a woken script that is not compiled is MISSING |
| Objects | object_create_anew (hs.c:6006), object_destroy (:5985), object_teleport (:6072) | OP_CREATE/OP_DESTROY/OP_MOVE (cinematic.c:669-754): C-equivalent |
| Pose | custom_animation (hs.c:6970 -> units.c:4131), scenery_animation_start (hs.c:6817, objects/scenery.c:192), recording_play (hs.c:6456, cutscene/recorded_animations.c:634) | baked clips; recordings partly H (47 + 21 in x10) |
| Attach | objects_scripting_attach (objects/objects.c:4208): only if the child has no parent; object_attach_to_marker (:3969) aligns the child's marker to the parent marker then object_attach_to_node; detach objects_scripting_detach (:3036) only if parent matches, object_detach (:2036-2070) turns the child's local pose into WORLD with the parent's node matrix NOW and copies the parent's velocities | OP_ATTACH needs child not parented (same rule); OP_DETACH just clears parent_object (cinematic.c:788-798); the world pose of a detached actor is the last rendered one (cinematic_actor_pose :621) |
| Camera | camera_set (hs.c:9291 -> camera/camera_scripting.c:304), camera_control (hs.c:9276 -> director.c:685) | OP_CAMERA |
| Shake | player_effect_set_max_translation (hs.c:10967), player_effect_start (hs.c:11015) | OP_SHAKE / OP_RUMBLE |
| FX | effect_new (hs.c:6173), effect marker attach | sound + sprite only (X8) |
| BSP | switch_bsp (hs.c:9785) instant | black holds 3.7-5.4 s (X10) |
| Fade/title | fade_in (hs.c:10119), cinematic_set_title (hs.c:10214) | OP_FADE, OP_TITLE |
| Screen filter | cinematic_screen_effect_* (hs.c:11393 -> rasterizer/rasterizer_cinematics.c:193) | MISSING (X1) |
| Faces | unit_set_emotion (hs.c:7049 -> units.c:4089) | MISSING (X2) |
| Weapons in hand | unit_ready_desired_weapon (units/units.c:7675-7730): weapon attached at the animation graph's weapon_class hand_marker_name / grip_marker_name | impostor card by user ruling 10-22 (level.c:33883-33898 cine_held_card_test) |
| AI | ai_attach_free (hs.c:7890 -> ai/ai_script.c:3513) makes an actor for a unit in no encounter; command lists drive it | none in a baked scene (X6, DEPARTURE) |
| PVS | object_pvs_activate (hs.c:6772 -> objects.c:1902), object_pvs_set_object (hs.c:6730 -> objects.c:550), object_pvs_set_camera (hs.c:6745) | no PVS: every scene actor drawn (DEPARTURE, fine) |

## 2. X3 verdict (Lead question): HYPOTHESIS, not confirmed as the cause of "Keyes pistol stitch"

- CONFIRMED part: OpenCE puts a real weapon in an armed actor's hand by `unit_ready_desired_weapon` (units.c:7675-7730); the card is a port departure (user ruling, cine_held_card_test, level.c:33887: weapon model of weapons.bin on a parent that is not captain / Cortana).
- The x20 HANDOVER is NOT that path. The script makes a scenery `pistola10` (`weapons\pistol\pistol`, palette scenery), `object_teleport keyesa10 keyes_pistol_basea10`, `objects_attach keyesa10 "right hand" pistola10 "keyes grip"` (hs.c:6610, docs/cutscenes/a10_x20.md:342-345; first copy at 0:00.2, second at 2:19.7), `custom_animation keyesa10 x20 "give_weapon" true` (:350), `object_destroy pistola10` (:352). Parent keyesa10 is the captain model, so cine_held_card_test returns 0: the pistol is a MESH attached by marker (child marker "keyes grip" on the pistol, parent "right hand").
- So "stitch broke" is a mesh-attach problem, candidates (H, ranked): (a) the pistol model has no marker "keyes grip" in the exported markers, so the attach offset is wrong; (b) the second attach (2:19.7) is dropped: runtime rule parent_object == UINT32_MAX is right, OP_CREATE resets it (cinematic.c:680) so that is fine; (c) the baked attach event fails validate_event (value[7] marker index outside -1..63 or non-integer, cinematic.c:397) and is skipped silently; (d) the pistol is hidden under the hand by the give_weapon clip because the clip moves the hand but the attach uses the bind marker. Needs ONE check: dump the a10 x20 event list for the two OP_ATTACH events and the pistol model's marker table. I could not run the player; do not change code before that.
- Scholar's table row X3 should read: "OpenCE mechanism confirmed, port departure by ruling; the x20 pistol is a scenery attach (objects_attach), cause HYPOTHESIS (a)-(d)".

## 3. P0 rows, OpenCE side

### x70 finale (d40_x70, her b4: Chief never seen after boarding, Chief 555 wu away)
- OpenCE: `objects_attach` makes the child part of the parent's node (objects.c:4208-4223, 3969-4001); `objects_detach` (objects.c:3180) calls object_detach (:2036-2070) which converts the child's parent-local position / forward / up to WORLD with the parent's node matrix AT THAT TICK (object_get_node_matrix x translation x rotation) and gives it the parent's translational and angular velocity. An actor attached to a moving parent is therefore in world space correct at the detach tick, wherever the parent flew.
- Port: OP_DETACH only clears parent_object (cinematic.c:797); the world pose comes from cinematic_actor_pose (:621), which level.c feeds with the pose of the LAST RENDERED frame. H (fits Parity 11-04 trace "reposition at tick 210 lost"): if the detach tick is not rendered (a skipped frame, a BSP hold, a seek in theatre), the stale pose stays; also the Chief's local position kept while parented is not reconverted. Fix shape (for Senior, no code from me): at OP_DETACH compute the world pose from the parent's node matrix at the event tick (the same function the renderer uses for the parent's marker), not from the last drawn pose; the pose cache stays only as a fallback. Cost: ~0 RAM (a 48 B temp), no VRAM, no AICA. Applies to both d40 finales (x70, x70 legendary), and every other attach / detach pair: x20 pipe, chip, helmet (docs/cutscenes: a10_x20 :76 :179-191 :296-321, d40_x70 :534).

### x20 handover pistol: see section 2.

### c10 x50 (her boot: empty Pelican, marines shoot each other, Flood absent)
- `(wake the_horror)` hs.c:5797 (docs/cutscenes/c10_x50.md :616, also control_infection :556, door_open :474): the woken scripts run `ai_attach_free` on Jenkins' infection forms and the monitor and then `ai_command_list_by_unit`, `object_teleport`, `object_destroy_containing` (ai/ai_script.c:3513 ai_scripting_attach_free -> actor_create_for_unit; CAMPAIGN_RUNTIME.md:1688 says the port never made these bipeds: object_create_anew_containing matched bipeds that are "not creatable"). C: OpenCE has the Flood in x50 only through these scripts.
- Fix shape: compile the three woken scripts into the baked event stream as plain object_create + custom_animation / clip + teleport events (no AI: the forms are scripted actors, X6 already treats such bipeds as posed). The Flood infection form is a gameplay model of c10 (resident for the level), so VRAM/RAM +0 beyond the per-scene preload; its animations: the scene clips are baked (disc only). Cost guess: disc +100-300 KB of clips, RAM 0 resident (scene budget is its own), AICA 0 (voices are X11).
- "Empty Pelican" and "marines shoot each other": H, same family as X7: vehicle_load_magic / unit_enter_vehicle seat lists (hs.c:7224, units.c:5365) exist but the marine graph has no seat idle for the Pelican's passenger seats (c10 graph: P-riderLF / LM / RF only, a10_x20.md:52): marines sit in stand idle on the marker or are absent. OpenCE has no hidden mechanism: it plays the seat's own idle clip; the port needs the seat clip (3 idles missing) or the actor drawn at the seat marker in its stand idle (current ADAPT).

### d20 insertion ("broken")
- Script: `object_pvs_set_camera fly_1a..1i` ten times (hs.c:6745, DEPARTURE: no PVS in the port, fine), `object_destroy/create pvs_rifle` then `object_pvs_set_object pvs_rifle` (hs.c:6730 -> objects.c:550) at 0:37.3 and 0:49.5: it forces the rifle's cluster into the PVS so the rifle on the ground is drawn while the camera is far. The port draws every scene actor regardless of PVS, so MISSING here costs nothing; the visible breakage is elsewhere (Banshee recordings H, "physics rows" 4 H). I cannot name the cause from source; OpenCE mechanism = recorded Banshee flight (recording_play, cutscene/recorded_animations.c:634) driven through vehicle physics, which the port replays from baked paths (X7). First check: whether the Banshee path events exist and the Banshee model is in the scene preload.

## 4. Ranked gaps with cost guesses (RAM / VRAM / AICA / disc)

| Rank | Gap | Fix | RAM | VRAM | AICA | Disc |
|---|---|---|---|---|---|---|
| 1 | x70 detach pose (both finales) | world pose from parent node at the event tick (cinematic.c OP_DETACH) | ~0 | 0 | 0 | 0 |
| 2 | x20 pistol attach (cause unknown) | dump events + marker table first | 0 | 0 | 0 | 0 |
| 3 | c10 x50 Flood scripts (the_horror, control_infection, door_open) | compile woken scripts into baked events | scene only | scene only | 0 | +100-300 KB |
| 4 | d20 insertion / outro Banshee | check recording events + preload | scene only | scene only | 0 | ? |
| 5 | X11 Disc 2 voice | F11 bake | 0 | 0 | scene streams | +MB on disc 2 |
| 6 | X5 star veil (x70, x10) | stars tag 28 in sky; a10 shared: golden test first | 0 | stars bitmap resident (28 in bitmaps.pak) | 0 | 0 |
| 7 | X10 BSP holds | cut the hold to 0.5-1 s where load allows | 0 | 0 | 0 | 0 |
| 8 | X2 faces, X4 exhaust lights, X8 particle fx | one mechanism each | small | small | 0 | small |
| 9 | X1 filters | b1 session | 0 | 0 | 0 | 0 |

OpenCE departures that are fine and need nothing: PVS calls, ai_* (X6), cinematic_screen_effect (P3), object_pvs_*.

## 5. Open questions for Lead / Senior
1. Dump the two OP_ATTACH events of a10 x20 (arg, aux, value[7]) and the markers of `weapons\pistol\pistol` and the captain model: Senior, one script.
2. For x70: is the pose at the detach tick from the cache (render) or the parent matrix? Read cinematic_actor_pose callers in level.c.
3. Review of Senior's wiring will follow the order in Scholar's table (P0 first); send me the diff.
