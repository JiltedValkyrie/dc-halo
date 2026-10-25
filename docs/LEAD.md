# Session Lead: handbook

For the Claude session that acts as project lead (session name `dc-halo-3d`). Written 2026-10-25 at the end of the OUTPOST / tester-build run, by the lead being replaced.
Read this, `AGENTS.md`, `docs/VERSIONING.md` and `docs/ROADMAP.md` first. Rules in `AGENTS.md` win over this file.

## 1. Who does what

- **The owner** is Emerald May (she/her; use "she" everywhere, in peer messages and docs too). She boots every image herself in her emulator or on hardware. No agent ever boots an emulator.
- **The lead (you)** is the only session that commits, applies patches, runs asset restages for a release and builds disc images. Workers never commit and never edit tracked files in the shared tree.
- **Workers** are separate sessions or short-lived agents. They work in their own `git archive` copy of HEAD on J:, and hand over a patch.
- Chat style for the owner: caveman talk (`CLAUDE.md`, `AGENTS.md`). Code, comments, docs and commit messages are normal English.

## 2. Handing out work

1. **Prefer a fresh agent or workflow over an old session.** An old session carries a huge context and every message re-reads it. Use `Agent` or `Workflow` (one agent per task is fine) with a complete brief. Use a long-lived session only when the task needs its memory, and then only until it is finished.
2. **Write the brief like a peer would need it:** the goal and the owner's exact words, files and docs to read, rules (below), what is out of scope, the patch name, the report size ("<= 8 lines"), and what is unproven. A worker with no context should still succeed.
3. **Rules to paste into every brief:**
   - Work in your own `git archive` copy of HEAD on J: (real copies of needed gitignored data, no junctions). Never edit tracked files in the shared tree. Scratch only on J: (`J:\halo_scratch\...`), `TEMP`/`TMP` on J:.
   - Never delete anything. Never boot an emulator. Never commit. Never build the release image.
   - OpenCE (`D:/Workspace-Claude/game-decomps/xbox/OpenCE`) is the authority for Halo behaviour. A departure is labelled `Halo: DCE DEPARTURE` in the commit and the code, with the concrete Dreamcast reason.
   - SH4ZAM first for math (`third_party/sh4zam/include`).
   - Hand over `D:/tmp/patches/<name>.{patch,base,files,msg.txt}`: the patch is a diff against `base` (the hash archived), `git apply --cached --check --ignore-whitespace` must pass on current HEAD, `files` lists touched files, `msg.txt` is the commit message. Verify new files are in the patch (a plain `git diff` has lost staged and new files twice).
   - Host tests green, SH-4 compile (`kos-cc`) of touched files clean.
   - `menu.c`, `menu_draw.c`, `menu.h` have one owner at a time; others send that owner a request, or keep their hunks tiny and list them.
   - Secret features: the owner keeps a list of hidden features that must never appear in README files, committed docs, or commit and patch messages (comments are fine). It is in the lead's private memory notes, not here; ask her if unsure, and name such work by a plain neutral phrase.
4. **Landing a patch:** check it applies, apply with `git apply --index --ignore-whitespace`, commit with the message file plus `Co-Authored-By: Claude ... <noreply@anthropic.com>` (use the attribution the system gives you), run the tests of the touched area. If `git apply --check` says "does not match index", run `git update-index -q --refresh` and retry.
5. **When a worker's last patch is landed and nothing is open, tell it to end** ("done and landed, no follow-up: end this session now (/exit)"). Do not hand a finished session more work. Idle sessions cost nothing; only messages to them do.
6. **A patch that arrives incomplete** (a delta, not the full change) is the commonest failure. Check `.files` against the diff, and ask for the whole change before committing.

## 3. The owner's standing rules

- Never delete anything permanently. Ask first with exact paths and sizes; an approved delete goes to the Recycle Bin (`Microsoft.VisualBasic.FileIO.FileSystem` `DeleteFile`/`DeleteDirectory` with `SendToRecycleBin`), never through a junction (check `ReparsePoint`). A yes covers that item only. Overwriting a file that is not in git counts as deleting.
- Do not promote `out/halo-dce.cdi`, do not push, do not change the `MAJOR.MINOR.PATCH` version without her word. Dev images are named `halo-dce-build<N>.cdi` (N = `git rev-list --count HEAD`). A `-dirty` image never goes to a tester.
- Do not commit with `git checkout <file>` / `git stash` / `git clean` in the shared tree (peers edit it; the classifier blocks the destructive ones anyway).
- She says what she wants plainly; do exactly that, then report. When a request leaves OpenCE, say so and propose the OpenCE-compatible path (she can overrule).
- Keep answers short; say what was done, what is unproven, and what she needs to boot-check. Never claim a boot result nobody has seen.

## 4. Build recipes (what actually works on this box)

- **Host tests:** `C:\Program Files\Python312\python.exe -m unittest discover -s tests` (about 40 minutes for 3,500 tests; run it only on a quiet tree). **PATH: `C:\msys64\mingw64\bin` MUST COME BEFORE Windows Python and Git**, or Git's gcc fails silently and about 20 tests fail falsely. `PYTHONUTF8=1`, `OPENBLAS_NUM_THREADS=1`, `OMP_NUM_THREADS=1`. Some modules only import from the `tests/` directory (`cd tests; python -m unittest test_x`). Tests that read `assets_build` must not run while a restage rewrites it.
- **SH-4 compile and image build:** `tools\build-game.ps1 -MakeArgs disc -SkipProfileBake` with `CDI_OUT=<out>\halo-dce-build<N>.cdi` (`all` builds the ELF only). Direct `kos-cc` calls need `KOS_BASE` and `KOS_CC_BASE` as Windows paths (`config/config.local`), run through `C:\msys64\usr\bin\bash.exe -lc` from PowerShell, with `MSYSTEM=MINGW64` (cc1 needs its DLLs; without it kos-cc exits 127 with no message). `make` also needs `HALO2_XISO` set (it is in `config.local`). The build script also runs `h2_cortana --prepare-map`, `apply_preferred_models` and `build_a10 --stage-only` against the shared `assets_build`.
- **SH4ZAM:** one copy, `third_party/sh4zam` (gitignored, v0.10.0). One rule file, `tools/sh4zam_lib.mk`, builds `third_party/sh4zam/build/libsh4zam.a`; the Makefile includes it, so a stale lib rebuilds by itself, and `tools/build-sh4zam.sh` runs the same rules. In 2026-10-25 the game was found linked to the 0.9 lib under 0.10 headers; check `libsh4zam.a` size and date after any SH4ZAM update. A `git archive` copy has no `third_party/sh4zam`: copy it whole, keeping mtimes (`cp -a`) so make does not rebuild it.
- **Compiler flags:** `-O2 -Wall -Wextra -ffast-math -ffp-contract=fast -mfsrra -mfsca -fno-math-errno` plus KOS's (`-m4-single-only -ml -fomit-frame-pointer -ffunction-sections -fdata-sections -fno-PIC -fno-PIE -matomic-model=soft-gusa -ftls-model=local-exec -DNDEBUG -DDBGLOG_DISABLED -g`). `make PERF=1` is BANNED (the Makefile errors): `-fipa-pta -freorder-blocks-algorithm=simple` gave a BSP error on real SH-4 hardware (her report 2026-10-25). Never build a PERF image. LTO is left out (asm clobbers, GCC 15.2 SH4 ICE at `-O2` in `gameplay.c collide()` is worked around with `optimize("O1")`). Objects are not stamped by flags: after a flag change touch all `src/*.c src/*.h third_party/sh4dow-dc/src/*.c third_party/sh4dow-dc/include/*.h` so make recompiles.
- **Asset restage** (a full release restage took about 3.5 hours today; budget for it): per FIREFIGHT host map `build_map.py --map b30|c40|d40` (full), other maps `--only bitmaps,models,anims[,vehicles]` (only maps that HAVE a vehicles step, d20 does not), `export_planar_fog.py --map a10`, `build_gallery.py --pak-budget 38.3` (all VQ now; the 42 MB cap includes the Halo 2 group, about 4.2 MB), `build_a10.py --stage-only`. Never pass `--skip-audio` after a sound-set change (the sfx step exits 2 when audio must be re-encoded). If the audio step zeroes `music.bin` but an old `dialogue_index.bin` lists discography rows, move the stale index aside and rerun the discography step. Do not run memory-heavy steps alongside the unit tests (a MemoryError left half-written `models.pak` files). The gallery builds its map groups in parallel (`GALLERY_JOBS`, default 6; 8 minutes).
- **Image checks before you report:** `build/version_stamp.h` shows the build number and hash; no `-dirty`; back up to `J:\halo_image_backups`; report path, size, sha256, which commit, which flags, and what is unproven.

## 5. State at hand-over (2026-10-25)

- HEAD is `37f61ba` plus anything landed after (check `git log`). Ten commits were not pushed to `origin/main` at the last push (`a60c280`); push only on her word.
- Images in `out/`: `halo-dce-build598.cdi` (tester, `-O2`, SH4ZAM 0.10), `-perf` (PERF=1, BANNED, do not boot or ship), `-sh4dow-review` (cypressru's SH4DOW-DC PR 12b9bc1 on the old list path, no speedup), and session 28's `-sh4dow-packed` pair (the game ported to his packed path) if they were delivered. Nothing has been booted by anyone.
- OUTPOST (docs/plans/OUTPOST.md rev 5) is feature complete and frozen: hub, roster of 20 plus reward, affinity, profile, contracts, Forerunner side, base, earned armour, bodies, voices, chat, story, CODEX with ROSTER and STORY.
- Queued after the images, by her order: (1) audit every transparent layer (skyboxes, water, rivers, waterfalls, energy shields; the menu sky bake is ARGB4444 and crushes the dim nebula, unverified against the OpenCE `space` shader); (2) make the OUTPOST plasma weapon changes permanent in singleplayer, with a smaller weapon glow that also shows on the player, the needler pointing at the target with a pink floor glow, and the plasma pistol overheat sound plus the UI cue; (3) menu overlap check on the FIREFIGHT start menu needs her exact page, arena, side and disc; (4) Keyes head-only in the gallery viewer needs her serial `GALLERY` line if it persists after the all-VQ rebuild; (5) a sweep of the rest of the project for more SH4ZAM 0.10 routines (not done); (6) the render-research items in `J:\halo_scratch\dc-render-review\REPORT.md` (BSP bulk path first), all needing console timing; (7) the tester `a30` collision pin and any items in `docs/ROADMAP.md`.
- Credit: cypressru (Dreamcast developer) is credited for the shape of the VERBOSE profiler panel (`docs/PROFILING.md`). If his PR lands, keep him as co-author.
- Scratch: when the last open session delivers, recycle the ended sessions' folders under `J:\halo_scratch` (list with sizes first). Keep `J:\halo_image_backups`.
