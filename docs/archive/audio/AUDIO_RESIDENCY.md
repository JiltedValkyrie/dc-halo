# Phased AICA residency (design, 2026-10-30; nothing implemented)

Her ruling: no streaming from disc for sounds that play (a one-shot reads the disc only at a load or prefetch point, never during playback). Idea: sounds of triggers that fire once
and cannot replay leave AICA sound RAM after their trigger has passed, and the next group is loaded ahead of its trigger. The quality planner then budgets by the worst SIMULTANEOUS
set instead of the whole-BSP union, which buys back sound-effect quality steps (`tools/audio/sfx_tiers.json`, `sfx_areas.py plan_quality`). OpenCE reference: it keeps every sound a
level uses in its sound cache and loads from disc on demand (`sound/sound_manager.c` cache, `sound_definitions.c`); phasing is a Dreamcast adaptation for the 2 MB AICA RAM, so no
OpenCE behaviour changes: every sound OpenCE plays is still played, only the residency window moves.

## 1. What is resident now (worst BSP of each map, KB, from `sfx_areas.json` after the device / HUD pinning)

| map | worst BSP | total | play blocks | pinned tags | vocals (`v_*`) | footsteps | ambient loops (`ambl`/`ambd`) | vehicle loops (`vehl`) | steps fit |
|---|---|---|---|---|---|---|---|---|---|
| a10 | a10b | 1289 | 784 | 504 | 333 | 175 | 54 + 31 x 4 | 33 | 22 |
| a30 | a30_a | 1627 | 1159 | 468 | 341 | 174 | 176 + 124 + 37 | 168 + 100 | 9 |
| a50 | a50_exterior | 1609 | 922 | 687 | 371 | 169 | 174 + 32 | 94 + 58 | 21 |
| b30 | b30a | 1622 | 994 | 628 | 328 | 168 | 135 + 90 + 39 | 154 + 22 | 19 |
| b40 | b40_a | 1627 | 998 | 629 | 328 | 246 | 63 | 62 + 59 + 52 + 43 | 9 |
| c10 | c10_exteriora | 1627 | 1036 | 591 | 293 | 289 | 79 + 31 x 2 | 88 (dirt) + 62 | 11 |
| c20 | c20_1 | 1059 | 437 | 621 | 31 | 65 | 222 | 104 | 22 |
| c40 | c40_c | 1626 | 991 | 635 | 212 | 246 | 169 + 63 + 31 | 87 + 33 | 9 |
| d20 | d20_exterior | 1625 | 715 | 909 | 209 | 223 | 189 + 17 | 13 | 21 |
| d40 | d40_terrain | 1625 | 900 | 725 | 0 | 273 | 182 + 47 + 33 | 67 + 41 + 36 | 18 |

(The line is 1632 KB = 1728 budget - 96 margin.) The biggest block that is NOT permanent is the vocals: the encounter voices (grunt, elite, marines, Flood ...) of the BSP, 200-370 KB.

## 2. What may be phased, what stays

Stays resident for the whole BSP (it can replay, or runs all the time): weapon fire / reload / empty / charge / overheat, impact and detonation classes, footsteps and vehicle foot sounds, HUD
sounds, ambient and vehicle LOOPS (`ambl`, `vehl`, `ambd`: a loop restarts whenever the player comes back), the machine and control sounds (a door opens as often as the player likes), the
player's own voice-less effects. Checkpoint revert and quit-and-continue re-enter any area, so anything whose trigger can be re-armed by a revert is a one-shot group, not core.

One-shot groups (candidates):
1. **Encounter voices** (`v_*` blocks of `aivox.bin`): a voice is needed while some encounter that spawns its actor type is alive or about to spawn; before the first spawn and after the last
   one has died (and the BSP's other encounters of that voice are done) it is not. Marines are a pool of 4 voices (2 per BSP resident now, `marine_voices_per_bsp`): the squads present decide.
2. **Scripted sound effects** (the `script` group: `CAMP_DIALOGUE` events whose line is a sound effect, scene-only effects, scripted `sound_impulse_start` / `sound_looping_start` with a
   once-only trigger): d40 538 KB, a10 817 KB, c10 323 KB, c40 129 KB in the group files; today they are preloaded at level load (`level.c` instruction scan) or counted by the margin.
3. **Device / scene sounds used in one area** (a lift of c10 / c40, a door of one room): the devfx tags are pinned for the whole map now (95-229 KB on c10 / c40); per BSP only the machines
   placed in that BSP are needed (phasing by BSP, not by trigger: the cheapest win).

## 3. Data: the ordered trigger list per map (bake)

`tools/assets/build_residency.py` (new, runs after the campaign and aivox steps, before `sfx`) writes `sfx/phases.bin` per BSP:

- **Triggers** come from the compiled package (`campaign.bin` instructions, `convert_campaign.py` records): (a) `CAMP_DIALOGUE` events with a sound tag; (b) encounter activation (the
  spawn rows of an encounter -> its actor variants -> their voices through the DCAV table); (c) scripted effects and cutscene starts that name a sound; (d) devices placed in the BSP.
- **Order** = the first-fire order the script graph gives (wake conditions: `CAMP_OP_WAIT` predicates, encounter `precomputed bsp index`, trigger volumes): the builder simulates the
  wake chains the way `campaign_runtime` runs them with every wait satisfied in dependency order, giving each one-shot trigger a rank. Triggers with no static order (volumes the player can
  enter in either order) are put in the SAME group (their union is resident together); the planner sees that union.
- **Replay flag**: a trigger that sits behind a `repeat` wake or a device (door, terminal) is core, not one-shot. Checkpoint revert re-arms: the scheduler derives which groups are
  pending from the campaign state's fired-trigger bits (already in the checkpoint), so a revert recomputes it, no extra save field.
- **Output**: per BSP `groups[]` = { trigger ids, entry ids (sfx index rows), bytes, rank }, `core` = the rest. Entries are ordinary rows of the existing index (no new sample data;
  the `v_*` voice blocks and the script group already are blocks of consecutive entries), so disc size and the CD-R profile do not change.

## 4. Planner

`sfx_areas.runtime_report` gets a phase model: `total(BSP) = core + max over k of (bytes(G_k) + bytes(G_{k+1}))` (the group that may still play plus the one being prepared), replacing
`core + sum of every group`. `plan_quality` already fits against `runtime_report`; with phases the number of fitted steps rises. A BSP with no phases is unchanged. The quality ladder is
decided at bake time, so the rates stay fixed; phasing only changes what is resident when.

### Estimated gain (ESTIMATE: worst BSP only, other BSPs may bind next; vocals only, from the skipped-step costs of the last plan)

Steps that would fit (of 22) if the vocals resident at once were a half / three quarters / all of today's vocal bytes less (i.e. 50 / 75 / 100 % of the vocal KB freed):

| map | now | 50 % of the vocals freed | 75 % | 100 % |
|---|---|---|---|---|
| a30 | 9 | 16 | 20 | 21 |
| b40 | 9 | 17 | 19 | 20 |
| c10 | 11 | 20 | 21 | 22 |
| c40 | 9 | 12 | 14 | 15 |
| b30 | 19 | 22 | 22 | 22 |
| d20 | 21 | 22 | 22 | 22 |
| a50 | 21 | 22 | 22 | 22 |
| d40 | 18 | 18 | 18 | 18 (its worst BSP has no vocals: only phase 2 and 3 help it) |
| a10, c20 | 22 | 22 | 22 | 22 |

How much of the vocals is really phaseable is the first number the bake will give (voices of the current + next encounter group against the BSP's union); expect 50 % on BSPs with 3 or
more voices and little on c20. d40 and c40 need group 2 (scripted effects, 538 / 129 KB) and group 3 (per-BSP devices) as well.

## 5. Runtime scheduler (`src/sfx_phase.c`, host-testable, no KOS in the logic)

State per group: PENDING -> LOADING -> READY -> ACTIVE -> RETIRING -> FREE. Inputs: the fired-trigger set (from `campaign` state), the player's BSP and cluster, `now`, live-voice table.

- **Prefetch** (PENDING -> READY): the next group (lowest rank not fired) is loaded as soon as the group before it has become ACTIVE or the BSP is entered, one run of consecutive entries per
  step (`block_run`, the same read as `sfx_preload_block`), at most one step per frame and only when `dialogue_diag` says every stream's ring has margin (no refill due in the next
  200 ms) and no level load is running. Disc reads happen only in these steps. A step that fails (no AICA room) leaves the group PENDING and logs one line.
- **Trigger** (READY -> ACTIVE): the group's trigger fires: the sounds play from RAM as today. If the trigger fires while the group is not READY: the line is DEFERRED up to 600 ms
  (the prefetch is prioritised), then dropped with a serial line `PHASE late G<k> BSP`; a deferred line never glitches playback. Voices (aivox) stay silent for an actor whose voice is not
  resident, as today.
- **Retire** (ACTIVE -> RETIRING -> FREE): when its trigger has fired AND every trigger of that group has fired (or the BSP is left), the group is retired after the last playing voice
  of it ends plus a 250 ms guard. DMA / channel lessons (docs/archive/audio/AUDIO.md "Real hardware: stream margins", the prefill DMA race, `snd_sfxmgr` round robin): never `snd_sfx_unload` a handle a
  channel may still read; the scheduler asks sfx for `sfx_entry_busy(id)` (the class pool and aivox live table already record `chan` and `end_ms` of every started clip; one table of
  (entry -> end_ms) covers all callers) and unloads only when `now > end_ms + guard`. `evict()` in `sfx.c` is the unload (it also releases loops of that entry).
- **Revert / continue**: the scheduler is rebuilt from the fired set on every level (re)start and checkpoint load: groups of fired triggers FREE, the first unfired group LOADING, the next
  PENDING. A revert after the last group fired reloads that group's predecessor? No: a revert returns the fired set to the checkpoint's, so the groups after it are pending again, those
  before stay free; the loads run in the load screen (the checkpoint load already waits) so the first group is READY on the first frame.
- **Budget guard**: the scheduler loads a group only if `sfx_resident_bytes() + group <= sfx_budget_bytes()`; the planner guarantees it for core + current + next.

## 6. Tests

`tests/sfx_phase_test.c` (host, the sfx / aivox fakes of `tests/sfx_test.c`): a simulated trigger sequence of 6 groups on one BSP: loads ahead (next group READY before its trigger),
retires after the last voice ends (never while a fake channel is playing: a busy clip survives the retire request), a trigger firing early defers 600 ms then drops, two triggers sharing a
group retire together, a revert to a checkpoint between groups 2 and 3 reloads group 3 and keeps 1 and 2 free, a failed prefetch (budget) leaves the group pending. `tests/test_residency.py`:
the bake (order from a synthetic compiled script, replay flag, union of unordered triggers, `phases.bin` round trip) and the planner (a phased BSP fits more steps than the same BSP
unphased; an unphased BSP is byte identical to today).

## 7. Order of work, risks

1. `build_residency.py` + the per-BSP device split (group 3: no scheduler needed, a pure planner / loader change) first: smallest, no trigger ordering.
2. Planner phase model with the vocals (group 1) and the scheduler for aivox voices (the voice is silent anyway when not resident: no deferral needed, the lowest-risk runtime).
3. Scripted effects (group 2) with deferral.

Risks: the trigger order is static analysis of scripts that the player can run in different orders (the union rule covers it, at the cost of the saving); a prefetch competing with dialogue
streams on the one GD-ROM (guarded by the ring margin; unmeasured on hardware: the first boot must read the `PHASE` rows); cutscene baked scenes load their own sounds (unchanged).
Nothing here is booted. CD-R safe: no new disc data.

## 8. Measured outcome (2026-10-30): steps 2 and 3 are not worth building

Step 1 (per-BSP device split) is built and baked. Before building the vocal groups the gain was measured from the scenario's spawn positions and encounters (the voices each spawn row needs:
the squad's actor variant -> its udlg, or the marine pool):

- **Spatial phasing** (the voices of the spawn rows within R of a point; R = 40 / 80 / 150 wu): saves nothing on almost every BSP (0 KB), at most 5-24 KB (a30_b 482 -> 458, b40_a 328 -> 317,
  c10_exteriorb 126 -> 119): grunts, elites and marines stand together everywhere.
- **Temporal phasing, best case** (only the voices of the single largest encounter resident, perfect knowledge of the order; the design needs current + next, which gives most of it back):
  a30_b 482 -> 246, b40_b 406 -> 223, c10_interiora 316 -> 169, a50_hangar 414 -> 252, b30a 328 -> 212, a10d 365 -> 185, c40_a 242 -> 223, c40_c 212 -> 212, d20_muster 198 -> 198, and nothing on
  the many BSPs with 2-3 encounters (b40_a1 / a2 / b3 / c1, most of c40 and d20).
- The trigger order is not in the compiled bytecode (waits are runtime predicates); a symbolic execution of the script graph would be needed, and a wrong order leaves units silent.
- The `script` group is not counted by the planner (the margin covers it), so unloading it recovers no steps either.

The estimate table of section 4 (vocals freed at 50 / 75 / 100 %) assumed half of the vocals phaseable; the measurement says 0 to about 80 KB on a30 / b40 / c10 / a50 and 0 elsewhere (1 to 3 steps at
most). Decision: not built. Alternatives with no quality loss that the planner can see: the footsteps blocks (170-290 KB per BSP), the vehicle loop blocks and the ambient loops, per BSP.
