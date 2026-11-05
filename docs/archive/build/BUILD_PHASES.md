# build_map.py phases: schedule by step type (her order 2026-11-05)

Junior's design, Lead accepted 2026-11-05. Code: `tools/assets/build_map.py` (PHASES, PHASE, build(phase=), run_phase, build_batches), test `tests/test_build_map_phases.py`.
Several campaign maps (`--all`, `--maps a,b,...`): every map finishes a phase before any map starts the next. One map alone (`--map X`), `--refresh-stale` and the MULTIPLAYER maps keep the table's own order.
Audio phases (P2a, P2c) run at most 6 maps at once (Lead). A failed map does not stop the other maps of its phase; then the bake stops before the next phase and names the map and step.


1 PHASE TABLE (step -> phase). Phases run in this order; inside a phase all maps run side by side (bake_limits width), steps of one map in their present relative order.
  P0 CORE      every step not named below (tags bitmaps hud-sprites bsp models placements water weapons map-info collision door-collision object-collision anims anims-ff vehicles attachments vehicle-collision preferred-models cross-quads)
  P1 LIGHTS    object-lights, dynamic-lights, planar-fog                      (her list: + "vehicle fx" -> see risk 1: vehfx cannot sit here)
  P2a SOUND    audio, stitch-music, dialogue, discography-arena, weapon-audio, ambient, footsteps, matfx, vehfx, vehicle-audio
  P2b CAMPAIGN campaign, vehicle-paths, campaign-runtime, cinematics            (not in her list; it sits between the sound halves, risk 2)
  P2c SOUND    aivox, outpost-voices, h2-ambience, sfx, sfx-use, credits-audio, credits-art
  P3 CARDS     impostors (skipped by IMPOSTORS_DEPRECATED unless --only), cutscene-cards, ff-terminal
  P4 CHUNK-VIS chunk-vis, one map after another, whole thread budget (run_exclusive + CHUNK_VIS_LOCK kept)

2 DEPENDENCIES THE PHASES KEEP (from each tool's header / reads; (v) = read in the code today, others = header text, proven in the first real multi-map bake, section 5)
  object-lights <- bsp, bitmaps (v: imports convert_bitmaps)   dynamic-lights <- placements (v: reads placements.json, bsp/*.pl)   planar-fog <- bsp   chunk-vis <- bsp only (v: bsp/<name>.dcb)
  footsteps <- collision, audio (v)   matfx <- bitmaps, footsteps (v)   vehfx <- matfx (v: "run after export_matfx")   => vehfx <- audio transitively
  dialogue, stitch-music <- audio   ambient <- audio (v)   weapon-audio <- weapons, audio   vehicle-audio <- audio, ambient, vehicles, attachments   discography-arena <- dialogue
  campaign-runtime (convert_campaign) <- campaign, audio + dialogue durations (--dry-run text: scripted sounds last 30 ticks when audio is not built)
  cinematics <- campaign, vehicle-paths, campaign-runtime, anims, models, placements, audio durations
  aivox <- cinematics.bin (v: scripted_sound_tags reads it when it exists)   sfx <- audio, ambient, footsteps, vehicle-audio, aivox, outpost-voices, h2-ambience, the campaign audit
  sfx-use <- weapons, collision, vehicles, campaign-runtime, sfx(v: runtime_audit.json)   cutscene-cards <- placements, cinematics.bin (v), impostors.pak   ff-terminal <- bitmaps, models, preferred-models (appends to their output)
  The proposed order breaks none of these on any of the 9 maps (phase_design.py checks every declared dependency before and after: both lists empty).

3 DRY RUN, 9 MAPS (steps per map; all nine get the same phase layout)
  a30 42, a50 41, b30 44, b40 42, c10 42, c20 39, c40 43, d20 42, d40 46 steps.
  Differences: b30 / c40 / d40 (FIREFIGHT hosts) add outpost-voices (P2c) and discography-arena (P2a) and anims-ff; d40 adds credits-audio + credits-art (P2c); ff-terminal (P3) on a30 b30 b40 c10 c20 c40 d20 d40; a50 has none.
  P0 = 20 steps, P1 = 3, P2a = 9-10, P2b = 4, P2c = 3-5, P3 = 2-3, P4 = 1 on every map.

4 RISKS
  1 vehfx (her "vehicle fx" in the lights group) reads matfx, which reads footsteps, which reads the converted audio. It cannot run in P1 unless audio ran before P1. Proposed: vehfx with the sound phase (P2a, after matfx). Alternative: P1 after a P0 that includes `audio` (then sound is not one group).
  2 "all sound bakes" cannot be ONE phase: dialogue/audio durations feed campaign-runtime and cinematics, and aivox + sfx + sfx-use read cinematics.bin / the campaign audit. So sound = P2a, campaign chain P2b, sound P2c. Phase count 7, not 4.
  3 sfx exit code 2 (re-encode): build() reruns audio..sfx steps of that map in the same worker. In P2c this reruns audio / dialogue / ambient after P2b already read clip lengths; safe only because the comment says campaign/cinematics read lengths, not class rates (build_map.py:384). The rerun list is SFX_REENCODE_STEPS; keep the code as it is.
  4 Failure handling: today one map failing leaves the other maps of its batch finishing (future.result() in order). With phases: finish the phase for the other maps, then stop before the next phase and raise; otherwise a P1 failure of one map lets nine maps run all later phases for nothing. Keep "finish each batch".
  5 --only X,Y: the phases only filter the chosen steps; steps keep their phase; a bare --only chunk-vis runs P4 alone. Existing rule "a bsp/collision --only chains dco-touch" must still add its step before the phase split.
  6 MP maps (mp_maps.MP_MAPS, --mp-all): their extra steps (netgame, mp-nav, dco-touch, h2-ambience, mp_step_commands) are NOT in the table: unlisted = P0 would move netgame/mp-nav earlier than today. dco-touch needs .dcc + .dcv (P0, fine); netgame <- map-info (fine); hosted Halo 2 maps' steps run LAST today. Proposal: leave the MP maps on the old per-map order (phases only for the campaign maps), or give mp steps P3. Needs your call.
  7 effort 1 (sequential): width 1, the phase loop makes it phase by phase over maps; legal and the same outputs.
  8 refresh_stale() and `--map X` single: call build(name, only) per map: keep as is; phases only matter in build_batches with several maps (a single map is one phase set in the old order; a one-map call must give byte-identical files to the old order).
  9 bake_record.json: record_bake(name, step, since) per step is unchanged; the stale check in verify_build_inputs compares source hashes, not order: no change.
  10 Hooks after the anims step (fp_rigs, player_body prints) stay with `anims` in P0.
  11 Thread budget: P1 / P2a run nine maps at once (BAKE_WIDTH = width, each gets budget // width threads), the same as today per step; ffmpeg pools in convert_audio / ambient_bank take that share. RAM of nine concurrent audio converts is the open number: measure on the first phased run (a Lead run, no estimate here).
  12 2-core affinity + HIGH priority: unchanged, they are set per process by bake_limits (apply at entry and by each tool); the phase loop adds no process.
  13 Impostors: deprecated, skipped; `impostors_current()` check stays inside build() for P3.
  14 a10 is not in this flow (A10_STEPS / build_a10_map); left alone.
  15 Logs: every line already starts with the map name ("== d40 sfx"); add the phase name ("== P2c d40 sfx") for reading nine interleaved maps.

5 PROOF = the first real multi-map bake (her order 2026-11-05: no proof bakes, test it live): read its log. Every map finishes a phase before the next starts (the `== P<n> <map> <step>` lines), a failed map stops the bake before the next phase and names map + step, and the free RAM in the audio phases P2a / P2c is the number to note (audio phases cap at six maps). The old-vs-phased byte compare of a30 + c20 that this note first asked for is dropped by her order.

6 CODE SKETCH (not applied): build(name, only, skip_audio, rebake_impostors, phase=None) skips steps whose PHASE != phase; build_batches runs `for phase in PHASES:` the ThreadPoolExecutor loop (P4: sequential for-loop, run_exclusive as today); PHASES / PHASE table in one dict next to CHUNK_VIS_STEPS. About 40 lines in build_map.py, no other file, plus tests/test_build_map_phases.py (the dependency check above as a test: every step in DEPS runs after its dependencies for every map in steps(name)).
