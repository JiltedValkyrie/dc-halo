# OUTPOST chain API: what a menu page calls (M3)

For the session that builds the STORY page (CONTINUE + CONTRACTS), the contract briefing and the FIREFIGHT custom page. **Halo: DCE DEPARTURE, port-only, not OpenCE** (OpenCE has no Firefight or OUTPOST). Everything below is portable C (no KOS) except `level_firefight_contract`, and everything is host tested (`tests/outpost_chain_test.c`, `tests/outpost_save_test.c`, `tests/test_outpost_chain.py`). The plan is [docs/archive/outpost/OUTPOST_MISSIONS.md](OUTPOST_MISSIONS.md); this file is the calling surface.

## 1. Where things are

| what | header | symbol |
|---|---|---|
| the 27 contracts | `src/outpost_chain.h` | `opc_contracts[27]`, `opc_get(n)` (n = 1..27, NULL outside), `OPC_CONTRACTS` (27, a `_Static_assert` and the test pin it) |
| the player's progress | `src/outpost_save.h` | `menu.op.chain` (cleared mask, bit n - 1), `chain_best[n - 1]`, `chain_step[n - 1]`; `ops_chain_done(&op, n)` |
| MISSION DIFFICULTY | `src/outpost_save.h` | `ops_mission_difficulty(&op)` / `ops_set_mission_difficulty(&op, FF_DIFF_*)` (EASY, NORMAL, HEROIC, LEGENDARY) |
| step preview | `src/firefight_difficulty.h` | `ff_step_of(stars, level)` (0..6; 3 = today's tuning); `ffd_steps[step].score` is the score multiplier |
| launch | `src/level.h` | `level_firefight_contract(...)` |

## 2. The list (one row a contract)

```c
const opc_contract_t *c = opc_get(n);
c->level, c->place      // "THE PILLAR OF AUTUMN", "MESS HALL" (upper case ASCII, at most 38 characters)
c->stars                // 1..4: display only (draw that many star quads; the fonts have no star glyph)
c->disc                 // 1 or 2
opc_side_names[c->side] // "COVENANT" / "FLOOD" / "QUARANTINE"
opc_state(op.chain, n, disc)   // OPC_ST_LOCKED, OPC_ST_AVAILABLE, OPC_ST_CLEARED, OPC_ST_OTHER_DISC
op.chain_best[n - 1]    // best score at any difficulty (0 = none); op.chain_step[n - 1] the step it was made at
```

* `disc` is the disc in the drive. The game asks `gallery_disc_maps()` for the maps on it; for the list a page may keep the disc number it already uses (menu.c `disc_prompt_ensure`). A contract of the other disc shows "ON DISC n" (`OPC_ST_OTHER_DISC`) and is not startable; its CLEARED mark is still `opc_done(op.chain, n)`.
* Linear: `opc_open(mask, n)` is true for 1 and for n when n - 1 is cleared; the mask is one number across both discs, so disc 2's chain needs disc 1's clears from the same HALOPOST.
* Best score with its difficulty: `chain_step[n - 1]` is the wave table's step. The word the page shows is the player's level when it was made; store nothing more: show the step as stars + offset, or keep the level word in the page (the HIGH SCORES entry carries the word, `ffr_entry_set_difficulty`).

## 3. CONTINUE and "all done"

```c
unsigned n = opc_next(op.chain);        // first contract not cleared (1..27), 0 when all 27 are
const opc_contract_t *c = opc_get(n);   // CONTINUE starts n; if c->disc != this disc, the page says "INSERT DISC n" instead
opc_cleared_count(op.chain) == OPC_CONTRACTS   // all cleared (CHIEF (SIM) is contract 27's unlock, THE LAST RUN)
```

## 4. The briefing (fixed place, fixed enemy, fixed objective; only DIFFICULTY is the player's)

* **Location:** `c->level` and `c->place`. **Enemy:** `opc_side_names[c->side]`. **Objective:** hold the place for 10 waves (`FF_WAVES`; contract 27 ends in MAYHEM, `c->flags & OPC_F_MAYHEM`). **Stars:** `c->stars`.
* **Text:** the two briefing lines and the debrief are the story texts (M4, keyed by contract number); until they land, use the objective line above. Text rules: upper case ASCII, metres not wu, no counts, at most 38 characters a line.
* **DIFFICULTY row:** LEFT / RIGHT over `FF_DIFF_EASY .. FF_DIFF_LEGENDARY`, stored with `ops_set_mission_difficulty(&menu.op, level)` (HALOPOST body byte 14, written with the file). The step it gives: `ff_step_of(c->stars, level)`; show it as the word and the score multiplier `ffd_steps[step].score` (x0.50 .. x1.50). Armour, base facilities and perks never change the step.

## 5. Launching a contract run

A new `launch_level` action in `main.c` (13 is free; 1, 6 to 12 are taken), after the page set `menu.launch_contract = n` (a new menu field of the page's own). The block is `action==9`'s FIREFIGHT block with one call changed:

```c
} else if (action == 13) {   /* OUTPOST CONTRACT (outpost_chain.h): a chain contract on its own level */
    const uint32_t earned_before = menu.op.earned;
    ffr_table_t before = menu.ff_table;
    outpost = menu.op;                                         // the run reads and may change the save
    if (OUTPOST_RELEASE && outpost_talk_new_run) outpost_talk_new_run();
    if (OUTPOST_RELEASE) { ot_apply(&outpost); outpost_run_setup(&outpost); }   // team, voices, player body, base (as action 9)
    level_firefight_contract(&menu.controls, &menu.video, music_volume, menu.launch_contract, ops_mission_difficulty(&outpost), &menu.ff_table);
    menu.op = outpost;
    ot_clear();
    if (level_campaign_error()[0]) menu_show_load_error(&menu, level_campaign_error());   // locked / not on this disc / no piece / no side unit
    if (memcmp(&before, &menu.ff_table, sizeof(before))) menu.ff_saved = firefight_vmu_save(&menu.ff_table) == 0;
    /* then the page: STORY (the carnage report has been shown by the run); ARMOUR UP if the chain raised the tier (C05 MARK V, C15 MARK VI) and the reward page if CHIEF (SIM) came online */
}
```

`level_firefight_contract(controls, video, music_volume, contract, level, record)` returns -1 with `level_campaign_error()` set for: not a contract, **locked** (`opc_open` on `outpost.chain` is false: the copy of `menu.op` must be in `outpost` first, as above), the contract's map **not on this disc**, no baked piece, or no unit of the side on the host. It plays on **the contract's own level** (its folder: tags, BSP, `arenas.bin`), the side of the chain (`opc_ff_side`: QUARANTINE is the sentinel side's slot until the waves code has its own; where the level has no sentinel the run falls back to COVENANT and says so on the serial line), the piece of the table (a file piece through `level_firefight_contract_arena`, freed at the run's exit; the free-play four and the SIM contracts from the ARENA row's rows) and the step `ff_step_of(stars, level)`. The seat roster is the ROSTER page's, exactly as for FIREFIGHT (`ot_apply`, `outpost_run_setup`; the team cap, the bots, the voices, the body, the base are read from `outpost`).

## 6. What a contract run writes (all at the run's end, once)

| when | what | where |
|---|---|---|
| wave 10 victory | the clear (`ff.mission_cleared`, first clear remembered) and `wins++` | RAM |
| `firefight_record_run` -> `firefight_outpost_award` | `ops_chain_clear(&op, n, score, step)`: the bit, the higher best score with its step; SUPPLY and EARNED (`orun_award_unlock`, +25 on a first clear); the first clear's unlock: `c->unlock` is a roster id (the bot becomes UNLOCKED), `OPC_UNLOCK_BASE` (contract 5: `ops_base_open` is true from then on, `OPS_CHAIN_BASE`), `OPC_UNLOCK_UPGRADE` (contract 14: a facility slot; printed, no state yet) or the reward (27: CHIEF (SIM)) | `outpost` (HALOPOST RAM copy) |
| `firefight_mission_record` | `runs++`, then `outpost_store()` writes HALOPOST once (chain tail bytes 400..538) | VMU |
| `firefight_record_run` | the HIGH SCORES entry (HALOFIRE) with the step, the level word and the contract number (`ffr_entry_set_difficulty`) | VMU |

A page learns what happened by comparing `menu.op` with a copy taken before: `ops_chain_done` before/after is the first clear, `bot[i].state` the unlock, `oa_tier_for(chain, tier)` the ARMOUR UP.

## 7. What a FIREFIGHT custom run writes, and must NOT write

FIREFIGHT (free play, `level_firefight(side, pick, ...)`, action 9) writes the HIGH SCORES entry with contract 0, SUPPLY and EARNED, the run count and the bots' trust. It **must not** write the chain: no `chain` bit, no `chain_best`, no unlock (`first_clear` is 0, `ff.contract` is 0). That holds today for every chain path. **One old path is still live**: a free-play run on an arena the OLD eight missions use (`opm_of_pick`, level.c `ff.mission = ...`) still clears the old 24 bit mask and grants the old table's unlocks. When the old MISSIONS page goes, delete that line (it becomes `ff.mission = -1`) so a custom run can never unlock anything.

**The ARENA row of FIREFIGHT and the contract picks (menu session, 2026-10-26).** `opc_pick_is_contract(pick)` is 1 for picks 2 to 5 (LANDFALL, HIGH GROUND, ICEFALL, WHITEOUT: b30a and c40_a) and 12 to 15 (the Halo 2 war games). The menu's ARENA mask (`MENU_FF_FREEPLAY_MASK` 0xF03F, `menu_ff_arena_mask`) still OFFERS them as free play: they are her 2026-10-25 arenas, and a custom run is safe because it writes nothing to the chain (`ff.contract` 0). Only the contract-only legacy picks 6..11 are dropped. The file pieces (the other 15 contracts) are never ARENA picks (`FF_PICK_CONTRACT`, `ff_bsp_arena_free_play` is 0). `level_firefight_arenas()` reports every pick the host has. If the lead wants the contract picks out of the ARENA row, it is one mask in menu.h (`& ~contract picks`) and the menu test.

## 8. Short example (the STORY page, in outline)

```c
// draw
for (unsigned n = 1; n <= OPC_CONTRACTS; n++) {
    const opc_contract_t *c = opc_get(n);
    const int st = opc_state(menu.op.chain, n, disc);
    row(n, c->level, c->place, c->stars, st, st == OPC_ST_CLEARED ? menu.op.chain_best[n - 1] : 0);
}
// A on a row: briefing, DIFFICULTY row; A again: menu.launch_contract = n; menu.launch_level = 13;
// CONTINUE: n = opc_next(menu.op.chain); n == 0 -> "ALL CONTRACTS CLEARED"
```

## 9. Facts to rely on, and the open ones

* Confirmed live: 27 contracts (19 file pieces + the 4 free-play pieces' contracts 9, 10, 20, 21 + the 4 SIM contracts 6, 14, 19, 25), the host test checks every non-SIM row against the baked pieces and the files.
* **The story's choices** (M4, [docs/archive/outpost/OUTPOST_STORY_M4.md](OUTPOST_STORY_M4.md); each is one column of `opc_contracts`): WAR GAMES 1 to 4 are MIDSHIP (pick 14), ZANZIBAR (13), LOCKOUT (12), IVORY TOWER (15) (1 and 2 on b30, 3 and 4 on c40); the unlocks are the story's table (the BASE at contract 5, the facility slot at 14, CHIEF (SIM) at 27; the SIM contracts and 24 to 26 none). **Proposed default, easy to change:** QUARANTINE plays as the sentinel side's slot until the waves code has its own side (and COVENANT where the level has no sentinel).
* The texts are in: `ost_brief(img, n)` / `ost_debrief(img, n)` (2 lines each, contract n = 1..27) and the documents 0, 1..27 (reports), 28 THE CONTRACTS, 29 THE LONG WATCH (the ending), 30 THE DEEPER DEBRIS (the bridge) from `outpost_story.bin` (`src/outpost_story.h`); `ost_opened_by(chain_before, chain_after, ids)` tells which documents a first clear opened; `src/outpost_docs.h` `od_*` lists the 31 for the STORY page (`od_open` / `od_title` / `od_locked_hint`; 28 follows the opening, 30 opens with contract 14, 29 with 27).
* Not wired yet: the HIGH SCORES list's contract column in the menu, the CARNAGE REPORT's contract line (the report shows the run as free play), the facility slot as saved state.
* Untested on hardware: everything runtime (hosting a level that is not c40/b30/d40 for FIREFIGHT, the file pieces' `arenas.bin` on disc, the side fallback). Host tests cover the tables, the rules and the save.
