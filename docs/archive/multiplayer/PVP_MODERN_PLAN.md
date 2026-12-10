# DC baseline multiplayer and OpenCE crossplay spike

### Native input packet clock correction (2026-11-04)

Input body keeps the completed simulation time T; outer distributed header now
uses T+1. Pinned OpenCE `source/game/game_time.c:510-517` runs game_tick,
increments clocks, then sends. `source/game/player_queues_new.c:709-715,1194`
retains the original action tick; `port/linux/game/network_distributed.c:2785,2795`
sends it under the current clock (`:1013,1133`). Previous helper used T for both.
Body INT32_MAX is rejected without mutation, so the final valid body is
INT32_MAX-1 and header INT32_MAX. Packet20's 0x3fffffff correction bound is not
an ordinary input-tick limit.

Strict, fast-math and sanitizer runs each pass62 control assertions; pinned
native control-bit oracle and two privacy checks pass. State remains132B; SH4 text1252B, down4B; static stack frames unchanged.
Current linked RAM/VRAM/AICA delta0B because this helper remains unlinked.
This fixes wire parity, with no live crossplay, new image or version credit.

Full caller still must separate player input/history from unit life. Native
local input capture continues through death/respawn; its global reset is for
new game/load (`player_queues_new.c:973-985`). Current helper's life reset and
scheduler's living-unit gate are unfinished prerequisites, not accepted native
runtime behavior. Unit motion, weapons, prediction and hit bindings need their
own generation resets. Parity and Scholar retain campaign55/MP15.


Owner: contributor lead. Started 2026-11-03. Branch: `feature/pvp-modern`.
User authorized this branch, this plan commit, pushing the branch to origin,
and iterative spikes. This is not approval to merge main or publish an image.

## Current delivery direction (2026-11-04)

### Separate track: VMU multiplayer leaderboard (2026-11-04)

User requested a readable live kills/deaths and K/D leaderboard on the VMU,
matching the game's current VMU art direction. Track F-PVP-VMU-LEADERBOARD is
independent of the playable network demo gates; it does not delay that demo.
Owner: contributor lead, with Cortana/Gouache layout review before UI wiring.

- Reuse the existing 48 x 32 monochrome LCD, 3x5 font, one-pixel margins and
  LOADOUT inverse-bar selection treatment (`src/vmu_loadout.h`, `vmu_font.h`,
  `docs/archive/ui/VMU_LOADOUT.md`). Prepare native-size layout previews first.
- Show rank, recognizable player callsign, kills, deaths and K/D for the current
  match. Start with both human players; define paging for larger rosters without
  shrinking the font. Keep the local player identifiable. If all columns do not
  fit legibly, use clearly labeled K/D-count and ratio pages with stable rows.
- Mirror the match's authoritative leaderboard order and totals; K/D is an
  additional statistic, not a change to Slayer scoring. Define zero-death display
  explicitly (for example a dash), deterministic tie ordering, long-name handling
  and numeric overflow before implementation. Do not invent scores while joining.
- Feed the same display model from verified DCE match state and, once integrated,
  native OpenCE statistics. Clear stale results on leave/rejoin; retain final
  results through the match report and reset on rematch. This is a live display;
  persistent VMU score-file storage is outside this initial track.
- Add an optional screen through existing VMU SCREENS settings. Preserve existing
  default screens, hotplug/no-VMU behavior and campaign screens. Reuse the existing
  192-byte LCD buffer; target zero heap/VRAM/AICA allocation. Measure additional
  state/stack/text before landing. Refresh changed data at most four times per
  second, following LOADOUT's cadence, without adding gameplay/network work.

Acceptance: readable 1:1 LCD previews and Flycast VMU display; paired match
scores agree through kills, deaths, respawns, ties, match end, rematch and rejoin;
zero/large values and long callsigns remain legible. Physical VMU readability
and Maple update cost require hardware evidence separately. Update GAME_GUIDE
and CONTROLS with the implemented option. Status OPEN: plan only, no code or
runtime acceptance, no campaign/MP percent increase.

The user explicitly authorized building on the secondary drive and using
Flycast to produce private online-multiplayer demo images immediately. This
lifts the earlier competing-WSL-build hold for Halo. Keep resource use bounded;
do not restart or reconfigure the other build. All recurring automations stay
stopped. This authorizes private demo work, not a public release or main merge.

The user then required cross-platform delivery in tandem for their boss.
DCE-to-DCE and DCE-to-native-OpenCE are now parallel delivery tracks; the older
instruction to postpone the OpenCE playable demonstration behind the baseline
is superseded. Crossplay stays explicit and opt-in, with no retail PC/MCC claim.
Two local Flycast instances establish local-network evidence only. Internet
acceptance requires a peer on a separate internet connection and paired
join/play/reconnect evidence. DreamPi remains a separate hardware gate.

Latest private image `halo-dce-v0.55-b7-mp0.15-PARITYTEST.cdi` is built from
clean `05cfbdf4`: 86,458,665 B, SHA-256
`df892d57fc71fd8b6030dab567dd54bec5aec0b80a11bfbaa6860974b79fe28e`.
Input verification passes. All 65 staged files read back exactly from the
CDI; its 2,371,956 B unscrambled boot program equals the sealed ELF load image.
Blood Gulch only, partial Disc 3 marker, RELS, native admission enabled,
CROSSPLAY default OFF. The native world/control/combat bridge is not in this
image. Story-art source-picture warning retained. No gameplay acceptance.

The isolated b7 Flycast HLE/OpenGL boot now reaches the actual main menu and
multiplayer setup page, displaying MP0.15 b7, Blood Gulch, Host and Join.
An earlier long replay failed before confirming multiplayer entry; short
captures exposed missed/repeated menu navigation, and the corrected replay
reaches the intended page. These establish boot/UI evidence only. No paired
movement, combat, load-memory budget, WAN or native PC crossplay acceptance
is claimed. Exact hashes, failed attempts and captures remain in the private
execution record; no SD copy or public release.

### Native host clock prerequisite (2026-11-04)

The unlinked packet20 decoder and client clock gate preserve the pinned native
wire layout and require a valid first host time before releasing the clock.
They request only forward corrections and do not manufacture simulation ticks.
The caller must connect this after real loading and invalidate prediction/input
history on a correction. No actual gameplay or host connection is implied.

Two focused tests pass without skips; strict, fast and sanitizer runs each pass
250,435 assertions. An independent pinned-source codec and handler oracle covers
129 packet counts and 392 clock cases. Its host build adapts native integer
widths because 32-bit libraries are unavailable; it is not a native runtime
test. SH-4 text is 436 B, caller state 8 B and decode stack 20 B; data/BSS,
heap, VRAM and AICA allocations are 0 B. Formal Haiku review remains open.

### Native tick observation seam (2026-11-04)

An optional native-build observer now brackets each actual DCE simulation loop
iteration, reporting the pre- and post-increment tick. Guest presentation ticks
are labeled separately; they cannot stand in for player movement or weapon
simulation. The observer has no binding yet. OpenCE captures actions at the
pre-increment tick, so the eventual adapter must preserve that value and finish
the action only after the real simulation step. DCE currently performs movement
and weapons outside this loop; resolving that ownership remains necessary.

Two focused tests pass with 2,267 assertions across mode configurations;
offline, hitscan and privacy checks pass, with three optional offline asset
checks skipped. Campaign and default DCE allocated object sections are
byte-identical. Native SH-4 text grows 116 B, guest stack 24 B, with zero new
state, heap, VRAM or AICA allocation. This is source/test evidence; no control,
combat, image or gameplay acceptance. Formal Haiku review remains unavailable.

### Admission worker scheduling (2026-11-04)

The b7 HOST screen reaches data verification. Its boot phase completed 99
callbacks in 10.245 seconds; this confirms progress but does not isolate every
source of delay. The previous worker voluntarily slept after every callback.
The DC worker now checks cancellation on every callback and sleeps after each
32 callbacks, matching the existing native worker's scheduling. At most 64 KiB
of CRC chunks lie between voluntary sleeps; disc I/O can still block. File
identity, CRC checks, single-worker ownership and join-before-reuse are retained.

Production-worker fixtures verify checksums, exact sleep positions, cancellation
before and during a sleep, job exclusion and reaping. The focused suite ran 23
tests: 22 passed, one Windows-only test skipped on Linux; a POSIX worker harness
covered production lifecycle. SH-4 compilation passed in four configurations:
ordinary quiet text +106 B, quiet worker stack +4 B, data/BSS unchanged; no new
VRAM or AICA allocation. Runtime startup time, menu responsiveness, DreamPi and
paired gameplay still require measurement on the next image. Formal Haiku review
is unavailable; lead review is supplemental.

### Native world and loader probe (2026-11-04)

The separate `MP_OPENCE_WORLD_PROBE=1` option (default 0; requires MP_OPENCE)
now connects the verified native ticket to the existing Blood Gulch loader,
real object constructors, host pose/vitality presentation and teardown.
It explicitly displays that gameplay is incomplete. Ordinary native admission
retains the zero gameplay-capability mask and cannot launch this probe.
CLIENT_LOADED follows actual loader completion; object synchronization follows
successful full-ID construction. Unsupported vehicles, missing resident models,
stale tickets and exhausted pools fail explicitly. Other host streams remain
marked unapplied; no movement, combat or match-flow completion is implied.

The world uses 5,228 B, its wrapper 5,244 B, inside the existing 17,416 B match
union. The retained lobby uses 6,848 B of the existing 8,960 B icon loan.
Existing placement slots are reused; new allocation/VRAM/AICA buffers are 0 B.
World wrapper + controls132 B + hits5876 B leaves 6,164 B of the match union
before future clock/inventory storage. Probe-specific SH-4 object text totals
17,523 B above probe0; final linked growth and live heap/VRAM/audio/stack budgets
remain unmeasured. Campaign preprocessed output is byte-identical to the base;
ordinary MP level text grows 152 B from the dispatcher signature, data/BSS 0 B.

Final corrected checks run 12 tests: nine pass, three missing-a10-bake skips.
World180 and probe-lifecycle176 assertions pass in each strict/fast/sanitizer
mode. Earlier harness-import failure and corrected receipts are retained.
All touched SH-4 objects compile. A real native on-foot host emits 26 creates,
including 20 equipment; all 24 weapon/equipment instances map to converted
items. That census used synthetic clients/readiness and is protocol/content
evidence only. No DCE map runtime acceptance has been established.

Source contract: `network_client_manager.c:1631-1681,1710-1790` requires the
real load, then first host clock; `player_queues_new.c:630-735` captures actions
at actual simulation ticks; `game_time.c:506-518` advances time afterward.
Next: decode packet20 and retain its initial clock hold, wire actual per-tick
controls/prediction, apply inventory/combat/rules/lifecycle streams, then prove
movement and damage on both actual clients. Lead supplemental review passed;
formal Haiku review and all paired gameplay gates remain open.

### Native transport and content checkpoint (2026-11-04)

The bounded C socket adapter exchanged actual admission and four settings
records with pinned native OpenCE, reaching revision 2 / Slayer. This used a
byte-preserving local Windows/WSL relay after direct virtual-link discovery
timed out. It proves native protocol interoperability, not direct Dreamcast,
playable crossplay or WAN acceptance. Final source hashes match the receipt;
the host exited cleanly. No precache or loaded acknowledgement was fabricated.
Four transport tests pass; strict, fast-math and sanitizer runs each pass
3,383 assertions. SH-4 adapter448B, external session5016B, optional UDP1201B;
standalone text3660B, data/BSS0B. KOS TCP buffers peak at131070B before
shrinking to6144B; UDP queue and queued-close lifetime remain resource gates.

Nine content checks pass without skips, including actual private Blood Gulch:
1806 full salted tag identities,35 damage definitions,15 projectile mappings.
The22440B private sidecar requires DPM inclusion, independent build provenance
for source identity, and runtime hashes of actual staged tag/weapon files.
The original map stays off disc. Ticket64B, view20B, scratch128B;
standalone SH-4 text2963B/data+BSS0B, module stack276B plus external calls.
Both modules remain unlinked here, native capabilities zero. Next: real menu
admission/shared content worker, then host-owned objects, controls and actual
collision reports. Shared movement/combat/death/score/respawn and live fit
remain unproven. Formal Haiku review remains unavailable; lead review is
supplemental and does not replace it.

The longer b6 HOST capture ended after 480 replay seconds, about 412 seconds
after choosing HOST, still checking. No admission or completed map load is
proven. Verification invokes 23,999 voluntary sleeps over 48,865,862 CRC bytes;
KOS scheduling can stretch these, but that is not a proven cause. The next
image adds bounded worker progress diagnostics instead of repeating unchanged
waiting. The retry instruction during CHECKING is a separate confirmed menu
defect; missing IP is expected until verification opens the network.

### Actual hitscan authority seam (2026-11-04)

The real body and vehicle-hull collision paths now expose a synchronous MP
callback before local damage. Unbound/offline/DCE behavior remains unchanged.
Native reported and dropped outcomes both suppress local harm, knockback,
credit and AI retaliation, preserving impact presentation and overpenetration.
This follows pinned OpenCE network_damage.c:748-805: queue pressure never
restores client authority. The callback retains actual local identities and
collision vectors; absent native node/region/material indices stay unknown.
The future adapter must resolve full native identities and observed host time.

Three focused checks pass without skips across strict, fast-math and sanitizer
runs. MP-off preprocessing is byte-identical; standalone MP text grows 428 B,
data/BSS/VRAM/AICA do not grow. Observation 60 B on SH-4, helper stack 64 B under
the unchanged 368 B caller, plus future callback/library frames. No native
backend binds this hook yet; moving projectiles, explosions, melee, hit queue
and shared gameplay remain open. No capability or acceptance credit is added.

### Actual native hit-report adapter (2026-11-04)

The unlinked `opence_hit` adapter now translates actual borrowed hitscan
observations using verified OCCT impact definitions, accepted native player
life, full constructed-object identities and observed host time. It never
restores local damage authority when a native report is refused. The caller
must still bind the real world resolver, collision hook and reliable transport.

Its 48-report queue covers 15 shotgun pellets through three bodies. Native
OpenCE permits 256 reports per tick; the smaller queue also retains unsent
reports across actual ticks to fit the Dreamcast match arena. This is an
explicit RAM departure: overflow drops the newest report, and sustained fire
on a slow link remains unqualified. A 350 B retained transport buffer accepts
three reports at a time. Peek/commit prevents loss on backpressure and prevents
resending accepted reports. Stale targets retire individually; new lives,
connections and content invalidate pending reports. Collision host timestamps
remain unchanged when a later completed client tick flushes the queue.

Source basis: pinned `items/projectiles.c:1560-1575`,
`objects/damage.c:505-520,1426-1468`, and
`port/linux/game/network_damage.c:748-805,2247-2253,2442-2468,2873-2901`.
The native distributed hit handler receives entries/count without the wrapper
tick (`network_distributed.c:5124-5125`). Four focused checks pass without skips;
strict, fast-math and sanitizer runs each pass 1,039 assertions. The extracted
native constructor/wire oracle matches the complete 108 B report exactly.

SH-4 state is 5,876 B in caller-owned match storage, standalone text 3,517 B,
data/BSS/VRAM/AICA allocation 0 B. A 28 B receipt and caller output buffer are
temporary. Known collision caller/seam/adapter frames total at least 696 B
before the future binding/resolver/library chain. Live stack, slow-link fit,
weapon timing, host damage, death/score/respawn and shared combat remain open.
Lead supplemental review passed; formal Haiku review remains unavailable.
Campaign 55 percent / MP 15 percent stay unchanged; no new image or gameplay
acceptance is credited to this source checkpoint.

### Staging and real content worker (2026-11-04)

The native staging command now creates the private sidecar and an independent
source-identity record before generating DPM. The actual original map stays
outside the disc. The production C reader verifies every staged record, hashes
actual converted tag/weapon files, and validates the native mappings. A fresh
private Blood Gulch stage passes this reader under sanitizers: 55 records,
1,806 tags and 27,163 cancellation checkpoints. This is local file evidence.

Native verification reuses the existing worker's 40 B static state and 16 KiB
stack; its 56 B result belongs to the caller. Wrong-kind polls cannot reap the
other mode's job, and new work waits for cancellation and join. Ordinary quiet
DCE worker text remains 2,271 B. The new native I/O/SHA object is 4,358 B text,
zero data/BSS; known worker/verifier stack sum is 5,356 B plus external calls.
Twenty focused checks pass with one legacy Windows-only skip; the new actual
POSIX-thread lifecycle fixture verifies eight joins. Diagnostic and privacy
checks also pass. No native precache, loaded or gameplay acceptance is set.

PARITYTEST worker diagnostics now include queue/start, boot-to-map transition,
completion/cancel and at most eight progress rows at 5, 10, 20, 40, 80, 160,
320 and 640 seconds. Baseline sleep scheduling remains unchanged until the
next runtime trace identifies the long-check behavior. Physical I/O
responsiveness remains unverified.

### Native menu and connection checkpoint (2026-11-04)

Explicit `MP_OPENCE=1` now links native session, transport, content verification
and the admission controller. The default build remains OFF; CROSSPLAY on
JOIN also starts OFF. The same image retains ordinary DCE mode. Native mode
verifies actual provisioned files, opens the existing BBA/PPP link, joins the
native host and registers the player after authoritative settings. It shows
the actual roster and pending-gameplay status. No precache, CLIENT_LOADED,
object readiness or launch is synthesized; game capabilities remain zero.

The controller loans 8,960 B of existing difficulty-icon storage. Its measured
SH-4 context is 6,764 B; generation and pointer control use 8 B against the
discarded 12 B file header, giving a net 4 B state reduction. Existing DCE
lobby and menu sizes are unchanged. Exact pixels are restored only after the
worker joins and sockets/link close. Native text adds 18,157 B before the
separate worker/linker delta; socket peaks and after-load heap remain gates.
New VRAM/AICA allocations: zero. No full-image memory-fit claim is made.

Actual menu/controller lifecycle passes strict, fast-math and sanitizers with
112 assertions each. Exact icon restoration, default DCE mode, native renderer,
all nine make guards and session/transport checks pass. Thirteen standalone
SH-4 objects compile with warnings as errors. Lead supplemental review found
no further issue; formal Haiku review remains unavailable. Campaign55/MP15
stay unchanged. Next build is image7, not a version bump. Boot diagnostics,
native world objects/loading, controls, hit reports and paired gameplay remain
open; these are required alongside the DCE baseline demo.

### Native control handoff (2026-11-04)

The native control adapter accepts only an actually bound, alive on-foot local
player inbox. It maps DCE actions to pinned native controller flags, normalizes
diagonal throttle with SH4ZAM, and records each actual completed client tick.
It retains four real button-history ticks and emits one 60 B UDP frame for the
latest completed tick. Duplicate, missing or backward ticks are refused; no
host timestamp substitutes for a completed client tick. Death, identity changes,
pause and disconnect discard pending actions. Native desired inventory selectors
and pickup-hold completion remain explicit caller facts, not guessed timers.

Two focused tests pass; strict, fast-math and sanitizer runs each pass 54 checks.
The independent pinned native enum oracle verifies the control bits. SH-4 state
is 132 B, standalone text1,256 B/data+BSS0B; local maximum stack84 B, plus codec
or library callees. The state is reserved inside the existing match nav union;
the adapter is not linked until the actual world owner wires it. No new global,
heap, VRAM or AICA storage; prediction, weapon timing, hit acceptance and live
shared movement remain open. Formal Haiku review unavailable. No playable or
version credit is added by this source checkpoint.

### Image7 qualification and HUD repair (2026-11-04)

The clean `f3dda4b8` MP build links with native admission and bounded content
worker diagnostics. Its private stage verifies 65 files / 72,018,470 B, with
55 DPM records / 46,526,874 payload B. The original map is not staged.
This is build/file evidence; no paired gameplay acceptance yet.

The ten-shard suite exposed stale fixture assumptions and one real runtime
fault: HUD flash phase zero called the raw reciprocal-square-root helper,
producing NaN before pixel conversion. The existing safe SH4ZAM square root
restores the pinned OpenCE `interface/hud_draw.c:get_flash_color` boundary.
Strict/fast/sanitizer tests check 18 exact boundaries each, and the actual
a10-tag regression passes. SH-4 text grows 8 B; data/BSS, stack, heap, VRAM
and AICA deltas are zero. No timing or gameplay acceptance is inferred.

Fixture corrections retain their assertions while naming missing whole-graph,
complete-campaign and inventory prerequisites, isolating missing-input tests
from environment configuration, and linking the host math library. Current
menu rows and icon-release cache invalidation are tested explicitly. Actual
Halo 2 map supplements close the earlier character-data skips: all 96 distinct
character checks pass, including 40 Cortana checks with the real fixed cache.
Voice export validation uses exact aligned index totals for both forms; a
disc-dependent 70 KB census cap is removed. The actual runtime AICA budget,
margin and full/trimmed/silent fallback are unchanged and remain tested.

Original failures stay in the private receipts. Committed-candidate rerun:
208 checks, 179 pass, 29 unavailable-corpus skips, zero failures/errors.
The relink changes only HUD and version objects; 119 others are byte-identical.
Linked text2,350,164/data16,840/BSS1,752,840 B. Final stage, CDI and ELF load
bytes verify exactly. Campaign55/MP15 stay unchanged; next image number8.
Formal Haiku review is unavailable;
lead supplemental review does not replace it. Native world/control/combat and
both paired runtime delivery gates remain open.

Current source checkpoint follows `839ef968`. The MP SH-4 ELF at `890f3947`
compiled and linked successfully. Blood Gulch conversion reached MP animation
metadata, where it exposed two real blockers: first-person throw key 0 was
incorrectly treated as a unit release key, and pistol/missile classes share a
rifle-named unit throw clip. The bake now preserves source class slot 20 in
existing DCN2 spare bytes; runtime resolves that exact target. The real Blood
Gulch production preflight passes all eight starting weapon definitions, and
21 focused checks pass without skips. Campaign conversion and MP-off runtime
preprocessing remain identical. Persistent RAM/VRAM/AICA growth: 0 B; cyborg
package stays 778,168 B / 195 clips, with nine existing metadata bytes changed.
All nine first-person graph packages remain byte-identical. Fresh MP compilation
and the complete remaining Blood Gulch bake passed at `15fd2b4b`. The new ELF
has 2,330,116 B text, 16,840 B data and 1,752,840 B BSS: text grew 432 B from the
earlier candidate; data/BSS did not grow. These are build sizes, not live heap
or frame-time evidence. The final identity stamp and disc verification passed
for b6 as recorded above.

Disc preflight exposed a verifier portability bug: preferred-model metadata
written on POSIX used forward slashes, while the verifier accepted only the
Windows spelling. Both metadata and the actual H2 Cortana package were already
correct. The exact relative path check now accepts either separator without
accepting another package, absolute paths or traversal; skin and texture
signatures remain mandatory. The initial missing-asset diagnosis was incorrect.
Full Cortana regeneration with the existing Windows encoder is byte-identical
to the tracked package. The WSL encoder produced different PNG compression
with identical pixels; those failed reproduction logs remain preserved.

The shared menu/gallery bake has completed (89 gallery entries, 23.30 MB per
disc). The 584-module suite ran in ten shards; nine executed and exposed stale
fixtures, missing asset prerequisites and strict GCC portability issues. Their
focused fixes are checked in without claiming a green full-suite result.
Shard 9 initially could not collect because Qt was absent. Private Qt/OpenGL
and a virtual display exposed a synthetic-fixture bug: FakeCatalog UI tests
painted a real GL viewport without GPU assets. Those fixtures now retain the
real CPU controls and signals while suppressing GL allocation/painting. The
actual renderer and real-asset tests are unchanged. The full UI module plus
standalone privacy regressions pass 195 checks with four missing-a10 skips;
a final real-widget hotkey check also passes. Without Qt, 193 checks collect:
two pure format checks pass and 191 GUI checks explicitly skip. Separate
renderer tests pass 35 synthetic/math/navigation checks; five real-a10 classes
remain skipped. A real Mesa 4.5 GL context was created, but this is not rendered
game acceptance. The library privacy check now matches a username as a path
component instead of rejecting ordinary prose such as square roots. Original
failed/crashed logs remain in the private evidence record. The launcher discovery fixture
now uses the platform-native Flycast executable name; seven focused checks
pass on Windows and POSIX without production changes. Partial campaign assets explicitly
skip unavailable data checks; they do not establish campaign acceptance. The
32-bit OpenCE gameplay oracle still lacks a compatible libc on this host.
Small runtime fixes initialize a roster card, bound callsign copying, preserve
zero-vector math, and bound diagnostic formatting without larger buffers.
Persistent RAM/VRAM/AICA growth for those repairs: 0 B. Linked text/stack and
live load-memory budgets remain unmeasured. Formal Haiku review is unavailable;
lead source review and focused checks do not replace that gate.

Native OpenCE crossplay has advanced beyond discovery. The unchanged pinned
build-337/network-41 host accepted a machine and synthetic player, sent the
complete 13,136-byte settings record, countdown and BEGIN_GAME. The invalid
join token was rejected with reason 2. `tools/net/opence_session.py` is a
bounded loopback-only experiment; its synthetic readiness is explicitly
labelled and it never sends CLIENT_LOADED. Source basis: pinned
`source/networking/network_messages.c`, `network_connection.c`,
`network_client_manager.c` and `network_client_message_handler.c` at `899219cc`.
Thirty-nine native probe/oracle/fixture checks passed without skips. The final
start exchange sent 721 B and received 43,188 B in 1,500 ms; these are handshake
measurements, not gameplay bandwidth or latency. Host-tool game RAM/VRAM/AICA
cost: 0 B. No DCE map load, movement, damage or playable crossplay is proven.

Next steps proceed in tandem: finish the corrected private Blood Gulch disc
and paired Flycast baseline; bring the proven session contract into a bounded
opt-in C adapter, then attach actual map loading and distributed simulation.
Do not send a fake loaded/readiness acknowledgement from the runtime. Both
tracks remain open until two real clients show shared movement and combat.
Exact local paths, active sessions, hashes and logs remain in the private demo
execution record. Never duplicate a running job after recovery.

### Native C session core checkpoint (2026-11-04, after 0a8789b5)

`src/net/opence_session.c/h` now implements bounded native v41 framing,
admission, streamed settings and explicit content/precache/load events. It is
not linked into either game image and does not open sockets or enable the
CROSSPLAY menu. It consumes one frame per feed, retains at most two players,
and never labels opaque native gameplay packets as DCE authoritative state.
The caller must verify real map/rules/assets before readiness; CLIENT_LOADED
requires a real successful load. Byte-identical settings repeats preserve
readiness, while partial records block it and changed records revoke it.
Queued stale writes require transport closure/re-admission.

Six focused native/privacy tests pass with no skips; strict and fast-math runs
each execute 1,517 C assertions. ASan/UBSan pass. Request bytes match the
live-tested Python session encoder. SH-4 GCC compiles the standalone object:
4,128 B text, 0 B data/BSS; state is 5,016 B and compact settings 364 B on native
and SH-4 targets. Current linked-image RAM/VRAM/AICA impact is 0 B because the
core is unused. Future integration needs that state, a 350 B request buffer,
socket/transport state and a proven lobby-to-match lifetime. The navigation
union does not yet establish an offset because match storage is absent in the
lobby. Static feed stack is 48 B, excluding callees; no live memory acceptance.

Source basis and remaining path: native `network_client_manager.c` real load,
`network_game_globals.c` reliable TCP/unreliable UDP, then
`port/linux/game/network_objects.c` client_ready/object synchronization and
`network_distributed.c` native object/unit/input state. Actual salted object
and source-tag mappings, player slots, hit reporting and per-stream validity
must be translated before shared movement/combat can pass. A Python admission
probe or an unlinked C core is not playable cross-platform delivery. Formal
Haiku review remains unavailable; coordinating source review is supplemental.

### Native host streams and player inbox (2026-11-04, after 3821f3cd)

The distributed codec now also decodes native inventory, statistics, object
state, standard Slayer rules, relayed actions, damage events, pings, pickup
notices, host text and mandatory aim/shield policies. Typed records preserve
native IDs, clocks and absent fields. Rule decoding requires confirmed standard
Slayer settings; shape alone does not establish the mode. Policy decoding does
not apply the policy. Unknown kinds still fail explicitly. No runtime linkage
or crossplay menu option has been added.

The pinned-source oracle now supplies 136 records and an 18-message mixed
batch. Strict, fast-math and sanitizer runs each pass 17,608 oracle checks;
standalone fixtures pass 12,005 checks. Standalone SH-4 text is 8,964 B,
data/BSS 0 B; largest individual static frame 204 B, measured notice call
chain 208 B before caller/library costs. These are standalone costs, not a
linked-image or live-memory measurement.

`src/net/opence_player_state.c/h` adds a two-human inbox. Each live update
requires an actual content-verified object binding, including full native ID
and local generation. Pose, vitality and prediction retain separate validity
and timestamps. Death packets create pending observations only; this core
never kills a player, awards a score or invents a missing timer. New lives
clear old history. Same-tick chunks for different players remain valid.

Lead-approved receive hardening: the native sender freezes one state per
player/tick, but its receiver accepts conflicting equal-tick arrivals. The
inbox accepts exact semantic duplicates and refuses contradictory repeats,
preventing a reordered packet from cancelling pending death. This narrow
correctness adaptation is tracked as DEPARTURE in FEATURE_GAPS. Source:
`port/linux/game/network_distributed.c:2608-2740,3279-3324,3843-3850,3984-4019`
at pinned `899219cc`. Newer corrections still require a real live binding.

Inbox strict, fast-math and sanitizer runs each pass 223 assertions. The
caller-owned state is 240 B; standalone SH-4 text 2,120 B, data/BSS 0 B;
largest static frame 476 B excludes callees. Current game RAM/VRAM/AICA
growth is 0 B because both components remain unlinked. Formal Haiku review
and real transport/content/load/object/control/hit integration remain open.

Private source-content checks also match all 1,806 converted tag-index rows
to the native map's classes and paths. This establishes a source tag mapping,
not live object creation, collision parity or a playable session. The next
crossplay milestone is an actual DCE load and native object synchronization;
movement and two-way combat must then pass in the real clients.

### Earlier distributed subset (2026-11-04, after 15fd2b4b)

`src/net/opence_distributed.c/h` adds bounded native TCP/UDP framing, batch
validation, object create/delete and variable unit-state decoding, plus real
52-byte input and 108-byte hit-report encoders. Full salted object/tag IDs,
host ticks and field-presence flags survive translation. No timers, readiness,
collision results or DCE v3 snapshots are fabricated. The codec remains
unlinked. Native inventory, statistics, rules, actions, damage events and
object-state kinds are still unsupported: a batch containing one is rejected,
so this subset cannot yet drive a real session.

Five focused codec tests pass, including strict/fast-math and ASan/UBSan.
The independent pinned-source oracle supplies 102 records from native structs
and the unchanged unit encoder; each mode passes 15,429 checks. Standalone
SH-4 text is 4,268 B, data/BSS 0 B; unit scratch 64 B, object scratch 132 B,
largest compiler-reported function stack frame 204 B. Current linked-image
RAM/VRAM/AICA change is 0 B. Future transport/table/asset costs remain open.
Lead source review is supplemental; formal Haiku review is unavailable.

Private source verification also proves that the native host's Blood Gulch
map is byte-identical to the map in the current DCE source archive. This does
not prove converted object mappings, load success or collision parity. Next:
typed native player/life state, remaining host streams, real loader and control
integration, then paired native OpenCE/Flycast movement and two-way combat.

## Latest direction (2026-11-03, after a49b8d86)

The user explicitly requested the sensible changes from the newer upstream
multiplayer branch, with our crossplay work layered on top and a demonstrable
Flycast session. This supersedes deferring the upstream integration and treating
crossplay as an optional stopping point: keep the persistent goal active through
a real DCE-in-Flycast / native OpenCE playable demonstration, in addition to the
DC baseline and required DreamPi qualification. Retail PC/MCC support is still
not established or promised. Transport tests do not close this requirement.

Immediate order: checkpoint admission work, merge/reconcile upstream
`feature/multiplayer`, keep one active menu/session owner, carry forward codec
fixes and modem policy, then wire match start and gameplay. Reconcile upstream's
v2 default with an explicit v1 compatibility path; do not silently claim v2 is
v1-compatible. Crossplay remains an explicit default-OFF mode, never an accidental
change to the DC connection. Existing CPU/resource, review and runtime gates hold.

Historical execution order below is superseded by the 2026-11-04 tandem
delivery direction above. Crossplay remains separate and opt-in; neither path
is accepted by native fixtures.

### Remote inventory collection checkpoint (2026-11-04, after efe35177)

The host's production remote weapon tick now collects ammunition, grenades and
an automatically accepted weapon through the existing pickup transaction.
Capacity comes from the remote weapon inventory; interaction origin is the
host-simulated remote body and tag-derived eye. The local player's death does
not block collection. Role, match membership, living remote-human identity,
finite positions and line of sight are checked. Grenade counts and selection,
partial ammunition depletion, dropped magazine/battery state and persistent
item removal are retained. Acquired weapons preserve inventory-slot identity;
the existing authority snapshot carries their resulting state.

OpenCE basis: `source/game/players.c` player_examine_nearby_objects calls
player_examine_nearby_item (`:4276-4460`), which uses players_decide_pickups for
server-owned ammunition/grenade/weapon collection. The must-be-readied gate
checks both primary and secondary trigger flags. The shared local pickup
transaction remains the source for capacity, depletion and sight rules;
campaign preprocessing is identical. No global player state is swapped.

Health, overshield, camouflage and FIREFIGHT supply are deliberately left on the
ground by this inventory-only API. Health/powerups need human vitality/timer and
damage handling, not the bot health-pack helper. Guest pickup messages/sounds,
item visibility, refills/drops and hold-to-swap interaction remain unwired.
This is an inventory source checkpoint, not complete pickup or demo acceptance.

Budget: persistent allocation, VRAM and AICA increase 0 B; online state stays
4,244 B, weapon state 508 B, and snapshots 200 B. Temporary collection room is
72 B, result 20 B and peer pointer context 12 B on the 32-bit target; compiler
frame/code cost and live memory floors remain unmeasured. No new resident pool.

`mp-human-inventory-first.log`: 15 focused Windows-native checks passed,
202.006 s, zero skips. The real weapon/gameplay fixture exercises collection
through the production tick, blocked sight, partial ammo, caps, both weapon
slots, trigger gating, invalid actors/positions, host death and unchanged local
player state, in strict and fast-math builds. Existing campaign/MP pickup cases
pass in both math modes; two-center residency, campaign preprocessing and frozen
a10/bridge guards also pass. `mp-human-inventory-trigger.log` repeats the real
weapon fixture with the secondary-trigger case: PASS in both math modes,
39.320 s, zero skips.
Tests use one Windows CPU at BelowNormal, Zig/Clang, with synthetic tags rather
than a loaded map. New private logs/TEMP use the user-selected secondary drive;
existing evidence and both WSL distros are preserved. No target build or boot.

Next: remote reload/hold-to-swap using the host's nearby-item offer and actual
drop pose; then human health/powerups and item/refill/drop/event replication.
Continue combat presentation and the full paired lifecycle. RE4 PID 1892459 was
still live at 00:45 local; the no-competing-Halo-build hold remains. Formal Haiku
review is pending/unavailable. No SH-4/Flycast/console/DreamPi/WAN acceptance.

### Two-human pickup residency checkpoint (2026-11-04, after 6b25aaa8)

The host's pickup interaction pool formerly followed only its camera, evicting
objects near a separated guest. Online host population now also uses the living
remote human's host-simulated actor position. Wrong role, missing/dead/reused
actor, absent match player and invalid positions cannot add that second center.
The host's own death does not remove the living guest's items. Authored item
reach, hidden/absent state, saved depletion, dropped ammunition/age and refill
ownership remain intact. This prepares collection; it does not implement remote
collection or guest item visibility yet.

OpenCE basis: `source/game/players.c:4595` player_examine_nearby_objects queries
around each player's unit and calls player_examine_nearby_item; that function
gates ammunition/grenade/equipment collection with players_decide_pickups
(`:315,4305-4349`). DCE keeps its existing bounded residency adaptation, expanding
coverage to the second human rather than making a second pool. The same 40
pickup slots and 16 procedural-drop limit are shared. Saturation can still defer
additional objects; density and residency cadence need actual-map qualification.

Budget: new persistent data/heap/VRAM/AICA allocation 0 B. Population adds a
temporary 12 B peer position and 4 B presence flag; target code/stack cost is
unmeasured. Existing SH4ZAM distances are used. Online state remains 4,244 B;
network layouts and the 200 B ceiling are untouched. Campaign preprocessing is
identical, and offline MP still uses the original single-center path.

Windows-native evidence: the existing local pickup test passed all four
campaign/MP, strict/fast-math combinations in `mp-pickup-residency-first.log`.
The new fixture initially omitted WPN_PLAYABLE; importing its production
definition fixed the fixture. The next run exposed a genuine fast-math issue
with float-by-value nonfinite validation. The new API now checks raw storage
bits before arithmetic. `mp-pickup-residency-third.log` passes 13 checks in
20.374 s, zero skips: actual pool and extracted level logic in strict/fast-math,
campaign preprocessing, frozen a10/bridge guards and local-path checks. Across
these receipts, 14 distinct focused checks passed. All ran serially on one
Windows CPU, BelowNormal, Zig/Clang. Synthetic placements/tags are not a loaded
map or gameplay demonstration. Formal Haiku review remains unavailable/pending.

Next: host-owned collection and reload/weapon-swap handling for the remote
human, then reliable item presence/refill/drop replication. Keep player
powerups separate from bot health-pack behavior; do not swap global player
state to simulate a remote human. Continue combat presentation and full match
lifecycle afterward. The RE4 pipeline was still live at 00:32 local; Halo
target/image/paired-Flycast work remains held. No new image, SH-4, Flycast,
console, DreamPi or WAN acceptance. The full playable-demo goal remains active.

### Online launch checkpoint (2026-11-04, after 5b685dcd)

HOST START now requests the existing READY-to-LOAD transition after both peers
verify the executable/map. The menu dispatches action 19 for the current
untaken LOAD, on host or guest; main calls `level_multiplayer_online`, which
consumes the immutable ticket once. Local offline map/bot/score choices cannot
replace the agreed match. A fresh Back press is processed before auto-launch,
so cancellation wins when it arrives on the same frame as LOAD. The session
controller remains single-owner, serviced by menu, loading and match phases.

After loading, both peers validate starting weapons and each available
throwable weapon's loaded animation timing before advertising LOADED. Old MP
anims therefore fail before RUN, with the rebake error preserved through
cleanup. Both-loaded RUN now enters the existing host-simulation / guest-state
loop instead of the former unconditional startup error. The frame timer is
reset after the wait, preventing loading time from becoming catch-up ticks.
Connection loss and cancellation still unwind the current ticket. Online
rematch still requires returning to HOST/JOIN with a fresh ticket; it cannot
take the offline restart path.

OpenCE basis: `source/networking/network_client_manager.c`,
`network_game_client_game_has_started`, creates game objects before reporting
loaded; server `network_server_manager.c:2449-2565,5412-5469` waits for loaded
machines. DCE retains its documented two-peer abort/timeout policy and explicit
v1/v2 probe paths. v3 packet layouts and modem cadence are unchanged. Offline
START still waits for link cleanup and dispatches action 17.

Budget: the menu readiness byte fills existing padding; native assertions
compare the prior view's size and port offset. New resident data, heap, VRAM
and AICA storage: 0 B. Preflight uses a temporary 8 B throw record. Online state
remains 4,244 B in existing storage. Target text/stack and live memory floors
remain unmeasured. The approved menu themes/layout are unchanged; START's
enabled state and its one-line help now reflect the actual readiness state.

Windows-native validation: 25 focused checks passed, zero skips.
`mp-launch-first.log`: five checks, 57.718 s, including actual menu/session
host START and guest LOAD dispatch, cancel-before-launch, one-use/replaced
tickets, both-loaded wait, missing timing rejection and the real weapon path.
`mp-launch-isolation-first.log`: 20 checks, 201.776 s, covering guest state,
input/snapshot streams, offline match/menu glue, unchanged MP-off campaign
preprocessing, frozen a10 source guards and local-path rules. The real session,
weapon, guest, input, snapshot and offline match fixtures include strict and
fast-math builds. Both menu themes use the same drawing components. Tests ran
serially on one Windows CPU at BelowNormal using Zig/Clang, not SH-4.
This is source launch wiring, not a demonstrated playable session. No image,
SH-4 build, Flycast, console, DreamPi or WAN result is added. Formal Haiku
review remains pending/unavailable. The RE4 pipeline was still live at 00:15
local, so the no-competing-build hold remains.

Next: trace `take_weapon_pickup`, `update_weapon_swap`, `mp_items_tick` and
OpenCE item interactions, then implement host-owned human pickup/weapon-swap
handling and replicated item presence. Follow with shot/swing/projectile
presentation and the paired full
match lifecycle. Qualify first-snapshot startup and rematch/rejoin on actual
instances. Once RE4 work is idle, rebake MP animations, build the exact private
candidate and run the paired Flycast session. Only that evidence can establish
playability; the demo goal remains active.

### Grenade recovery checkpoint (2026-11-04, after 60ecfa5b)

Both online humans now select the loaded weapon-class third-person throw clip
for release and recovery timing. OpenCE references: `source/units/units.c`,
`unit_throw_grenade_begin`, `unit_update`, `unit_animation_busy` and
`unit_update_animation`; `source/models/model_animations.c`,
`animation_update_internal`. The primary key releases once at start+key-1;
weapon control remains busy through the clip and resumes at start+frames.
Button release gates the next throw, not weapon use after recovery. A melee
interruption can release the pending grenade once and cannot duplicate an
already released one. Offline throw scheduling remains the legacy path.

The MP-only animation wrapper writes primary-key+1 into each retained throw
clip's existing DCN2 spare u16. The campaign converter and anim library are
untouched. Old MP data without this metadata fails explicitly with a rebake
message instead of silently assuming rifle timing. No real assets have been
rebaked yet. Native tests use synthetic rifle key 8 / 38 frames and pistol
key 6 / 24 frames; those fixtures are not a new asset census or runtime result.

Guest desired zoom clears on a permitted throw request and on host recovery
feedback, preventing stale input from restoring the previous scope. v3 uses
the existing unit-flags bit 2 for this feedback; v1/v2 leave it clear. Local
online zoom also respects recovery. Packet-loss/presentation qualification is
still pending; transient busy feedback alone is not a reliable event stream.

Budget: throw state remains 8 B, key/frame fields reuse padding; the DCN2
entry remains 48 B. Online state remains 4,244 B inside existing storage;
v3 INPUT/SNAP remain 60/200 B and legacy layouts remain 28/78 B. Added resident
data, VRAM and AICA storage: 0 B. Target text/stack and live heap/VRAM are
unmeasured; the 2 MiB heap / 448 KiB VRAM / zero UPFAIL gates remain open.

Windows-native validation: 28 distinct focused checks passed, with zero skips.
`mp-grenade-unzoom-first.log` passed the four input/snapshot checks before the
campaign identity check found the new wrappers in the offline output; those
wrappers now preprocess to the original calls when MP is off.
`mp-grenade-recovery-final.log` passed ten metadata, legacy, melee/team and
real remote-weapon checks before the old campaign baseline exposed upstream's
merged shared presentation changes. Direct comparison proved current MP-off
`level.c` identical to `60ecfa5b`, while `gameplay.c/h` still match `4a7fe614`.
The level baseline now uses that merged checkpoint, without changing either
frozen a10 pin. `mp-grenade-guest-isolation-final.log` passed all 14 guest,
campaign identity, frozen-source and local-path checks (43.389 s). Real weapon
and guest fixtures passed strict and fast-math modes; local melee/team fixtures
also passed MP off/on. The metadata runner read Invader definitions from the
configured WSL checkout without launching a WSL conversion. These are
Zig/Clang Windows tests, not SH-4 compiler results.

No SH-4 build, image, Flycast, console, modem or WAN acceptance is added.
Formal Haiku review remains unavailable/pending. RE4 conversions and packaging
were still active at 00:03 local on November 4, so the resource hold remains.

Next: validate required animation metadata before entering RUN, then finish
the minimum menu/match launch path and remaining replicated combat/item and
rematch state. After the competing build is idle, rebake the MP map, build a
private image and exercise two actual DCE instances. START and the post-RUN
simulation stop remain explicit gates; this source checkpoint is not a demo.

### Upstream refresh (2026-11-03, after 70223788)

Merged `origin/feature/multiplayer` at `68f24377` into this feature branch.
This incorporates 38 upstream commits, including the approved menu themes,
loading/title presentation, banner support, MP build stamp/version spelling,
vehicle asset build fixes and Halo 2 extraction tooling. No conversion or image
build was run. XFAR remains inert/parked, as upstream intended. Main was not
changed. The two documentation conflicts retain both teams' history; this plan
is MP-10 in the multiplayer index, preserving upstream's MP-07/08/09 rows.

The combat, movement, packet and session implementations are unchanged by this
merge. Our ready/load service callbacks and online pages survive the automatic
source merge. The new optional menu image callback required a designated
initializer in the lobby drawing fixture. Banner tests now honor SH4ZAM, and
the MP fixture suppresses only Clang's unused SH4ZAM INFINITY diagnostic under
fast-math; Werror and fast-math remain enabled. These test-only adaptations add
0 B runtime RAM, VRAM or AICA. Upstream's menu allocations/residency and target
text/stack still need real target measurements; this source merge does not
certify the 2 MiB heap / 448 KiB VRAM / zero UPFAIL gates.

Windows-native evidence: 97 distinct focused checks passed across the recovery
runs, including lobby and match glue, bot/rules fixtures, v1/input/snapshot
codecs, modem cadence, load/network servicing, frozen a10 source guards and
menu banner parsing/drawing. Receipts: `upstream-sync-core-second.log` (29 pass,
9 skip, then a test-import setup error), `upstream-sync-isolation-ui.log`
(31 pass, 6 skip, then a nonexistent module name), `upstream-sync-ui-final.log`
(12 pass, 2 skip, then the Clang diagnostic), and
`upstream-sync-match-final.log` (25 pass, zero skips, 38.265 s). The import setup
and module selection were corrected, the banner native skip was subsequently
executed and passed, and the Clang failure was corrected and rerun. Remaining
16 skipped checks: eight GNU make checks and one POSIX shell recipe check
(unavailable Windows tools), three frozen bake checks plus one bridge baked-data
check and one font-pack theme check (assets absent), one baked MP XFAR check,
and one explicitly parked XFAR hook check. None is counted as passed. Compiler
is the Windows Zig/Clang fallback, not SH-4 GCC. Formal Haiku review remains
unavailable and unpassed; no SH-4/Flycast/hardware/DreamPi/WAN acceptance.

**Current step / next:** push this source integration checkpoint, then finish
shared online grenade recovery/guest unzoom and wire the minimum menu-to-match
launch for a paired smoke test; presentation/items and the full demo acceptance
remain open. The three prior RE4 extraction PIDs ended by the 23:44 local recheck, but
the RE4 pipelines continue (2448114/2488420), with route build 2670614
observed live. Heavy Halo work remains held. Continue only small serial
Windows checks at one CPU/BelowNormal; recheck those processes before any heavy
work. All recurring automations remain stopped. Campaign percentage stays 55;
the imported upstream MP 15 label is not new acceptance of our online demo.

### Host-owned human grenades (2026-11-03, after 82e834fd)

Remote throws now use the player projectile path, with the remote actor as
owner/ignored body/faction and the host's inventory as the only count source.
The guest requests a type, never a count. Selection locks during wind-up; the
release reads current aim, camera height and feet. Successful allocation alone
spends a grenade; exhaustion, empty inventory and invalid/dead owners do not.
An empty type falls back and switches to the remaining type. Held/repeated
input does not repeat a throw. Death cancels the pending throw. A melee
interruption before hand-off cancels; after hand-off it releases one grenade
at the existing player's reduced-power calculation.

The original frag bytes and authority inbox plasma/type bytes are reused;
the host snapshot producer preserves those fields. Spawn initializes them only
on the host, so spawning a guest's remote body cannot corrupt its received local
inventory. Online context remains 4,244 B; no new resident pool, wire bytes,
VRAM or audio assets. Both grenade types use existing throw sounds. Actual
target text/stack, heap, VRAM and audio residency still require target evidence.

OpenCE trace: `source/units/units.c:unit_throw_grenade_begin`,
`unit_throw_grenade_move_to_hand`, `unit_throw_grenade_release` and the
`unit_update` grenade-state switch. The current DCE helper retains its fixed
cyborg keyframe and ends at release. OpenCE instead has an ending state until
the throw animation finishes and the button is up. That recovery parity gap,
guest unzoom/presentation, and the existing local-only void-return adaptation
remain explicit follow-up work before enabling online launch; these tests do
not certify complete grenade behavior. Bot ballistic aiming is not used.

Evidence: 11 focused checks PASS, zero skips, 48.089 s
(`mp-human-grenade-first.log`): five native fixture groups and six source guards.
They cover real weapon/gameplay/collision code, local melee/team behavior in
MP-off/on strict/fast modes, production host grenade release/count/ownership,
guest reactions, unchanged MP-off preprocessing, snapshots and the existing
throw schedule. Synthetic tags and platform boundary stubs remain; no actual
asset load or network/emulator run. The four-check final interruption/inventory
recheck also PASSes, zero skips, 15.377 s (`mp-human-grenade-final.log`); these
repeat earlier groups, not four additional acceptance tests. Formal Haiku
review is unavailable, not passed.

**Current step / next:** checkpoint the validated host-authority slice. Next
resolve online grenade recovery and guest unzoom, then item ownership and
replicated shot/swing/projectile presentation. Connect the minimum match launch
path for the first paired Flycast smoke test before final polish, while keeping
all demo acceptance gates open. Other RE4 work still owns the heavy build slot;
three RE4 extraction PIDs were still live at 23:33 local. Small Windows source
checks use one CPU at BelowNormal. No SH-4 build, Flycast,
console, DreamPi or WAN acceptance. All recurring automations remain stopped.

### Host-owned human melee (2026-11-03, after 1cb674c2)

The host now consumes the guest's melee control through the real player weapon
state. Start and advance are separate ticks; the existing animation keyframe
causes one blow. Inventory, zoom, firing and reload remain busy during the
swing, and a recovered short press uses the same single input sample as motion.
The human fan excludes its attacker, includes the local host, respects world
occlusion and teams, and preserves the actual attacker's damage/kill credit.
Strike-time feet, aim, forward velocity and airborne ticks set the damage.
Doors and host-side swing/material sounds use the existing player paths/assets.

The first native run exposed a local-player omission: lethal-to-unsuspecting
was computed only for actor victims. Host-facing qualification and the local
instant-kill path now handle the remote human's rear blow. The new scratch flag
fits existing damage-record padding; a native baseline/current layout comparison
checks that claim. Online context remains 4,244 B in the existing 17,416 B union;
weapon context remains 508 B. No added resident pool, packet bytes, VRAM assets
or audio assets. Target text/stack and actual heap/VRAM/AICA remain unmeasured.

OpenCE trace: `source/game/player_control.c` writes the melee unit-control bit;
`source/units/bipeds.c:biped_update` starts or advances the player swing;
`source/units/units.c:unit_cause_player_melee_damage` supplies the fan, owner,
velocity scale and airborne rule; `source/objects/damage.c` and
`source/units/units.c:unit_unsuspecting` supply the rear-hit rule. This retains
the existing DCE capsule/band collision and scalar self-response adaptations;
it does not qualify posed collision, tagged response effects or online visuals.

Evidence: the corrected first focused rerun passed three checks, zero skips,
31.999 s (`mp-human-melee-second.log`). The final run passed eight checks, zero
skips, 63.671 s (`mp-human-melee-final.log`): four native fixture groups, two
source guards and two path checks. Native checks cover strict/fast math, the
existing local fan/team cases with MP off/on, production remote swing/owner
damage, guest reaction integration and campaign damage traces. Campaign hashes
remain 7da1ea10 / 6a53b440; MP-off preprocessing remains identical. Synthetic
tags exercise production remote input/weapon/strike
functions with real gameplay/weapon/collision code. Platform sound, device and
movement boundaries are stubs; existing real movement coverage is separate.
No SH-4 build, Flycast, console, DreamPi or WAN acceptance. Formal Haiku review
remains unavailable, not passed. Version stays 0.5.5; no image increment.

**Current step / next:** this source checkpoint is validated. Implement
host-owned human grenade release/count/type using
the existing throw keyframe and player projectile path; do not substitute the
bot's ballistic aiming. Follow with item ownership and replicated shot/swing
presentation, profiles and teardown/rematch. START/main dispatch and the post-RUN
stop remain until the gameplay path is connected. Heavy Halo work remains held
while the competing RE4 pipeline runs (the latest resource check still found
three live extraction processes); keep source checks on one Windows CPU at BelowNormal. All recurring automations remain stopped.

### Live damage integration (2026-11-03, after ece2cefb)

Host hits now produce reliable guest-human reactions through the existing
synchronous gameplay event hook. The payload records this hit's impulse delta,
resulting stun/timer, source, effect scale and life before death callbacks.
Health, death and scoring remain snapshot-owned. Guest application runs before
controls even without a new snapshot; old lives retire, future lives wait, and
only applied/retired records are acknowledged. The guest ages accepted stun on
its presentation clock and uses the existing hit feedback/rumble/zoom paths.
Campaign mode is already enabled for multiplayer, so its existing turning-stun
path also sees the replicated body stun; no new turning model is introduced.

Guest velocity corrections record their host tick. Reactions already contained
in that velocity do not accelerate twice; older snapshots cannot erase a newer
applied impulse. Host movement refuses reported positions while reactions are
unacknowledged and until the guest tick is newer than the application ACK.
Normal input controls continue. The live sender makes one capped attempt per
rendered frame, independent of simulation catch-up. Full/invalid queues fail the
match explicitly instead of losing an unacknowledged hit.

Memory: online context 4,244 B within the unchanged 17,416 B bot-navigation
union; added match allocation/VRAM/AICA 0 B. Gameplay storage is unchanged.
Target text/stack and actual map heap/VRAM/UPFAIL still require the target build
and runtime gates. Native end-to-end fixture uses real gameplay hits and
extracted production producer/send/receive/consumer/ACK functions, with copied
datagrams and synthetic tags at platform boundaries. Eleven focused
checks PASS, zero skips, 854.055 s (`mp-damage-live-first.log`): gameplay damage,
input/snapshot/weapon consumers, reliable transport, real room/ramp mover and
MP-off preprocessed identity. Campaign strict/fast traces remain 7da1ea10 /
6a53b440; room/ramp traces and the 3,604 B mover pool remain unchanged. The
final SH4ZAM vector-helper change and added ACK/input ordering, older snapshot
versus impulse, future-life application and tick-wrap cases pass in strict/fast
modes; those two repeated native checks plus two path checks PASS in 74.438 s
(`mp-damage-live-final.log`). Total: 11 focused checks (7 native fixture groups and 4 source guards) plus
2 path checks. Repeated runs do not add to that count. All run on one Windows
CPU at BelowNormal with
the existing Zig/Clang wrapper. No SH-4 build, Flycast, console, DreamPi or WAN
acceptance is claimed.

OpenCE trace: `port/linux/game/network_damage.c:network_damage_handle_events`
replays player effects/aftermath without replaying health or statistics;
`source/objects/damage.c:object_damage_aftermath` and
`source/units/units.c:unit_damage_aftermath` supply cyborg impulse/stun behavior.
The single-UDP bounded retry path remains the documented DCE adaptation.

**Next:** connect remote shot presentation and human melee/grenade/item
ownership in `mp_level_remote_weapon`, then interpolate remote poses. Sustained
multi-pellet fire plus modem loss needs queue-pressure qualification: the
32-record queue is a bounded failure policy, not proven modem capacity. Complete
profiles, teardown/rematch, START/main dispatch and the post-RUN stop before
paired gameplay. Keep all recurring automations stopped. Heavy Halo work stays
held while the competing build is active; small Windows checks use one CPU at
BelowNormal. Last live resource check at 23:06 local still showed competing
SH-4 compilers and hardware-model jobs. Formal Haiku review remains unavailable,
not passed.

### Reliable damage transport (2026-11-03, after 52329907)

`mp_damage.h` now supplies a 32-record ordered reaction queue with explicit
application ACKs, bounded retries and atomic packet validation. A received
record is not acknowledged until the caller applies it or retires its obsolete
life. Gaps wait; buffered duplicates must match; old duplicates cannot replay;
unsent/future ACKs are refused. Sequence and rate clocks handle wrap. ACKs carry
the guest application tick for the next step's pre-damage prediction fence.
Queue overflow returns failure without silently discarding a reaction.

The existing menu-owned session routes v3 DAMAGE host->guest and DAMAGE_ACK
guest->host only in RUN. v1/v2 reject the new kinds before changing receive
sequence state. Nonce/seed bind the application records to their current match.
The largest reaction payload is 160 B (three 48 B records + 16 B header);
ACK is 16 B. INPUT remains 60 B in v3 / 28 B legacy, SNAP remains 200 B / 78 B.
Rates cap at 5 batches/ACKs per second for modem, 10 for BBA, with no catch-up
burst. Maximum added modem traffic is calculated as 990 B/s down + 270 B/s up
including IP/UDP/DCE, before PPP. No line measurement is claimed.

OpenCE evidence: `port/linux/game/network_damage.c:network_damage_handle_events`
replays player effects and aftermath beside unit snapshots, which own harm;
the original port uses a separate reliable endpoint. The bounded UDP retry
channel is the existing DCE transport adaptation. Record details and limits are
in `NET_PROTOCOL.md`. The channel union is 1,564 B and fits with current 2,656 B
online state inside the existing 17,416 B work union. It is not instantiated in
the live level yet: current added resident heap/VRAM/AICA is 0 B; target text
and stack remain unmeasured.

Validation: 14 scoped native checks PASS, zero skips, 89.283 s,
`mp-damage-wire-first.log`, including strict/fast damage exchange with lost
data/ACKs, reorder, wrap, malformed floats, full queues, wrong roles and legacy
refusal, plus existing session/codec/rate/campaign guards. The production
menu/session routing regression also passes in strict/fast modes: one check,
14.188 s, `mp-damage-wire-menu.log`. It verifies both inbound and outbound kinds,
wrong-role refusal, pre-RUN refusal and stale tickets. The unique native union
is 15 checks, zero skips. The final damage rerun also pushes the missing outer
packet past the 16-packet receive window before retrying with a fresh sequence;
it and two local-path checks pass (19.321 s, `mp-damage-wire-final.log`). Repeats
do not increase the native count: 15 native plus 2 path checks in total.
All checks use one CPU at BelowNormal. No game/Flycast/console/modem acceptance.

**Next:** embed the role-alternative queue in `mp_online_t`; wire actual host
damage callbacks and guest reactions before controls. Health/score remain
snapshot-owned. Reconcile impulse replay with snapshot velocity corrections,
age stun on the guest, handle life changes and queue failure, and refuse
pre-damage prediction claims until the matching application ACK/tick. The live
level still ignores these new packet kinds, so this is transport groundwork,
not completed guest damage feedback. Then action/items, remote presentation,
match lifecycle and START/main dispatch remain. Competing WSL work still holds
heavy jobs; formal Haiku review, full shards and runtime gates remain pending.
Version 0.5.5 stays unchanged; all recurring automations remain stopped.

### Host human stun and landing damage (2026-11-03, after 3a3de861; historical checkpoint)

The authoritative damage callback now carries scaled stun increment/cap and
duration to the current remote human. Host movement and jumping consume it;
queued guest poses cannot erase active host stun. The timer follows the gameplay
clock, including wrap and repeated catch-up moves, and expires old stun before
stacking a later hit. Turning attenuation and reliable guest damage replay are
still open; this internal callback is not a network event.

Host remote landings now use the actual capsule impact and the existing DCE
falling-damage curve. Landing deaths survive the subsequent movement-state
update. The local host/offline MP human now also takes landing damage; a guest
does not author it. The existing 0.25 s spawn/teleport grace is retained (eight
airborne ticks remotely). This does not add maximum-distance/void-fall parity
or per-biped falling immunity. Campaign and ordinary bot behavior stay guarded.

OpenCE references: `source/units/units.c:unit_damage_aftermath` for stun
increment/cap/time, `source/units/bipeds.c:biped_update_moving` and jumping for
the penalties, and `biped_falling_damage` for the harmful-velocity curve.
The bounded DCE timer and landing grace are existing port adaptations.

Budget: motion state 28 -> 36 B, online context 2,648 -> 2,656 B within the
existing 17,416 B bot-nav union: **0 B added match allocation/VRAM/AICA**.
The 3,604 B mover pool and native gameplay state (45,048 B MP off / 45,056 B
MP on) are unchanged. Wire sizes/rates stay unchanged. Target text/stack and
loaded-map budgets remain unmeasured.

Validation: **37 scoped native checks PASS, zero skips**, 362.730 s,
`mp-human-stun-fall-final.log`, one CPU at BelowNormal, Clang 21.1/Zig 0.16.
Coverage includes actual damage callbacks, scaled/capped stun and expiry,
catch-up/wrap clocks, real room/ramp movement slowdown, host-only landing damage,
landing death preservation, weapon/input/snapshot/prediction/start boundaries,
and campaign isolation. Strict/fast campaign and mover traces remain unchanged.
The MP-off preprocessed campaign sources still match the earlier baseline.
The two local-path hygiene checks also pass (14.349 s,
`mp-human-stun-fall-paths.log`).

Earlier logs are retained: `mp-human-stun-fall-first.log` passed two checks
before the clock correction; `mp-human-stun-fall-regression.log` passed the
damage/mover/weapon checks then exposed extra braces from the previous impulse
patch in the MP-off source comparison. The braces and new stun enum are now
MP-only, preserving the original comparison rather than changing its baseline.
These are native fixtures; no SH-4/Flycast/console/modem or paired acceptance.

**Next:** reliable guest damage replay alongside action/item events, turning
stun and remote presentation. This checkpoint completes only the host slice.
Melee/grenade/pickup authority, profiles, teardown/rematch and START/main
dispatch remain open. Two actual DCE instances, subsequent opt-in OpenCE
crossplay, and DreamPi remain required. Competing WSL work retains priority;
no Halo heavy jobs while active. Formal Haiku review and full shards remain
pending. No fresh Scholar/Parity estimates or verified campaign completion;
keep 0.5.5 with no image increment. All recurring automations remain stopped.

### Human damage impulses (2026-11-03, after 1021dd14; historical checkpoint)

The online guest body now carries an explicit remote-human flag in its existing
16-bit actor flags. Its damage uses the human cyborg impulse, and ordinary
`actor_knock` leaves that impulse for the host human mover. Previously the
braindead flag stopped AI decisions but did not stop the AI ground-only push.
The host consumes all three components once, converts wu/tick to mover wu/s,
sets airborne state and clears jump recovery. Downward impulses retain their
sign. Fresh actor-slot initialization clears both the pending impulse and flag.
Local multiplayer players use the same direction/strength and signed vertical
consumption; campaign and offline bot-actor impulse paths remain unchanged.

Source: OpenCE `source/objects/damage.c:object_damage_aftermath` passes the
normalized damage direction plus 0.45 up, multiplied by damage acceleration,
object acceleration scale and one tick. `source/units/bipeds.c:biped_accelerate`
halves that impulse for living bipeds, adds all three velocity components and
marks the body airborne. The MP helper follows that living/dead distinction,
uses the existing cyborg scale 0.7, and uses the actual damage direction when
available. The fallback normalizes body minus source. Impervious remote bodies
receive vitality damage without knockback; invulnerable bodies receive neither.
This does not implement corpse motion or export new per-biped acceleration data.

A pending pre-hit client prediction is discarded on the impulse tick and its
echo cleared before acceptance. This prevents that queued endpoint from undoing
the host impulse immediately. **This is not reliable guest damage replay:**
subsequent prediction claims, lost damage events, client stun and visual/audio
responses still require the authoritative event path before HOST START is safe.
No wire layout or rate changes: INPUT 60 B, SNAP 200 B, legacy INPUT 28 B.

Storage: no added resident fields, match allocation, heap, VRAM or AICA.
Online context remains 2,648 B within the existing 17,416 B bot-nav union;
player-mover pool remains 3,604 B. Native gameplay state remains 45,048 B without
MP / 45,056 B with MP (the existing camouflage fields account for those 8 B).
SH-4 text/stack cost and loaded-map budgets remain unmeasured.

Validation: **30 scoped native checks PASS, zero skips**, 75.860 s,
`mp-human-impulse-regression.log`, one CPU at BelowNormal, Clang 21.1/Zig 0.16.
The actual damage/update fixture checks living versus lethal strength, both
player representations, stacked hits, impervious/invulnerable bodies, slot reuse
and existing bot behavior. Campaign impulse/update traces match with MP off/on:
strict `7da1ea10`, fast `6a53b440`. Real room/ramp mover traces remain unchanged:
strict `5f4f4faa` / `8e29fee9`, fast `f6b3525d` / `0d855045`. The real-mover
fixture checks lift, one-time consumption, downward force and same-tick
prediction refusal after settling on the actual floor. Weapon, prediction,
match-wiring, campaign-guard and start-barrier regressions also pass.

Private earlier logs retained: `mp-human-impulse-first.log` caught a fixture
assumption about the existing 8 B MP camouflage state;
`mp-human-impulse-native.log` then caught a ramp fixture starting below its
floor. Neither failed run is claimed as a pass. All results are native source
fixtures, not SH-4/Flycast/console/modem or paired gameplay acceptance.

**Next:** finish host human stun and landing damage, then reliable guest damage
replay alongside action/item events. Remote presentation, melee/grenade/pickup
authority, profiles, teardown/rematch and START/main dispatch remain open.
Competing WSL build is live; no Halo WSL jobs, conversion, full build/image or
paired Flycast. Formal Haiku review and full shards remain pending. No new
campaign completion or fresh Scholar/Parity estimate; keep 0.5.5 and no image
increment. All recurring automations remain stopped.

### Host position acceptance (2026-11-03, after f1570355; historical checkpoint)

v3 INPUT now carries a completed on-foot endpoint with position and quantized
velocity, at the existing 15 Hz modem / 30 Hz BBA cadence. The exact packet is
**60 B**, up from 40 B; legacy v1/v2 stay 28 B and SNAP stays 200 B. Old v3
development packets fail exact-length checks; both peers require the same build.
Nonce, seed, life, flags, padding and raw finite/world bounds are checked before
queue/RTT or pending-position mutation. Only a successfully queued newer input
replaces pending position. Dead/blocked/vehicle/end states omit the claim.

After real host movement, `mp_prediction_host.h` checks the 3.5 wu acceptance
radius, tag-derived run/jump allowance and two 90-tick host-speed windows,
30-tick position anchor, elapsed client time capped by host time plus six ticks,
and a falling ceiling with at most 15 ticks of RTT allowance. Host impulses can
increase the allowance; previously accepted client velocity cannot amplify it.
A host teleport reanchors. Corrections within 0.25 wu move halfway; exact same
position preserves host velocity. Only acceptance earns PREDICTED, expiring at
three host ticks; a new refused claim clears the earlier echo. Respawn clears
pending claims, anchors, speed history and acknowledgements.

OpenCE evidence: `port/linux/game/network_distributed.c:1740-1748,1928-1976,
2209-2606`, `network_objects.c:848-910`. DCE adaptations: position piggybacks on
INPUT rather than another message; its tick labels the actual completed guest
endpoint, unlike OpenCE's before-step input timestamp. Catch-up still records
only the actual final endpoint. This does not establish fixed-step input replay.
Current host floor contact uses the port's existing lift-box rule to preserve
host height; remote sticky post-jump lift ownership and synchronized platform
motion remain open. General moving-platform/vehicle play is not qualified.

Budget: **148 B** host state; total online context **2,648 B** inside the existing
**17,416 B** bot-nav union. **0 B added match allocation/VRAM/AICA**. Target
text/stack and loaded-map budgets remain unmeasured. Calculated modem IPv4/UDP:
**2,380 B/s down + 1,470 B/s up**, before PPP/control/reliable events; the added
position costs 300 B/s upstream, with no extra datagrams. BBA combined is
10,080 B/s including IPv4/UDP. These are byte calculations, not line measurements.

Validation: **31 scoped native checks PASS, zero skips**, 230.198 s, in
`mp-host-prediction-regression.log`. After using SH4ZAM scalar min/max helpers,
the host-bound and real-mover checks passed again (63.559 s,
`mp-host-prediction-final.log`). Self-review then separated an exact-position
acknowledgement from an applied correction so it cannot overwrite the mover's
acceleration state. A production real-mover regression forecasts and replays
the same step with a matching position but forged velocity, requiring identical
mover state. The final two-check rerun passed (30.704 s,
`mp-host-prediction-exact-position.log`). All runs: one CPU, BelowNormal,
Clang 21.1/Zig 0.16, strict/fast math. Repeats do not increase the 31-check count.

The production fixture connects packet receipt to the real host mover,
snapshot producer, wire codec and guest history correction; it verifies that
rejected claims clear the echo and duplicates do not re-enter pending. Synthetic
room/ramp local traces remain identical with/without the remote mover:
strict 5f4f4faa / 8e29fee9, fast f6b3525d / 0d855045; pool 3,604 B. These are
fixture traces, not game/map/FPS measurements. Earlier
`mp-host-prediction-first.log` stopped on an overly short hover-test window;
the fixture now spans 150 ticks and verifies sustained rejection after the
ceiling falls. Logs stay under the private evidence root. No SH-4 build,
Flycast, physical console or modem result.

**Next:** finish the host human stun/knockback/landing-damage path using actual
gameplay state and the mover's impact result. Then finish remote presentation,
loss-safe action/item events, melee/grenade/pickup authority, profile use and
teardown/rematch; wire START/main dispatch and remove the post-RUN stop only
once the actual match path is coherent. The two-DCE Slayer and later opt-in
OpenCE/Flycast demonstrations remain required. WSL competition remains live;
no full build, conversion, image or paired Flycast while that hold applies.
Formal Haiku review is unavailable, full shards/runtime gates remain open.
Version 0.5.5 unchanged, no image increment; all recurring automations stay off.

### Guest position correction (2026-11-03, after 6571b3a7; historical checkpoint)

The guest records 64 actual local tick endpoints in the existing match work
area. On a host-accepted prediction echo, correction compares the host position
with the matching recorded tick and life, then moves by that error, retaining
movement since. Applied displacement also shifts stored positions of that life
so later echoes cannot repeat the same correction. The low-16 tick resolves
against the current full tick; missing, evicted, future or 64-plus-tick-old
samples fall back to direct correction. New lives/death reset history. Zero-tick renders do not
overwrite an already recorded endpoint. Catch-up records only its real final
position, not invented intermediate positions: this is a DCE frame-sampling
adaptation; fixed-step prediction and its exact input/position phase remain open.

OpenCE source: `port/linux/game/network_distributed.c:1994-2116`, 64 positions,
3.0 wu correction tolerance, same currently-supported lift phase tolerance of
4.0 wu; `network_objects.c:848-910` state reconciliation. Within tolerance,
local position and velocity stay untouched. On correction the port updates
the camera, velocity and frame fall state and invalidates old mover contact
planes. Local look remains input-owned. Lift history uses current floor contact,
not the sticky post-jump lift reference. No replicated lift motion is claimed.
Impossible composed positions are rejected before history/RTT mutation; invalid
local positions can recover from a valid host position.

**Critical remaining gate:** `NET_SNAP_PREDICTED` still stays clear on the host.
OpenCE `network_distributed.c:1740-1748` echoes a client tick only after the host
accepts its position, valid for fewer than three host ticks; INPUT receipt is
not that acceptance. Guest correction is wired, but the host prediction
validation path is not. Current real packets use the direct tolerance fallback.
Round-trip history is stored but not yet used for inventory holdback.

Budget: **1,552 B** history; online context **2,500 B**, inside the existing
**17,416 B** navigation union. **0 B added match allocation/VRAM/AICA**, no wire
growth (INPUT 40 B, SNAP 200 B). Target code/stack and loaded-map budgets remain
unmeasured. No SH-4/Flycast/console evidence.

Validation: **30 scoped native checks PASS, zero skips**, 793.348 s, including
input, guest application, snapshots, remote weapons, real mover room/ramp
traces, campaign guards and the held launch boundary. After switching vector
math to SH4ZAM helpers and adding the explicit history age bound, **6 final
checks PASS**, 82.851 s: prediction traces, the three guest tests and the two
staged-file path checks. The four repeated tests do not increase coverage count:
**32 unique checks total**. Clang 21.1/Zig 0.16, strict and fast math, one CPU,
BelowNormal. Logs: `mp-prediction-regression.log`, `mp-prediction-final.log`
under the private evidence root. Synthetic delayed positions and production
function fixtures establish neither host prediction acceptance nor a live match.

**Next:** trace and implement the host's bounded on-foot prediction acceptance and echo from
`network_distributed.c:2153-2606` (identity, speed/height/anchor/time bounds),
including the DCE input/position tick phase. Do not substitute last INPUT tick
for an accepted-position acknowledgement. Host action/presentation follow-up:
`mp_level_snapshot_players` still maps local carried-weapon rotation to
`NET_INPUT_SWAP`; align that with the pickup-hold bit when completing contextual
actions (`player_control.c:1403-1477`, `units.h:103-119`). Remote interpolation, reliable
events/items, remaining human actions, profiles and teardown/rematch still gate
launch. Competing WSL work remains active; only one-core BelowNormal native
checks. Full shards, formal Haiku review and runtime acceptance remain pending.
Version 0.5.5 unchanged; no image increment; automations remain stopped.

### Guest input checkpoint (2026-11-03, after 982e99f1)

The frame now samples real guest controls and transmits completed input ticks
through the existing ticket-gated sender. Directions use OpenCE's forward/left
axes, facing uses the current local view, crouch uses the port's existing toggle,
and desired weapon/grenade/zoom selections persist through delayed host state.
Carried-weapon rotation does not set the pickup-swap bit; a seven-tick action
hold does. Host rules still decide whether an action is allowed. Remote melee,
grenade, contextual pickup/device/vehicle handling remain unfinished.

Zero-tick render frames retain presses. Catch-up generates bounded four-tick
button history and attaches a newly observed press once to the newest completed
tick, avoiding loss solely because a render frame completed six simulation
steps. This is a DCE render-sampling adaptation, not input prediction replay.
At most one current packet is sent per frame: 15 Hz modem/unknown, 30 Hz only
when both links are known BBA. Failed sends consume their cadence interval;
four ticks of buttons provide bounded recovery, not reliable events. Pause,
controller removal, death and game over clear pending controls/history. Online
controller removal keeps the match/frame clock and network pump alive instead
of entering the campaign's disconnected-controller pause.

v3 INPUT is now **40 B**: unchanged 28 B input prefix plus nonce, match seed and
life serial (u32 each). Identity is checked before queue/RTT mutation, and host
respawn clears old held/pending input. Explicit v1/v2 retain the original 28 B
wire form; v3 rejects it. Both peers still need the exact matching executable.
This is DCE session/life protection, not OpenCE wire compatibility. Host SNAP
remains 200 B. Calculated modem IPv4/UDP stream budget is now **2,380 B/s down +
1,170 B/s up**, before PPP/control/events; actual DreamPi throughput is unmeasured.

OpenCE sources: `source/game/player_control.c:698-727` desired inventory,
`:1403-1477` controls/action and pickup hold; `source/units/units.h:103-119`
control bits; `port/linux/game/network_distributed.c:2766-2798,3898-3908`
completed-tick input sending; `source/game/player_queues_new.c:1089-1138,441-463`
host history and silence. The port's existing seven-tick pickup threshold is
reused. The host still needs contextual action priority before gameplay launch.

Memory: **32 B** guest sender state; online context **948 B**, still inside the
existing **17,416 B** navigation union: **0 B added match allocation/VRAM/AICA**.
No new resident allocation. Target text/stack and loaded-map budgets remain open.
Native regression: **29 checks PASS, zero skips**, 278.344 s, Windows one-core
BelowNormal, Zig 0.16/Clang 21.1. New `test_mp_input` exercises the production
sender/receiver with synthetic controls/tags and a copied-datagram transport,
strict and fast math: zero-tick presses, catch-up, drop recovery, selectors,
neutral input, tick wrap, match/life rejection and legacy bytes. Guest-state,
snapshot, real remote-weapon/mover, campaign guards and start-barrier checks
also pass. Room/ramp local traces match with/without the remote mover; this is
native fixture evidence, not a complete game loop, SH-4 or Flycast evidence.
The two tracked-text path checks also pass after staging all new files
(16.369 s). Logs: `mp-input-regression.log` and `mp-input-paths.log` under the
private evidence root; no raw/private data is committed.

**Next:** trace OpenCE own-position history and correction
(`network_distributed.c:2004-2055`) and wire bounded guest movement history with
host acknowledgement; then remote interpolation, reliable combat/item/lifecycle
events and remaining host human actions. Desired selectors currently persist
without acknowledgement-based reconciliation; forced host dezoom and local
ammo/weapon holdback remain part of that work. HOST START/main dispatch and the
post-RUN stop remain.
The competing WSL build remains live; only one-core BelowNormal Windows tests
are admitted. Full shards, formal Haiku review and runtime gates stay open.
Version stays 0.5.5, no image increment; recurring automations remain stopped.

### Guest state application checkpoint (2026-11-03, after 4a7fe614)

The frame now consumes the guest's validated v3 inbox before local controls.
Wire guest 1 becomes local player 0; wire host 0 becomes remote actor 1, resolved
through its real actor slot. A new life resets the local camera/mover/throw state
or creates the remote actor. Death starts existing presentation without calling
the score-producing damage/death APIs. Repeated packets do not repeat spawn or
death callbacks; allocation failure leaves the inbox available for retry.
Inventory is assigned directly, avoiding `weapon_select`'s reload completion
and old-slot writeback. Rules/statistics overwrite received values; FFA player
slots are remapped while Team Slayer red/blue identity is retained.

`gameplay_update_guest` advances only the presentation clock and existing flash,
hurt and corpse-age fields. It does not run recharge, AI, movement, projectiles,
damage, pickups or their callbacks. Guest guards also cover frame weapon/melee
updates, grenade actions, weapon swaps, fall damage, device/vehicle actions,
AI/actor settle, pickup collection/physics, delayed weapon drops, script events
and autosave. Offline/host paths retain their simulation. Existing viewmodel,
FX and render animation can continue with presentation time.

This remains **incomplete network play**, behind HOST START/main dispatch and
the post-RUN stop. Position correction is direct, not prediction reconciliation
or remote interpolation. OpenCE's `network_objects.c:3040-3130` preserves local
weapon choice and waits a round trip before correcting spent ammo; that holdback
must be added with actual input history, not claimed by these baseline setters.
Likewise, damage direction/effects, exact powerup durations, shot/kill/pickup
events, item presence, remote profile/name/colour and final match teardown still
need their own authority/presentation paths. The current host leaves before
emitting its final postgame tick; reliable teardown/rematch remains a gate.

OpenCE references: `port/linux/game/network_distributed.c:2608-2740` (no-statistics
death, unit attachment, host vitality, local correction/remote blending),
`:4985-4995` (statistics); `port/linux/game/network_objects.c:3040-3130`
(inventory without pickup/drop rules), `source/objects/damage.c:159-166`
(no client shield simulation). Existing DCE corpse rendering is reused;
neither animation fidelity nor visual quality is established by a native stub.

Budget: **916 B** online context (+16 B applied tick/life tracking) remains in
the existing **17,416 B** bot-nav union: **0 B added match allocation, VRAM or
AICA**. No protocol/payload change. Target code/stack and loaded-map budgets
remain unmeasured.

Native evidence: **27 unique scoped checks PASS, zero skips**, across the broad
run and focused guest rerun. The broad run passed 26/27 in 473.891 s; its only
failure was an overstrict byte comparison of corpse-age float arithmetic under
fast-math. A diagnostic isolated one rounding bit. The corrected test allows
1e-6 only for five permitted presentation floats and still byte-compares every
other gameplay field, including combat/projectile/pickup state. The three guest
checks then passed in **71.471 s**, strict and fast-math. Initial fixture-only
collision macro/helper redeclarations were also corrected before this result.
Logs: `<PvP evidence>/mp-guest-second.log`, `mp-guest-clock-diagnostic.log` and
`mp-guest-final.log`; all associated exec sessions have completed.

The lifecycle fixture uses the production guest consumer and real weapon and
gameplay structures/clock, with counted model/camera/actor-pool boundaries.
It covers first/missed-life respawns, duplicate state, deaths without scoring,
FFA/team slot mapping, failed-spawn retry, inventory replacement and invalid
clock input. Other scoped checks cover snapshots, host weapons, real human
movement, level wiring, campaign pins and startup. Latest campaign-disabled
preprocessing of all edited level/gameplay files matches `4a7fe614` after headers
are excluded on both sides; this is source evidence, not target object identity.
The two tracked-path checks also passed in **29.584 s**, with new files staged
(`mp-guest-path-check.log`). No build/test process remains for this checkpoint.
Compiler: Zig 0.16 / Clang 21.1 native fallback, not GCC or SH-4 qualification.
Full shards, formal review, target build and paired runtime remain open.

**Next:** transmit real guest input at the simulation boundary, retain input
history for local prediction and settled inventory correction, interpolate the
remote pose, and implement reliable combat/item/lifecycle presentation. Complete
remote human melee/grenade/pickup authority and agreed player metadata before
lifting the launch stop. Then build the exact candidate and demonstrate paired
DCE play; opt-in OpenCE and physical DreamPi/WAN stay separate gates. Competing
WSL work is still live; only one-core BelowNormal Windows tests were admitted.
Formal Haiku review remains unavailable. Recurring automations remain stopped.

### Authoritative snapshot checkpoint (2026-11-03, after ef3213ab)

Protocol v3 SNAP now repeats a schema-1 authority envelope with the existing
pose prefix: exactly **200 B**. It carries the connection nonce, match seed,
per-player life serial, two carried weapon kinds with ammo/heat/battery state,
active weapon timers, grenade counts, zoom, speed, teams, scores/statistics,
respawn timers and game-over state. Legacy v1/v2 remain **78 B**, unchanged;
v3 never silently consumes a legacy-only pose. Matching executable fingerprints
remain required. This is a DCE format, not OpenCE wire compatibility.

Life changes only after a successful host spawn; zero means never spawned.
Repeating the serial repairs an entirely missed death/respawn interval. Pose
and authority are decoded and committed together, after session/match, clock,
inventory and life checks. A malformed future packet cannot advance either
inbox. Rules time freezes after game over; the stream adds postgame ticks so a
lost final score packet can be repaired by a subsequent packet. Transient shots,
kill announcements and pickups still need reliable events; item presence and
guest application are not implemented by this envelope. Remote grenade actions
are also still pending; their currently stored frag count is transmitted.

OpenCE source trace: `port/linux/game/network_distributed.c:2652-2668` uses unit
identity when attaching client bodies; `:3609-3674` refreshes host statistics;
`:4985-4995` assigns those statistics without replaying kills; `:5012-5014`
dispatches inventories separately. DCE adapts this to a two-player bounded
snapshot rather than a full OpenCE object-datum graph. Quantized weapon timers
are presentation state, not exact weapon simulation replay.

Budget: **900 B** online context (780 B prior + 120 B authority) still fits the
existing **17,416 B** bot-nav union: **0 B added match allocation, VRAM or AICA**.
Load ticket remains **48 B**; negotiated protocol occupies prior padding.
Target text/stack and loaded-map budgets remain unmeasured. At modem cadence,
calculated IPv4/UDP traffic is **2,380 B/s host + 990 B/s guest** before PPP,
control and reliable events; this is not a DreamPi throughput result.

Native validation: **27 scoped checks PASS, zero skips, 65.843 s**. The
production sender/receiver executes in normal and fast-math builds: life wrap,
missed-death repair, active/inactive inventory, negative scores, postgame clock,
18 malformed future-state cases, explicit host-state failure, protocol isolation
and unchanged legacy exchange. Real remote weapon/owner-damage, current-ticket
menu/controller, startup/wait, frame wiring and campaign guards also pass. Native
online context is confirmed 900 B. Compiler is Zig/Clang, not GCC/SH-4 evidence.
The test session is terminal; no test or build remains to resume. Formal Haiku
review is still unavailable; no substitute model or runtime acceptance is claimed.

**Next:** apply the received life/inventory/rules state to the guest, separating
presentation/prediction from host-owned damage, shield recharge, pickups and
score mutation. Audit frame-local weapon/grenade/fall/vehicle/settle writers as
well as `gameplay_update`; guest input transmission, remote human melee/grenades/
pickups, reliable events and menu/main launch remain. Keep the explicit post-RUN
stop until this forms a coherent match. Prioritize the paired DCE baseline;
the requested opt-in DCE/Flycast-to-OpenCE demo stays separately unproven.
No SH-4 build, image, Flycast, console, modem or WAN run occurred. Competing WSL
processes remain live, so tests stay serial Windows-native, one CPU BelowNormal.
Recurring automations remain stopped.

### Match snapshot stream checkpoint (2026-11-03, after 733a0768)

The production host now captures both actual bodies after the frame's match
steps and sends one newest 78 B SNAP through the existing ticket-owned session.
The existing scheduler caps SNAP at 10 Hz with a modem or unknown link, 30 Hz
only with both links known BBA. Repeated frames, older ticks and catch-up frames
do not emit a backlog. INPUT transmission is still pending.

Local human vitality is converted from percent; remote actor vitality from
absolute tag units divided by its maximum. Velocity already uses units per tick.
Selected weapons are host-owned inventory slots, never weapon-kind IDs. The
host's slot map retains surviving weapons across pickups. Remote buttons record
the action actually consumed, including recovered transient input. Death credit
is retained after the actor unbinds and cleared at spawn. Prediction flags remain
clear because prediction reconciliation is not implemented. Remote powerups,
vehicle ownership and corresponding events still require work.

The guest receiver now validates an entire two-player pair before replacing its
inbox or advancing its clock. Missing/duplicate/foreign IDs, invalid entries and
stale ticks leave both prior bodies and the old tick intact. Packet entry order
does not matter. Slot mapping is explicit: on the guest, wire 1 is local human 0,
wire 0 is local actor 1; killer IDs require the same conversion. Inbox receipt
does not yet mutate live gameplay, inventory, scores, spawns or camera state.

OpenCE trace against the current configured source:
`port/linux/game/network_distributed.c:1691-1762` captures host unit state;
`:2608-2740` applies it on the client, with host unit identity at `:2652-2668`,
host damage/powerups at `:2692-2715`, local correction and remote blending at
`:2723-2726`. `source/objects/damage.c:159-166` suppresses client shield
simulation. Older line citations in the imported codec predate this checkout.
The existing SNAP bytes have **no unit/life generation**: if every death packet
is lost, alive-to-alive cannot establish that it is the same unit. Do not use
that transition as a respawn detector. Inventory/ammo/grenade counts, scores,
match end and item presence also need authoritative replication.

Budget: online context **780 B**, including a 120 B snapshot inbox, remains
inside the existing **17,416 B** bot-nav union. **0 B added match allocation,
VRAM or AICA**. Temporary decoded states and send buffers use stack; SH-4
text/stack and loaded-map heap remain unmeasured. No asset or wire-format change.

Native snapshot evidence: **4 focused checks PASS, zero skips, 28.936 s**. The
extracted production capture/send/receive functions execute in strict and
fast-math modes, including malformed-second-entry clock poisoning, complete
pair rejection, reordered players, tick wrap/reset, role/ticket gates, vitality,
weapon-slot changes, death fields and stream cadence. Existing snapshot codec
and rate tests pass. A separate serial regression selection completed **23
checks PASS, zero skips, 74.103 s**: real human mover/remote weapon fixtures,
match wiring, campaign guards, v1 codec exchange and online startup/wait.
Total **27 unique focused checks PASS**. The native toolchain is Zig/Clang,
not a GCC/SH-4 qualification. This is mock-transport/source evidence, not a
played match. Both runs are terminal; no build/test job remains to resume.

**Next:** introduce loss-safe unit/life identity and authoritative inventory/
rules/events without changing legacy v1 bytes, then apply the guest inbox with
local prediction/remote interpolation and host-only damage, recharge, item and
score mutation. `gameplay_update` currently advances both presentation time and
combat: separating those is required, as are the frame-local weapon, grenade,
pickup, fall-damage, vehicle and actor-settle writers. Guest input sampling and
the remaining human combat paths follow. HOST START/main dispatch and the
post-RUN stop stay disabled until those paths are coherent. Required paired DCE
and DCE/Flycast-to-native-OpenCE demos, DreamPi/WAN qualification, formal Haiku
review and target/full-suite gates remain open. The competing WSL workload is
live; only serial Windows-native checks run on one CPU at BelowNormal priority.

### Host human weapon checkpoint (2026-11-03, after fd64091a)

The host remote consumer now keeps a real `weapon_t`: selected inventory, ammo,
reload, cooldown, error ramp, heat, battery and charged release. One sampled
`net_action_t` drives both movement and weapons; taking the input queue twice
would consume its recovered button history before weapons see it. The wire's
weapon index selects a host-owned inventory slot (0 rifle, 1 pistol at spawn),
never a `WPN_*` kind. Remote zoom is bounded by the selected weapon's tag.

FIRE and FIRE2 use the persistent weapon's actual trigger/error/random state,
then call the existing owner-aware gameplay hitscan/projectile functions with
the remote actor slot. Shot origin is the remote body plus the tag's standing/
crouching camera height. The local camera/weapon singleton and bot trigger path
are not used. The remote body carries the selected weapon; its radar firing
time records a shot. Respawn rebuilds the default human loadout.
Both starting weapons must have valid tags, triggers and projectile definitions;
the default pistol's ownership bit alone cannot validate a loaded map.

OpenCE sources: `source/game/player_control.c:698-727,1435-1465`,
`source/units/units.c:6014-6045,11848-11857` (desired inventory slot and held
controls); `source/items/weapons.c:2591-2864,3183-3204` (firing and secondary
restrictions). Secondary/grenade flags are not an immediate charged shot.
`weapon_update` supplies charged release through FIRE2. Existing DCE weapon
adaptations remain; this slice does not prove complete OpenCE human parity.

Budget: real weapon 500 B plus 8 B mapping/zoom; online context is now **640 B**
inside the existing **17,416 B** bot-nav work union. **0 B added match allocation,
VRAM or AICA**. Target text/stack and loaded-map budgets remain unmeasured.
Formal Haiku review is still unavailable; supplemental source review is separate.

The real-weapon/gameplay host fixture passes strict and fast-math modes: inventory
slot selection, independent state, local/remote trigger timing, ammo/reload,
latched fire, invalid loadouts, recovered transient input, owner-attributed damage
to the host player, charged FIRE2 projectile ownership and crouched origin.
Supplemental review found the default-pistol validation gap and two weak fixture
assertions; corrected before this result. The initial host compile rejected an
existing GCC optimize attribute under Clang; the harness now handles that
compiler difference without modifying production gameplay code.

Final evidence: **21 focused checks PASS, zero skips, 42.550 s**, including the
real remote weapon consumer in strict/fast-math mode, match wiring, campaign
guards and online entry/wait. The real human-mover fixture also passed all
strict/fast-math room/ramp variants in the initial two-test selection (whose
other test failed on that compiler attribute): **22 unique passing checks**
for this slice. The unchanged bot firing helper and campaign code remain
guarded; this is not an offline-bot runtime regression pass. Fixture platform
boundaries and synthetic data do not prove actual asset loading or a full match.
HOST START/main dispatch and the post-RUN stop remain disabled. Still required:
guest sampling/sending and authoritative snapshots/events; human melee/grenade/
pickup ownership; damage stun/knockback; landing damage; aim-assistance parity;
remote sound/pose/camo effects; and actual match lifecycle qualification.
No SH-4 build, image, Flycast, console, DreamPi or WAN test has run for this slice.
The competing WSL workload still has priority; only small Windows-native checks
run serially on one CPU at BelowNormal priority.

**Next:** wire authoritative guest state and guest input sampling. Snapshot
weapon indices also denote inventory slots; keep their host mapping consistent.
Validate the complete two-player snapshot before committing its newest tick;
guest combat/items/recharge remain host-authoritative. Then finish
the listed human combat/event paths before enabling the online launch. Preserve
the required paired DCE demo and DCE/Flycast-to-native-OpenCE demonstration.

### Host remote controls checkpoint (2026-11-03, after d75ab719)

Validated slot-1 INPUT now reaches the production host movement consumer once
per match tick. It uses the real human capsule, player tag speeds/acceleration,
aim, held crouch, jump recovery and landing recovery. Online host ticks bypass
bot steering, navigation and firing. Respawn resets the remote motion/body;
malformed, stale or foreign-player input is rejected, silence releases controls,
and connection/physics failures leave through the error path. Guest match-rule
ticks return without advancing host rules; other guest authority paths remain
unfinished. The frame receiver drains once before simulation, not per catch-up tick.

The existing controller now exposes ticket-checked INPUT/SNAP sending, bounded
to 200 payload bytes, plus a valid-gameplay acknowledgement to stop RUN retries.
Negotiated link types fit the existing 48 B ticket padding. Online state is
128 B inside the existing 17,416 B bot-nav work union; compile-time size/alignment
checks prevent growth. **0 B added resident data, match heap, VRAM or AICA**;
the native body pool remains 3,604 B. Target text/stack and loaded-map budgets
are still unmeasured. SH4ZAM is already used by the wire-input codec and motion;
it is a math dependency, not a crossplay service or a setup blocker.

OpenCE trace: `source/input/input_abstraction.c:262-275` and
`source/units/bipeds.c:3831-3836` establish positive throttle j as left;
`source/game/player_control.c:1423-1431,1482-1485` carries held crouch/jump;
`source/units/bipeds.c:2208-2218,3050-3065,3914-3944,4027-4052` supplies jump
recovery, standing clearance and crouch behavior. Existing DCE player-motion
adaptations remain. Its local edge/toggle input still needs reconciliation with
held network controls; this slice does not establish complete human parity.

**Still disabled:** HOST START/main dispatch and the post-RUN stop. The remote
consumer is host-tested preparation, not an online game or a Flycast session.
Human weapon state, damage stun/knockback, landing damage/pose/sounds, guest
sampling/sending and authoritative snapshots/events still need wiring. Do not
substitute the bot trigger/aim-error path or let the guest resolve combat/items.

Evidence: **22 unique focused native checks PASS after affected-test reruns,
zero skips**, Windows Zig/Clang, one CPU/BelowNormal. The 22-check rerun passed
21 in 46.437 s; the remaining source assertion still expected a successful
exit on every leave. Updated it for error exits. Supplemental review caught
initial aim overwriting spawn facing before the first packet; fixed and covered
with nonzero facing plus neutral gravity. Both affected checks then PASS in
34.996 s. The real mover runs strict/fast-math room/ramp fixtures; local traces
still match campaign binaries and the pool remains 3,604 B. Real controller
checks exercise send roles, payload bounds, loading, stale tickets and link loss.
The extracted level fixture exercises production receive/poll/move functions,
but substitutes tag/actor lookup and does not execute production spawn/reset;
that lifecycle and the complete loop still need runtime qualification.

The full ten-shard suite, SH-4 build, Flycast, native OpenCE play and physical
DreamPi/WAN qualification remain pending. Formal Haiku review is unavailable;
supplemental source review does not fulfill that gate. The competing WSL build
is still active; no Halo WSL build, conversion, image or emulator was launched.

**Next:** add actual remote human weapon state using existing online storage,
then validated authoritative guest snapshots and guest input sampling. Keep
START blocked until the real consumer/authority path is connected. Finish the
DC paired demo, then the required DCE/Flycast-to-native-OpenCE demonstration.

### Remote human mover checkpoint (2026-11-03, after 39720458)

`amove_human_step` now runs the same player capsule/physics as the local player
in a reserved existing actor slot. Full aim, crouch, jump/fall displacement and
door/floor post-clips reach that slot, never the local player's state. Identity
changes or `amove_reset` start a fresh occupant; stale post-clips are ignored.
AI movement and idle gravity cannot advance a claimed human slot. Release it
with `amove_reset` before returning it to an NPC or corpse. The caller must also
reset its own movement/crouch/landing state on respawn.

OpenCE rechecked: `source/units/bipeds.c:664-689` chooses the capsule for every
player-owned biped; `:3775-3864` applies player movement tags to its controls.
Reusing the bot's sphere would not meet that behavior. This shares the existing
DCE player path, including its documented adaptations; it does not newly claim
complete OpenCE human parity. The match's remote control consumer is still unwired.

Cost: **0 B added body-pool/static data, heap, VRAM or AICA**. An existing kind
byte marks ownership; no extra player body or allocation. Target text/stack
cost and loaded-map budgets remain unmeasured. The native pool stays **3,604 B**
in both campaign and multiplayer test binaries.

Evidence: **7 focused native checks PASS, zero skips, 25.461 s**, Windows
Zig/Clang on one CPU/BelowNormal. The real mover runs room and ramp fixtures at
60/30/20/15 Hz, with jump, crouch, teleport and interleaved remote bodies; local
traces match campaign-only builds in both strict and fast-math configurations.
Lifecycle checks cover identity changes, respawn, stale post-clips, door/floor
helpers, invalid slots, disabled mover and release back to an NPC. Campaign
guards and local-path checks pass. The initial host fixture needed the same
memalign-to-malloc shim as existing collision tests; fixed before these results.
Campaign `actor_mover.c` preprocessing equals `39720458` after whitespace
normalization (SHA256 c72178a1d54b0c352505951fb6d7753c6409db130452d01f937efe3e743f56fa).
This is source identity, not target object identity. Two local-path checks also
pass after the documentation update; the local evidence log records the proof.
This is host evidence only. No SH-4 build, image, Flycast or hardware run.
Formal Haiku review remains unavailable and unfulfilled.

**Next:** put the online context in `mp_run_t`'s unused bot-nav work storage;
translate validated guest controls through `player_motion.h` and this human
mover at host ticks, retaining separate crouch/fall/velocity/landing state.
Wire actual human weapon state rather than the bot trigger/aim-error path.
Then consume authoritative snapshots on the guest, wire START/main dispatch,
and replace the explicit post-RUN stop only with real replicated gameplay.
Paired Flycast and native OpenCE play remain required. Another WSL build was
still actively compiling; no heavy Halo job or emulator was launched.

### Online load-ticket checkpoint (2026-11-03, after 89b6e907)

The menu-owned controller now issues one 48 B caller-owned ticket per LOAD:
agreed map/rules/score/seed/CRC, guest nonce, role and both wire-slot identities.
`mp_net_match_state` rejects a dropped/replaced connection or changed match;
stale cleanup cannot close the replacement session. `mp_net_loaded` is valid
only for a consumed current LOAD. It is idempotent after successful completion.
No extra session, controller state or worker was added.

`level_multiplayer_online` consumes the ticket and calls the real level loader
with the agreed settings. `level_view_match` waits after the final asset/setup
and HEAP boundary, before simulation. The wait services loading audio/network,
yields, accepts a fresh B/Backspace cancellation, and follows normal cleanup on
failure. Failed assets never announce LOADED. Offline entry points still use
the same loader with NULL ticket; online rematch cannot take the offline retry.

**Still not playable:** HOST START and main-loop online dispatch are not enabled.
After successful RUN, the new online entry currently unwinds with an explicit
"network player simulation is not connected" error; it cannot impersonate an
online match by running bots. This temporary stop must be replaced by the real
remote-input/snapshot consumer, then connected to HOST/JOIN and main dispatch.
Do not describe the loading entry or mock checks as a Flycast session.

Cost: **0 B added resident controller RAM, match heap, VRAM or AICA**. Ticket is
48 B stack, compile-time bounded; native controller remains 676 B. Wait uses a
temporary controls input and scalar locals; total target stack/text and loaded
map budgets are unmeasured. No map conversion, SH-4 build or image was run.

Evidence: **15 unique focused checks PASS, zero skips**, Windows Zig/Clang,
one CPU/BelowNormal. Initial 13-check selection had 12 PASS and a new fixture
compile error (missing menu types and disabled host assertions); fixed the
fixture with actual menu types and always-on checks. Seven affected checks
then PASS in 15.291 s. Production menu/controller tests run strict and fast-math
and cover host/guest tickets, 20.13 s live loading, rejoin during load, bad
tickets, link failure and cleanup; extracted production entry/wait tests cover
RUN, disconnect, failed assets, held/released B and keyboard cancel. Three final
entry/campaign checks PASS in 5.212 s (entry overlaps). Campaign level_view's
preprocessed source matches 89b6e907 byte-for-byte at DCE_MULTIPLAYER=0
(SHA256 e8e55e6295758ac7516c1e5f2811142c93f276217f569152c9b3fae2ab45587e).
This is host/source evidence only, not SH-4 object identity, a real asset load
or runtime acceptance.

**Next action:** reuse offline bot-only storage for online input/snapshot state,
pass the ticket into the frame receiver, drive host slot 1 from decoded input
and reconcile guest objects/vitality from validated authoritative snapshots.
Keep guest damage/death/respawn/items/scores authoritative to host and keep
sampling/sending out of fixed-step catch-up. Replace the temporary post-RUN stop
only with that real consumer, then wire the menu/main launch and paired runtime
path. Remaining human-body parity and reliable event gaps are listed below.
Then native OpenCE reliable join/settings/start and the opt-in adapter.

OpenCE source checked: `source/networking/network_client_manager.c:1702-1781`
creates objects then reports loaded, while its distributed client clock waits
for host updates; `network_server_manager.c:2449-2565` gates the start on loaded
machines. The DCE repeated-UDP barrier is the already documented adaptation.
Another WSL job was verified compiling/linking this turn; heavy Halo work stays
held. Formal Haiku review and current Scholar/Parity sessions unavailable;
version remains 0.5.5 with no image increment. All owned tests are terminal.

### Loading/frame service checkpoint (2026-11-03, after 96e124bd)

The production loading boundaries now pump the same session as the menu:
`loading_service.h` preserves the current audio callback, then services MP
networking. `loading.c` calls it on progress updates and 64 KiB read chunks;
`assets.c` calls it on tag-index chunks. Clearing/replacing audio does not remove
network service, and no saved callback needs restoring on load failure/retry.
`level_view` polls once at the MP frame head, before controls/simulation, outside
the fixed-step catch-up loop. Campaign builds have no network reference.

`mp_lobby_poll` accepts a frame-local gameplay receiver. INPUT/SNAP reach it only
after verification and RUN, with the current connection rebound before delivery;
READY, loading and reconnects cannot deliver into a stale match. The menu and
loading callers pass no gameplay receiver. The level's receiver is still the
next slice: these hooks do not yet apply snapshots or drive a remote player.

Cost: **0 B added resident controller RAM, heap, VRAM or AICA**. Native controller
still 676 B. Dispatch context is three pointers on the stack (12 B SH-4 fields,
24 B on the native 64-bit host); total target stack/text remains unmeasured.
No extra worker or session. The existing receive cap applies per call; no catch-up
send burst. Long raw reads/CPU-only work still need measured polling-gap coverage.

Evidence: **16 unique focused checks PASS, zero skips**, Windows Zig/Clang,
one CPU/BelowNormal. Original selection: 15 PASS and one fixture compile error
(missing DISC_UNBUFFERED define in the extracted reader, fixed). Seven affected
loader/campaign-guard checks then PASS in 4.472 s. Includes real production
menu/session over mock links with menu updates stopped for 20.13 s, alternating
audio/NULL service; real extracted loading_read with successful/short reads;
strict/fast-math delivery gates; audio/throttle/campaign isolation. No real disc
load, SH-4 build, full suite, Flycast gameplay or DreamPi evidence claimed.

**Next action:** connect the online role/load ticket to `level_multiplayer`,
consume LOAD once and finish LOADED/RUN before simulation. Then wire the host's
slot 1 to received action and the guest to authoritative snapshots. Source trace:
`level_view` controls/look/weapon updates are frame-based; `mp_level_tick` catches
up to `gameplay.tick`, so sampling and sending must not multiply during catch-up.
`mp_level_step` owns respawn/death/items/scores and bot decisions: guest must not
run those independently. Host slot 1 can reuse the first actor row, while guest
wire slot 1 maps to local player 0 and wire slot 0 to local actor 1. Reuse match
storage where possible; measure any text/stack growth on SH-4.

OpenCE trace (pinned source): `port/linux/game/network_distributed.c:2833-2872`
routes inputs; `source/game/player_queues_new.c:431-463,1096-1145` owns tick queues
and silence; `source/game/player_control.c:858-873,1403-1488` maps human controls.
Snapshots originate at `network_distributed.c:1355-1420`. Existing actor movement
is not full human parity: retain explicit work for inventory/pickups, swaps,
jump/crouch, melee, reliable deaths/spawns/scores and prediction. Those gaps must
be closed before the requested demonstration is accepted, not relabeled done.
HOST START remains disabled until that consumer exists. Native OpenCE reliable
join/settings/start and crossplay adapter follow. Another WSL workload remains
active; no Halo heavy job or emulator launched. Owned tests finished. Formal
Haiku review unavailable; campaign version 0.5.5, no new image or percent claim.

### Upstream follow-up checkpoint (2026-11-03, after 32289e0d)

Merged `feature/multiplayer` through `63232b14` on our ready/load checkpoint.
This carries upstream's networking merge history, VMU loadout/picker/save
migration, source shadow-proxy trim and corrected test stubs/pins. The tracker
conflict was documentation only: retain newer upstream rows and our F-PVP rows.
Our v3 barrier, explicit v1/v2 compatibility, codec fixes, admission worker,
modem rate policy and OpenCE spike remain. No second session owner was added.
Corrected NETPLAY_TEST_PLAN's stream calculation to the actual 37 B snapshot
entry and 4 B snapshot header; target throughput still needs measurement.

Verification: **31 focused checks PASS, zero skipped**, Windows native Zig 0.16 /
Clang 21.1, one CPU, BelowNormal, 66.417 s. Covers VMU renderer/wiring/Cortana,
menu/save migration, proxy source/row/parser, the held-weapon pin, production
lobby/menu, ready/load, legacy codec and private-path checks. No full suite,
font-pack overlap run, asset rebake, SH-4 build or runtime acceptance claimed.
The proxy change still needs its bake gate. Upstream VMU cost/offset numbers
are inherited reports, not a fresh measurement of this contributor branch.

Current step stays the real loading/frame pump and remote gameplay consumer,
then native OpenCE join/settings/start and its explicit adapter. The shared
machine still has another WSL workload and Flycast active; no Halo WSL job,
conversion, image build or emulator was launched. All owned tests finished.
Formal Haiku review remains unavailable; this is a pushed checkpoint, not a
finished gameplay feature. Version stays 0.5.5, no image increment.

### Ready/load barrier checkpoint (2026-11-03, after 2338e104)

The production lobby now exchanges actual verification readiness. Protocol v3
adds a 16 B PREGAME payload; explicit v1 and upstream-v2 compatibility keep their
old control layouts and cannot send or accept this new kind. No automatic
downgrade. `net_pregame.h` separates CHECK, READY, host-authorized LOAD, LOADED
and RUN. Only a verified pair permits host LOAD; each loader consumes it once.
Both loaders must finish before the host starts simulation. Guest waits for
host RUN and must then take authoritative gameplay time from snapshots.

Current-state retries use fresh packet sequence numbers at 250 ms intervals,
with immediate phase transitions. No burst after a stall. Payload includes the
guest nonce, match seed and map CRC; stale/wrong-instance messages cannot advance
the barrier. Rejoin resets ready/load state. A live but unfinished peer times out
60 s after the first machine finishes loading; silence still uses 15 s. The
two-human adaptation aborts instead of starting a solo game. Required loader
failure/cancel handling is BYE and unwind, never a fake LOADED result.

OpenCE trace at the pinned source: client `network_client_manager.c:2748-2788`
sends map-precache status; server `network_server_manager.c:5324-5345` gates begin
on it. Client `:1702-1781` creates objects then reports loaded; server
`:2449-2565,5412-5469` starts host simulation after loaded acknowledgments or
removes the 60 s holdout. Our transport adaptation is repeated bounded UDP state.
This is not an OpenCE wire-format implementation or proof of crossplay.

Memory: 24 B pregame state shares the opening-request union; native controller
remains **676 B** (play 636 B + 40 B), compile-time bounded. Added resident
controller RAM, heap, VRAM and AICA are **0 B** for this slice. Wire calculation:
16 + 10 + 28 B, up to four steady packets/s = 216 B/s per direction plus
keep-alives; transitions send immediately. Target text/stack and total loaded
game budgets remain unmeasured. Existing admission worker cost is unchanged.

**Next action:** expose the same controller to the MP match, compose a network
pump with `loading_set_tick`/asset read callbacks, and poll once per rendered
frame before simulation. Hook sites: `level_multiplayer`, `level_view` after
load and at its loop head; preserve all loader exits/retries/audio callbacks.
Chunked callbacks do not cover long raw reads or CPU-only load work; measure
the longest polling gap. Wire the remote player/input/snapshot path before
enabling HOST START. The barrier currently has no level-loading consumer, so
the menu remains deliberately unplayable; this is a source checkpoint only.
Then complete native OpenCE reliable join/settings/start and the opt-in adapter.
Resource hold, formal Haiku review, target/full-suite and runtime gates remain.

Verification: **15 unique targeted checks PASS, zero skipped** on Windows
Zig 0.16 / Clang 21.1, one CPU / BelowNormal. The 13-check protocol/lobby/menu/
campaign-source selection passed in 44.695 s; timeout/lifecycle strict and
fast-math plus two private-path checks passed in 13.901 s (two overlap).
Tests cover lost LOAD/RUN, no premature/double load, 19.8 s live loading,
60 s timeout cleanup, rejoin with no BYE, stale nonce/map/seed, malformed state,
clock wrap, legacy handshakes and original v1 codec bytes. An initial fixture
incorrectly expected rejoin readiness before its deliberately slow map check;
it now asserts the wait and eventual readiness. This is mock-link/state evidence,
not a real asset load or playable session. No Halo process is left running.
Campaign version remains 0.5.5; no new Scholar/Parity estimate or image increment.

### Earlier upstream integration checkpoint (2026-11-03)

Integrated upstream multiplayer `5a23bd3415cdbe6639cf69d02dfa530f8bdc9133`
on top of our pushed `cc898cad` checkpoint, retaining both histories. The newer
HOST/JOIN pages, link reuse, player metadata, reconnect handling and codecs are
the base. Our discovery/transport tools, manifest reader/worker, codec float
fixes and conservative modem policy remain. Crossplay is still unwired in the
game; this merge does not claim a playable session.

One `menu_net.c` controller now owns `mp_lobby`; the old `main.c` polling path
is removed. It verifies boot/map bytes asynchronously, preserves upstream
Slayer/Team Slayer lobby options on the 13 CE maps, assigns guest slot 1, and
rejects unsupported metadata. B cancels/reaps a check while retaining an open
link; offline START waits for link and worker cleanup. Network START stays dim.
Strong implementation symbols fix the Windows/Clang weak-callback link failure;
menu-only builds retain optional hooks. The v2 menu never silently downgrades;
v1 compatibility is explicitly selected before the first packet.

Final targeted test union: **80 tests, 72 PASS / 8 SKIP** (Windows native
Zig 0.16 / Clang 21.1; one CPU, BelowNormal). Modules: `test_net` (17 with
`test_pvp_probe`), `test_mp_lobby`, two menu cases from `test_mp_engine`,
`test_net_manifest_reader`, `test_pvp_manifest`, `test_mp_makefile`,
`test_no_local_paths`, `test_opence_discovery`, and `test_menu_text_pass`.
Initial menu failures were corrected and their tests rerun; no failures remain
in that union. The three oracle cases pass using the existing pinned OpenCE
reference executable; that is native codec evidence, not a fresh OpenCE game
session. Skips: seven GNU-make checks (make absent), one real-symlink check
(Windows privilege absent). No full-suite, SH-4 or physical acceptance implied.
After final menu wording and documentation corrections, nine overlapping menu
renderer/text and private-path checks passed again (130.297 s); the unique union
remains 72 PASS / 8 SKIP.

Native sizes: controller 676 B, containing the 636 B upstream play state plus
40 B admission request/control state; session 128 B. This replaces the old
568 B controller instead of retaining two controllers. Worker still has one
temporary 16 KiB stack, file-stream heap and <=64 B target static estimate;
VRAM/AICA addition 0 B. Target text/stack, RAM offset and load-budget
qualification remain open.
Version stays 0.5.5: no campaign-progress evidence or image increment. Scholar/
Parity campaign estimates were unavailable in this session; none were invented.
Formal Haiku review remains pending (required reviewer unavailable).

Recovery: no Halo process/build is left running at this checkpoint. Other WSL
and Flycast jobs were observed active; keep the resource hold and all recurring
automations stopped. Recheck those jobs before any Halo build or emulator run.
Next source slice: trace synchronized pregame ready/start and carry the single
controller into network match loading; keep polling during load and refuse
mismatched rules/data. Then wire host-authoritative remote input and guest
snapshots, reliable combat/match events, and leave/rejoin; preserve offline bots.
Complete the native OpenCE reliable join/settings/start spike and default-OFF
CROSSPLAY mode on this new base. Automatic manifest staging, full sharded tests,
SH-4 build/campaign identity, memory gates, paired Flycast and physical DreamPi/
WAN evidence still stand between this checkpoint and the playable demo goal.

### Admission checkpoint before upstream integration

Added DPM1 producer, strict streaming C reader and MP-only worker. HOST checks
the actual boot executable and selected CE map before listening. JOIN checks its
boot executable before HELLO, then verifies the host's map after WELCOME while
continuing network polling. Missing/corrupt data, mismatched fingerprints and
unsupported slot/map/Slayer/score offers refuse admission. No match launches yet.
CRC32 fingerprints detect accidental mismatch; they are not authentication.

Producer: `python -m tools.net.pvp_manifest <staged-disc-root> beavercreek` (or
another CE folder). Run after final staging, before packing an image; repeat for
each network map. Exclusive output refuses existing/stale manifests. Immutable
staging is required. Includes the selected map recursively and shared root BIN/PAK
files; excludes executable/marker files handled separately. Required map files:
map.bin, mpgame.bin, weapons.bin, tagindex.bin and bsp/<map>.dcc. No private data
was converted, staged or packaged in this checkpoint. Automatic build-stage
generation still needs integration after the upstream merge.

Reader checks paths, order/duplicates, required entries, length/CRC and each
actual file. Boot bytes come from /cd/1ST_READ.BIN, salted with size and DCV1,
instead of the old version-label hash. The worker yields between 2 KiB reads;
blocking disc latency never runs on the frame thread. Cancellation waits for
worker completion before another job or leaving the page. No cache survives a
session, and media must remain unchanged between validation and loading.

Host evidence: 38 selected tests, **30 PASS / 8 SKIP**, 15.049 s. Skips: one actual
symlink test (Windows privilege unavailable) and seven GNU-make dry-run checks
(GNU make absent). Parser/producer agreement, file mutation, malformed manifests,
cancel/reopen and actual production-worker lifecycle over Windows threads pass.
Lobby strict/fast-math tests cover mismatched data, unsupported offers, cancel
before dial, and >15 s map verification while keep-alives maintain the session.
The Windows thread shim is not KOS ABI/scheduling or hardware evidence.

Cost before target measurement: lobby 560 -> 568 B in host harness; parser 152 B
temporary; worker <=64 B static on SH-4, one temporary 16 KiB thread stack plus
KOS thread/FILE allocations; read buffer 2 KiB is inside that stack. VRAM/AICA 0 B.
The worker is reaped before starting gameplay. SH-4 text/stack/memory offset,
campaign object identity, physical timing and Haiku review remain pending.
Campaign evidence/version unchanged at 0.5.5; no image was built or booted.

## Persistent demo goal (2026-11-03)

The user requested a persistent goal until a playable demo exists. The active
thread goal now targets this Halo PvP work, replacing the old blocked RE4
objective without claiming RE4 completion. Goal readback confirmed ACTIVE.
No token budget was requested. Recurring monitors and progress emails remain
stopped; this goal does not reinstate them.

Completion requires **two actual DCE instances playing a complete Slayer match
on one small CE map**, with matching build/map/rules, host/join, spawn, movement,
firing/damage, score, death/respawn, match end, rematch and leave/rejoin. Preserve
offline bot matches. Deliver reproducible private demo instructions/package and
paired runtime evidence; source, host tests, SH-4 build and runtime acceptance
must stay distinct. Discovery and synthetic traffic cannot close this goal.
Physical-console, modem and WAN acceptance remain separate gates. the maintainer's
2026-11-03 clarification makes **DreamPi compatibility mandatory for DC mode**;
a BBA/Flycast demo alone cannot close that compatibility requirement.

Priority is the DC baseline: trace and wire menu -> session -> gameplay in
bounded slices, test faults and lifecycle, then validate actual paired runtime.
S2 discovery is a checkpoint only. Complete reliable native join/settings/start
feasibility and then the required OpenCE crossplay demonstration on top of the
DC gameplay integration. The latest direction above supersedes the earlier
optional-crossplay stopping point.

**Current step:** upstream `5a23bd34` is integrated in `2338e104`. The one
`menu_net` controller now adds v3 readiness/load synchronization while preserving
explicit v1/v2 compatibility. Next wire the controller through actual loading
and frame updates, then remote-player gameplay; keep START disabled until that
path exists. No new SH-4 image, Flycast play or physical DreamPi evidence yet.

## Starting point

Start from `origin/feature/networking` at `50b155978318fd1073e45d36b32d292f38ecff50`.
It supplies the DC UDP protocol, KOS BBA/modem backend, and session driver.
The host/join menu and match loop do not call that driver yet. Offline bots
and a compiled networking layer do not establish two-human gameplay.

After committing and pushing this plan, integrate the six newer multiplayer
commits through `origin/feature/multiplayer` at
`729a759220dcc9a82fd04ed5087a4722826d0ec8` before gameplay wiring. Recheck tips,
review the merge, and retain both parent histories. Do not merge campaign/main
changes opportunistically. Work in an isolated checkout; preserve other lanes.

### Upstream refresh (2026-11-03)

Historical pre-merge inspection. The integration checkpoint at the top supersedes
the pending merge, placeholder CRC and uncommitted-manifest statements below.

Fresh origin fetch found `feature/multiplayer` at
`5a23bd3415cdbe6639cf69d02dfa530f8bdc9133` (16:47 EST), with 16 commits absent
from our `28d73dc1` checkpoint. Our branch has eight commits absent upstream;
its local and origin tips matched exactly at this check. The old
`feature/networking` remote ref was deleted; current upstream network work is
on `feature/multiplayer`. GitHub returned no open PRs and no Actions runs.

Read upstream `docs/archive/multiplayer/NET_START_HERE.md` before further work:
it contains HOST/JOIN/LEAVE UI, session-nonce reconnect handling, input and
snapshot codecs, a native UDP demo, and the proposed guest-body integration.
The handoff explicitly says the network match loop, prediction and reliable
game events are not wired. Its host tests and compiled transport do not establish
two-human gameplay or console acceptance.

A `git merge-tree --write-tree --name-only` preview (no checkout/index change)
reported conflicts in seven files: GAME_GUIDE, multiplayer INDEX, menu.c,
menu.h, menu_draw.c, mp_menu_test.c and net_play_test.c. Even auto-merged files
need semantic review: upstream has a separate menu network owner and changes
the net_play API. Do not run both lobby drivers against the one link.

Upstream changes NET_PROTO from 1 to 2, HELLO from 6 to 23 payload bytes, and
WELCOME from 12 to 27. The 10-byte header and 200-byte ceiling remain. v2 adds
player metadata and a reconnect nonce and explicitly refuses old versions;
it is not v1 wire compatibility. Review/reconcile this boundary before an
integration build instead of silently adopting v2 or duplicating its codecs.
Map CRC is still zero in upstream menu_net_host, so map/rules admission remains
necessary whichever lobby is retained. Keep our uncommitted, host-only manifest
builder/tests intact while reconciling the base; no runtime consumer is wired yet.

Independent source-snapshot check: `tests.test_net` ran ten tests in 88.919 s
on Windows, one CPU / BelowNormal, using the available Zig 0.16 / Clang 21.1
shim. Eight passed; input and snapshot tests errored compiling their fast-math
variants (`-Wnan-infinity-disabled` promoted by `-Werror`). Their strict variants
had passed. Rechecking only those two fast-math harnesses with that diagnostic
disabled, without changing upstream source, produced one failed non-finite
sanitization assertion each (`net_input_test.c:53`, `net_snap_test.c:98`). Do not
count this as a green upstream run, or as a proven SH-4/GCC runtime defect.
Reproduce with the intended GCC toolchain before target acceptance. The source
correction and its host evidence are recorded below. No full game build, image
or emulator was run.

### Codec checkpoint and DreamPi requirement (2026-11-03)

Imported INPUT/SNAP headers and their tests from upstream `5a23bd34` (original
codec commit `b85fe089`, follow-up `bbde2966`). Existing v1 control packets remain
byte-identical: HELLO 6 B, WELCOME 12 B, header 10 B, payload cap 200 B. The codec
tests exchange them through the existing v1 session, including loss, duplicates,
reordering, match reset and leave/rejoin. These are synthetic peers, not a level.
The upstream v2 menu/metadata/nonce changes remain unmerged; neither branch can
be advertised as interoperable with the other. Build/map admission still needs
real fingerprints instead of the lobby's placeholder map CRC.

The non-finite failure also reproduced with runtime integer bits copied into
float fields, so it was not only a NAN/INFINITY literal fixture problem. Read
integer bits from struct storage before passing a value to float math; sanitize
invalid action/snapshot fields to zero, retain raw received-position rejection,
and clamp velocity/vitality before scaling to prevent finite overflow. Keep
valid-value rounding and layouts unchanged. Also make the input-silence clock
subtraction unsigned before its signed age comparison. OpenCE reference remains
`899219cc0a14b03bc12f0517a1e9ee4c37158af8`: `distributed_action_valid`,
`distributed_add_new_ticks`, `update_server_handle_distributed_input` in
`source/game/player_queues_new.c`, and `distributed_vector_pack`,
`distributed_vitality_pack`, `distributed_angle_pack` in
`port/linux/game/network_distributed.c`.

`python -m unittest -v tests.test_net`: **11 PASS**, 44.359 s, native
Zig/Clang 21.1, one CPU / BelowNormal. Codec and v1-exchange harnesses passed
both strict and fast-math builds. Only Clang's diagnostic about SH4ZAM's unused
INFINITY declarations is disabled; assertions and fast-math remain enabled.
Real GCC/SH-4 compilation and physical runtime remain pending. This is a
checkpoint, not completed networking or a substitute for the required review.

Checkpoint regressions: **13 PASS**, 35.725 s, covering `tests.test_mp_lobby`,
`tests.test_pvp_probe` (two OS processes with real loopback UDP),
`tests.test_menu_scope`, the MP menu-page test and `tests.test_no_local_paths`.
Together with the 11 network checks, 24 targeted tests passed. These do not
replace the full sharded suite or target gates. No campaign gameplay evidence
changed; version remains 0.5.5, with no image/build-number increment.

`src/net_rate.h` supplies a caller-owned scheduler: 30 Hz INPUT/SNAP only when
both ends are known BBA; otherwise 15 Hz INPUT and 10 Hz SNAP, while simulation
stays at 30 Hz. Unknown peer type is conservative: v1 WELCOME has no host-link
field. No catch-up burst after a stall. Tests cover mixed/unknown links, repeated
ticks, wrap and reset. This policy is **not wired into gameplay yet**. For two
players, stream traffic is 1,450 B/s including session headers, or 2,150 B/s with
IPv4/UDP headers, both directions combined; PPP framing, control and reliable
events are extra. See NET_PROTOCOL's exact table; these are calculations, not
measured modem throughput.

Caller-state estimates: input guest 8 B, input host 52 B, snapshot guest 8 B,
rate scheduler 8 B per outgoing stream. Headers allocate no global storage or
heap; no new VRAM/AICA. They are not wired into the game yet, so final resident
text/stack and the integration's memory offset must be measured on SH-4 before
acceptance; upstream text numbers do not establish this branch's budget.

| Required DreamPi check | Evidence needed before compatibility is accepted |
|---|---|
| Physical link | Actual Dreamcast modem + working DreamPi, compatible USB modem/phone wiring and saved ISP settings; record dial/PPP success and assigned console address |
| Peer matrix | DreamPi-to-DreamPi and mixed DreamPi/BBA; exercise each host role with identical build/map/rules and paired logs |
| Complete match | Same Slayer acceptance as the baseline, plus input responsiveness, traffic/ring-drop counts and frame-time evidence with PPP active |
| Lifecycle | Cancel dial, absent carrier, dropped line, explicit reconnect, leave/rejoin, rematch without redial; three open/close cycles with recovered heap |
| Memory and pacing | End-load heap >= 2 MiB, VRAM reserve >= 448 KiB, UPFAIL 0; measure PPP CPU share and frame starvation, no per-packet serial logging |
| WAN separately | Verify host reachability and a narrowly scoped UDP forward to the console's assigned address where needed; no router configuration changes are implicit |

DreamPi supplies the dial-up bridge, not a Halo protocol adapter. Its official
[port-forwarding code](https://github.com/Kazade/dreampi/blob/master/port_forwarding.py)
targets the Dreamcast address and currently does not list our UDP 5150/5151.
Do not assume automatic port opening or forward to the Pi's management address.
Hardware availability and an agreed test window are runtime prerequisites;
independent code and host validation continue while those gates are pending.

Upstream's multiplayer-only build support is already in this branch via
`de5bc205`: `tools/build-game.ps1 -Content multiplayer` skips campaign-map baking;
`make mp-elf` rebuilds the MP executable without baking maps. Follow
[MULTIPLAYER_BUILD.md](../../MULTIPLAYER_BUILD.md) for prerequisites/staging.
This avoids unnecessary campaign conversion but does not lift the current WSL
resource hold or establish the upstream quoted build time on this machine.

## Two modes

| Mode | Initial peers | Compatibility contract | Acceptance |
|---|---|---|---|
| DC baseline | Two instances of Halo DCE, first Flycast/BBA, then physical Dreamcast | Preserve `src/net_proto.h` v1 control packets, build check, 200-byte payload ceiling and existing link lifecycle; no OpenCE bytes on this connection | Join, matching map/rules, spawn, move, fire, damage, score, death/respawn, end, rematch, leave/rejoin |
| OpenCE crossplay (experimental) | One DCE client and one native OpenCE PC host | Separate adapter and explicit opt-in. Pin an OpenCE revision and network version; reject unsupported versions/maps/rules before loading | First a real OpenCE handshake, then a shared-map movement test, then a complete two-player Slayer round |

DC mode is the supported baseline goal; crossplay must never silently replace
its protocol or make it depend on a PC service. Preserve offline bot matches.
Initially support two humans, one small CE map and Slayer, without bots or
vehicles in the network match. Broader player counts and modes need new gates.
Do not call the existing transport or the first spike a playable baseline.

User UI requirement (2026-11-03): add a **CROSSPLAY** toggle to NETWORK, default
**OFF** (DC v1 only); **ON** explicitly selects the experimental OpenCE adapter.
Keep it unavailable until the pinned adapter passes join/settings/start and
shared-map gameplay checks. Do not silently auto-detect/switch protocols or
change mode during an open connection. Unsupported version/map/rules must produce
a clear refusal. Use existing repo menu terms, list/card/footer, themes and
controls; update GAME_GUIDE and CONTROLS when enabling the toggle. The current
connection-only lobby does not expose a working crossplay option.

For DC peers, retain explicit build/map/rules checks and documented failures.
Existing v1 build equality is stricter than future wire compatibility; do not
remove it just to make differing builds join. Future extensions need versioned
capability negotiation and deliberate old-peer refusal, not an implicit fallback.

## OpenCE reference and feasibility boundary

Pin the locally inspected OpenCE revision
`899219cc0a14b03bc12f0517a1e9ee4c37158af8` (network version 41 in
`port/linux/include/halo_port_limits.h`). Revalidate at any revision change.
OpenCE on Windows, Linux, Android and web has its own crossplay. SteamOS can use
its portable Linux build; native macOS is listed as work in progress.
This does not establish interoperability with DCE, retail Halo PC/Custom
Edition, MCC, Xbox system link, or Xbox Live. Those are not initial targets.
Custom Edition map support is not retail-client protocol support.

Reference paths relative to the OpenCE root:

- `port/linux/NETCODE.md`: host-authoritative distributed simulation, prediction,
  version checks, join and replication. Retail lockstep is not the PC port model.
- `source/networking/network_game_protocol.h`: ports and rejection reasons.
- `source/networking/network_connection.c`: reliable/unreliable endpoints.
- `source/networking/network_client_manager.c`: join acceptance and start path.
- `source/networking/network_messages.c`: message formats/serialization.
- `port/linux/game/network_distributed.c`: authoritative state updates.

DCE v1 is a different wire protocol, despite sharing port numbers. A gateway
alone cannot reconcile different collision, movement, weapon rules, object/tag
identities, map checksums, tick timing or state ownership. Prefer a bounded
OpenCE-side adapter if a direct DCE implementation exceeds its memory/CPU budget;
that would require a modified OpenCE host and must be labelled as such.
Do not add a second full simulation or WebRTC stack to the Dreamcast as a shortcut.

## Ordered iterations

| Step | Deliverable | Pass condition | What it does not prove |
|---|---|---|---|
| S0 | This plan committed and pushed | Remote branch SHA equals local commit | Any runtime functionality |
| S1 | Windows/Linux host harness using the actual DCE C session code over loopback UDP | Handshake, payload exchange, wrong-build refusal, leave/rejoin and existing fault tests pass; baseline header unchanged | Flycast, KOS, modem or gameplay |
| S2 | OpenCE compatibility probe and source-pinned protocol contract | Establish the real discovery/join boundary, version refusal, and the smallest adapter requirement; retain reproducible commands/results | Crossplay until an actual OpenCE peer participates |
| S3 | Two isolated Flycast instances using BBA | Paired logs identify both builds; correct network setup and bidirectional traffic | Console or WAN acceptance |
| S4 | DCE baseline 1v1 Slayer | Full match lifecycle above, packet faults, no game-thread blocking, no offline regression | OpenCE crossplay |
| S5 | OpenCE shared-map spike | Actual OpenCE host plus DCE client: join, two positions, movement, shot/damage and respawn agree | All maps, modes, Internet service or retail Halo compatibility |

Stop expanding crossplay after a failed feasibility gate; record the exact
missing layer and keep DC baseline progress independent. A synthetic PC endpoint
or replay fixture must be labelled synthetic, never an OpenCE interoperability pass.

## Verification and budgets

- Host-only tools/tests add **0 B to Dreamcast RAM, VRAM and AICA**, because they
  are outside the game build. Any later linked code must report measured text,
  data, BSS, peak heap, per-tick CPU and bandwidth before admission.
- Preserve end-load heap >= 2 MiB, free VRAM >= 448 KiB and UPFAIL=0. Existing
  networking estimates are not fresh hardware measurements.
- Test loss, reordering, duplication, truncation, invalid endpoints, version/build
  mismatch, disconnect, timeout, clock/sequence wrap and reconnect. Keep bounded
  receive work, queues, payload sizes and retry duration; no per-frame logging.
- BBA first. Retain modem code and its lower rate budgets; no modem acceptance
  without a physical Dreamcast/DreamPi test. Do not raise its packet ceiling.
- Two Flycasts need isolated configs/save data. Disable DCNet/UPnP for the local
  spike, verify routing/NAT rather than assuming emulator netplay supplies it.
- Targeted protocol tests first. The full suite, when required, uses ten shards.
  Source, host tests, SH-4 build, Flycast, hardware and WAN evidence stay separate.
- The initial spike needed no asset conversion or image. The persistent demo
  now includes the necessary private build/package once resource and build gates
  permit it. Visible-look changes, SD writes, public releases/servers, recurring
  schedules and main merges still require their existing authority/gates.

## Checkpoint and handback

After each bounded iteration: update the corresponding `FEATURE_GAPS.md` row
and this result table, run relevant checks, inspect the exact diff, commit owned
files only, push `origin feature/pvp-modern` without force, and verify the remote
SHA. Never push private assets, paths, configuration, credentials or raw dumps.
Campaign version stays unchanged: networking probes add no campaign progress.

| Date | Step | Evidence | Status / next action |
|---|---|---|---|
| 2026-11-03 | S0 | Plan commit `9bf5e203` pushed and remote SHA verified | COMPLETE; no runtime claim |
| 2026-11-03 | Integration | Multiplayer tip `729a7592` merged without conflicts in `b685e3cd` | Source merge only; combined game build/boot not tested |
| 2026-11-03 | S1 checkpoint | Probe implementation pushed in `7148f8ab` before running it | Superseded by the validation row below; checkpoint retained for recovery |
| 2026-11-03 | S1 validation | Windows x64, Zig 0.16.0 / Clang 21.1.0: 21 selected tests, 14 passed, 7 skipped (GNU make absent), 0 failures, 5.877 s | Host UDP transport PASS, including two-process rejoin and build/map rejection; no game/Flycast/console/OpenCE proof |
| 2026-11-03 | S2 inspection | DCE DN v1 versus OpenCE message header, discovery decode, advertisement version and reliable join inspected at the pinned source | Different wire formats confirmed; actual OpenCE discovery/handshake is the next implementation step |
| 2026-11-03 | S2 codec | Windows Zig/Clang built six unmodified OpenCE codec C units at the pinned revision; Python search bytes match C encoding and decode through C; C advertisements decode in Python | 33 selected tests PASS, 0 skipped, 7.467 s, including 19 discovery tests; synthetic fixture/socket tests are not an OpenCE host |
| 2026-11-03 | S2 pre-host endpoint | Probe against loopback port 5150 returned exit 1, no UDP listener, join_attempted=false | Correct failure before starting a host; superseded by the live discovery row |
| 2026-11-03 16:43 EST | S2 live discovery | Exact pinned CI Windows release, OpenCE build-337/network 41, replied on loopback: Blood Gulch, dedicated/distributed, 2 slots, 0 players; one search, 15.0 ms response | Live discovery PASS; server status confirmed lobby and next Slayer/Blood Gulch; quit exited 0. No join or gameplay attempted |
| 2026-11-03 | Review | Required fresh Haiku review attempted using the installed Claude CLI; returned `Not logged in` before inference | Independent review PENDING; self-inspection and targeted tests do not replace it |
| 2026-11-03 | Persistent demo goal | Replaced the blocked RE4 objective using the supported goal API; native goal readback ACTIVE | DC playable baseline first; next menu/session/gameplay wiring; no new runtime claim |
| 2026-11-03 | DC lobby | Actual menu calls mp_lobby -> net_play -> net_proto; 13 targeted Windows checks PASS, including delayed cancel, refusal, timeout, leave/rejoin, offline setup and both existing themes through a synthetic-width recording sink | CODED, no SH-4 build/boot; map admission, ready/start and gameplay replication next; Haiku review still pending |

### DC lobby checkpoint

Historical first-lobby checkpoint. The later admission and upstream-integration
checkpoints supersede its NETWORK page, main-loop ownership, version-string
fingerprint, zero map CRC and memory figures. Preserve these as earlier evidence,
not current instructions.

`src/mp_lobby.h` is consumed by the MP-only title loop, once per frame after
`menu_update`. NETWORK uses the existing list/card/footer, HOST/JOIN terminology
and FEET FIRST / DOSSIER themes; no custom palette or parallel UI framework.
The original START continues to launch offline bots. Lobby cancellation polls
the asynchronous close to completion, including cancellation during a modem dial.
Errors are preserved for the player; failed joins do not redial automatically.
The peer build ID hashes the existing stable `halo_version_long()` string.

The OpenCE reference at the pinned revision is
`source/networking/network_client_manager.c:network_game_client_accepted_into_game`
(1888-1945): acceptance enters pregame and requests settings. Accordingly, this
slice reports a connection and never treats WELCOME as permission to start a
match. Map CRC is still zero, so map identity is **unverified**; this is an
explicit next gate, not a checksum acceptance or gameplay compatibility claim.

Measured Windows structure sizes: lobby 560 B (net_play 556 B plus 4 B control),
menu 4472 -> 4568 B (+96 B per copy). Main has one menu plus the existing frame
cache copy: 752 B combined increase, plus a 4 B build ID; transient renderer
stack and linked text/rodata still need target measurement. Added heap allocation
0 B, VRAM 0 B, AICA 0 B. Opening the existing KOS link still has its own roughly
132 KiB admission minimum; no claim that the full loaded-map memory gates pass.

Native campaign-off objects for menu.c, menu_draw.c and menu_cache.c retain
identical non-debug sections and relocations against the pre-lobby checkpoint.
Complete COFF files differ in source debug checksums. This is native isolation
evidence, not the required SH-4 object comparison. main.c's integration is
MP-guarded and checked by tests.test_net. Real-font layout, target build,
paired Flycast and physical-console checks remain pending under the existing
resource/runtime gates; synthetic text widths do not establish pixel QA.

Reproduce the scoped checks with a host compiler in CC and SH4ZAM set:
`python -m unittest tests.test_mp_lobby tests.test_net tests.test_mp_engine.MpEngineHost.test_mp_menu_page tests.test_menu_scope`.
The shared mock link is in tests/net_link_mock.h and also drives the existing
net_play tests. No game assets are used in these checks.

### Host-probe reproduction and resume constraints

Fetch and check out `origin/feature/pvp-modern`; do not resume from main or
feature/networking. The active contributor checkout is native Windows. Another
WSL build has priority: **do not start Halo WSL jobs, asset conversion, image
builds or two Flycasts while it is active**. No recurring automation is authorized.
Use one CPU core and below-normal priority for the small Windows host checks.

The earlier S1 receipt below used two OS processes, `src/net_proto.h`, loopback UDP sockets,
and a synthetic marker payload. The C bridge is a host-only shared library.
Build hashes and fixture CRCs are synthetic; no player simulation is present.
All five new tests passed: data/leave/rejoin, build rejection, map rejection,
foreign/oversized packets, and a bounded silent-peer deadline. Existing
`tests.test_net` passed all seven tests, including C compiled with strict and
Dreamcast math flags; it supplies deterministic loss/reorder/duplicate/clock/
sequence cases. Two private-path tests passed. Seven GNU-make dry-run tests
were skipped, so combined campaign/MP build-rule execution is still pending.
The first UDP run caught Windows WSAEMSGSIZE on an oversized packet: the probe
now drops only that specific error and keeps listening. DC source is unchanged.

Compiler: any working host GCC, or this repo's `tools/cc_shim` with Zig.
Set `CC` to the compiler executable, then run serially:

```text
python -m unittest tests.test_net tests.test_pvp_probe tests.test_mp_makefile tests.test_no_local_paths
python tools/net/pvp_probe.py build --cc <host-compiler> --output <owned-scratch>
python tools/net/pvp_probe.py host --library <built-library> --sessions 2
python tools/net/pvp_probe.py guest --library <built-library> --peer-port <ready-port>
```

Run the guest twice to complete the two-session host probe. Endpoint tools bind
loopback only and stop at a deadline; do not use them as a game server. Resume
the DC menu/session/gameplay wiring under the persistent demo goal above. S2's
reliable join/settings/start boundary is required by the latest crossplay goal;
its codec and live native discovery are tested, but no DCE player has joined. With GNU make,
also run the seven deferred dry-run checks
without invoking a full build. Complete the required Haiku review when that
reviewer is available; do not silently substitute a different model. Campaign version
unchanged; new tooling adds 0 B to Dreamcast RAM, VRAM and AICA. The merged
upstream multiplayer changes have not been newly budgeted or booted here.

### S2 source findings and next experiment

At the pinned OpenCE revision, `source/bungie_net/common/message_header.h`
defines a 16-bit header carrying size/type/flags, whereas DCE expects its
10-byte DN header. `source/memory/data_packet_groups.c` appends a message-kind
byte; `source/memory/data_packets.c` handles the packet-definition version.
That per-message codec version is distinct from network version 41: do not
substitute one for the other.

`network_game_server_handle_datagram` in
`source/networking/network_server_message_handler.c` accepts discovery/ping
packets through the OpenCE decoder. Its advertisement writer places the native
network version and distributed-simulation flag into reserved advertisement
bytes. A discovery response alone is not an accepted player connection.
The join/settings/start sequence still uses the OpenCE connection/message
machinery, not a DCE HELLO/WELCOME exchange.

Implemented `tools/net/opence_discovery.py`: 16-byte search, exact 280-byte
advertisement parser, codec version 1 / discovery version 2 / native network
version 41 checked separately. Outer header and search shorts are big-endian;
the 276-byte advertisement is raw little-endian. Nonce and source endpoint
must match. Bad lengths, types, flags, text and counts are rejected. One IPv4
loopback endpoint only, ephemeral client port (upstream replies directly), at
most three searches, bounded timeout and 256 received datagrams. Output excludes
keys/join tokens and explicitly says discovery only, peer identity unverified,
join not attempted. No game code or Dreamcast memory cost.

`tools/net/build_opence_reference.py` reads exact pinned Git objects into owned
scratch; it compiles the upstream encoder, decoder, packet tables, byte-swapping
and header routines unchanged with a small cseries host-services shim. The C
oracle extracts upstream structs and asserts their 32-bit layout/offsets. The
fixture `tests/fixtures/opence_discovery_v41.json` is synthetic C-generated data,
with source SHA-256 receipts, not a network capture. Reproduce on Windows with
the repo's Zig/Clang host compiler (32-bit executable, no WSL):

```text
python -m tools.net.build_opence_reference --source <OPENCE_SOURCE> --cc <host-compiler> --output <owned-scratch>
```

Set `OPENCE_REFERENCE_EXE` to that scratch directory's `opence_reference.exe`,
and `CC` to the host compiler. Then:

```text
python -m unittest tests.test_opence_discovery tests.test_net tests.test_pvp_probe tests.test_no_local_paths
python -m tools.net.opence_discovery --host 127.0.0.1 --port 5150 --timeout 3
```

Without `OPENCE_REFERENCE_EXE`, three upstream-oracle tests are explicitly
skipped; the fixture/parser/socket checks still run. Exit 0 from the probe means
an advertisement only, 2 means unsupported version/platform/netcode, and 1 means
timeout/invalid input/transport failure. No network response is never success.

### Live native peer receipt and next gate

The exact revision had a Windows release in
[upstream CI run 41265016350](https://github.com/OpenCommunityEdition/OpenCE/actions/runs/41265016350),
artifact `13066399472` (`halo-windows-release`, 15,337,057 bytes). The downloaded
archive matched GitHub's advertised SHA-256:
`f37fa51edc72e0c99526bf6497318f26da880c19296d875a27b568bc76386618`.
Its `halo.exe` SHA-256 is
`84c5f97deac43be11b8672fecc16e40dd8a94f8d28080c7f8ae299e22bb68774`;
`--version` returned `OpenCE build-337 (network version 41)`.

The actual host ran 16:43:34-16:43:41 EST with one CPU affinity bit, BelowNormal,
headless, isolated config/saves/logs, and only private UI/Blood Gulch maps copied
from the owner's Xbox disc (36,716,544 bytes total; no conversion). The probe
received a matching nonce/source advertisement in 15.0 ms after one search;
this is discovery round-trip evidence, not a gameplay latency measurement.
The host's own status said lobby, next Slayer on Blood Gulch, internet play off.
The early lobby advertisement had engine_type=0, map_version=0 and score=0:
do not treat those as negotiated rules or a verified map checksum. The reliable
settings/start exchange still has to establish those before gameplay.
The host accepted `quit`, exited 0, and its process/listener were gone on readback.

For reproduction, use the matching binary and SDL3.dll with private Xbox
`maps/ui.map` and `maps/bloodgulch.map`. Configure an isolated headless `--server`
instance as described by upstream `port/linux/README.md` and
`docs/dedicated_server.md`: `network.online=false`, `network.address="127.0.0.1"`,
`network.broadcast="127.0.0.1"`, `server.public=false`, `server.web_port=0`,
`server.auto_update="off"`, `update.auto=false`, `debug.telnet_console=false`,
`server.rotation="bloodgulch:slayer"`, `server.max_players=2`. Point paths.data,
paths.saves and paths.logs to owned private directories; never reuse another
player's config. Verify UDP 5150 is available before launch, bound duration and
CPU use, run the probe above, then send `quit` and verify exit. No public listing,
credential, raw packet dump or copyrighted game asset belongs in this repo.

Next: source-trace and probe the reliable join/rejection, settings fragments and
start sequence against this same pinned local host. Decide the minimum adapter
from that evidence; keep DCE baseline independent. No full game/WSL build,
conversion or two-Flycast run under the resource hold. Do not change the DCE
protocol simply to make it answer the OpenCE probe. No joined player, replicated
movement, combat, Dreamcast/Flycast or hardware acceptance has been established.

Sources: [OpenCE README](https://github.com/OpenCommunityEdition/OpenCE),
[OpenCE netcode](https://github.com/OpenCommunityEdition/OpenCE/blob/main/port/linux/NETCODE.md),
[Flycast](https://github.com/flyinghead/flycast). Existing local detail:
[NET_PROTOCOL.md](NET_PROTOCOL.md), [NETPLAY_SPIKE.md](NETPLAY_SPIKE.md),
[OPENCE_REPLICATION_MODEL.md](OPENCE_REPLICATION_MODEL.md).


### VMU leaderboard implementation checkpoint (2026-11-04)

Optional screen ID7 implemented with current font/inverse header, full counts,
zero-death dash and rotating rank-ordered player pages. Synchronous DCE score
sampling uses applied host state for guests; native probe displays NO MATCH.
Fourteen focused tests, menu navigation and final sampling/renderer checks pass.
Actual-render previews reviewed; formal designer review unavailable. No added
persistent roster/heap/VRAM/AICA. vmu.c SH4 text +452 B, show stack +4 B;
extracted hook proxy 3307 B text and 132 B stack, full link cost pending.
Source implemented, image/Flycast/hardware and paired match acceptance pending.

### Private b8 image qualified and opened (2026-11-04)

Clean runtime source d06a9abf, feature/pvp-modern. Build increment only:
campaign55 / MP15 unchanged. MP_OPENCE=1, MP_OPENCE_WORLD_PROBE=1,
MP_SERIAL_VERBOSE=1; runtime crossplay defaults OFF. b8 includes batched
admission-worker yields and the guarded native map probe; newer clock,
movement and VMU work is not part of this image.

Original ten-shard run: 5,899 tests, 4,935 passed, 949 skipped, 15 failures/errors.
Corrected fixtures and prerequisites: all 15 original failing cases now pass
against the frozen b8 runtime source (14 plus the renamed distributed guard
assertion). Original failure logs retained. This is reconciled full-run evidence,
not a new all-green full suite; skipped prerequisites remain unqualified.
Parity supplemental review PASS; Scholar keeps percentages unchanged.
Test corrections add 0 B Dreamcast RAM/VRAM/AICA.

CDI 86,477,353 B; all 65 staged files and the actual 2,388,628 B boot program
read back and match stage/exact ELF. ELF text2,365,432/data16,840/BSS1,752,840 B;
these are static sizes, not loaded-map memory acceptance. Identity banner
scrubbed before packaging. Build-input verifier warns that absent OUTPOST story
pictures prevent that optional picture comparison; no OUTPOST acceptance.
Launched for user inspection. Host checking-data fix, paired gameplay, native
crossplay, WAN and physical-device acceptance remain OPEN. See BUILDS row8.


### Native clock and local collision helper checkpoint (2026-11-04)

Parity and Scholar scoped PASS; campaign55 / MP15 unchanged. Actual OpenCE
899219cc network_client_manager.c:1631-1681 is the clock oracle; first valid
clock releases hold, only forward corrections apply. Input remains prohibited
until a real completed local tick (port/linux/game/network_distributed.c:2766).
Clock strict/fast/sanitizer389 checks pass; frozen tick37 retained. Scoped
native level compilation passes. Local motion strict/fast/sanitizer room/ramp
checks match existing remote movement across480 steps per arm; helper is not
yet wired into native gameplay. OFF lobby and remote-motion allocated bytes
remain identical. No synthetic simulation completion or readiness added.

Native isolated text+1112B; lobby+32B fits existing8960B loan. Local wrapper
1280B text proxy currently unused. New heap/VRAM/AICA0B; full linked delta,
stack-chain/free-memory floor and paired-play acceptance remain OPEN. Next:
bounded scheduler/life resets, then real physics plus weapon/life work before
input completion/transmission. Inventory and authoritative respawn unresolved.
This checkpoint is newer than b8 and is not present in that disc.


### Paired serial report (2026-11-04)

`python tools/net/session_report.py --host HOST.log --guest GUEST.log` emits
private JSON with source hashes, line references, role-tagged events, traffic
samples, MPDATA phases and music polling gaps. Timestamps stay boot-local.
Identical/wrong-role logs cannot establish both-role join evidence. Even two
join events remain UNQUALIFIED: no peer/build/map correlation, completed
gameplay, current session, LAN, crossplay or WAN acceptance is inferred.
Missing or capped rows never establish absence of failure. Five focused tests
pass; Parity and Scholar scoped PASS. Campaign55/MP15 unchanged; Dreamcast
RAM/VRAM/AICA0B. Reports retain addresses and must stay private.
