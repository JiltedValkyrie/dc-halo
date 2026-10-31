# Versioning

How the version shown on the title screen and the pause page is made, who changes it, and what a tester build must be.
Code: `src/version.h` (the hand-set numbers), `src/version.c` (`halo_version_string`, `halo_version_long`), the Makefile
stamp `build/version_stamp.h`, `tools/build_number.py` and the record `docs/BUILDS.md`. Sessions defer to this file; do not invent another scheme.

Set by the user's ruling 2026-10-26: the version is the campaign progress in percent, and a build is one image made at that version, not a commit.

## The string

    v0.3.8 Build 12 (d68b288)            title screen and pause page
    v0.3.8 Build 12 (d68b288-dirty)      same, built from a tree with uncommitted tracked changes
    Halo: DCE 0.3.8+12.d68b288           log / serial form (SemVer 2.0 with build metadata)

| Part | What it means | Where it comes from | Who changes it |
|---|---|---|---|
| `v0.M.P` | the campaign is `10*M + P` percent finished: `v0.3.1` is 31 %, `v0.3.5` is 35 %, `v0.9.9` is 99 % | constants in `src/version.h` | dc-halo-lead's decision only (the user's ruling 2026-10-28), from perceived campaign progress; no other session changes it |
| `Build N` | images made at this exact version: the highest row for it in `docs/BUILDS.md` plus one | `tools/build_number.py next` (read by the Makefile); `tools/build-game.ps1` adds the row after an image was made | nobody types it |
| `(d68b288)` | the commit | `git rev-parse --short=7 HEAD`; `-dirty` when `git diff --quiet HEAD` fails (`docs/BUILDS.md` itself is ignored by that test, since its row is added after the image) | nobody |

`v0` means the campaign is not finished. `v1.0.0` is the whole campaign playable from beginning to end, the user's call. `v1.0.0` is declared when the lead judges the campaign complete. Her example: 35 % is `v0.3.5 Build 1` on
its first image; if the progress does not change and more images are made it becomes `v0.3.5 Build 12`, and so on. When the version ticks up, the build number
starts again at 1 for the new version (no row exists for it yet).

A commit, a failed build, a test run or a build that makes no new image never moves the build number. Only a successful image does, by one. If git is missing
the hash is `nogit`; if `docs/BUILDS.md` cannot be read the build is `0`.

## When the version changes

- **Every build is a version review (the user's rule, 2026-10-30):** before each numbered image dc-halo-lead re-estimates the campaign percent against `docs/ROADMAP.md` and the finished work since the last image, and either keeps the version or raises it (never lowers it). The decision and the one-line estimate go in the commit message and in the `docs/BUILDS.md` notes; a raised version restarts the build number at 1.

- **Who:** dc-halo-lead decides (the user's ruling 2026-10-28: the version is no longer the user's call). Only progress on the ported OpenCE campaign counts; anything that deviates from OpenCE Campaign (FIREFIGHT, OUTPOST, menus, editor, extras, tools) adds nothing. A bump is its own commit (`Version 0.3.8`) made before the image build, with a
  one-line progress estimate in the message. It never goes backwards.
- **How progress is measured:** against `docs/ROADMAP.md` and the blocks of `docs/archive/campaign/FULL_GAME_PLAN.md`, by what is finished and what is left, not by the plan's
  week estimates (far too slow: the user, 2026-10-26, the project started 2026-10-14 and her date for the whole campaign is 2026-12-24 at the latest). Work counts in full
  when it is coded and the user has booted it, and at half when it is only coded.
- **Assessment 2026-10-26 (rough, lead):** about 30 % coded and booted, plus about 15 % coded and not yet booted at half weight, so about 38 %: `v0.3.8`.
  Done or mostly done: M0-M9, ten maps compiled as campaigns on two discs, cutscenes in engine, audio, the OpenCE biped mover, Warthog core, enemy behaviour
  (Jackal, Elite, Grunt), FIREFIGHT, the OUTPOST base. Left: Hunter / Flood / Sentinel behaviour, AI vocals on disc 2, the other vehicles, multiplayer, a measured stable
  frame rate on the big maps, the OUTPOST missions, and the booting of most of it.

A change that breaks old saves or settings does not by itself move the version; it bumps the format `VERSION` integer in `src/settings.c` /
the save code, which is independent of this version and must not be derived from it.

Between bumps the version does not move; the build number tells two images apart. Two images with the same `vX.Y.Z` and a different `Build` are different code.

## CDI file names

Every image is named `halo-dce-v<MAJOR.MINOR.PATCH>-b<N>.cdi` (for example `halo-dce-v0.3.8-b3.cdi`), the version and build on the title screen. Never `batch##`:
batch is not a release identity. The hash stays on the title screen, in `docs/BUILDS.md` and in the release notes.

## No dev builds (the flag file is always `RELS`)

The user's ruling 2026-10-28: there are no dev builds, and the code is good enough. Every image is a release and every name is numbered (`halo-dce-v<M.m.p>-b<N>.cdi`,
from `tools/build_number.py name`). `out/halo-dce.cdi` and `-dev` file names are gone.

The flag file is still on the disc: `/devmode.bin` at the root of every disc (`tools/devmode.py`; engine side `/cd/devmode.bin`), exactly 2048 bytes (one sector),
bytes 0..3 the magic, the rest zero. `make disc` writes `RELS`, and `tools/verify_build_inputs.py` refuses a stage whose flag is not `RELS`. `DEVM` (debug menu
available) is never written by a build; a short file or no file is also a release.

`tools/promote_image.py` (copied a numbered image to `out/halo-dce.cdi` and patched its flag to `RELS`) is gone: with every image already `RELS` it had nothing to do.
It was sent to the Recycle Bin on her yes, 2026-10-28; git history still has it.

A release player can still turn the debug menu on for one session (her ask 2026-10-28, so issues can be reported): on the PRESS START title, UP UP DOWN DOWN UP UP UP UP (keyboard: arrows). The last UP plays the accept sound and the title stays; START then goes on as usual and "Debug Mode" shows next to the build. A wrong press starts the code over; it works on the title only, and the next boot is a release again (`src/menu.c` update, `tests/menu_test.c`).

## Build number rules

- It is a plain decimal, no leading zeros, no separators: `1`, `12`, `103`.
- It is per exact version, from `docs/BUILDS.md`, which is committed: the lead commits the new row after the image (`Build log v0.3.8 b3`). The row carries the number
  and hash the image was stamped with (`build/version_stamp.h`), so the record matches the title screen, `-dirty` included.
- Two images never share a row; the tool refuses to write a second row for the same version and build.
- The hash is the proof. When a number and a hash disagree, trust the hash.

## What a tester build must be

1. Clean tree: no `-dirty` in the string. A dirty image is a development build and is not given out.
2. Built from a commit that is on `main` (or the branch the user named) and whose tests pass or whose failures are
   written down.
3. Built as a numbered image; every build is a release (see above). The build string on the title screen is how the user and tester agree on which
   image they are talking about; bug reports quote it.
4. If the version changed for this build, the bump is its own commit (`Version 0.3.9`) made before the build, so the image carries the new number.
5. Built in a fresh `git archive` copy with no reused `.o` files, so no old compile flags can linger in the objects.

## Tags

- Tag a tester release with an annotated tag `vMAJOR.MINOR.PATCH-bN` on the commit that was built
  (`git tag -a v0.3.8-b3 -m "Halo: DCE 0.3.8 build 3"`). The tag is the release; the row in `docs/BUILDS.md` is the record.
- Create tags locally when cutting the build. Pushing tags (or anything else) to GitHub happens only when the user says
  so in their own words.
- Never move or delete a tag that a tester has been given. If a release is wrong, build again; the next build number is the fix.

## Cutting a tester build (checklist)

1. `git status` is clean (everything committed, by owner file lists).
2. User says which version (or "same version, new build").
3. If the version changes: edit `src/version.h`, commit `Version X.Y.Z`.
4. `python tools/assets/build_map.py --map a10 --stage-only`, then the build (`tools/build-game.ps1`, CDI to
   `out/halo-dce-v<X.Y.Z>-b<N>.cdi`, the name `tools/build_number.py name` prints; if the emulator holds the file, build to a new name).
5. `tools/build-game.ps1` adds the row to `docs/BUILDS.md` after the image exists (only for a make that exited 0 and wrote a new image). Commit that row.
6. Check the title screen string: right version, right build number, no `-dirty`.
7. Tell the user the string, the image path, the sha256 and the commit hash. Promote and push only on their word.
