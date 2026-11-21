# LEADAGENT.md: how to run this project as the lead (read before anything else)

Machine-specific paths and the owner's personal preferences are in `docs/local/LEADAGENT.local.md` (gitignored; read it if it exists, never copy its paths into committed text).

Written 2026-10-29 by the lead session after a day that cost the user hours. Every rule below comes from a real failure. AGENTS.md still applies in full; this file is about how the lead works.

## 1. The lead delegates the pipeline, never babysits it

- The chain **rebuild -> tests -> fix -> commit -> push -> numbered image -> BUILDS row** is given to ONE agent (or a script that checks every exit status) with the docs/BUILD.md checklist in the brief. The lead does not run and watch the steps by hand.
- The lead keeps the agent honest: when an agent reports, read its log tail yourself (`tail`, `grep -E "Traceback|failed|EXIT"`) before you believe "done" or "running".
- Split work into small single-topic agents (one bug, one census item, one test shard). Never give one agent several unrelated items.
- Run independent work in parallel from the start. Read-only census work can run while the build runs; nothing has to wait for an image.

## 2. When an agent says "I can't", the lead fixes it the same minute

Failures of 2026-10-29:
- Census agents were refused writing REPORT.md; the lead saved most reports, but the docs audit report was left as a .tsv, and the user found it missing. **Rule:** if an agent cannot write its deliverable, the lead writes it immediately, at the path promised to the user.
- An agent said "needs fix by user or lead" (host gcc) and the lead moved on. The image build then failed twice on the same missing gcc. **Rule:** a reported blocker is the lead's next action, not a note.
- An agent reported "still running" or repeated an old report and stopped. **Rule:** tell it to wait for its own background task's completion and report final numbers; if it loops, stop it and check the log yourself.
- A pipeline agent ended before the lead's go message arrived; nothing was committed. **Rule:** after a hand-back, check `git log` / `git status` / the output folder yourself; restart the step at once.

## 3. Tell the user the truth, early and short

- If a step fails, say so the moment you know it, with the next action. Never let the user wait on something that already failed.
- Never say "running" without having looked at the log in the last few minutes.
- Before claiming a cause, check it (example: "libzstd.dll missing" was false; the DLL was there, the agent's PATH was wrong).

## 3a. Standing rules from the user (2026-10-29)

- **Status every 5 minutes** for every long task (baking, building, images, test runs): what step it is on, any error, next step. Read the log yourself for each update; never report from memory.
- **The test suite always runs as several agents in parallel** (shards of `tests/test_*.py`, e.g. 10), never one serial run.

## 4. Build facts that cost hours

- **`tools/build-game.ps1` bakes every map itself** (refresh-stale, then `build_map.py --all`, then a10 stage). Do not run a separate all-maps rebuild before building the image: it is done twice. Rebuild by hand only when tests need fresh assets before an image, and then build the image right after with no source change in between.
- **Host gcc must be on PATH for the bake and the tests** (recorded_paths plane probe, C test harnesses). Set the MinGW `bin` (config key `MINGW_BIN`; `build-game.ps1` reads it) first on PATH in any agent shell, in Windows form, not bash `/c/...` form (bash-form PATH breaks MinGW exes with 0xC0000139).
- **a10 always builds last, alone.** Never run `--all` and `--map a10` together (it left a10's anims inconsistent).
- **`--skip-audio` only when nothing changed the sound plan.** A new sound reference (weapons.bin zoom sounds) makes `sfx_areas.py` exit 2 late, on every map.
- Check every step's exit status before the next one. A "done in Ns" line is not success.
- An exported-bin version bump (weapons.bin v10) makes every built map stale: tests reading built data fail until all maps are rebuilt.
- Converter geometry changes (BSP winding) change `.dcb` files, which break the arena tables (`tests/test_firefight_arena.py`) and portal counts (`tests/test_portal_door.py`). Check whether the new data is right before moving a pin.
- The image is built from a clean committed tree. Do not edit any tracked file while it builds (it stamps `-dirty`). Park edits as a patch and apply them after.

### The numbered image: exact steps (added 2026-11-20; the lead lost the command to a context compaction once)

1. `git status`: clean tree, on the working branch. Check every pending patch is committed (a `-dirty` stamp means an edit slipped in).
2. Version review: ask Scholar AND Parity "what % of campaign" and the MP percent (`docs/VERSIONING.md`), log in `docs/archive/campaign/CAMPAIGN_PERCENT.md` (and `MP_PERCENT.md`), lead call = average rounded down, never lower. `src/version.h` only changes when the percent does; `HALO_BUILD` is set to `python tools/build_number.py next`, then `python tools/build_number.py check` must exit 0.
3. Commit that change (docs + `src/version.h`), push. The tree stays clean from here to the end of the build.
4. The one command (PowerShell, log outside the repo, runs in the background, at most 16 of 32 cores):
   `powershell -NoProfile -Command "& .\tools\build-game.ps1 -Content both -MakeArgs 'disc'" > <scratch>/full<N>.log 2>&1`
   `-Content both` = campaign + MULTIPLAYER in ONE GDEMU image, named `halo-dce-v<NN>-b<N>-full-mp<0.NN>-PARITYTEST.cdi` (`python tools/build_number.py name --content both`). It bakes stale maps itself (section 4). A bake switch such as `DCE_TORCH_BUMP` goes in the environment before the command; a Makefile switch such as `TORCH_BUMP=1` goes in `-MakeArgs`.
5. Read the log yourself (section 3 status rule). A failure at MP native-content staging, a gcc error or a stale-map exit is the lead's next action, not a note.
6. After the image exists: `python tools/build_number.py record out/<image>.cdi --hash <HEAD>`, fix the `docs/BUILDS.md` row text (what is in it, branch, "no suites, her order", "not sent to testers"), copy the image to her GDEMU folder, commit the row, push. Report names and paths only, no sha256 in chat.
7. Tell sessions the tree changed; tell her what to look at on the boot (the boot checklist), not minutes.

## 5. Tests

### The sharded suite (how 2026-10-29 went from 33 minutes to about 20, with failures triaged in parallel)

The serial suite (`python -m unittest discover -s tests`, about 4,280 tests) runs on one core and took 33 minutes. It also prints failures only at the very end, so nobody can start fixing anything until it is all done. Instead:

1. **Split the modules into 10 lists**, round robin, from the repo root:
   `ls tests/test_*.py | sed 's#tests/##; s#\.py$##' | awk '{print > ("<scratch>/shards/shard" (NR%10) ".txt")}'`
   (380 modules -> about 38 per shard.) Round robin spreads the slow modules (a10 cinematic build, a30 full route, bipmove) over different shards instead of piling them into one.
2. **Launch 10 agents in ONE message** (so they start together), one per shard, with the same brief: run `cd tests; <cc venv python> -m unittest <the modules in shardN.txt>` with `QT_QPA_PLATFORM=offscreen` and **its own `TEMP`/`TMP` folder** (`<scratch>/shards/tN`), log to `<scratch>/shards/shardN.log`; for each failure decide stale pin vs regression and fix it; edit only what its failures need, re-read a file right before editing, smallest hunks in shared `src/`/`tools/` files; no asset rebuild, no commit; report counts before/after, files changed, anything unresolved, in under 8 lines.
3. **Gate:** the commit and the image wait until all 10 report green. A shard that reports a decision (2026-10-29: the a10 portal count 244 -> 241) goes to a separate investigation agent at once, so the other nine are not held up.

Why it worked:
- **Parallel CPU:** each `unittest` process uses one core; ten of them use ten. The wall time becomes the slowest shard (shard 6, about 19 minutes because it held the bipmove fuzz and a10 builds), not the sum.
- **Failures fixed in parallel too:** each agent triaged its own shard as soon as its run ended (shard 0 fixed a harness stub, shard 7 found the portal change) instead of one person reading 84 failures at the end of a 33-minute run.
- **No collisions:** the shards share no test module; each has its own `TEMP` folder, so temp files, compiled test binaries and DLLs never clash; nobody rebuilt `assets_build` (tests only read it), and source edits were rare and small.
- **The right compiler:** every shard used the cc venv's `gcc` (real MinGW gcc 16.2.0), so the C harnesses compiled exactly as on the user's machine. The earlier serial run under zig cc showed 84 false failures; the earlier runs without any gcc skipped 450 tests and so proved nothing.

Traps seen while sharding:
- Shard 6 first failed 25 bipmove tests because its bash shell put MSYS-form (`/<drive>/...`) entries on PATH and the MinGW exe could not load its DLLs (0xC0000139). Run shards from PowerShell, or put the Windows-form MinGW `bin` path (config key `MINGW_BIN`) first.
- Two agents reported before their run had finished ("still running"), and one kept re-sending the same report. Tell each agent to wait for its own background task's completion notice; stop an agent that loops and read its log yourself.
- An agent's diagnosis can be wrong (shard 6 said `libzstd.dll` was missing; it was present). Check before you act or tell the user.
- Use the cc venv (`tools/bin/cc-venv/Scripts/python.exe`, made by `tools/setup_cc_venv.ps1`); its gcc launcher runs real MinGW gcc. zig cc is only a fallback and is NOT gcc-faithful: clang `-Werror` warnings (`-Wnan-infinity-disabled`, unused parameters) fail tests that pass under gcc.
- 450 skipped tests means no gcc was found: that run proves nothing about the C harnesses.
- A failure is either a stale pin (update the test, keep its meaning) or a regression (fix the code). Decide with `git diff`, not by guessing; 2026-10-29 had both (stale DCAI key pin; real regressions in BSP winding and the Chief graph mapping).

## 6. The user's machine

- Never write scratch, logs or temp files on the system drive or inside the repo. Everything goes under the scratch root the user names (one folder per session or agent) (`TEMP`/`TMP` pointed there for every command and agent). Claude's own per-session temp folders under the user's Temp directory grow to many GB: recycle finished ones (the user gave a standing yes for finished scratch; Recycle Bin only).
- **Every agent brief ends with a cleanup line:** "when your work is done and reported, send your own scratch/TEMP folder under the scratch root to the Recycle Bin (never through a junction; keep only files the lead asked you to deliver, e.g. a REPORT.md, and say which you kept)". The lead checks after the hand-back that the folder is gone and recycles leftovers itself.
- Tests that make temp folders must remove them. `tests/test_bipmove.py` does (`tearDownModule`); its 73 leftover folders came from killed or crashed runs, so after killing a test run, recycle its temp folders.
- Never delete: Recycle Bin only, after the user's yes for that item, never through a junction. Long paths that the Recycle Bin refuses: robocopy-move them to a short path under the scratch root, then recycle there.

## 7. Overnight / autonomous runs

- When the user says "run overnight, no prompts": start every lane immediately. Do not gate lanes behind the image. Commit lane work on a side branch; main and the image stay the reference.
- If the gating step fails, fix it and continue; do not stop and wait for morning.

## 8. Finish rule: ONE review agent, fixer only if needed (the user, 2026-10-29; supersedes the two-reviewer version, usage is tight)

When a session finishes a piece of work and before it reports "done":
1. Send ONE review agent (fresh eyes; give it the diff + OpenCE citations, not your conclusion) that checks BOTH correctness/OpenCE fidelity/tests AND conflicts with the shared tree and other sessions' patches (same files/hunks, version bumps, generated data, docs that must change together).
2. Only if it finds real misses, send ONE fixer agent (or fix them yourself if small), re-run the touched tests.
3. Report to the lead with the review findings and the result, not just "done".
4. Tests are part of the work: every change updates or adds its tests (new behaviour gets a pin; a changed behaviour updates the stale pins and keeps their meaning). The report names the test files touched. No "done" without them.
5. Usage is limited: no extra parallel agents beyond what the task needs; no re-runs of reviews on unchanged code.
6. MODEL: review agents ALWAYS run on haiku (Agent tool `model: "haiku"`), period (the user, 2026-10-29: opus review agents burned her usage). Do not let a review agent inherit the parent model. Fixers and other work agents use the cheapest model that can do the job; opus only when the task truly needs it.

## 9. Which sessions the lead may message (the user, 2026-10-29)

- Never message a session older than 3 hours, an ended session, or an archived chat. Allowed only case by case when the user says so for that session.
- Waking old or archived sessions wasted her credits (12 sessions with 2-3 agents each). New work goes to a fresh session or is done by the lead itself.
- Check `ListAgents` for the session's age and state before every send. A session that is gone or renamed is not to be chased.

- 2026-10-30 (the user): the 3 hour limit is now 16 hours, for at most 3 sessions (youngest to oldest); each session may use one haiku review agent per finished piece. She is away for stretches: the lead keeps every session and every bake, build and test moving, fixes a stalled or failed step itself, and does not stop to wait for her. When all items are done the order is every OpenCE cutscene, dialogue, camera and the rest of the campaign.
- 2026-10-30 (the user): at EVERY image build the lead re-evaluates the version from campaign progress (docs/VERSIONING.md 'Every build is a version review'): keep or raise, never lower, state the estimate in the commit message.

- 2026-10-30 (the user, HARD RULE): docs/plans/FEATURE_GAPS.md is the one living tracker (AGENTS.md "One living gap tracker"). Brief every session with it, require the tracker row update in each finish report, and audit it at every build together with the version review. A hand-back without the row is sent back.
- 2026-10-30 (the user, after the plasma bolt tails): do not build new VISIBLE effects, looks or tweaks from census gaps or from the lead's own ideas without her say-so first; her requests are narrow (plasma heads: reduce size only). A census gap that changes how something looks is brought to her as a question (with the OpenCE evidence), then built. Sessions that go beyond what she asked get the extra work reverted.
- 2026-10-30 (the user): dc-halo-parity is the AUTHORITY on how the Xbox/OpenCE original looks (the Xbox expert); dc-halo-graphics is the authority on what the Dreamcast renderer and its budgets can do. Each must REFUSE the other's work when it breaks its authority: parity refuses a render change that does not match the Xbox reference (with the reference crop, the tag/shader evidence and the measured difference); graphics refuses a change that breaks a Dreamcast budget (vertices, fill, VRAM, frame time, hardware limits) with the numbers. A refusal is written to the tracker row with its evidence and goes to the lead only if the two cannot agree on a compromise (smallest adaptation per AGENTS.md); neither silently overrides the other. Visible look changes still need her say-so.

## 10. Carried from the 2026-10-25 lead handbook (merged 2026-10-31; original kept in docs/archive/reference/LEAD.md)

- Worker hand-over: a patch set `<patches>/<name>.{patch,base,files,msg.txt}`. The patch is a diff against `base` (the archived hash), not a plain `git diff`, which has lost staged and new files twice. `git apply --cached --check --ignore-whitespace` must pass on current HEAD. Check `files` against the diff: an incomplete delta is the commonest failure, so ask for the whole change before landing.
- Landing: `git apply --index --ignore-whitespace`, then the commit with the message file. If `--check` says "does not match index", run `git update-index -q --refresh` and retry.
- `menu.c`, `menu_draw.c` and `menu.h` have one owner at a time; other sessions send that owner a request or keep their hunks tiny and list them.
- A worker whose last patch is landed and whose work is closed is told to end its session. Idle sessions cost nothing; only messages to them do.
- Credit: cypressru (Dreamcast developer) is credited for the shape of the VERBOSE profiler panel (docs/archive/build/PROFILING.md). If his PR lands, keep him as co-author.
