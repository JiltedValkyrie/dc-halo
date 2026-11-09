# Cross-play PR series A to D4: guide for the maintainer (2026-11-09)

Seven PRs from the fork bring the Dreamcast cross-play client (network version 42) into `staging`. Each PR is one topic,
cut as a few clean commits; nothing here is a replay of the fork's work-in-progress history. This page is the map:
order, what to review, the server they pair with, the disc files, tests, the three scans and what is left out.

**Status in one line:** host-tested and SH-4 compiled on every branch; the owner played a full cross-play match on a real Dreamcast over a modem with an image of the same code before the review fixes; the one problem it showed (leaving the end report) is fixed here, hardware re-test pending.

## The series

Stacked: each branch holds the one before it, because a PR from a fork cannot target another PR's branch.
A starts on PR #162 (`staging/net-robustness`, 4849314d): the v42 world code is written on top of #162's soft host-fact
model and S3-30 normalise, so A cannot apply to `staging` without it. #160 and #161 are **not** needed and **not** included.

| PR | Name | Branch | Depends on | Main files | Purpose |
|---|---|---|---|---|---|
| A | Cross-play support | `staging/xp-a-crossplay-support` | #162 | `src/net/dce_compact.c/h` (new), `opence_distributed.c/h`, `opence_world.c/h`, `opence_transport.c/h`, `opence_session.c/h`, `opence_lobby.c`, `opence_level_reports.inc`, `src/level.c`, `menu_net.c`, `menu.h`, `menu_draw.c`, `xp_tunnel.c/h`, `mk/mp.mk`, `mk/directory.mk` | v42 compact client, respawn rescue, version refusal ("update your disc"), scan fixes, PR #55 leftovers |
| B | Modem cross-play | `staging/xp-b-modem-crossplay` | A | `crossplay_official.c/h`, `crossplay_provider.c`, `crossplay_provider_kos.c`, `opence_transport.h`, `opence_level_*.inc`, `mk/mp.mk`, `tools/net/prepare_crossplay_pins.py`, `config/xppins.example.cfg` | `MP_XP_MODEM_PROFILE`: a modem joins official servers only, input and position every 4th tick; official servers come from `XPPINS.CFG` on the disc |
| C | Online setup improvements | `staging/xp-c-online-setup` | B | `menu.c/h`, `menu_draw.c`, `menu_net.c`, `net_kos.c`, `net.h`, `net_wait.h` (new), `directory_runtime.c`, `directory_setup.c/h`, `opence_lobby.c`, `mk/directory.mk` | ONLINE SETUP hub row, setup kept on the VMU for modem discs, RENEW NOW, bounded DISCONNECT and dial abort with a safe stack close (S2-1); a redial clears CONNECTION LOST; the modem close sends its last bytes |
| D1 | Cross-play list certificate | `staging/xp-d1-list-certificate` | C | `mk/mp.mk`, `tools/net/prepare_crossplay_ca.py` | `XPLISTCA.DER` packaged on crossplay discs, so the public list loads |
| D2 | Cross-play servers listed on Dreamcast | `staging/xp-d2-servers-listed` | D1 | `src/net/crossplay_limits.c` | every v42 server in the public list is joinable on broadband, dedicated ones included; modem rule unchanged |
| D3 | Quick Slay rules | `staging/xp-d3-quick-slay` | D2 | `src/net/opence_content.c` | the exact Quick Slay preset (score 10, respawn 3 s, 5 min) is accepted |
| D4 | Match end report | `staging/xp-d4-match-end-report` | D3 | `src/level.c`, `opence_level_authority.inc`, `opence_level_tick.inc`, `opence_lobby.c/h`, `opence_world.c/h` | host's final scores kept, the normal Carnage Report, A/B leaves; leaving the report is an orderly close |

Placed by need: a file whose change spans topics sits in the earliest topic that needs it.
- `opence_lobby.c`: A (v42, diagnostics), B (modem notice macro), C (bounded close, roster), D4 (postgame), each its own hunks.
- C also carries "a loaded match survives a roster change" (`opence_lobby_probe_current`): it came in the same fork commit as
  the bounded DISCONNECT and shares its test file. Security scan S3-3 is about it.
- D3's code (`opence_content.c` and its tests) applies to `staging` alone; only its tracker rows depend on the stack.
- B's official-server tests assert today's rule on broadband (a dedicated row is refused); D2 flips those lines
  together with `allow_dedicated`. In the fork they were written after D2.
- The post-match exit fix (fork ae4808e3) is split: the menu's lost flag and the modem send-ring drain go with DISCONNECT
  in C; the orderly close after GAME_OVER (`postgame_end`) goes with the report in D4, with the F-XP-POSTGAME-EXIT row.
- The tracker rows travel with their topic. `F-XP-REVIEW-20261109` grows: A has the SH4ZAM, perf and S3-1/2/4 fixes,
  B adds S3-5, C adds S2-1.

## How to review

Review each PR as its own commits only. Older commits in a PR's list belong to the PRs before it.

| PR | Review range | Commits |
|---|---|---|
| A | `4849314d..staging/xp-a-crossplay-support` (#162's tip to A) | 3 (PR #55 leftovers; v42 client and respawn rescue; scan fixes and this guide) |
| B | `staging/xp-a-crossplay-support..staging/xp-b-modem-crossplay` | 1 |
| C | `staging/xp-b-modem-crossplay..staging/xp-c-online-setup` | 1 |
| D1 | `staging/xp-c-online-setup..staging/xp-d1-list-certificate` | 1 |
| D2 | `staging/xp-d1-list-certificate..staging/xp-d2-servers-listed` | 1 |
| D3 | `staging/xp-d2-servers-listed..staging/xp-d3-quick-slay` | 1 |
| D4 | `staging/xp-d3-quick-slay..staging/xp-d4-match-end-report` | 1 |

Merge order: #162, then A, B, C, D1, D2, D3, D4. If #162 lands squashed, A is rebased onto the new `staging` (the stack
moves with it; no content change). Each commit message lists the fork commits it consolidates and its RAM/VRAM numbers.

## Server pairing

- The client speaks network version 42 only, as the paired server does: `lamb2k/opence-dce-server`, branch
  `dce-compact-v42-playerless60`, commit `729a5af1`. The live official servers ran a binary recorded as that commit on
  2026-11-09 (V42_RESUME_20261109.md, "Fresh join evidence").
- `src/net/dce_compact.c/h` is a copy of that server's codec (`port/linux/game/dce_compact.{c,h}` at `729a5af1`); the two
  are identical apart from header comments. That includes the 3-byte unchanged-delta fix of the respawn rescue: the
  server has it as `269a3232` ("dce_unit_decode accepts the 3-byte unchanged delta (head, base, mask); keys still need 4"),
  inside `729a5af1`, the live binary on the official servers. Nothing is pending on either side.
- A host of another version is refused before the lobby (`OPENCE_TRANSPORT_VERSION`, or the host's rejection codes 0/1):
  the join card says **HOST VERSION DIFFERS** and "The host runs another version. Update your disc, or ask the host to."
- The modem notice (B) is a standard OpenCE client build record (`network_distributed.h:167-180`) naming `dce-modem`.
  The paired server slows its stream for it; a stock OpenCE host stores and logs the text.

## Build flags and disc files

| Switch | Default | What it does |
|---|---|---|
| `MP_OPENCE=1 MP_OPENCE_WORLD_PROBE=1 MP_CHUPATHINGY=1` | 0 | the crossplay image (unchanged switches); the series changes only what these builds compile |
| `MP_XP_MODEM_PROFILE=1` (B) | 0 | modem profile; experimental; also sets `DIRECTORY_CONSOLE_SETUP=1` (C) |
| `XP_OFFICIAL_PINS_FILE=<file>` (B) | unset | make argument, environment or `config/config.local` key: the official servers file for `mp-disc` |
| `NET_MODEM_DIAG=1` | 0 | serial diagnostics (DCECOMPACT, DCESTREAM, QAUNIT, QAREJECT); nothing per frame otherwise |

Disc files, crossplay `mp-disc` only (`MP_CHUPATHINGY=1`):
- **`XPPINS.CFG`** (B): 1 to 4 lines `<invite><TAB><name>`; invite 64 lowercase hex (first 32 = the server key's hash),
  name 1 to 15 printable characters; line 1 is the broadband official server, the modem profile pins every line.
  `tools/net/prepare_crossplay_pins.py` checks it with the game's own rules; a bad file stops the build; no file gives one
  warning and a disc with no official server. The repository holds only `config/xppins.example.cfg` placeholders: a
  server key or token change needs a new file and image, no code. Cost: one data sector, 332 B BSS, about 0.5-0.7 KB code.
- **`XPLISTCA.DER`** (D1): the pinned public-list root (ISRG Root X2, 543 B, one sector), supplied through
  `mkdcdisc -f` when the stage lacks it; a staged copy that differs from the pin stops packaging. No code or RAM change.

## Tests

Host suites in Linux (WSL), Python unittest, one process per module, host gcc; the SH4ZAM headers and the directory
dependencies as the build uses them; no `OPENCE_SOURCE`, so pinned-OpenCE tests skip.

Full suite, #162's tip (the base) against D4 (the whole series):

| Tree | Modules | Tests | Skipped | Failing tests |
|---|---|---|---|---|
| base `4849314d` | 756 | 6,869 | 1,444 | 42 |
| D4 tip | 767 | 6,933 | 1,443 | 42 |

The 42 failing tests are the **same tests by name on both trees**, all environment: no baked maps and no `HALO_XISO` (real-data tests), no `OPENCE_SOURCE`, the launcher GUI without a display. The series adds 11 modules and 64 tests and no failure. The fork's own run of its integration branch, with maps baked, had 17 environment failures, also the same set on base and tip.

Per topic (each branch on its own: the modules its files touch; D1-D3 also rerun the lobby, session, close-worker and public-list modules after the exit fix landed in C):

| PR | Modules | Tests | Skipped | Failing |
|---|---|---|---|---|
| A | 82 | 1,355 | 196 | 7, all in the base set above |
| B | 23 | 376 | 31 | 0 |
| C | 19 | 397 | 26 | 1, in the base set (`test_directory_runtime` real-config case) |
| D1 | 6 | 57 | 4 | 0 |
| D2 | 5 | 48 | 3 | 0 |
| D3 | 9 | 69 | 7 | 0 |
| D4 | the full suite above | 6,933 | 1,443 | 42, the base set |

`test_no_local_paths` passes on every branch (run on the git checkout).

SH-4: `make mp-elf` builds with 0 errors on every branch: the broadband crossplay profile on all seven, the modem profile
from B, the default MP profile on A and D4. Warnings are the base's 15 in every build, plus 4 in modem builds from C on, where
console setup is on: `directory_*.c` missing-initializer warnings in files this series does not touch, which come with
`DIRECTORY_CONSOLE_SETUP=1` itself. The series adds no warning (C keeps the ONLINE SETUP date inside its buffer).

## Cost (SH-4 MP ELF, `sh-elf-size`, each branch against the one before)

| PR | Crossplay broadband: text / data / BSS (B) | Modem profile | Default MP build |
|---|---|---|---|
| A | +7,844 / 0 / 0 (`dce_compact.o` +7,820, `opence_distributed.o` +2,444, `opence_world.o` +1,479, `xp_tunnel.o` +639; `menu_net.o`, `level.o`, `menu_draw.o` small) | n/a (no profile yet) | +8 / 0 / 0 |
| B | +736 / 0 / +352 (`XPPINS.CFG` pins) | +704 text over broadband | 0 |
| C | +1,248 / +4 / 0 (`net_kos.o` +796, `menu_net.o` +264) | +13,192 / +8 / -22,816 (console setup turned on) | +1,056 / +4 / +32 |
| D1 | 0 (one 2048 B disc sector) | 0 | 0 |
| D2 | 0 (one const byte) | 0 | 0 |
| D3 | +128 | +116 | 0 |
| D4 | +1,856 (`level.o` +1,368, `opence_world.o` +304, `opence_lobby.o` +192) | about +1,900 (D3 and D4 together +2,016 on the ELF) | 0 |
| **Series** | **+11,812 / +4 / +352** (2,902,480 -> 2,914,292 text) | 2,926,972 / 17,024 / 1,311,732 at D4 | **+1,064 / +4 / +32** |

Heap, crossplay matches only: `opence_world_t` 5,248 -> 14,004 B (+8,756 B, inside `mp_native_t`'s 96 KiB ceiling); the tag
names freed after load give back 65-72 KB. VRAM 0 and AICA 0 throughout. The campaign ELF was not built here; the series' `level.c` changes sit in the native-match code under the crossplay guards, as the fork commits state.


## Scan status (fork scans of 2026-11-09)

Reports, sanitised copies: [SH4ZAM](reviews/XP_SCAN_SH4ZAM_20261109.md), [performance and memory](reviews/XP_SCAN_PERF_20261109.md),
[security](reviews/XP_SCAN_SECURITY_20261109.md). They read the fork's integration branch (a206fe95), which also held
#160-#162; line numbers point there.

### SH4ZAM (2 should-fix, 4 consider)

| Finding | Severity | Status |
|---|---|---|
| `opence_distributed.c` comment calls the fsrra normalise exact | should-fix | Fixed in A: says approximate on SH-4, and why it is safe (m 0.5..1.5, DC-local, never hashed or sent) |
| hand `x*x+y*y+z*z` on received axes (2 places) | should-fix | Fixed in A: one `axis_normalise` helper with `shz_mag_sqr3f`; host results unchanged (12,025 fixture checks); text -48 B |
| one helper, OpenCE's length band and orthogonal up | consider | Partly: one helper (A). Length band and orthogonalisation left: a behaviour change against OpenCE `distributed_axes_make_valid` that needs Parity |
| NaN guards `v - v == 0` folded by `-ffast-math` in `dce_compact.c` encoders | consider | Left: server codec copy; the PR author's server fork changes it first, then the copy follows. Encoders are not called on the DC |
| `floorf` in the encoder | consider | Left: same reason |
| `tools/sh4zam_scan.py` does not scan `src/net` | consider | Left for the maintainer: upstream tool; suggested allowlist reason for `dce_compact.c` is in the report |

### Performance and memory (2 should-fix, 9 consider, 13 fine)

| Finding | Severity | Status |
|---|---|---|
| S1 `discio.c` tail guard can stream past end of file | should-fix | Fixed in **PR #160** (b8c2f765, already pushed): streams only to the last whole sector |
| S2 a native match kept the tag-name table resident | should-fix | Fixed in A: names dropped after the last by-name lookup; **returns 65-72 KB heap** per crossplay map (Blood Gulch 74,028 B, Hang Em High 67,715 B, from the built tag index); boot row owed |
| C1 kind-100 records scan 128 slots twice | consider | Left: estimate 0.1-0.2 ms/frame at broadband rates |
| C2 / security nit-4: encoders compiled into the client | consider | Left: estimate 4-6 KB text; a decode-only switch would go into the server fork's codec first (PR author) |
| C3 `xp_stream_diag` built without `NET_MODEM_DIAG` | consider | Left: estimate 0.5-0.8 KB text |
| C4 modem input and position as two datagrams | consider | Left with B (modem pacing is experimental): batching saves about 0.5 KB/s |
| C5 key requests for an object with no world slot | consider | Left: unlikely with 128 slots in 2-player Slayer |
| C6 `opence_world_t` +8,756 B per native match (5,248 -> 14,004 B, heap) | consider | Left: inside the 96 KB `mp_native_t` ceiling; the probe-only build embeds it in every match |
| C7 DCESTREAM row every 5 s (diag images) | consider | Left: diagnostics only |
| C8 `take_view` stack up to about 4.4 KB | consider | Left: estimate; check with the stack row |
| C9 100 ms timed lock on an A press | consider | Left: menu only |
| F1-F13 | fine | No action (F5, PEER_MS 30 s, is #161's) |

### Security (S1 0, S2 1, S3 8, nit 9)

| Finding | Severity | Status |
|---|---|---|
| S2-1 bounded DISCONNECT freed the KOS stack under live workers | S2 | Fixed in C: the line drops at 8 s, the stack is freed only when every worker has ended; `net_kos.o` +428 B text, +4 B data; a parked close keeps about 116 KB (BBA) / 67 KB (modem) until the slowest worker's timeout |
| S3-1 refused compact records advanced the delta chain | S3 | Fixed in A: the chain is cleared and keys requested |
| S3-2 delta sums could overflow | S3 | Fixed in A: a base past the 24-bit range is refused, so the sum stays inside +-2^23 + 2^15 |
| S3-3 after load, a settings change no longer ends the match | S3 | Left for your ruling: it comes with the roster-change fix in C |
| S3-4 soft drops had no limit | S3 | Fixed in A: 200 dropped host facts in a row end the match as a protocol failure (counter in the world's pad byte, no size change). Left: a hard fail for an owner change of the local player's own biped |
| S3-5 a fake listed row could grey out or misdescribe the official server | S3 | Fixed in B (`crossplay_provider.o` +80 B, modem +64 B). Left: a fake that copies the whole pinned invite; only a signed list or a server check closes that |
| S3-6 runtime content check reduced to the stored hashes | S3 | Left: #162's change (check moved to the image build) |
| S3-7 the old official token is in `staging`'s history | S3 | Server operation: rotate the token and ship it only through `XPPINS.CFG` (B removes it from source) |
| S3-8 dial abort calls KOS modem/PPP from the game thread | S3 | Left for your ruling (C); local action only |
| nit-1 to nit-9 | nit | Left (nit-4 see C2; nit-5 is #161's comment; nit-8 is D2's `allow_dedicated` policy, recorded in F-XP-LIST-DEDICATED) |

Total RAM and code from the fixes: text +428 B (S2-1), -48 B then +188 B (`opence_distributed.o`), +139 B
(`opence_world.o`), +80 B (`crossplay_provider.o`), +96 B (`level.o`); BSS 0, VRAM 0, AICA 0; heap: 65-72 KB returned
per native match.

## PR #55 review: what this series does with it

Fixed here (A unless named):
- **S2-2** `OPENCE_SOURCE` read from the environment or `config/config.local` (`mk/directory.mk`, `tools/build-game.sh`).
- **S2-3** the 899219cc pin stays; a missing object is named with the fetch command (`prepare_directory_*.py`, MULTIPLAYER_BUILD.md).
- **S2-6** a test for the receive drain behind directory datagrams.
- **S2-9** README and CROSSPLAY_LICENCES.md say plainly that a normal build puts no licence texts on the disc (the generator stays open, #72).
- **S3-1** the unindexed crossplay notes get INDEX rows. **S3-5** pinned-OpenCE tests read `config/config.local` and skip when the pin is missing.
- **S3-15** with late join off, only the nonce claims a held seat. **S3-31** `xp_tunnel.o` / `xp_route_kos.o` wait for `monocypher.h`.
- **nit-1** MP_MEMORY.md says what it does not hold. **nit-2 / nit-23** `mk/chupathingy.mk` removed. **nit-21** patch comment.
  **nit-22** the KCP edits are named. **nit-24** the native lobby harness skips on Windows.
- **Decision "official invite compiled into the disc"** (B): it leaves the source for `XPPINS.CFG`.

In the open PRs, not here: S3-8, S3-9, S3-11, nit-3 (#160); S3-7, S3-12, S3-17 (further: the soft host-fact model), S3-30, S3-32 (#162; A refines S3-30, see SH4ZAM above).
Already in `staging` (its own fixes): S1-1, S2-1 (KCP window 32), S2-4, S2-5, S2-6 (the fix), S2-11, S3-2, S3-3, S3-4,
S3-13, S3-16, S3-18, S3-19, S3-20, S3-21, S3-22, nit-4.
Out of this repository by your ruling (browser tool, kit): S2-7, S2-8, S2-10, S3-23 to S3-26.
Kept as the review left them: S3-6, S3-10, S3-14, S3-27 to S3-29, S3-33, nit-5 to nit-20. Decision 5 (memory gate on
crossplay-on images) still stands: no LOADRAM row exists for these builds yet.

## Not included, and why

- **Browser test tool, net-relay server kit, deployment config:** your PR #55 ruling keeps them out of this repository.
- **Any real server invite or hostname:** official servers come only from the disc file; the repo has placeholders.
- **The fork's version stamps and progress rows** (`src/version.h`, BUILDS rows, CAMPAIGN_PERCENT / MP_PERCENT): you keep your own.
- **The fork's integration ledger** and its check tool.
- **Modem pacing** (server-side stream rate for a modem) stays experimental: B ships the client half behind a default-off switch.
- **PR #160 and #161:** their content stays in those PRs; this series neither needs nor repeats it.

## Boot and hardware status

Owner tests, 2026-11-09. Disc: modem crossplay image from fork commit 1136aec4 (official servers from `XPPINS.CFG`, list
certificate, Quick Slay, RENEW fix). It predates the four review-fix commits (S2-1 safe close; SH4ZAM normalise; tag names
freed; S3-1/2/4/5), so those are **not** hardware-tested. Real Dreamcast on a real modem line, plus a broadband Flycast
opponent (Ethernet build of the same commit).

| # | Test | Result | Topics |
|---|---|---|---|
| 1 | PC CROSSPLAY JOIN on the modem console lists all three official servers from the disc file (TEST 1 with its rotated key) | PASS | B, D1 |
| 2 | Modem console joins TEST 2 (Quick Slay preset) | PASS | B, D3 |
| 3 | Flycast broadband joins TEST 2 directly | PASS | A, D2, D3 |
| 4 | Full Quick Slay match: server log "game: started: short_slayer on hangemhigh, 2 players", modem stream batching applied for the console ("streams batch every 100 ms"), "game: ended (time) after 299 s", Carnage Report on both, final scores identical on both | PASS | A, D4 |
| 5 | Leaving the Carnage Report with A/B: the console menu showed CONNECTION LOST, and the server logged the console as "lost the connection" 20 s after it left, not a clean close | **Fixed** in D4 (orderly close after GAME_OVER, `opence_lobby.c`) and C (a redial clears CONNECTION LOST, `menu_net.c`; the modem close drains its send ring so the BYE leaves, `net_kos.c`), tracker F-XP-POSTGAME-EXIT; **hardware re-test pending (next modem disc)** | D4, C |

Not yet tried on hardware: DISCONNECT mid-match, ONLINE SETUP and RENEW NOW, the review-fix commits and the item 5 fix.
Memory rows still owed at the next boot: TAGNAMES, HEAP after load (>= 2 MiB), LOADRAM, VRAM LEDGER (>= 448 KiB), UPFAIL 0.

## Open items

- Hardware re-test of item 5 (A/B after the report: the server logs the console as left, no CONNECTION LOST).
- Your rulings: S3-3 (settings change after load), S3-8 (dial abort thread), nit-8 (dedicated servers joinable).
- Token rotation for the old official invite (S3-7).
- Perf considers C1-C9 and SH4ZAM considers, above.
- Hardware runs of DISCONNECT, ONLINE SETUP / RENEW NOW and the review fixes, with their memory rows.
