# Crossplay A-F: mp-elf compile and XP_VEHICLES=1 PARITYTEST image notes (Senior, 2026-11-16, #421)

Prepared only. Nothing here has been run. Heavy jobs wait for the user's go (one heavy job at a time, 4 cores free, BelowNormal).

## 1. make mp-elf (SH-4 compile of the net files, A-F in the tree)

Why: kos_cc_check.sh has no multiplayer flags, so it cannot compile the net objects with mbedtls / MP headers. mp-elf builds every object in build/mp/ with the image flags.

- Run from an MSYS2 shell or PowerShell / Windows Python, never Git Bash (mk/mp.mk header).
- OFF baseline (what the player disc gets): `make mp-elf MP_CHUPATHINGY=1` (MP_OPENCE and MP_OPENCE_WORLD_PROBE default to 1 when MP_CHUPATHINGY=1).
- ON: `make mp-elf MP_CHUPATHINGY=1 XP_VEHICLES=1`. XP_VEHICLES needs MP_CHUPATHINGY=1 (mk/mp.mk errors otherwise).
- Compare the two with `sh-elf-size -A out/halo-dce-mp.elf` (rename the OFF elf first, mp-elf never overwrites an image but does rewrite out/halo-dce-mp.elf). Expected, from objects: OFF == B sections; ON level.o text +3,668 B, opence_vehicles.o 964 B, BSS 0.
- Pass: rc 0, no new warning against the 16 level.o / 0 net-object warnings seen with kos-cc and POC flags, `tools/sh4zam_scan.py --check` green.

## 2. XP_VEHICLES=1 PARITYTEST image (Lead builds, Parity boots)

Name carries -PARITYTEST (docs/VERSIONING.md): `halo-dce-v<0.PP>-b<N>-mp<P>-PARITYTEST.cdi`, never sent to testers. Stage disc 3 with tools/stage_discs.py, then `make mp-disc MP_DISC_ASSETS=<DEST>/disc3 MP_CHUPATHINGY=1 XP_VEHICLES=1`.

Two flavours:

| Image | Extra switches | Use |
|---|---|---|
| Hand boot | NET_MODEM_DIAG=1 (rows on the pop-up) | a person joins the official row, rides and drives |
| Unattended | NET_MODEM_DIAG=1 XP_AUTOJOIN=1 XP_QA_AUTOPILOT=1 (script on slot 0, wander on the other; 3 = script, 2 = wander) | autopilot enters, rides, exits; test images only, never a player disc |

SERIAL: PARITYTEST sends every row (SERIAL_VERBOSE 1).

What to boot: join a PC host with vehicles (Blood Gulch is the named case in the tracker) over BBA: official pinned row, then in the match walk to a Warthog / Ghost, press the action button (enter), drive, exit, swap seats with a second player, shoot from the turret.

Log lines to read (serial):

| Row | Meaning / pass |
|---|---|
| `LOADRAM`, `HEAP after load` | Blood Gulch with vehicle models: >= 2 MB free (gate); also compare ON vs OFF heap: +1,884 B per match expected |
| `VRAM LEDGER`, `Texture upload failed`, `UPFAIL` | no failure (UPFAIL 0), VRAM free above reserve |
| `XPVEH new id .. tag .. placement .. slot ..` | one per host vehicle create; `no placement for tag` = FAIL; `further vehicle ...` means the 48-row cap hit |
| `XPVEH gone id ..` | vehicle destroyed |
| `XPVEH out of the seat: the host's position ..` | after exit; position must equal the host's |
| `XPQA autopilot: script / wander`, `XPQA seat a/b -> c/d tick ..`, `XPQA autojoin: ..` | autopilot run only; PASS/FAIL line of the script |
| `XPCEIL` (every 5 s) | frame avg / worst, heap, objects, downlink: 30 fps target, 8 players about 29.9 fps (his Flycast number) |
| `XPFAIL world=.. lobby=.. phase=.. transport=.. session=..` | must NOT appear in a good run; if it does, the row names why |
| `Hitch` | capped at 40, no serial storm |

Gate to ship ON: the two DEPARTURE rulings (host-driven driver, seat at once on the host's word; tracker F-XP-VEHICLES), a clean run of the above on hardware or Flycast, LOADRAM / HEAP numbers entered in the tracker row.

## 3. #222-#226 (stale PRs): recommendation

The PRs are already in our tree: 7f2c9cdb "Merge lamb2k PR #226 stack (#162, #220-#226)"; commits 86626c45 (Quick Slay), 1293b8ab (servers listed), fb132e5e (list certificate), 39c5abc5 (match end report), b43f02bb (online setup); `git cherry` shows their old heads' patches present. #222's fb72283a is carried by tranche B (first commit). My earlier "stale, not in tree" was by commit hash only, which was wrong.
Recommend CLOSE all five on GitHub with one comment: merged into feature/multiplayer (7f2c9cdb; B for #222), review findings tracked in #239-#244 and #421; no rebase. Keep issues #242-#244 open until their findings are verified fixed.
