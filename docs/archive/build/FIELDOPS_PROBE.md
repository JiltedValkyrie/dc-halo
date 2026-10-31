# FIELD OPS hardware probe (test image fieldops-test-1)

Status 2026-10-30: built, NOT booted. A test image for P0 of [docs/archive/feature/VMU_MINIGAME.md](../feature/VMU_MINIGAME.md), not a release: it has no number, it is never a tester image, and it never replaces an earlier one. Halo: DCE DEPARTURE, port-only probe, not OpenCE.

Build: `powershell -File tools\fieldops_probe\build_fieldops_probe.ps1` (writes `out\fieldops-test-1.cdi`; an existing name is refused, use `-Name fieldops-test-2`). Source: `tools\fieldops_probe\fieldops_probe.c`, record code `src\vmu_char.h`.

## What you need

- A Dreamcast with a controller in port A.
- Two VMUs with batteries in (or one VMU and a second one you can join to it, see step 4). Both should be `slot A1` and the second in another slot.
- The probe disc: `fieldops-test-1.cdi` on your usual CD-R or GDemu. The disc serial is `HALOFOPS01`.

## Screen

The TV shows the menu first. Each button writes its result below it. Nothing is sent over serial.

```
FIELD OPS hardware probe 1 (test, not a release)
A  write FIELDCHR data file to the first VMU
X  write FIELDOPS game file (0xCC) to the first VMU
START  list every VMU's files
B  read FIELDCHR from every VMU
```

## Steps

1. **Start the probe.** The screen prints `VMUs found: N` and one line per VMU (`VMU 1 = slot A1`, ...). Write down N and the slot names. If it says 0, put the VMUs in and press START.
2. **Test (b): game-flagged file.** Press **X**. It prints `write FIELDOPS ... OK`. Then press **START**: the list for the first VMU shows a `FIELDOPS` line ending `GAME copyable 2 blk` (the file is 640 bytes, rounded up to two 512-byte blocks). Then, on the VMU itself, open the game menu (the VMU shows GAME files there; the label is the one your VMU shows). Check FIELDOPS is listed. **Do not start it**: it is a zero-filled probe, not a game.
3. **Test (c) setup: data file.** Press **A**. It prints `write FIELDCHR (data, copyable) ... OK`. Press **START**: a `FIELDCHR` line ending `DATA copyable 1 blk` for the first VMU.
4. **Test (a): copy between VMUs.** Join the second VMU to the first one as the VMU manual describes for a VMU-to-VMU transfer (one VMU docked on the other's connector). On the first VMU, open its file manager (the screen where files are listed and copied: the button path on your VMU is not verified by us, so use the labels you see and write them down). Select `FIELDCHR`, choose copy, and choose the second VMU as the destination. Confirm it is there.
5. **Test (c): read the copied file.** Press **B**. It reads FIELDCHR from every VMU. The second VMU should now print `B: <slot> FIELDCHR CRC ok: ident 123456789 levels 1 2 3 4 5 xp 300 day 1 counter 1`.

## What each test proves

| Test | Proves | Pass | Fail, report |
|---|---|---|---|
| (b) X + START + VMU game menu | the console can write a 0xCC game-flagged file (`VMUFS_VMUGAME`) and the VMU's own menu lists it | the list shows `GAME`, the VMU menu lists FIELDOPS | the write line says FAILED, or the VMU menu does not list it (write the menu's labels) |
| (a) VMU file manager copy | the VMU's own copy path moves a data file to a second VMU (no link code) | the second VMU lists FIELDCHR | the copy is refused (write the message the VMU shows) |
| (c) B on the copied VMU | the console reads a VMU file written by another VMU, and the record CRC passes | `CRC ok` with the values above | `no FIELDCHR file`, `not a FIELD OPS package` or `refused` |

## What to report back

Send the lines the TV showed, in order, and the VMU labels you used. For each test, one of: pass, FAILED (with the line), or not done. Note the number of VMUs found and their slot names. If anything freezes, write down the last line on the TV and whether the VMU screen still responds.

## Known limits

- The probe writes fixed values (ident 123456789, levels 1 to 5). It is not a character.
- It writes into the first VMU found: that is the VMU for both X and A. Test (c) reads all VMUs.
- The VMU's copy path (step 4) is the one thing we have not verified; the button labels come from your VMU.

## Test-3: her identity (out/fieldops-test-3.cdi)

Same probe, built with `-HerIdentity` (`powershell -File tools\fieldops_probe\build_fieldops_probe.ps1 -Name fieldops-test-3 -HerIdentity`). It writes a FIELDCHR that the game's auto-check accepts as HER character, so the merge, the pay and the FIELD OPS REPORT can be seen. test-1 and test-2 are unchanged.

**Before you start:** make your profile in the game (test-2 or the release build) and let it save, so a HALOPOST file is on a VMU card. The probe reads your identity from that file.

1. **Boot test-3.** The TV shows `FIELD OPS hardware probe 3`. Check `VMUs found` as before.
2. **Press A.** Expect `A: her identity <number>, press 1: levels 2 1 3 0 4, xp 50, day 2, counter 1`, then `write FIELDCHR ... OK`. If it says `no readable HALOPOST`, the save is not on any card yet: make the profile in the game, save, then boot test-3 again.
3. **Sharing (optional):** copy FIELDCHR from the first VMU to the second with the VMU file manager, as in step 4 above.
4. **Boot test-2** with the VMU that holds FIELDCHR in its slot. At start the game reads every card: the FIELDCHR merges and pays. Then open **OUTPOST FIREFIGHT** on the main menu (the hub), and the **FIELD OPS REPORT** opens. Expect `TRAINING MERGED`: `10 levels and 50 XP came in from the VMU card. Paid: 20 SUPPLY, and as much EARNED.` The status line shows `SHIELD 2  MOVE 1  MELEE 3  REVIVE 0  AIM 4`.
5. **A new session, same boot of test-3:** press A again. It writes press 2: counter 2, day 3, xp 100. Boot test-2 again: it merges again, the levels are the same so none are gained, and the day is new, so it pays 10 SUPPLY (`Paid: 10 SUPPLY`).
6. **Replay:** boot test-2 again with the same card (no new press): the report says `NOTHING NEW`, nothing paid. A second VMU with a copy of the same record does the same.

Each boot of test-3 starts again at press 1 (counter 1). To send a new session, press A again within the same boot, or boot test-3 and press A once, then boot test-2 to see it. A copy of an older session never moves the counter back.

Expected numbers come from `src/outpost_train.h`: SUPPLY 10 per new day stamp, plus 1 per level gained, at most 30 per check; EARNED the same as SUPPLY.
