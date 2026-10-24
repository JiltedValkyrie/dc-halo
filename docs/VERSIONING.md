# Versioning

How the version shown on the title screen and the pause page is made, who changes it, and what a tester build must be.
Code: `src/version.h` (the hand-set numbers), `src/version.c` (`halo_version_string`, `halo_version_long`), the Makefile
stamp `build/version_stamp.h`. Sessions defer to this file; do not invent another scheme.

## The string

    v0.9.0 build 68 d68b288            title screen and pause page
    v0.9.0 build 68 d68b288-dirty      same, built from a tree with uncommitted tracked changes
    Halo: DCE 0.9.0+68.d68b288         log / serial form (SemVer 2.0 with build metadata)

Three parts, three owners:

| Part | Where it comes from | Who changes it |
|---|---|---|
| `MAJOR.MINOR.PATCH` | constants in `src/version.h` | a human decision only (the user says when), never an agent on its own |
| `build N` | `git rev-list --count HEAD`, written by the Makefile | nobody: it rises by one per commit |
| `d68b288[-dirty]` | `git rev-parse --short=7 HEAD`; `-dirty` when `git diff --quiet HEAD` fails | nobody |

If git is missing the stamp falls back to build `0` and hash `nogit`. Nothing here is ever typed by hand except the three
version numbers.

## When MAJOR / MINOR / PATCH change (pre-1.0 port)

The version tracks how far the port is from the full game (the user's ruling 2026-10-21: "go by how far you think we are to having a full game").

- **MAJOR** stays `0` until the whole game in `docs/plans/FULL_GAME_PLAN.md` is playable (the ten campaign maps on two discs, saves,
  vehicles, multiplayer). `1.0.0` is the user's call, nobody else's.
- **MINOR** is the tenths of the way to the full game: `0.3` is about 30 %. It is assessed against `docs/ROADMAP.md` and the plan's
  effort table (about 40 weeks of work in total; work counted as done when it is coded and the user has booted it, not merely coded),
  when the user asks or when a milestone closes. It never goes backwards. A MINOR bump resets PATCH to `0`.
  Assessment 2026-10-22 (rough, lead): about 35 %, so still `0.3.x` (`0.3.1`): all ten maps compile as campaigns, cutscenes baked in engine, audio pooled and
  higher quality, character LOD pipeline and Jackal behaviour under way, but nearly all of the disc 2 work is unbooted and multiplayer, Hunter / Flood / Sentinel
  behaviour, AI vocals on disc 2 and a measured stable 30 fps are not done.
  Assessment 2026-10-21: about 30 %, so `0.3.0`. Done or mostly done: M0-M7 (a10 mission, weapons, death, saves, ten maps), the Warthog core,
  the OpenCE biped mover, the CE fidelity work, the campaign compiler. Not done: AI vocals and pathfinding, new actor types, dropships,
  the other vehicles, multiplayer, eight of the ten campaign maps, a boot-verified stable 30 fps.
- **PATCH** moves for everything else that ships in a tester build: fixes, tuning, performance work, asset rebuilds, UI text.
  Most releases are PATCH.
- **Delegation (the user, 2026-10-22):** the project lead (dc-halo-3d) may bump PATCH after commits when a batch is worth a new number,
  and MINOR when a rough progress check says a tenth has been crossed ("don't need to be thorough, as you see fit"). MAJOR stays hers.
  Every bump is its own commit (`Version X.Y.Z`) made before the image build, with a one-line progress estimate in the message.

A change that breaks old saves or settings does not by itself move MINOR; it bumps the format `VERSION` integer in `src/settings.c` /
the save code, which is independent of this version and must not be derived from it.

Between bumps the version does not move; the build number is what tells two images apart. Two images with the same `vX.Y.Z` and a
different `build` are different code.

## CDI file names

Every image is named `halo-dce-build<N>.cdi`, `N` the build number on the title screen
(for example `halo-dce-build333.cdi`). Never `batch##`: batch is not a release identity. The hash
stays on the title screen and in the release notes when two branches could share a build number.

## Build number rules

- It is a plain decimal, no leading zeros, no separators: `68`, `412`, `1034`.
- It counts commits reachable from `HEAD`, so it is per branch and per worktree. A worktree on an older commit shows an
  older number. Two different branches can show the same number; the hash tells them apart.
- It stays meaningful only while history is not rewritten. Do not rebase, squash or amend commits that a shared image
  was built from; the numbers would shift and old screenshots/bug reports would point at the wrong code.
- The hash is the proof. When a number and a hash disagree, trust the hash.

## What a tester build must be

1. Clean tree: no `-dirty` in the string. A dirty image is a development build and is not given out.
2. Built from a commit that is on `main` (or the branch the user named) and whose tests pass or whose failures are
   written down.
3. Built to the dev image first (`out/halo-dce-dev.cdi`). Promoting it to `out/halo-dce.cdi` needs the user's explicit
   OK (see `AGENTS.md`, Dev image first). The build string on the title screen is how the user and tester agree on which
   image they are talking about; bug reports quote it.
4. If the version numbers changed for this build, the bump is its own commit (`Version 0.9.1`) made before the build,
   so the image carries the new number and the commit is easy to find.

## Tags

- Tag a tester release with an annotated tag `vMAJOR.MINOR.PATCH` on the commit that carries that version
  (`git tag -a v0.9.1 -m "Halo: DCE 0.9.1 build 71"`). The tag is the release; the build number is only for ordering.
- Create tags locally when cutting the build. Pushing tags (or anything else) to GitHub happens only when the user says
  so in their own words.
- Never move or delete a tag that a tester has been given. If a release is wrong, bump PATCH and tag the fix.

## Cutting a tester build (checklist)

1. `git status` is clean (everything committed, by owner file lists; see the hunk-split method in the memory notes if a
   file is shared).
2. User says which version (or "same version, new build").
3. If the version changes: edit `src/version.h`, commit `Version X.Y.Z`.
4. `python tools/assets/build_a10.py --stage-only`, then the dev build (`tools/build-game.ps1`, CDI to
   `out/halo-dce-dev.cdi`; if the emulator holds the file, build to `out/halo-dce-dev.tmp.cdi` and rename later).
5. Check the title screen string: right version, right build number, no `-dirty`.
6. Tag (local), tell the user the string, the image path and the commit hash. Promote and push only on their word.
