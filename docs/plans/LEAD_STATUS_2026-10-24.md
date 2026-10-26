# Lead status, 2026-10-24 (evening)

Written by the project lead session (dc-halo-3d/da) at an account switch. HEAD `ac798a1`. Last tester image: build 356 (`c0c072f`). No image from anything after it yet.

## Image state

- KOS kernel banner leak fixed with an equal length byte patch of `libkallisti.a` (original kept outside the repo). Check `out/halo-dce.elf` (not the CDI) for the build machine's user name, the old workspace names and `C:/Users`: 0 matches now.
- The tree is dirty (other sessions' uncommitted work, shared docs). A `-dirty` image never goes to a tester. Next image needs: the open patches committed, then restage.
- Restage list for the next image: preferred-model rebuild for a10 b40 c40 d40; b30 bsp rebuild (water subdivide); water export for b30 c10 d20 (`tools/assets/export_water.py`); bitmaps rebuild per map (UI art dropped/stubbed); gallery rebuild. Then `tools\build-game.ps1 -ExecutionPolicy Bypass`, image to the release folder as `halo-dce-build<N>.cdi`.
- Push to GitHub only on her word (last push 281ba47).

## Committed since build 356

| Commit | What |
|---|---|
| 7c23854 | Ride tests for the lean body graph |
| dc35d17 | First start asks control scheme (DUAL STICK warns) |
| 419a854 | DREAMCAST MAGIC tabs |
| 6661296, 43c8e3e | Campaign UI art dropped / stubbed (about 12 MiB over ten maps) |
| 2272da1, 22008c3 | Sniper and pistol scope picture |
| 6e086f4 | Chief rider / death body use the low model |
| d8ab999 | b30 sea water subdivide |
| 512102f | Water crossing fx (OpenCE water plane) |
| 0a6ff40, 9281bf4, 886f951 | Foggy Hill cutoff + sort, repair, SH4DOW-DC standalone library |
| fa4f790, ac798a1 | FIREFIGHT pieces A and B |

## Sessions

| Session | Task | State |
|---|---|---|
| c5 (47) | FIREFIGHT / PURGATORY | A, B committed. C (record, HALOFIRE VMU, HIGH SCORE screen) in progress, then third person. |
| 69 | Foggy Hill | All committed. Waiting for her boot numbers (goal under 8 ms; was 14.70 ms in the Pillar of Autumn line-up). |
| 53 (fx) | Water | Sea + media fx committed. Left: projectile splash, vehicle foot sounds (plan first, AICA RAM). |
| d2 (ui), was 17 | HUD / UI | Scope committed. Left: check `hud_msg_icons_sm`. |
| 83 | Menus / controls | Idle, DISCOGRAPHY request withdrawn by her. |

## Open items for her

- Say whether to build now from a clean export of HEAD, or wait for 9c's patch and Codex's F1.
- Boot checks owed: Foggy Hill timings, scope pictures, water fx row, b30 sea edges, a30 Warthog Chief, FIREFIGHT.
- Recycle scratch only after she confirms a build works (each session's scratch folder).
