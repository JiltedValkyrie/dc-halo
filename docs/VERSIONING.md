# Versioning

How version on title screen and pause page is made, who change it, what tester build must be.
Code: `src/version.h` (the hand-set numbers), `src/version.c` (`halo_version_string`, `halo_version_long`), the Makefile
stamp `build/version_stamp.h`, `tools/build_number.py` and the record `docs/BUILDS.md`. Sessions follow this file. No other scheme.

User ruling 2026-10-26: version = campaign progress in percent. Build = one image at that version, not a commit.

## The string

    v0.3.8 Build 12 (d68b288)            halo_version_string(): serial log, launcher
    v0.3.8 Build 12 (d68b288-dirty)      same, built from a tree with uncommitted tracked changes
    v0.38 b12                            campaign pages, MAIN, pause (menu_draw.c version_text; F-MP-VERSION, her 2026-11-03: the percent is the number)
    MP 0.15 b12                          MULTIPLAYER pages and every page over a match pause
    v0.38 b12  MP 0.15                   title screen, dim
    Halo: DCE 0.3.8+12.d68b288           log / serial form (SemVer 2.0 with build metadata)

| Part | What it means | Where it comes from | Who changes it |
|---|---|---|---|
| `v0.M.P` | the campaign is `10*M + P` percent finished: `v0.3.1` is 31 %, `v0.3.5` is 35 %, `v0.9.9` is 99 % | constants in `src/version.h` | dc-halo-lead's decision only (the user's ruling 2026-10-28), from perceived campaign progress; no other session changes it |
| `MP 0.M P` | the MULTIPLAYER half, `10*M + P` percent, same rule, spelled `MP 0.15`; on screen only, never in the string above | `HALO_MP_VERSION_*` in `src/version.h` | dc-halo-lead only, never lowered (her 2026-11-03) |
| `Build N` | images made at this exact version: the highest row for it in `docs/BUILDS.md` plus one | `HALO_BUILD` in `src/version.h`, committed (#411: a clone built anywhere shows the same build); the Makefile reads it with sed, `tools/build_number.py next` / `name` read it; `tools/build-game.ps1` adds the row after an image was made | dc-halo-lead only, before each numbered image |
| `(d68b288)` | the commit | `git rev-parse --short=7 HEAD`; `-dirty` when `git diff --quiet HEAD` fails (`docs/BUILDS.md` itself is ignored by that test, since its row is added after the image) | nobody |

`v0` = campaign not finished. `v1.0.0` = whole campaign playable start to end. Lead declares `v1.0.0` when campaign judged complete. Her example: 35 % is `v0.3.5 Build 1` on
its first image; if the progress does not change and more images are made it becomes `v0.3.5 Build 12`, and so on. When the version ticks up, the build number
starts again at 1 for the new version (no row exists for it yet).

Commit, failed build, test run, build with no new image, an image made from a clone anywhere else: build number never moves. Lead moves it, by one, before
each numbered image (`HALO_BUILD`, the next number after the version's highest `docs/BUILDS.md` row; `1` after a version change). If git is missing the hash is `nogit`.

## When the version changes

- **Every build is a version review (the user's rule, 2026-10-30):** before each numbered image dc-halo-lead re-estimates campaign percent against `docs/ROADMAP.md` and work finished since last image. The percent is asked at every IMAGE BUILD (her ruling 2026-11-15): Scholar and Parity each give one, and the version is their average ROUNDED DOWN (log: `docs/archive/campaign/CAMPAIGN_PERCENT.md`). Keeps version or raises it (never lowers). Decision and one-line estimate go in commit message and `docs/BUILDS.md` notes. Raised version restarts build number at 1.

- **Who:** dc-halo-lead decides (user ruling 2026-10-28: version no longer user's call). Only progress on ported OpenCE campaign counts. Deviations from OpenCE Campaign (FIREFIGHT, OUTPOST, menus, editor, extras, tools) add nothing. Bump is own commit (`Version 0.3.8`) before image build, one-line progress estimate in message. Never goes backwards.
- **How progress is measured:** against `docs/ROADMAP.md` and the blocks of `docs/archive/campaign/FULL_GAME_PLAN.md`, by what is finished and what is left, not by the plan's
  week estimates (far too slow: the user, 2026-10-26, project started 2026-10-14, her date for whole campaign is 2026-12-24 at latest). Work counts full
  when coded and user booted it. Coded and not booted counts 0 (Parity's ruling 2026-11-15, her delegation: only booted and proven work moves the percent; before that it
  counted half).
- **Assessment 2026-10-26 (rough, lead; HISTORY, superseded: it used the half weight rule that ended 2026-11-15):** about 30 % coded and booted, plus about 15 % coded and not yet booted at half weight, so about 38 %: `v0.3.8`.
  Done or mostly done: M0-M9, ten maps compiled as campaigns on two discs, cutscenes in engine, audio, the OpenCE biped mover, Warthog core, enemy behaviour
  (Jackal, Elite, Grunt), FIREFIGHT, the OUTPOST base. Left: Hunter / Flood / Sentinel behaviour, AI vocals on disc 2, the other vehicles, multiplayer, a measured stable
  frame rate on the big maps, the OUTPOST missions, and the booting of most of it.

Change that breaks old saves or settings does not move version by itself. It bumps format `VERSION` integer in `src/settings.c` /
save code. That integer is independent of this version, never derived from it.

Between bumps version stays. Build number tells images apart. Same `vX.Y.Z`, different `Build` = different code.

## Spelling: the number IS the percent (her ruling 2026-11-03)

From now a version is written as the percent itself, two digits: the campaign is `v0.55` (55 %), the MULTIPLAYER version `0.15` (15 %), the finished campaign
`v1.00`. The old triple is the same number: `0.5.5` = `v0.55`, `1.0.0` = `v1.00` (`percent = 100 * MAJOR + 10 * MINOR + PATCH`, so `src/version.h` keeps its
three constants and ONE helper, `tools/build_number.py spell()`, writes the percent). The title / log strings in `src/version.c` (`v0.5.5 Build N (hash)`,
`Halo: DCE 0.5.5+N.hash`) are NOT respelled.

- ONE build counter per campaign version: `docs/BUILDS.md` rows spelled `0.5.5` (old) and `0.55` (new) are the SAME key, so the build number continues; old rows are
  never rewritten and no old image is renamed. New rows and new image names use the percent spelling only.
- Tools accept both spellings everywhere a version is read (`build_number.rows()` / `next_build()` / `record()`, `verify_build_inputs.RELEASE_NAME`, the launcher's
  image patterns and log tag, `tools/mapeditor/bake.py NUMBERED_IMAGE`): an old `halo-dce-v0.5.5-b4.cdi` stays a release image and stays launchable.

## CDI file names

Every image named `halo-dce-v<NN>-b<N>.cdi` (for example `halo-dce-v0.55-b3.cdi`; before 2026-11-03 `halo-dce-v0.5.5-b3.cdi`), version and build on title screen. Never
`batch##`: batch not a release identity. Hash stays on title screen, in `docs/BUILDS.md` and release notes.

Build profiles (F15.content, Lead 2026-11-03; MP_PORT_PLAN.md sec 14): SAME build counter for all three, suffix = content. The MULTIPLAYER version `<0.NN>`
(section below) is a LABEL in the name, never a second counter; `<N>` stays the count of images at the campaign version `<NN>`:

| Content | Name | Made by |
|---|---|---|
| campaign + OUTPOST + FIREFIGHT | `halo-dce-v<NN>-b<N>.cdi` | `make disc` (as before) |
| MULTIPLAYER only | `halo-dce-v<NN>-b<N>-mp<0.NN>.cdi` | `make mp-disc` (`tools/build_number.py name --content multiplayer`) |
| both, one image | `halo-dce-v<NN>-b<N>-full-mp<0.NN>.cdi` | after F15.exec (the hop); until then both = the two images above, two numbers |

Example: `halo-dce-v0.55-b4-mp0.15-PARITYTEST.cdi`. An image with the MULTIPLAYER half ALWAYS ends `-PARITYTEST.cdi` (always the LAST part) until she approves
MULTIPLAYER (`tools/build_number.py MP_APPROVED`, launcher `MP_APPROVED`): mp-disc refuse any other name and any existing file. Parity test only, never to testers, until
then (F15). GD-ROM disc images keep `halo-dce-disc1/2/3.cdi` (disc 3 `-PARITYTEST` until then). Each image is one BUILDS row.

Gallery side images (her order 2026-11-18, F-OCEAN-GALLERY): an MP-only image that carries a gallery-only effect names it before `-PARITYTEST`: `halo-dce-v<NN>-b<N>-mp<0.NN>-OCEAN-PARITYTEST.cdi` (`-OCEAN-` switches OCEAN_GALLERY on, mk/mp.mk; Zanzibar with the SH4DER-PVR ocean demo's water). Still last part `-PARITYTEST`, same build counter. Its BUILDS row says "gallery, never sent"; it is never sent to testers. A release or an ordinary PARITYTEST image has no such object and no hook (byte compare).

## MULTIPLAYER version (a label, not a counter)

Same idea as the campaign version, for the MULTIPLAYER half only (Lead 2026-11-03): the number is the MP percent, `0.15` = 15 % of a finished MULTIPLAYER (spelled like the campaign: two digits). It is set by hand
by dc-halo-lead in `src/version.h` (`HALO_MP_VERSION_MAJOR` / `_MINOR` / `_PATCH`) from Scholar's and Parity's percent (average of the two, only booted and proven
counts; [MP_PERCENT.md](archive/multiplayer/MP_PERCENT.md), basis [MP_PERCENT_BASIS.md](archive/multiplayer/MP_PERCENT_BASIS.md)). The campaign version is NOT touched by it.

- It is a LABEL: it names the MP / full image (`-mp<0.NN>`); `tools/build_number.py mpversion` prints it. On screen the campaign pages show the campaign version and the MULTIPLAYER menu and match show the MP version (the swap), and the title shows both (Lead 2026-11-03; #44 Gouache 2026-11-06: one rule for every page, the version in the footer hint row at the bottom right, hint font, slate, 24 px right margin, dropped when it would sit within 32 px of the hints, no header copy; `src/menu_draw.c` version_text, Senior). The long string (`v0.5.5 Build N (hash)`, `halo_version_long()`) is unchanged.
- It is NOT a counter: `docs/BUILDS.md` rows, `next` and `Build N` count images at the campaign version only (`rows()` reads the version and number columns, so an MP bump never restarts or skips a number).
- The campaign string and log form (`src/version.c`) are unchanged; the campaign image name uses the percent spelling above.
- The MP ELF carries the same `Build N` as its image name (`build/mp/version_stamp.h`, `mk/mp.mk`).

## No dev builds (the flag file is always `RELS`)

User ruling 2026-10-28: no dev builds. Every image is release, every name numbered (`halo-dce-v<NN>-b<N>.cdi`,
from `tools/build_number.py name`). `out/halo-dce.cdi` and `-dev` file names are gone.

Flag file still on disc: `/devmode.bin` at the root of every disc (`tools/devmode.py`; engine side `/cd/devmode.bin`), exactly 2048 bytes (one sector),
bytes 0..3 the magic, the rest zero. `make disc` writes `RELS`, and `tools/verify_build_inputs.py` refuses a stage whose flag is not `RELS`. `DEVM` (debug menu
available) is never written by a build; a short file or no file is also a release.

`tools/promote_image.py` (copied numbered image to `out/halo-dce.cdi`, patched flag to `RELS`) is gone: every image already `RELS`, nothing to do.
Sent to Recycle Bin on her yes, 2026-10-28; git history has it.

PARITYTEST image only (F-DEBUG-CODE-RELEASE: release and tester image, code do nothing): debug menu on for one session: on the PRESS START title, UP UP DOWN DOWN UP UP UP UP (keyboard: arrows). Last UP plays accept sound, title stays; START goes on as usual, "Debug Mode" shows next to build. Wrong press restarts code; works on title only; next boot is release again (`src/menu.c` update, `tests/debug_code_test.c`).

## Build number rules

- Plain decimal, no leading zeros, no separators: `1`, `12`, `103`.
- Per exact version, committed in `src/version.h` `HALO_BUILD` (#411, her 2026-11-15: a clone showed `b0`). Lead sets it before the image (`tools/build_number.py check`
  fails while that number is already recorded for other code and prints the one to set), commits it with the code, builds, then commits the new `docs/BUILDS.md`
  row (`Build log v0.3.8 b3`). Row carries number and hash image was stamped with (`build/version_stamp.h`), so record matches title screen, `-dirty` included.
- Two images never share a row. Tool refuses second row for the same image. PARITYTEST and TESTER images of one tree share the number (same commit); a number
  already recorded for another commit gets no row (an image of a clone, or `HALO_BUILD` not set): a note, not an error.
- Hash is proof. Number and hash disagree: trust hash.

## What a tester build must be

1. Clean tree. No `-dirty` in string. Dirty image never given out.
2. Built from a commit that is on `main` (or the branch the user named) and whose tests pass or whose failures are
   written down.
3. Built as a numbered image; every build is a release (see above). The build string on the title screen is how the user and tester agree on which
   image they are talking about; bug reports quote it.
4. If the version changed for this build, the bump is its own commit (`Version 0.3.9`) made before the build, so the image carries the new number.
5. Built in a fresh `git archive` copy with no reused `.o` files, so no old compile flags can linger in the objects.

## Tags

- Tag a tester release with an annotated tag `vMAJOR.MINOR.PATCH-bN` on the commit that was built
  (`git tag -a v0.3.8-b3 -m "Halo: DCE 0.3.8 build 3"`). The tag is the release; the row in `docs/BUILDS.md` is the record.
- Create tags locally when cutting build. Push tags (or anything) to GitHub only when user says so in own words.
- Never move or delete tag given to tester. Release wrong: build again, next build number is the fix.

## Cutting a tester build (checklist)

1. `git status` is clean (everything committed, by owner file lists).
2. User says which version (or "same version, new build").
3. Set `HALO_BUILD` in `src/version.h` (`tools/build_number.py check` says the number; `1` when the version changes, then also the version), commit `Version X.Y.Z bN`.
4. `python tools/assets/build_map.py --map a10 --stage-only`, then the build (`tools/build-game.ps1`, CDI to
   `out/halo-dce-v<X.Y.Z>-b<N>.cdi`, the name `tools/build_number.py name` prints; if the emulator holds the file, build to a new name).
5. `tools/build-game.ps1` adds the row to `docs/BUILDS.md` after the image exists (only for a make that exited 0 and wrote a new image). Commit that row.
6. Check the title screen string: right version, right build number, no `-dirty`.
7. Tell the user the string, the image path, the sha256 and the commit hash. Promote and push only on their word.
