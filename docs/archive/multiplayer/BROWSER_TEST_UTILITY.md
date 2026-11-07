# F-PVP-BROWSER-TEST — utility qualification, 2026-11-04

Owner: contributor lead. Isolated `feature/halo-browser-test`; base `46202b83`. User requested lean parallel track while desktop Flycast qualification continues. No gameplay changes; Dreamcast RAM / VRAM / AICA cost **0 B each**. No campaign/MP percentage or image number change.

| Piece | Evidence / remaining gate |
|---|---|
| Page | Plain HTML/CSS/modules, canvas, automatic verified image preparation, Play, fullscreen, match address/invite, bounded report. Halo: DCE FEET FIRST theme; desktop1200x900 and390px browser render checked. No gameplay image used. |
| Access | Shared sign-in form with secure HttpOnly cookie over HTTPS; HTTP Basic fallback; missing secrets fail closed. Every asset/runtime/image request authenticated. No credentials/client account database; private optional R2 binding. No deployment. |
| Pinning | Manifest requires source commit, exact image size/SHA-256; bounds downloads. Default manifest pending. No private image or BIOS copied. |
| Runtime | Private pinned core boots b8 title and accepts Start/menu input in isolated headless tests. Authenticated local Worker final2 passed login/autoload/Play/Start/Reset/fresh Start. Guest-network capability remains false. |
| Tests | 12 Node tests pass; actual workerd synthetic auth/asset/R2/range smoke passes using compatibility **2026-09-18** (installed binary maximum). Requested2026-11-04 runtime smoke initially rejected by old binary; production-date runtime remains untested. Wrangler4.131.1 dry-run passes. |
| Cost | External tool only; zero Dreamcast resident bytes. Browser image cap128 MiB plus copies/core memory; no browser performance claim. |

## Reuse first; no speculative transport

Audited [nasomers/flycast-wasm](https://github.com/nasomers/flycast-wasm/tree/16e9c7b4b7065a4bd42e7490e8aab3e9283d5415), pin `16e9c7b4b7065a4bd42e7490e8aab3e9283d5415`:

- [Production script](https://github.com/nasomers/flycast-wasm/blob/16e9c7b4b7065a4bd42e7490e8aab3e9283d5415/build-prod.sh) selects upstream Flycast `2c48c01`, LIBRETRO, WebGL2 and EmulatorJS RetroArch objects. Script has no explicit POSIX-socket proxy/WebSocket linker setup. Undefined symbols allowed; successful linking alone cannot establish networking.
- [Port patch](https://github.com/nasomers/flycast-wasm/blob/16e9c7b4b7065a4bd42e7490e8aab3e9283d5415/patches/wasm-jit-phase1-modified.patch) has no guest BBA/pico-network removal hunk. [Core options](https://github.com/nasomers/flycast-wasm/blob/16e9c7b4b7065a4bd42e7490e8aab3e9283d5415/config/dreamcast-core-options.json) do not configure BBA/networking.
- `build/flycast_stubs.o` supplied as LLVM bitcode; source absent from published tree. Readable symbols concern filename helpers, `bm_Reset`, GL string wrapper; no visible network stub names. This is not full disassembly or a network qualification.
  **Update 2026-11-07 (#62, PR #55 S2-10):** the live web tool no longer links this object. Its core is built from `flycast_stubs.c` (written from the object's symbols and behaviour; not byte-identical). The source is public at https://github.com/lamb2k/dce-web-tool (commit `fccb44a`), linked from the site's "Source and licences" page. The tool and its core are kept out of this repository (held out at the PR #55 merge).
- [Pinned upstream CMake](https://github.com/flyinghead/flycast/blob/2c48c01/CMakeLists.txt) includes picoTCP and core/network for libretro; ICE/GGPO guarded outside libretro. [picoppp.cpp](https://github.com/flyinghead/flycast/blob/2c48c01/core/network/picoppp.cpp) retains guest UDP forwarding through ASIO `UdpSocket::sendto` / `socket.send_to`.

**Conclusion:** guest networking source exists; web build's actual host egress remains unverified. Preserve existing Halo wire format and emulator guest stack. First boot pinned artifact, enable existing BBA/core option if exposed, and capture an actual outbound/reply round trip. If built-in path works, reuse unchanged. Only a demonstrated browser-boundary failure justifies a narrow adapter. No transport or relay implemented here.

[Emscripten networking](https://emscripten.org/docs/porting/networking.html) documents browser UDP restrictions and optional socket proxies; that restriction does not prove this artifact lacks an existing solution. OpenArcade `control-peer.mjs`, `rollback-peer.mjs`, `media.mjs`, `turn.mjs` inspected read-only: controller/rollback channels and media relay are different from guest IP traffic. No OpenArcade backend or UI imported.

## Next owner step

1. Lead review and commit prepared files; full-current-date Worker runtime test still needed; branded-page browser review recorded below.
2. Qualify exact pinned browser core/frontend with selected private image; keep desktop Flycast path independent.
3. Test existing guest networking first. Wire adapter capabilities only against real boot/input/connection evidence.
4. Configure private hostname, shared secrets and private bucket after review; then verify anonymous direct page/core/image requests denied, authenticated bytes match pins, and actual separate-network match before marking playable.

Cloudflare routing reference: [Worker-first authentication](https://developers.cloudflare.com/workers/static-assets/routing/worker-script/). No shared infrastructure or other worktree changed.

## Branded page pass (2026-11-04)

User requested project branding while retaining lean utility. FEET FIRST treatment follows `src/menu_widgets.c` theme0 and `docs/archive/ui/MENU_WORDING.md` theme wording: ink/slate, paper text, single ice-blue header rule, square controls. Header uses HALO: DCE / Dreamcast Evolved; no third-party logo, private artwork, fonts or new dependency. Desktop canvas stays dominant4:3; mobile stacks controls. No new gameplay behavior or OpenCE UI claim: external testing page only.

Actual Edge headless renders:1200x900 desktop and390CSSpx mobile. Mobile measured viewport390 / document390; Load and Join remain disabled for pending manifest/runtime. Initial CLI mobile capture used browser minimum layout width and was superseded by actual device-metrics capture. Screenshots retained in private evidence, not release assets. Designer final PASS for desktop and mobile look only.12 existing Node checks and2 privacy checks pass. Worker/auth/CSP unchanged. Browser runtime, networking, production-date workerd and deployment gates remain open. Dreamcast RAM/VRAM/AICA0B.

## Automatic image preparation (2026-11-04)

After authenticated page load, a fresh no-store manifest triggers image retrieval automatically. No download button or local file picker remains. Progress reports download and SHA-256 verification; Play starts only the qualified runtime after verification. Pending manifests and unqualified runtime keep Play disabled.

IndexedDB retains at most one verified image per origin, keyed by SHA-256. Cached bytes are reverified after each fresh authenticated manifest. Corruption evicts/refetches; changed hash downloads/replaces; denied/full/unavailable storage falls back to network. Cached private image remains on tester device until replaced or site data cleared; credentials are never cached by this module.

19 Node checks pass, including actual app-module startup under DOM harness without a click, hash failure keeps Play disabled, cache reuse/corruption/changed pin/storage failure and progress. Browser IndexedDB/device behavior and actual Flycast runtime remain unqualified. No deployment or image upload. Dreamcast RAM/VRAM/AICA 0 B; versions unchanged.

## Pinned browser runtime and final utility integration (2026-11-04)

Published nasomers/flycast-wasm16e9c7b4 core failed HLE font ZIP loading because its link script omitted libzip. Isolated rebuild pins Flycast2c48c0188a2afc158b02b6d1865d898756a03071, EJS RetroArch ed3265745eccec99b48f99e2a2ffc8a6a93823bb and Emscripten3.1.74. Restored libzip/miniupnpc/libelf dependency closure and correct archive-member stripping. Next failure was a real GL_INVALID_ENUM: published glGetString override sent GL_EXTENSIONS0x1F03 to WebGL getParameter. Narrow override branch uses pinned SDK extension enumeration. Two libc++ streambuf signature warnings remain noted; no suppression or whole-game correctness claim.

Private tested identity (never committed/uploaded): JS309,253B SHA25607ab8544227d38ff66351c2eeef87c31bb5b01c0850f67bbd39f9b7e0acb0ed4; WASM10,878,062B SHA2568efb13364ff88bdd91ea8b4c799e38d0ef3196ab5b3ac0d6235ff25930604133. Run6 reaches b8 title. Run9 Start reaches Controls, Up changes selection. These establish rendering/menu input, not map gameplay, sound quality or guest networking.

Fresh Edge profiles opened automatic sync/extension pages, hiding the test target. Guest mode, disabled sync/extensions and native target focus produced one visible isolated headless page; no synthetic document.hidden override or user-window interaction. Run10 pause holds frontend counter22347 across two samples and resume advances22833. Counter measures frontend iterations, not game FPS. Soft core reset did not produce a clean title-return proof, so final Reset uses full disposal/recreation of the runtime frame.

Final utility changes: exact Halo DCE Network Test Tool title, existing FEET FIRST layout, automatic verified image/cache, Play/full reboot Reset/Fullscreen, mapped keyboard/gamepad controls, diagnostic download. Removed decorative Join/address form because no browser connection path exists. Private runtime JS uses SRI; WASM is verified before instantiation. Same-origin iframe releases audio/WebGL on disposal. Authenticated local Worker final2 now passes login, automatic image verification, Play, Start/menu navigation, full Reset/title return and fresh Start. Root owns authentication/local hosting.11 scoped tests pass (automatic preparation/cache, input mapping, bad runtime rejection, diagnostic filtering and failed-boot audio cleanup).

Active audio path is the core's AudioWorklet, not OpenAL when worklet initialization succeeds. Diagnostics prefer _flyAud ready/state/sample rate/queued frames/underrun frames/dropped frames; OpenAL queue starvation metrics apply only to fallback. Worklet underrun counter omits re-prime silence and is not a complete audible-gap duration. Long-task counters and WASM memory are bounded summaries. No audio-skip cause asserted yet; separate measurement lane owns that investigation. Core requests44100Hz; native iframe-owned AudioContext preserves that rate. Parent-created context inherited parent CSP and rejected blob worklet initialization; iframe-owned context fixes that routing defect without broadening parent CSP. Guest network transport/egress is still unqualified; no working Host/Join/direct-connect claim. User will perform later two-device connectivity checks; no paired-network automation added. Dreamcast RAM/VRAM/AICA0B.


## Authenticated final2 lifecycle receipt (2026-11-04)

Actual local workerd page passed login, automatic verified image preparation, Play, Start, Up, full Reset and fresh Start, with one visible/focused headless target. Private evidence: `final2-receipt.json`, per-step JSON/PNG and `final2-console.json`. Desktop1200px and mobile390px captured; mobile document width390px. Designer final1 visual PASS remains appearance-only. No production deployment or network-game acceptance follows from this test.

Native iframe AudioWorklet initialized at44100Hz twice and remained running before/after Reset; no worklet CSP rejection remains. WASM memory268435456B (256MiB), excluding image copies/browser overhead. Underrun frames351 at title,449 after Start; recreated runtime511 at reset,610 after fresh Start,623 at mobile capture. Dropped frames0. OpenAL starvation0 describes inactive fallback, not gap-free sound. Re-prime silence is not included in worklet underruns; audible sound quality and remaining transition/startup gaps remain OPEN.

Existing core WebGL `INVALID_ENUM: enable/disable: invalid capability` warnings persist after Start: final2 counts148/147; raw run9 baseline already counts128/128. This establishes a pre-existing core-path warning, not an iframe regression; exact offending capability and visual impact remain unqualified. No pinned-core change or warning suppression. Title/menu/input/lifecycle evidence does not certify error-free rendering or map gameplay. Guest networking capability remains false. Dreamcast RAM/VRAM/AICA0B.

Current final checks:29 Node tests and2 local-path privacy checks PASS. Root separately verified actual local access denial, authenticated image hash/range and runtime-frame CSP; synthetic Miniflare auth/assets/private R2/range smoke PASS at compatibility2026-09-11. Current production-date compatibility remains untested.

## Authenticated gateway boundary (2026-11-04)

The Worker now handles `/api/guest-network`: a form-login cookie is required even
when Basic credentials are valid. Exact-origin mutations and WebSocket upgrades
are forwarded only to the operator-configured `GUEST_GATEWAY_URL`, authenticated
with server-only `GUEST_GATEWAY_KEY` and an HMAC-derived session identity/expiry.
The browser cannot supply a backend destination. Cookies, Basic credentials and
caller-supplied trust headers never cross that boundary. Lease metadata is
bounded, validated and stripped; redirects and malformed responses fail closed.
Missing gateway configuration keeps networking unavailable.

Seven proxy and six authentication tests pass. An actual isolated local Worker
and gateway exchanged a 42-byte ARP request and matching 64-byte reply after
login, lease creation and WebSocket authentication. This was a transport fixture,
not traffic from an emulated game. The public utility still reports guest
networking unavailable. The new core/gateway, verified-directory destination
admission and actual fixed-image DHCP/gameplay qualification are separate work.
No game image, main-console memory, VRAM or AICA cost is added by this proxy.


## Reviewed gateway source checkpoint (2026-11-04)

The authenticated Ethernet gateway is now source-qualified with 23 focused
fixtures. Exact configured directory DNS/TLS routing and master-signed catalogue
verification admit at most 32 exact UDP tuples for at most 90 seconds. Failed
refresh revokes permission; private control-pipe messages cannot be supplied by
the browser. Optional host mapping uses four operator pins, with sanitized
advertised endpoint metadata. The final port bound is 1024..65535.

All 42 browser utility tests pass, including eight proxy checks. Independent
source review passes after the catalogue port-bound correction. The real
authenticated Worker/ARP fixture remains transport evidence only. The running
non-network tester and original gateway were not replaced.

Game RAM/VRAM/AICA delta is 0 B; campaign55% and multiplayer15% remain unchanged.
Separate Linux snapshots: helper RSS3072KiB, idle adapter26112KiB, transient
catalogue-fetch subprocess27520KiB. These are not a combined peak or a gameplay
capacity measurement. See [gateway details](../../../tools/browser-test/gateway/README.md).

The Flycast core patch has a separate reconnect lifecycle fix in progress.
Actual guest DHCP, TLS, admission, reconnect and user-operated paired gameplay
remain required before networking capability is enabled.


## Reconnect core checkpoint (2026-11-04)

Portable pinned source patches now include the browser Ethernet service and
reconnect correction. A new transport lease preserves an initialized guest
network device; true device/core teardown still clears it. Stale generations,
queued frames and reentrant stop/configure attempts fail closed.

Production C++ service and queue sanitizer tests, six adapter tests, 38-file
source reconstruction and actual rebuilt WASM export smoke pass. Independent
review passes. Known emulator state is 50,448 bytes, one byte above the earlier
revision; initial WASM memory remains 256 MiB. Dreamcast RAM/VRAM/AICA delta0B.
Pins distinguish reconnect-r2 from the earlier r1 build. The actual r2 smoke
checks inactive-device RX refusal and stop reentry; r2 game boot, actual guest
DHCP/device traffic and paired gameplay remain unqualified. Existing served
runtime pins and capability remain unchanged.

See [source and reproduction](../../../tools/browser-test/core-patches/README.md).

## Production attachment and b9 readiness (2026-11-04)

The production page now attaches the reviewed bounded Ethernet adapter to its
disposable core. Same-origin authenticated lease acquisition is bounded to
4096 bytes and seven seconds; socket readiness is bounded to ten seconds.
Initialization is followed immediately by a paused loop and a zero-frame guard,
then authenticated transport activation and guest resume. Stop/Reset/error and
page teardown close the transport and revoke the exact issued lease. Late POST
responses are revoked without resurrection. Offline fallback remains available.

Independent source review passes, including the narrow manifest filename fix.
The complete browser Node suite passes 73 tests. New coverage includes lease
cancellation before/during/after POST, late reply revocation, socket timeout,
teardown ordering, offline fallback and execution of the actual runtime-frame
source with platform seams. Those seam tests are distinct from actual core
execution.

Actual isolated local workerd used the same authenticated backend/gateway
configuration, with no CORS or auth bypass and no injected network packets.
Pinned b9 is source `d8e352901c83a610c26b2ec38eb7e1e28960b640`, 86,575,465-byte
CDI SHA256 `6998e8824259be64c698aec7e188e8c6a8eb23f2b5cdeacd39f17ee591b73fa3`.
The VMU-r3 core pins are unchanged. The actual run established:

- Authenticated Ready, verified image, b9 title and onboarding/theme/main-menu
  input. Startup guest-frame count was exactly zero before gateway activation.
- Successful automatic setup produced valid HALONETR/HALONETK with trusted
  clock flag one; actual core RTC was nine seconds after provision time.
- Gateway authenticated and core transport ready, while guest device-start and
  transmitted/received guest frame counters remained zero at the title.

The attempted navigation entered campaign/INSERT DISC 1 instead of JOIN; short
directional input pulses were not reliably observed. Later transport state was
stopped, with no retained terminal reason. No guest DHCP, guest directory TLS,
signed-list retrieval, runtime loaded-map RAM fit, Host/Join or paired-game
acceptance is claimed. In particular, no frames is not evidence of a DHCP
failure when the guest networking path was never entered. Existing b8 VMU
Reset/persistence evidence is not a b9 Reset receipt.

Two earlier Ready deadlines were pre-boot harness failures. Independent checks
found an invalid display-label manifest and a dotted basename rejected by the
old validator; both are corrected while preserving image/source/master pins.
The harness also submitted before the sign-in module was ready; retrying the
ordinary button after document completion succeeded. Its stdin/close timer did
not end the iterator as intended, so the actual final session ran approximately
4 minutes 46 seconds before explicit Browser.close. The offline harness now
uses a command file and a hard browser deadline, but that correction has not
been re-probed. Headless browser and owned local workerd are closed at the
user's request to avoid competing with desktop testing.

Private evidence is in `browser-b9-20261104`: actual title/menu step JSON/PNG,
final counters, manifest-correction receipt and final Node-test log. No raw VMU,
seed, private key, packet stream or authentication data was exported. Known
emulator Ethernet state remains 50,448 bytes; JS TX payload remains at most
48,448 bytes/32 frames, WebSocket buffering at most 65,536 bytes plus browser
internals. This attachment adds no Dreamcast RAM/VRAM/AICA allocation. Campaign
55% and multiplayer15% are unchanged.
