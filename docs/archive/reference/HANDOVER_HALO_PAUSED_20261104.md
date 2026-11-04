# Halo DCE paused handover - 2026-11-04

User requested PAUSE because usage low. Goal PAUSED, not complete. No new agents,
builds, tests, images, deployments, provisioning or probes until user resumes.
This supersedes older active-work instructions for this contributor lane.
Read AGENTS.md, LEADAGENT.md, config/config.local and FEATURE_GAPS.md first.
Other lead/campaign lanes may be active: preserve unrelated work.

**Incoming agent: does this handover/backlog look right? Before implementing,
explicitly identify incorrect assumptions, missing work and recommended changes.
Verify current tree/services; this document is not proof. Wait for user resume.**

## Frozen reference

- Canonical feature/pvp-modern: 2d19c388 before this docs-only handover. Origin
  JiltedValkyrie/dc-halo. No main/feature-multiplayer merge authorized.
- Campaign55%, MP15% unchanged; existing Scholar/Parity answers give no new credit.
- Approved DCE-first order: Crossplay OFF; discovery/advertising, updated menus,
  VMU leaderboard, then USER-operated paired gameplay/reconnect across Dreamcast,
  desktop Flycast and mixed DCE devices. Native OpenCE remains later milestone.
- No paired emulator automation. Visible desktop/emulator control remains stopped;
  earlier specific launch permission does not grant ongoing UI/input control.
- Preserve VMUs/keys/saves/source/captures/images. Never modify live VMUs or restore
  consumed RNG. Provision fresh entropy and verified signed UTC OFFLINE immediately
  before any later authorized run. No private artifacts in remote checkpoints.
- Keep gameplay heap >=2MiB, VRAM reserve >=448KiB, UPFAIL0 and AICA gates.
  Resource receipts alone do not prove runtime fit. Final diagnostic ON budget open.

Latest image b11: source ba3b53f550ebffb2b3b6b9be589b83bbd89e937f,
halo-dce-v0.55-b11-mp0.15-PARITYTEST.cdi, 86,575,465 bytes, SHA256
92781927dde05a2a85a10d8871acac050f2eee5f3d6d92adc254829a5b273699.
64 staged payloads equal b9; boot program equals final ELF PT_LOAD. Includes
unbuffered music opens and capped menu timing probe. ALL directory reply consumers
SERIAL_VERBOSE0; native/world OFF. Optional user musicstream loop-head patch NOT
included. Next image b12; no new build now.

B11 full615-module/10-process suite:5947 tests/1150 skips/15 initial errors from
one undefined SERIAL_VERBOSE guard. Final guard fix plus13 targeted checks cover
all9 failed methods/15 suberrors; native Windows worker check passes. Final SDK,
package and readback pass. Do not call original full run error-free. Audio/ELF
text+32B, data/BSS unchanged; other-object identity qualified for assertion paths.

Official Flycast title:10x30 frames, audio46-90us, wall19869-20771us/frame;
no underrun first48s. Later roughly555ms underrun: audio loop/perf still OPEN.
B11 HOST:24070 checks/error0/68629ms guest; older b9 307318/318164ms.
Uncontrolled practical comparison, no console A/B or batching-benefit claim.
User says still too slow. Search-yield patch separate, NOT in b11.

Authenticated tester: https://halo-dce.lamb-d-steven.workers.dev . Frontend
1f40e2fe/deploy2e5cf075; exact hosted manifest/image, unauth401/login200,
directory200/enrollment-config200 previously verified. No handover deployment.
Requested URL email already sent; do not send unsolicited messages.

## Backlog after explicit resume, priority order

1. **Guest VERIFY root cause.** Latest requested diagnostic source complete,
   checkpoint below.31 actual-fetch cases OFF/ON/ASAN+UBSAN pass; read, cancel,
   drain, numeric-time, concurrent8-row cap and OFF object identity pass.
   No final SH4 sizing, stack, image or runtime evidence. Earlier+643B host
   estimate SUPERSEDED by final fields. ON counter1B before target alignment;
   locals/frame/code unmeasured; job/reply heap and VRAM/AICA delta0B.
   Existing SERIAL1 publisher already adds8B job/4B reply; keep ALL reply TUs
   consistent. mk/directory.mk does NOT inherit MP_SERIAL_VERBOSE.

   Fetch: DIR stage=<cfg|dns|connect|hs|verify|http|auth> tls=%d flags=%x http=%u
   ms_dns=%u ms_hs=%u ms_total=%u active=%d heap=%u phase=%u error=%d sys=%d

   Read: DIR read=%d now=%u sigtime=%u body=%zu rows=%u

   sigtime strictly numeric, heap free BYTES, errno observational/stale caveat;
   shared8-row lifetime cap, no secrets/raw headers. Re-arm seeds immediately
   before future run; ensure known live catalog row. Only if timeout confirmed,
   separate transport error reporting and assess larger/separate handshake budget.

2. **Browser idle socket drop.** Game-free test: about599s advertised lease,
   close1006/wasCleanfalse at124.93s. DELETE cleanup404. Lease expiry NOT proven.
   Parked patch:25s standard server Ping/browser automatic Pong plus retained
   sanitized numeric terminal reason.80 Node PASS;44 gateway PASS/1 existing
   environment skip; privacy2 PASS. Not freshly root-reviewed/deployed/restarted;
   live mitigation unproven. Auth/TTL/max2 unchanged; <=23pings/socket/600s,
   one task/timer socket,944B shallow estimate excludes retained overhead; DC0B.
   Review final diff before authorized bounded idle check.

3. **Browser real guest Ethernet.** Actual b11 browser boot/enrollment/trusted
   clock passed; JOIN could not load matches. DeviceStarted0/TX0/RX0 throughout;
   gateway stopped before Join around126s. After lifetime fix, prove real BBA
   start, DHCP/ARP/UDP, directory and join, then user paired play. Boot/ready and
   headless ARP fixtures do not prove guest networking.

4. **Search/admission delay.** Parked directory-read-cadence batches sleep every32
   callbacks, cancellation each callback/after sleep; all reads/CRCs preserved.
   8B local context, persistent heap/static/VRAM/AICA0B.15PASS/1platform skip,
   privacy2/Parity source PASS. Target stack/text unknown. SEARCH postfetch only,
   not HOST latency fix. Keep complete integrity admission; measure elapsed time.

5. **Audio loop-head patch.** Other user agent's2-line musicstream edit preserved
   separately; original dirty edit untouched. Unreviewed/untested/not in b11.
   Inspect actual loop-boundary I/O. User waived formal setvbuf A/B; cancelled
   control/common-maxgulp plans stay cancelled, not pending work.

6. **DCE paired gameplay.** Limited real evidence: fresh b9 retry ticket/probe/ACK
   accepted twice; signed1-row reachable catalog; user client eventually found
   match. B11 one-row catalog also observed. NO paired gameplay proof. Open:
   join/load/start, both movement/combat, authoritative inventory/health/powerups,
   weapon swap, item/drop/refill/feedback, interpolation/presentation, first
   snapshot/startup, teardown/rematch/leave-rejoin/failed join, lift ownership,
   pool density, sustained modem fire, WAN/DreamPi/console. User owns paired tests.

7. **Menus/VMU.** Navigation/readiness UX already landed: do not reapply old
   patches blindly. No split-screen. Browser/Customise/Head-to-head unfinished;
   physical leaderboard LCD/update/readability/budget open. Physical secure setup
   provider absent: honest unavailable state, never pretend Setup provisions VMU.

8. **Native OpenCE HOLD.** Preserve authority/prediction/reports/weapons/gameplay
   and replay transport fixtures. Capability0; not accepted native gameplay.
   Resume after DCE-first milestone with OpenCE caller fidelity/runtime budgets.

9. **QA tools a50 bake.** Discovered background asset bake suspended SIGSTOP under
   user pause; outputs retained. Exact PIDs/resume procedure in private handover.
   Revalidate before resuming same process; never start duplicate bake blindly.

## Rejected hunches and traps

- urllib403 was diagnostic User-Agent artifact, Cloudflare1010. Actual guest
  headers/no UA and descriptive UA returned200; Ed25519 and actual b11 C parser
  passed populated/empty signed catalogs. Do not claim actual guest403.
- VERIFY conflates handshake/socket/deadline, HTTP status/framing, auth/schema.
  Global10000ms plus5 C elliptic-curve ops on low-priority SH4 are UNMEASURED
  timeout hypothesis. User ranks timeout/socket medium-low,429/5xx low-medium.
- Read60/min/client; catalog varies0/1,TTL90. Empty list is NOT VERIFY.
  Guest/VMU clocks2-6s vs300s window mostly rules out observed clock issue;
  CA parse replay passed,9093KB heap makes setup OOM unlikely. Profile windows
  expired around20:34-20:41Z; CLOCK stops refresh after expiry.
- Do not echo secrets, change firewall, silently restart authenticated services,
  clean/reset worktrees or overwrite images. Private detailed evidence remains local.

## Recovery checkpoints

All16 source checkpoints pushed atomically to feature/checkpoint-20261104/<lane>;
remote hashes read back. Original local HEAD/index/dirty edits unchanged. Public
source/tests/docs only; local notes and empty scale excluded and preserved.
These are RECOVERY copies, NOT16 integrations. Historical enrollment/menu/music/
publisher/admission/directory lanes already partly landed through other commits.
Compare ancestry/content before cherry-pick. No new acceptance from preservation.

| Lane | Checkpoint |
|---|---|
| music-loop-preserved | 8a89ec070d5efdc8c5f623817164229bf7151974 |
| admission-read-batching | eed28ee3c975bd171e4fbe456fcc0c020cca13ea |
| dce-device-enrollment | 556e321c2d3604d443702e0075dbe02c9b9bac06 |
| dce-publish-diagnostics | 2798bac3801c03868faabf403823520edd597c20 |
| dce-replay-transport | 100226181060dd182871575377f321d0b97c4351 |
| dce-server-browser | 994a15f32188b9f3956174b841cebd96afe35dc0 |
| dce-vmu-setup | 4cfb7dc2e64c12537380052debce120757b2580e |
| directory-fetch-diagnostics | ea268cc360831e3d1f5e573c3268ecf45fbf8d36 |
| directory-publish-diagnostics | 2bfa57b24c0510bcb9f01f0711bd974a09c18ba7 |
| directory-read-cadence-20261104 | a70e02a0f84aea35670511c28af6d85ff755dd18 |
| halo-browser-test | 5d1bef2f960f51c4417c8be461e388ea7f081373 |
| menu-timing-probe | 203a0c7996cdc7cf920fb40539522f301c1a544e |
| music-stdio-20261104 | 45e56f632b265e8ca6fdadaafb08c19e0a32d94a |
| native-client-gameplay | 30554dafbc34e0cd5de40179639f34bc4ed23caf |
| native-tick-scheduler | 67b780d0cd065842c35da804e3d2e2d3075294ca |
| server-list-runtime | cb2918265c8212e74dadd315858a0e124c3ea71a |

Incoming agent: **Does this backlog look right? What is missing/wrong, and what
would you change before continuing?** State evidence gaps first. Keep pause until
user resumes. Full playable/native/browser goal remains incomplete.
