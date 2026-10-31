# F96 and F103b cost notes (senior, 2026-10-31, before any code)

Her ruling (2026-10-31): RAM is tight, core beats and gameplay timing first, cost in numbers before code, reuse what is resident, cut or park what does not fit.
Numbers below are from the b11 serial (dc-halo-logs, 20261031-v0.5.0b11-0944, the a10b gameplay load at line 1300) and assets_build/a10/models.json.

## F96 a10b bridge: bridge_leave_prompt and bridge_kill_kill_kill

OpenCE (scholar's audit, row F96): mission_bridge wakes bridge_leave_prompt (Keyes a10_flavor_300 / 310, Cortana a10_641 while the player lingers in the bridge volumes) and calls
bridge_kill_kill_kill when the player attacks the crew (ai_allegiance_remove player human, ai_place of a marine kill squad that magically sees the player, Cortana a10_642 / 643).

a10b after load: 921 KB main RAM free at the end of the load (HEAP after load: free 1081 KB, largest block 824 KB), five sfx blocks refused by the AICA (ambl5, ambl6, ambd0, vehl0, vehl1: 128 KB in all).

### Piece A: bridge_leave_prompt (the nag lines). COST ~0

- Script only: a thread in dc_bridge (volume tests on the player, sleeps, three voice lines). Instructions are part of the .dccp already loaded (a few dozen 16-byte instructions, < 1 KB in the campaign package).
- The voice clips are in the dialog pak and STREAM from the disc through the dialogue channels (src/dialogue.c): 0 resident main RAM, 0 AICA blocks (the voice ring is the one every line uses).
- CPU: one player volume test per tick while the thread waits (well under 0.1 ms).
- Verdict: fits. Flavour, but free.

### Piece B: bridge_kill_kill_kill (betrayal consequence). COST: a new model ON DEMAND, unless a resident substitute is accepted

- Allegiance: the op exists (F19, CAMP_ALLEGIANCE), 0 bytes.
- Cortana a10_642 / 643: streamed lines, 0 resident bytes.
- The kill squad: ai_place of marines. Resident on a10b: characters\crewman\crewman (model 79,168 B) and the marine ANIMATION graph (loaded at line 1308); the marine MODEL is NOT resident on a10b
  (characters\marine_armored\marine_armored is 190,240 B in a10's models.pak; which marine variant the squad names is to be confirmed by scholar).
  Placing the squad as written means loading that model when the player turns on the crew: about 190 KB of main RAM in a level that has 921 KB free and a largest block of 824 KB, at a moment
  of combat (a disc read mid-fight, ~0.3-0.5 s stall).
- Options, cheapest first:
  1. SUBSTITUTE (her rule: similar resident asset, 0 extra bytes, DEPARTURE row): the squad spawns as the resident crewman model with the marine graph and a weapon already resident on a10b
     (plasma rifle / pistol are resident; the human assault rifle is NOT: check). Meaning survives (the ship's own crew turns on a traitor), speaker / timing survive (Cortana's lines unchanged).
  2. ON-DEMAND load of the marine model only when bridge_kill_kill_kill fires (never on a normal playthrough): +190 KB only then; refused if the largest block cannot take it, then option 1.
  3. Park the kill squad, keep allegiance + Cortana lines (the crew already present turn hostile through the allegiance change).
- Recommendation: piece A now; piece B as option 3 (allegiance + lines, 0 bytes) plus option 1 if scholar confirms the squad's variant and the crewman substitute reads right.

## F103b b30 ai_conversation non-blocking (marines head for the Pelican when line 2 begins)

OpenCE (scholar): ai_conversation does not block its thread (hs.c:9209, ai_script.c:2794); ai_conversation_line (ai_communication.c:2691) answers the line index of the first live
conversation with that scenario index, else 999; -1 while queued (:5216), +1 per line (:5681); status 0..4 (:2570). b30 mission_beach_lz does (sleep_until (< 1 (ai_conversation_line lz_conv))).

- State needed: per live conversation, its scenario index (u8), current line (s8: -1..n, 999 as a sentinel), status (u8), the line's start tick (u32): 8 B a conversation;
  CAMPAIGN_MAX_CONVERSATIONS (campaign.h) of them in campaign_t.state. If 16: 128 B of main RAM, saved with the checkpoint (+128 B in the save record: check the VMU block budget).
- No asset, no AICA, no VRAM. CPU: one advance check per live conversation per tick (< 0.05 ms).
- Work: the conversation runner moves out of the calling thread into its own per-tick step (campaign.c); CAMP_P_CONV_LINE reads the state (-1 / n / 999 kept exact).
- Verdict: fits (gameplay timing, a core beat of the b30 extraction). Rebake b30 only.

## Bakes these need (one scheduled run)

- F98 (landed in the frozen batch): `tools/assets/build_map.py --map <m> --only campaign-runtime` for every map with a campaign: a10, a30, a50, b30, b40, c10, c20, c40, d20, d40, then the disc
  restage (build-game.ps1 stages after the map jobs). No model, texture or audio bake.
- F96: a10 campaign-runtime only. F103b: b30 campaign-runtime only (+ the save record size check).
