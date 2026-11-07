# DCE authenticated directory checkpoint, 2026-11-04

PARTLY. Exact signed master response now flows through bounded JSON/base64,
host signature verification and typed request results. Modules remain unlinked.
No Find Games UI, enabled TLS/crypto provider, worker, clock source or endpoint.
Native crypto provider now implemented and KOS-linked only in isolated probes.
No asset bake, numbered image, emulator, live gameplay or WAN claim.

## Native contract and scope

Pinned OpenCE `899219cc0a14b03bc12f0517a1e9ee4c37158af8`:
`port/linux/src/master_list.c` owns master-list trust/generation lifecycle;
`port/linux/src/p2p_lobby.c` functions `listing_read`/`listing_signed` define
embedded host bytes; `port/web/site/servers.js` functions `verifyList`,
`readEntry`, `decodeListing`, `mergeServers` supply executable reference.
`docs/master_protocol.md` defines OpenCE-Master-v1.

Sibling `tools/server-directory/client.mjs` calls master verification, extracts
`servers[].listing`, decodes/verifies host bytes, filters network version and
publish expiry. This C path follows that chain, without inventing a new wire
protocol or direct-connect address. Host-signed names/map/counts override master
metadata. Password entries retain sealed tokens separately; plain token remains
zero. No native invite conversion, IP synthesis or gameplay admission.

Source and fixed vectors sign eleven bytes `hceu-lobby-1` plus exact host bytes,
without NUL. Protocol prose says twelve; executable source/vectors establish
eleven. Master signature covers exact raw JSON, without that host prefix.

## Implemented path

- `directory_request_begin/append`: caller-owned16KiB exact body; generation,
  stale completion, cancellation and10s timeout gates. Oversize rejects whole
  document, never truncates signed bytes. Generation never wraps.
- `directory_request_finish`: no caller-trusted verified Boolean or synthetic
  IP rows. Calls `directory_response_read`; clears raw bytes after success or
  failure. Pending result never published; failure clears every typed entry.
- `directory_response_read`: requires explicit pinned master key, signature
  header/key header, SHA256 and Ed25519 callbacks, trusted UTC flag and network
  version. Derives keyid from SHA256(public key); verifies exact body BEFORE
  JSON parsing. Missing providers/clock refuse all data.
- Envelope: protocol1, matching signed master keyid, signed master time within
  plus/minus300s. Unsigned Signature-Time ignored. Duplicate known envelope
  fields, malformed JSON or over-budget response reject whole document.
- Entries: required id/updated/listing/count schema, publish age below90s and
  no more than300s future; bounded canonical base64; embedded host signature,
  network version, capacity and closed-state checks. Invalid/expired entries
  skip individually, including duplicate known entry fields. Deduplicate by
  host key, newest master updated wins. Reachable is master probe report only.
- Typed results retain native `map[33]`: all32 characters plus NUL. Obsolete
  map[32] direct-IP row removed, so display cannot truncate map identity.

Bounded adaptations:16KiB body,16 raw entries (17 rejects whole list), JSON
nesting12, canonical16-lowercase-hex protocol server IDs, unsigned integer
lexemes for protocol/count/time fields. Unknown JSON fields validate then skip;
UTF8 and escaped surrogate pairs validate. No large JSON token array or heap.
No public fallback, server pings, partial oversized list or shared private keys.

Future HTTP adapter must enforce validated HTTPS hostname/certificate, single
signature headers, no redirects/compression and bounded header/body framing.
Caller retains exclusive input/output ownership during synchronous completion;
future workers queue completion, never retain caller memory after teardown.
Crypto callback must reject small-order keys as native p2p_ed25519_verify does;
unlinked native provider below implements that rule. Trusted time cannot be uptime.

## Measured costs

SH4 GCC `-Os -std=c11 -Wall -Wextra -Werror -fstack-usage`:

| Item | Bytes |
|---|---:|
| Request caller storage |20184 (was17812; +2372)|
| Typed result within request |3784|
| Each typed entry within result |236|
| Request object text |424|
| Response object text |3915|
| Host parser object text |673|
| Combined standalone text |5012 (was1209; +3803)|
| Data/BSS, new heap, VRAM, AICA |0 each|

Storage remains below20KiB; that assertion excludes stack. Response frame1220B
is NOT full call-chain cost. Conservative module-chain bound1744B includes
request finish20, response1220, next32,13 value frames x32, string48 and hex4 8;
provider/libc stacks excluded. Request storage plus that bound21928B BEFORE
crypto/TLS/worker costs. Host request20192B. Modules unlinked: current linked
RAM/VRAM/AICA change0B. Future linked code and transient budgets need approval.
No claim full HTTPS provider fits the earlier20KiB staging bound.

Read-only next-stage audit: OpenCE vendors MbedTLS3.6.7 and Monocypher4.0.3;
KOS ports recipes exist but no installed TLS libraries found. Verification-only
Monocypher SH4 roots retain16316B text before libc/final link. Default MbedTLS
SH4 record buffers/contexts total38742B before dynamic certificate/key costs.
KOS getentropy mixes RAM with microsecond time: secure entropy unqualified.
TLS remains disabled until entropy, trust store/clock, peak transient memory and
resident code offset are qualified. Temporary menu heap ownership is possible
through existing menu buffer release pattern; icon8960B loan is not sole option.

## Validation and remaining gates

19 focused tests PASS, no skips in qualified run: fixed upstream signed master
and host vectors, real host Ed25519/SHA256 callbacks, exact-body mutations,
clock/expiry boundaries, stale/cancel/timeout lifecycle, missing providers,
UTF8/escapes/depth/duplicate/schema limits, canonical base64,16distinct hosts,
full32-character map and ASan/UBSan parser/request bounds. Pinned OpenCE JS
reference verifier independently agrees on tested valid/password/bad-signature/
expired-list/expired-entry cases; its SHA256 checked before execution.

Fixtures use public upstream vectors from opence-master-server
`a38bbbf7add066bce3ec429cc97717db75e0194c`; populated envelopes signed with public
RFC8032 test key only. No actual deployed populated response claimed. Sanitizer
harness mocks crypto solely to reach parser mutations; separate host tests use
real signatures. SH4 strict compile and diff-check pass. Windows local-path
checks2 PASS, run separately because Linux Git cannot resolve Windows worktree metadata.

Parity scoped PASS for this unlinked extension: source, typed ownership,
duplicate handling and corrected full module-memory accounting reviewed;
reviewer did not independently rerun tests. Runtime integration remains OPEN.
Remaining: game linkage/TLS/entropy/trust, actual hosted signed fixtures,
measured allocation/worker drain and loaded-game zero-growth plan, incoming
upstream menu integration, native invitation/admission, DreamPi/Flycast and WAN.

## Native crypto provider checkpoint

`src/net/directory_crypto.c/h` fills caller-owned callback descriptor with real
SHA256 and native Ed25519 verification. No singleton, mutable state, heap,
randomness, secrets or extra runtime abstraction. Input bounded16KiB before
size_t-to-native-int conversion; invalid SHA input clears output. No game
makefile change or automatic provider enablement.

`tools/net/prepare_directory_crypto.py` reads immutable git objects at pinned
OpenCE revision above, never working-file contents or network URLs. It extracts
native SHA256 helpers, `p2p_sha256`, `p2p_equal`, `p2p_ed25519_to_x25519` and
`p2p_ed25519_verify` unchanged into an owned generated translation unit.
Monocypher4.0.3 sources remain byte-identical. Original sources, OpenCE license,
Monocypher license and relative-path SHA256 provenance accompany output.
Fresh/empty output required; every file uses exclusive creation. Existing
foreign artifacts or previous generated outputs are refused without overwrite.

Native verification first converts public key to X25519 and rejects small-order
points through clamped scalar multiplication, then checks RFC8032 Ed25519 with
Monocypher's SHA512 variant. Tests demonstrate bare equation accepts identity
key forgery while this required native gate rejects it. No custom crypto
algorithm or reduced verification policy added.

### Actual KOS measurements

KOS GCC15.2.0, -Os, function/data sections, --gc-sections, stack/callgraph output;
isolated `tests/directory_crypto_probe.mk`, no game image or emulator execution.

| Component | Text | Data/BSS |
|---|---:|---:|
| Retained actual provider, native SHA/verification and Monocypher |17767 B|0/0 B|
| Retained complete request/response/listing plus actual provider |22776 B|0/0 B|
| KOS baseline ELF |92072 B|2140/15408 B|
| KOS provider probe ELF |110400 B|2140/15408 B|
| KOS complete-component probe ELF |115576 B|2140/15408 B|

Provider probe delta18328B includes352B probe code/fixture delta; complete probe
delta23504B includes same352B plus376B link/helper/alignment overhead beyond
retained component22776B. These are NOT final game-link deltas. KOS sectioned
reader alone5009B versus prior plain-object5012B, a3B configuration difference.
No resident offset approved: game linkage remains0B, VRAM/AICA0B, new heap0B.

Compiler callgraph plus .su: provider verification chain1716B, SHA256 chain496B.
Complete known verification path: request finish20 + response1220 + listing476
+ provider1716 =3432B. This dominates bounded JSON path. Linked SH4 disassembly
checked memcpy/memset/memcmp/strcmp/strlen,64-bit shift helpers and generated
12-byte copy helper: no stack adjustment or calls. Request20184+known chain3432
=23616B before caller descriptors, worker/interrupt allowance and TLS. No claim
whole future worker fits this number or loaded-game code growth has an offset.

38 combined focused tests PASS (including19 native-provider tests), plus2
Windows local-path checks and clean diff-check. Native-provider tests cover
authenticated response lifecycle through actual C provider, fixed/public
signature vectors, pinned JS differential,
SHA padding/max input, small-order keys/identity forgery, S>=group-order,
malformed signatures, null/oversize bounds, native-source/license hashes,
foreign-output collision preservation and ASan/UBSan. Host tests are execution
evidence; KOS ELFs establish successful linkage/section sizes, not console runtime.
Parity final scoped PASS: native extraction/bounds/small-order gate, collision
safeguard/exclusive creation and completed budget reviewed after resume.
Parity and Scholar report campaign55%,MP15% unchanged; no gameplay credit.
No new gameplay acceptance. Final test job finished; no active lane jobs.

Next TLS step remains qualification of pinned native MbedTLS3.6.7 with actual
KOS sockets, certificate/hostname validation, trusted UTC and qualified entropy;
no permissive stand-in trust. Use bounded menu-only heap with cancellation,
worker drain and release before every native/game session. Measure actual TLS
allocation/stack peaks and resident code offset before integration. Existing
SDK entropy implementation remains unqualified; no TLS enablement in this slice.
