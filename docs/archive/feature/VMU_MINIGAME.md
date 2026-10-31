# VMU minigame: train and share your OUTPOST Spartan (design and feasibility, F57)

Status: **DESIGN ONLY, 2026-10-30.** Nothing is coded, nothing is booted, no file under `src/` or `tools/` was touched. Tracker row: [FEATURE_GAPS.md](../../plans/FEATURE_GAPS.md) F57.

**Halo: DCE DEPARTURE, port-only extra, not OpenCE.** OpenCE has no VMU training, no character sharing and no Firefight or OUTPOST profile, so there is no OpenCE behaviour to trace or change. The one platform fact used is the Dreamcast's own VMU hardware (a memory card with a screen, buttons, a buzzer and a link between two VMUs), which is the Dreamcast reason the AGENTS.md rule asks for.

## 0. Verdict

Progress 2026-10-30 (dc-halo-vmu): the game is called FIELD OPS and its menu entry is "FIELD OPS (VMU)" (the user's ruling). No link code is planned: sharing is a VMU-to-VMU file copy through the BIOS file manager. Done without hardware: the 16-byte record and its merge rules, `src/vmu_char.h`, host tested by `tests/vmu_char_test.c` and `tests/test_vmu_char.py`. P0 (the hardware proof) is still open and needs the user with two VMUs.

- **Feasible in principle, not yet proven.** The console side is easy: KOS exposes the VMU game-file flag (a `0xCC` entry) and the share codec already packs a Spartan into 36 bits. The minigame and the link are the hard part: the VMU runs LC86 (LC8670 family) assembly, and the link timing and the in-VMU file API are not documented in anything we could open.
- **The cheapest first test does not need the link code at all.** If the VMU's own file manager can copy a plain data file from one VMU to another, sharing works with zero LC86 code (P0 test A).
- **Recommendation: prototype first.** Spend about one week on the two P0 tests. Build the console side only if they pass. Do not commit to the minigame until the LC86 toolchain has run one real file on a VMU.

## 1. What a character is, and how small it can be

Read from the tree (2026-10-30):

- `src/outpost_save.h` (`ops_t`): the HALOPOST file is `OPS_FILE_BYTES` 896 bytes: a 16-byte header and an 880-byte body. The body uses **539 bytes** (`OPS_USED_BYTES`); **341 bytes are spare** and read as zero. The profile is body bytes 0..15 (TAG, gender, colour, interests, flags, backstory, armoury pick, difficulty). Progress (contracts, supply, `earned`, medals, tier, runs, wins) starts at 16. Roster, walk-ins, import slots (272..399) and the MISSIONS chain (400..538) follow.
- `src/outpost_share.h` and [docs/archive/outpost/OUTPOST_SHARE_CODE.md](../outpost/OUTPOST_SHARE_CODE.md) section 2.2: the **FRIEND ID** is 8 base64 symbols = 48 bits: a 36-bit payload (TAG index, gender, swatch 0..7, armour tier 0..2, interest rank of 697 masks) plus a 12-bit CRC. This is already the agreed "what another player may see" of a character. It carries no progress and no stat.
- `src/outpost_caps.h`: the stats a character can move are shield recharge delay, movement speed, melee damage, revive time and accuracy (plus turret aim for GUNNER). No stat may gain more than 10 % from all OUTPOST sources together, with a host test.
- There is **no player skill level and no XP** today. `earned` (lifetime SUPPLY) and `medals` are progress, not skills. Training is therefore new data.

Proposed portable record **HALOCHR v1 (16 bytes)**:

| Offset | Bytes | Field | Source or new |
|---|---|---|---|
| 0 | 1 | magic and version (0xC1 = v1) | new |
| 1 | 5 | identity: the 36-bit share payload (no CRC) | existing codec |
| 6 | 2 | five training levels, 3 bits each (0..7): SHIELD, MOVE, MELEE, REVIVE, AIM | new |
| 8 | 2 | training XP, u16 (a total, never lowered) | new |
| 10 | 2 | last training day (days since the VMU clock's epoch, 0 = never) | new |
| 12 | 1 | sessions today (0..3) | new |
| 13 | 1 | session counter (wraps at 256) | new |
| 14 | 2 | CRC-16 over bytes 0..13 | new |

Sizes: 16 bytes of record, 22 bytes per link frame (section 6). On the card, a `vmu_pkg` file is a 128-byte header plus data. Without an icon the file is 144 bytes (one 512-byte block). With a 32x32 icon it is about 690 bytes (two blocks), using the overhead figures in [docs/archive/feature/SAVEGAME.md](../../plans/SAVEGAME.md). A friend store of 8 received records (HALOSHR) is about 820 bytes, two blocks.

Console-side addition for training (HALOPOST): the spare body bytes **540..547** (8 bytes): levels (2), XP (2), last applied session counter (1), last applied day (2), pad (1). `used` grows from 539 to 547; older builds read `used >= 272` and ignore the tail, as the share plan already does for chains. Import slots (16 bytes each) need **no change**: friends do not carry training (section 5).

## 2. VMU facts

Status: **VERIFIED** = read in a source we opened; **REPORTED** = from a search summary or a page we could not open fully; **UNVERIFIED** = not confirmed.

| Fact | Value | Source | Status |
|---|---|---|---|
| CPU | 8-bit Sanyo LC8670 (customised, LC86000 code-compatible) | [Wikipedia: VMU](https://en.wikipedia.org/wiki/VMU); [vmu-snake README](https://github.com/sega-dreamcast/vmu-snake/blob/master/README.md) | VERIFIED (two sources, names differ: LC8670, LC86K87, LC868700 are reported) |
| RAM, clock speed | not stated | none opened | UNVERIFIED |
| Flash | 128 KB = 256 blocks of 512 bytes; 200 user blocks; 28 KB (56 blocks) system | Wikipedia; vmu-snake README; KOS `VMU_BLOCK_SIZE 512` in `third_party/KallistiOS/kernel/arch/dreamcast/include/dc/vmufs.h` | VERIFIED (figures agree: 256 - 200 = 56) |
| Extra blocks | KOS: "extra 41 blocks"; Wikipedia: 44 blocks (Dream Explorer) | `dc/maple/vmu.h` `vmu_toggle_241_blocks`; Wikipedia | CONFLICT, UNVERIFIED; design uses 200 |
| LCD | 48 x 32 pixels, 1 bit per pixel | KOS `VMU_SCREEN_WIDTH 48`, `VMU_SCREEN_HEIGHT 32` in `dc/maple/vmu.h` | VERIFIED |
| Buttons | D-pad, A, B, Mode, Sleep | KOS `VMU_DPAD_*`, `VMU_A`, `VMU_B`, `VMU_MODE`, `VMU_SLEEP` (`dc/maple/vmu.h`); Wikipedia | VERIFIED |
| Buzzer | square-wave tone, two waveforms (the second ignored by standard VMUs) | KOS `vmu_beep_waveform`, `vmu_beep_raw` (`dc/maple/vmu.h`) | VERIFIED for the console-side call; the in-minigame buzzer API is UNVERIFIED |
| Clock | real-time clock, set by the user on first use | Wikipedia | VERIFIED (battery loss resets it: UNVERIFIED) |
| Power | two CR2032 cells; a VMU with no cells cannot play downloaded minigames | Wikipedia | VERIFIED (Wikipedia; not re-read against a second source) |
| Connector to a second VMU | VMUs join directly at the top connector; up to two per controller, eight per console | Wikipedia | VERIFIED (Wikipedia) |
| Link signalling | 2-channel synchronous serial, 8-bit words, channels SIO0 and SIO1; RX is a one-byte delayed echo of TX | [dreamcast.wiki: VMU serial communication](https://dreamcast.wiki/VMU_serial_communication) | REPORTED (the page was read; the pinout and echo are its statements) |
| Link pins | 2 CLKi / SCK1, 3 RX / SI1, 4 TX / SO1, 10 TX / SO0, 11 RX / SI0, 13 CLKo / SCK0; pins 1, 5..9, 12 not described | same page | REPORTED; pin-to-pin mapping between two VMUs not stated |
| Link baud and framing | not stated | same page | UNVERIFIED |
| Link transfer | VMU-to-VMU file transfers are "driven by the BIOS", and the system file manager copies files between VMUs | same page; Chao Adventure named as an exchanging game | REPORTED; the routine name and the copy rules are UNVERIFIED |
| Game file type | `0xCC` = game, `0x33` = data, copy-protect `0xFF` | KOS `VMU_FILE_GAME`, `VMU_FILE_DATA`, `VMU_FILE_PROTECTED` in `dc/vmufs.h` | VERIFIED (KOS) |
| Writing a game file from the console | `vmufs_write(..., VMUFS_VMUGAME)` | KOS `dc/vmufs.h` | VERIFIED (flag exists); the game image format is UNVERIFIED |
| Minigame on the VMU | downloaded from a Dreamcast title, started from the VMU menu; homebrew is "freely available" | Wikipedia; [Legend of Mana Dreamcast](https://github.com/suinevere/legend-of-mana-dreamcast) (Ring Ring Land: a pet sent from the ranch installs it as the VMU GAME file) | REPORTED (the Legend of Mana README states the install; no byte layout) |
| Toolchain | Sanyo LC86K assembly; waterbear assembler (Rust, Apache-2.0, `waterbear assemble in.s -o out.vms`) | [waterbear repo](https://github.com/wtetzner/waterbear), fetched 2026-10-30 | VERIFIED: the repo calls itself "Assembler/Disassembler for the Dreamcast VMU", Apache-2.0, `assemble ... -o example.vms`. NOT verified: that it targets the LC86 family by name (the page names only aslc86k, another assembler, in its credits); no C compiler mentioned. No Rust toolchain on the dev box (2026-10-30), so nothing was built |
| Flash API for a minigame | BIOS calls, block read and write | none opened | UNVERIFIED |
| Flash endurance | not stated | none opened | UNVERIFIED |

Where the VMU's own minigame reads and writes data, the design rests on one assumption that P0 must test: **a minigame can update a data file on its own VMU**. If it cannot, the minigame writes nothing and the console reads only the training result the player shows on screen (a code, like the FRIEND ID).

## 3. How the pieces talk

```
Dreamcast (console, OUTPOST)                       VMU (minigame)
  HALOPOST  (player profile, saved)                  HALOTRN  (LC86 game file, 0xCC, copy-protected)
  HALOCHR   written when the player sends a copy  -> HALOCHR  (character copy, data file)
  reads training back on the next OUTPOST visit  <- HALOCHR  (training fields, CRC checked)
  merges with the caps (section 5)
```

- **Install:** the console writes `HALOTRN` with `vmufs_write(..., VMUFS_VMUGAME | VMUFS_OVERWRITE)`. The file is copy-protected (`0xFF`) by default (question 6).
- **Character copy:** the console writes `HALOCHR` (one block) when the player chooses "TRAIN ON VMU" or "SHARE" in OUTPOST. A new row is needed in the roster; its wording follows the menu-note rule in AGENTS.md (what, not where).
- **Training data:** the minigame updates the training bytes of `HALOCHR` in place, with its own CRC, once at the end of a session. Never during a session (flash wear, and a power cut would lose the session anyway).
- **Read-back:** the console reads `HALOCHR` from the same card on the next OUTPOST visit and merges. The console never trusts a file it cannot CRC-check.
- **No link is needed for this loop.** It is the "minigame on the go" path.

## 4. The training minigame (what the player does)

Screen, 48 x 32, one bit per pixel:

- Row 1: the TAG (up to 4 characters, the 3 x 5 font used in `src/vmu.c` fits 4 characters in 16 pixels).
- Rows 2..4: the drill (one picture, one line of words).
- Rows 5 to 7: the five level pips for the five skills, and the session timer as a bar.

Five drills, one per capped stat (names are the screen words, the stat is the one in `outpost_caps.h`):

| Drill (screen word) | Stat | One button, or D-pad | What the player does |
|---|---|---|---|
| AIM | accuracy | A | a marker sweeps a bar; press A in the zone |
| MOVE | movement speed | D-pad | copy a four-arrow pattern before the bar empties |
| MELEE | melee damage | A | press A as a dot enters a box |
| REVIVE | revive time | A (hold) | hold A for a set time, release on the mark |
| SHIELD | shield recharge | A | press A when the shield bar fills, not before |

Rules (all numbers are design estimates, tuned later):

- One session = one drill, 60 seconds, about 8 to 12 tries.
- A session that passes the drill raises that skill by **one level** (levels 0..7, the 3-bit field). XP rises by the score.
- **Daily cap:** 3 sessions per day (the record's "sessions today"). With no clock set, the cap cannot be enforced; see question 3.
- B quits (no write). Mode shows the levels. Sleep is the VMU's own power key.
- Sound: a short tone for a hit and a low one for a miss, through the buzzer call (LC86 side: UNVERIFIED). A tone on level-up.
- Power: the game sleeps after 20 seconds with no press (design target; battery life UNVERIFIED). Without cells it does not run at all (Wikipedia).

What makes it "pet-like" without being a timer you must keep: progress is slow (one level per passed session, three sessions a day) and the game never punishes a missed day.

## 5. Merging a training result into the console profile

The console is the only place a character is kept. The VMU is a courier. Rules, applied on every OUTPOST visit that reads `HALOCHR`:

| Check | Rule | Why |
|---|---|---|
| CRC-16 of the record | must match, else ignore the file and change nothing | corruption |
| magic and version | 0xC1 only | future formats are refused, not guessed |
| identity | the 36-bit payload must equal the console's own identity now | a VMU copy of another Spartan (or of an old callsign) never merges |
| session counter | merge only if it is newer than the last applied counter, wrapping at 256 (HALOPOST body 540..547); equal or older is refused | an old copy of a record never moves the counter back, and the same session never merges twice |
| levels | per skill, the console keeps the higher of its own and the VMU's | never overwrite a better save |
| levels per merge | at most **+2 per skill** per merge | bounds damage from a hand-edited VMU |
| XP | keep the higher total; a single merge adds at most **300 XP** | same, for XP |
| day stamp | a day in the future is refused | clock errors |
| caps | training is one more source in `outpost_caps.h`; the existing 10 % clamp still applies | balance: training can never break the caps |

Limits, stated plainly: a CRC is typo detection, not security. Someone with a PC VMU tool can write any record. The rules above bound what that can buy (levels within the 10 % cap, at most +2 per merge) and keep it to one character. That is the same level of trust the FRIEND ID already has.

## 6. Sharing over a VMU-to-VMU link

### 6.1 Option A (test first): the VMU file manager copies a file

If the BIOS file manager copies a data file (`0x33`, copy flag `0x00`) between two VMUs, sharing needs **no LC86 code**. The sender's console writes `HALOSHR-OUT` (the 16-byte record, copyable). The players copy it with the VMU's own menu. The receiver's console reads the file and imports it. This is the cheapest route and a fallback if option B fails. Status: **UNVERIFIED** (the wiki says transfers are BIOS-driven; the copy rules are not stated).

### 6.2 Option B: our own protocol in the minigame

Only if option A is not enough. Status of every number: UNVERIFIED (baud, framing, timing). The design:

- **Roles:** the player who presses A on SEND is the **master**; the other VMU is in RECEIVE and is the **slave**. A master cannot start without a slave in RECEIVE.
- **Frame, 22 bytes:** `SYNC 0xA5 | TYPE u8 | SEQ u8 | LEN u8 | PAYLOAD 16 | CRC-16 over TYPE..PAYLOAD`.
- **Types:** HELLO (protocol version, sender's identity), ACK, NAK, RECORD (16 bytes), DONE, ABORT.
- **Sequence:** HELLO, slave ACK, RECORD (the master's HALOCHR identity part plus the training fields, or only the identity: question 2), slave ACK or NAK, DONE.
- **Retry:** each frame up to 3 times; then ABORT. Neither VMU changes its file on ABORT.
- **Receiver writes last:** the slave writes its store only after the whole record passed CRC. Store is HALOSHR (up to 8 records, each 16 bytes; a 9th needs a send-home on the console, as for imports).
- **Echo:** the wiki says RX is a one-byte delayed echo of TX. The receive loop must skip that echo, not treat it as a reply (to test in P0).
- **Time estimate:** 22 bytes, about 4 frames per exchange: under 5 seconds if the link runs at a few kilobaud (UNVERIFIED; measure in P0).

### 6.3 Received characters on the console

- The console imports a received record with the existing `ops_import_add` (`src/outpost_save.h`). The duplicate rule, the 8-slot cap, the counter names (`XK7Q-B`, `XK7Q-B0`) and the send-home confirm are all unchanged.
- **Friends do not bring training.** The existing share rule says the code carries no stat. A friend's levels are not copied into the importer's bot; the bot's numbers still come from its role table. This keeps the share format and the caps unchanged (question 2).

## 7. Phases and effort

Estimates are working days for one developer, and they are guesses until P0 is done.

| Phase | What | Days | Exit test |
|---|---|---|---|
| P0 | Research and decisions: test A (BIOS file copy between two VMUs), the LC86 toolchain (waterbear builds a file, one file runs on a real VMU), a link timing measurement (two VMUs), a check of the game file layout against one real game, the VMU clock behaviour | 3 to 5 | a written result for each test; decisions 1 to 10 answered |
| P1 | Console side: HALOCHR write and read, HALOTRN install with `VMUFS_VMUGAME`, the merge rules of section 5, the training fields in HALOPOST (body 540..547), the TRAIN ON VMU row, host tests | 5 to 7 | host tests for CRC, merge caps, identity refusal, counter, round-trip; `tests/` pins as for `test_outpost_save` |
| P2 | Minigame prototype on an emulator: one drill, the display, the write-back of the record | 8 to 15 | the drill runs in an emulator; the record reads back on the console (host test with a captured file) |
| P3 | Full training loop: five drills, daily cap, sound, sleep, power, the level pips | 5 to 8 | the five drills run; the cap holds; battery draw measured on hardware |
| P4 | Link sharing (option A or B): frames, retry, store, the console import | 6 to 10 (A: 1 to 2) | two real VMUs exchange a record and the importer keeps it |
| P5 | Test plan and release: host tests, emulator runs (run by the user, per AGENTS.md), two-VMU hardware runs, a boot with the numbered image | 3 to 5 | the checklist in section 8 passes |

Total: about **30 to 50 working days** if option B is needed, about **15 to 25** if option A works (P4 shrinks, P2 is the minigame only for training). Both assume the LC86 toolchain works first time; it has not been tested here.

Gaps the plan does not fill: art (the 48 x 32 bitmaps), the icon for HALOTRN, and the wording of the OUTPOST menu row. The wording follows the menu-note rule (what, not where; one short sentence).

## 8. Test plan

- **Host (C, `-Wall -Wextra -Werror`, as the other OUTPOST tests):** record pack and unpack, CRC-16 and CRC-12 vectors, merge rules (every row of section 5), identity refusal, counter replay, levels never lowered, XP cap, frame encode and decode, a fuzz of corrupt frames (no crash, no change to the store).
- **Emulator (P2 and P3, run by the user):** the drill logic, the 48 x 32 screens, the write-back of one record. Candidate emulators in section 9.
- **Hardware (P4 and P5, the user with two VMUs and a real Dreamcast):** install HALOTRN, run a session, read back, cap at three a day, pull the cells (no run), two-VMU send and receive, a send with the cable out (ABORT, no change), a second send of the same record (refused).
- **Image:** every image is a numbered build from a clean tree (AGENTS.md); the first image with this feature is a tester image, and its row in [BUILDS.md](../../BUILDS.md) says what the boot must confirm.

## 9. Emulators

- **DreamPotato** ([github.com/RikkiGibson/DreamPotato](https://github.com/RikkiGibson/DreamPotato)): a VMU emulator aimed at timing-accurate LC86 play; its source includes an LC86k assembly grammar. Status alpha or beta (a third-party guide). A Flycast link is described by that guide (UNVERIFIED).
- **vmu-workbench** ([github.com/iwa-kasoutuuuuuka/vmu-workbench](https://github.com/iwa-kasoutuuuuuka/vmu-workbench)): a VMU editor with an "LC86K minigame emulator" (the README is mostly Japanese; UNVERIFIED in detail).
- **Flycast** (the project's default, [releases](https://github.com/flyinghead/flycast/releases)): a search summary lists DreamPotato support in its release notes (REPORTED). The [Emulation General Wiki](https://emulation.gametechwiki.com/index.php/Dreamcast_emulators) says Flycast, redream and Demul show the VMU screen but cannot run standalone minigames. The two sources conflict: **UNVERIFIED**.
- **Demul and redream:** the wiki entry above; minigame support UNVERIFIED.

The project's launcher uses Flycast and Demul (docs/BUILD.md); a VMU-game test needs whichever emulator is shown to run a game file.

## 10. Risks

| Risk | Effect | Mitigation |
|---|---|---|
| LC86 assembly effort; no tested C path (REPORTED) | P2 and P3 take the longest | one drill first; waterbear builds; P0 proves the toolchain on one file |
| The LC86 flash and BIOS API unknown | the minigame cannot write its file | P0 test; the console-only fallback (section 2, last paragraph) |
| Link timing and echo unknown | option B slips | P0 measurement; option A first |
| Undocumented SFRs (waterbear notes support for them) | licence and fidelity questions if we copy vendor register knowledge | use documented LC86000 SFRs only; record every register we rely on |
| Flash wear | a bad card or a lost save | one write per session, at most three a day; CRC-checked writes |
| VMU variants and clones (the 8BitMods VMU Pro is mentioned as 8-bit emulation; UNVERIFIED) | a file that works on one VMU fails on another | test on two real Sega VMUs; mark the tested models in the guide |
| Battery and clock resets | the daily cap cannot run | the cap falls back to one session per power-on (question 3) |
| Save tampering | a stronger character than intended | the 10 % cap, the +2 per merge limit, identity check (section 5) |
| Licensing of the VMU firmware | none of our code runs Sega firmware; the VMU's own BIOS does the work | no BIOS image in the disc; the minigame is our own LC86 code |
| Balance with armour | training stacks inside the 10 % cap | train inside the cap: it is worth least where armour already sits at the cap |
| Scope creep | a fully networked trade | option A first; one-way send; no trade, no chat |

## 11. Recommendation

**Prototype first, then decide.**

Reasons:

- The console side and the record are cheap and reuse code that is already tested (the share codec, the import slots, the caps).
- The VMU side is genuinely new platform work, with no tested toolchain in this repo and no measured link. Its cost is the unknown, not the design.
- The BIOS file copy (P0 test A) may give sharing with no LC86 work at all. That single test decides most of the plan.

If P0 fails on the toolchain (no LC86 build that runs on a real VMU), **do not build** the minigame; keep the console side as a "character code on the VMU" feature only if the user still wants it.

## 12. Questions for the user

1. Is an LC86 minigame in scope, or is "copy a file with the VMU menu" enough for sharing?
2. Do friends carry training (levels) or only the look and identity? The current share rule says no stat in a code.
3. Daily cap of three sessions: right? And what happens when the VMU clock is unset (one session per power-on, or no training)?
4. Are the five trained skills right (SHIELD, MOVE, MELEE, REVIVE, AIM), and should training sit inside the 10 % cap (the plan says yes)?
5. Should the minigame file be copy-protected (`0xFF`) so players cannot copy it to other VMUs?
6. Sharing one way (send only) or a two-way trade?
7. Which emulator does the user want for P2 (DreamPotato, or Flycast if it runs game files)?
8. Hardware for P4 and P5: two Sega VMUs and a real Dreamcast, or emulator only?
9. Is the training row on the OUTPOST roster page acceptable, and what should its one-line wording say?

## Sources

- KOS headers in the repo: `third_party/KallistiOS/kernel/arch/dreamcast/include/dc/vmufs.h` (VMU_FILE_GAME, VMU_FILE_DATA, VMU_FILE_PROTECTED, VMUFS_VMUGAME, VMU_BLOCK_SIZE, vmufs_write) and `third_party/KallistiOS/kernel/arch/dreamcast/include/dc/maple/vmu.h` (LCD 48 x 32, buttons, vmu_beep_waveform, vmu_beep_raw, vmu_toggle_241_blocks).
- Repo, read 2026-10-30: `src/outpost_save.h`, `src/outpost_share.h`, `src/outpost_profile.h`, `src/outpost_caps.h`, `src/outpost_vmu.c`, `src/savegame.c`, `src/vmu.c`, [docs/archive/outpost/OUTPOST.md](../outpost/OUTPOST.md), [docs/archive/outpost/OUTPOST_SHARE_CODE.md](../outpost/OUTPOST_SHARE_CODE.md), [docs/archive/feature/SAVEGAME.md](../../plans/SAVEGAME.md), [BUILD.md](../../BUILD.md).
- [Wikipedia: VMU](https://en.wikipedia.org/wiki/VMU) (CPU, flash, buttons, batteries, link, minigames).
- [vmu-snake README](https://github.com/sega-dreamcast/vmu-snake/blob/master/README.md) (CPU family, 256 blocks, 200 user blocks).
- [dreamcast.wiki: VMU serial communication](https://dreamcast.wiki/VMU_serial_communication) (pinout, synchronous 8-bit, BIOS-driven transfer, one-byte echo).
- [waterbear](https://github.com/wtetzner/waterbear) (assembler, `assemble` command, `.vms` output, Apache-2.0).
- [Legend of Mana Dreamcast](https://github.com/suinevere/legend-of-mana-dreamcast) (Ring Ring Land as a VMU game file; no byte layout).
- [DreamPotato](https://github.com/RikkiGibson/DreamPotato), [vmu-workbench](https://github.com/iwa-kasoutuuuuuka/vmu-workbench), [Flycast releases](https://github.com/flyinghead/flycast/releases), [Emulation General Wiki: Dreamcast emulators](https://emulation.gametechwiki.com/index.php/Dreamcast_emulators).
- Not opened (UNVERIFIED): dreamcast.wiki VMU development page (a 404 when fetched), the Dreamcast VMU hardware PDF the serial page cites, the LC86000 datasheet.
