# Campaign vertical slice implementation plan for Claude

2026-10-14 update: user authorized implementation of **all remaining phases**.
Later user instruction: story cutscenes render **in-engine**. Earlier video
choice superseded. Full a10 escape remains endpoint.

Implementation and acceptance now separate. Runtime adaptation exists across
phases 3-10; final physical-playthrough and hardware gates still open. Exact
implemented behavior, deliberate approximations and test evidence:
[docs/archive/campaign/CAMPAIGN_RUNTIME.md](CAMPAIGN_RUNTIME.md). Extraction evidence:
[docs/archive/campaign/CAMPAIGN_RECON.md](CAMPAIGN_RECON.md).
Final build/test record: [docs/archive/campaign/CAMPAIGN_VALIDATION.md](CAMPAIGN_VALIDATION.md).
Full-game status (all maps, weapons, perf gate, VMU save) now lives in
[ROADMAP.md](../../ROADMAP.md); this file covers the a10 vertical slice only.

| Phase | Current evidence | Gate still open |
| --- | --- | --- |
| 1 | Full a10 scope, in-engine scenes, Normal/fast tutorial selection established | Asset/presentation review during physical playthrough |
| 2 | Source extraction plus 28 compiled adaptation tracks; unsupported required operations rejected | Original omitted staging documented, not full HSC parity |
| 3 | Campaign lifecycle and acknowledged events; host full-route progression | Resource/lifecycle checks across repeated rendered runs |
| 4 | Source camera/object/audio timelines and shared watched/skipped handoff | Visual/audio review; static-pose cinematic approximation |
| 5 | All seven BSP transitions, oriented volumes, doors and collision integrated | Complete physical route, including tunnel/crouch passages |
| 6 | Player health/shields, weapons, hits, grenades, pickups, HUD and death integrated | Combat feel and real-device integration |
| 7 | Source spawns, 32 resident actors, bounded sensing/movement and persistent ledger | Navigation/encounter behavior across actual route |
| 8 | Script predicates/events, dialogue/music and objectives connected | Natural pacing; source choreography/subtitle omissions |
| 9 | RAM checkpoint snapshots and restore; host save/restore at all 22 route checkpoints | Repeated real death/retry and pause tests |
| 10 | Final source gates, in-engine x30, Thank You/title code | Two consecutive rendered playthroughs |
| 11 | Fixed limits and existing profiling; asset budget checks | Measured worst-case RAM/VRAM/AICA/frame time |
| 12 | Host suites, dependency staging and Dreamcast ELF build | Physical end-to-end acceptance and tested final disc |

Target flow: opening cutscene -> playable vertical slice -> ending cutscene -> Thank You -> title.

Opening CS means opening cutscene. Confirmed endpoint: full a10 escape through
`x30`/`game_won`, then Thank You/title. Tutorial branch kept as reduced controls
exercise. Story scenes render in-engine.

## 1. Confirm scope and actual starting state

- Read current source, existing Claude plan, scenario data, asset manifests.
- Treat source as truth. Docs stale: animation, collision, weapons, SH4ZAM work already exists.
- Write exact playable route: starting location, required rooms, encounters, story beats, endpoint.
- Inventory existing systems versus missing systems. Preserve current working changes.
- **Gate:** one agreed route and complete list of required events/assets.

## 2. Extract campaign flow

- Inspect Xbox scenario scripts, trigger volumes, object names, encounters, device groups, BSP transitions, dialogue references.
- Use local OpenCE/Xbox references for behavior; Halo-64 for simplified implementation ideas.
- Build event table: trigger -> prerequisites -> action -> completion -> checkpoint.
- Identify mandatory events and optional presentation.
- Implement only script operations reached by this slice. Unsupported required operations must report errors.
- **Gate:** every required story beat has a known trigger and completion condition.

## 3. Create campaign state and lifecycle

- Separate campaign state from `level.c` viewer controls/rendering.
- States: opening cinematic, gameplay, scripted sequence, transition, death/retry, pause, ending cinematic, Thank You, title.
- Own player state, objectives, encounter progress, persistent objects, checkpoints.
- Separate “new campaign,” “resume pause,” and “restart checkpoint.”
- Define resource ownership and cleanup across every transition.
- **Gate:** placeholder sequence completes full loop without leaks or stale state.

## 4. Implement opening cinematic and handoff

- Verify existing `intro_play()` content matches intended opening scene.
- Render reduced in-engine cinematic from available assets; user chose this over video.
- In-engine route must handle currently skipped compressed cinematic animation, or use an explicit fallback.
- Add synchronized dialogue/subtitles, skip handling, camera control.
- Watched and skipped versions must establish identical gameplay state.
- **Gate:** both paths spawn player correctly, restore control/audio, and fire opening events once.

## 5. Make route traversable

- Add scenario trigger volumes, interactive doors, controls, moving-device collision, pickups.
- Connect required BSP sections with controlled loading and safe player placement.
- Preserve relevant campaign state across sections; unload old resources.
- Prefer deliberate loading pauses over uncontrolled streaming stalls.
- **Gate:** player can walk complete route without combat, missing collision, blocked doors, or lost progress.

## 6. Complete player combat

- Extend existing weapon/state-machine code.
- Add health, shields, recharge, damage, death, HUD, ammo and weapon pickups.
- Implement only weapons/grenades required by route.
- Add actor hit detection, damage regions where useful, friendly-fire rules, impacts and feedback.
- Keep simulation timing independent of rendering; cap catch-up work.
- **Gate:** damage, firing, reload, pickups, death and retry work together.

## 7. Implement required encounters

- Small AI state machines: idle, alert, move, attack, react, die.
- Use extracted navigation where practical; authored waypoint fallback for this route.
- Add line-of-sight checks, cover choices, faction rules and essential ally behavior.
- Schedule expensive sensing/pathfinding across frames.
- Reduce distant simulation frequency; keep campaign-critical events advancing.
- Bound active actors, projectiles, effects and ragdoll substitutes.
- **Gate:** every encounter can start, fight and finish without scripting deadlocks.

## 8. Connect story, dialogue and objectives

- Run required campaign scripts through a small interpreter or explicit event state machines.
- Support waits, conditions, trigger entry, actor/device actions, dialogue completion and objective updates.
- Use completion signals; add bounded fallback for missing optional audio/animation.
- Schedule dialogue, music and SFX within shared AICA memory/channel budgets.
- Add subtitles and objective prompts.
- **Gate:** slice plays naturally without debug commands or manually advancing events.

## 9. Add checkpoints and recovery

- Save compact logical state: checkpoint ID, player inventory/vitals, objective flags, encounter/device state.
- Reconstruct assets and actors; never serialize runtime pointers.
- Restore RNG state where reproducibility matters.
- Support death retry, restart, pause/resume and quit.
- VMU campaign persistence only if required; missing VMU must not block play.
- **Gate:** retry every checkpoint repeatedly; no duplicate actors, rewards or dialogue.

## 10. Implement ending and return

- Final event disables combat/control safely and starts ending cinematic.
- Watched/skipped ending both reach Thank You.
- Release campaign resources, restore title scene/music, allow another run.
- **Gate:** complete two consecutive playthroughs without restarting executable.

## 11. Budget and optimize throughout

- Measure worst rooms, encounters, cinematics and transitions.
- Track CPU frame time, GPU wait, peak RAM/VRAM/AICA use and disc stalls.
- Prefer SH4ZAM approximations, cached transforms, baked lighting, VQ, LOD and bounded simulation.
- Keep signed math and gameplay thresholds reliable; approximation must not break collision or progression.
- Protect in-flight textures during eviction. Preload encounter dependencies.
- Aim for stable 30 FPS; document measured fallback target if needed.
- **Gate:** resource budgets include peak transition overlap, not just steady gameplay.

## 12. Validate and package

- Test progression/save logic on host; emulator for integration; real Dreamcast for timing and memory.
- Cover cinematic skips, death during events, door transitions, pause, missing optional assets, no VMU, repeated restart.
- Run complete slice from title through ending without developer shortcuts.
- Update stale docs, build reproducible CDI, record remaining limitations.
- **Done:** opening -> all agreed playable beats -> ending -> Thank You -> title works reliably.

## Claude execution rule

Finish one playable milestone at time. Each milestone report: changed files, test evidence, measured budgets, remaining blockers. No full-engine rewrite. No claiming campaign complete because viewer can load all BSPs.
