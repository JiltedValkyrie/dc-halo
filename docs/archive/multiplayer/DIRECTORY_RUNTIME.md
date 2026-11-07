# Signed directory runtime

2026-11-04: CODED; game-image/runtime acceptance OPEN. DCE discovery, host
publication and selected-server join wired with DCE_OPENCE=0. No new game image,
console boot or two-device gameplay acceptance here. Campaign55%, MP15% unchanged.

## Implemented

FIND MATCH / JOIN opens existing-theme server browser: REFRESH, DIRECT CONNECT,
bounded16 authenticated rows, loading/empty/error/full states, B cancellation.
DIRECT CONNECT retains actual IPv4/port editor and existing native/custom
admission. Directory is not required for a direct LAN connection.

Worker: real nonblocking KOS TLS sockets, bounded framing, exact signed body,
pinned master and native host signatures/expiry. Duplicate security/framing headers, redirects,
compressed content, ambiguous length, oversized body and malformed chunking
refused. Required certificate/hostname validation; no permissive TLS fallback.
DNS may block inside worker; cancellation drains before freeing job/closing
link or entering a match. No late UI mutation. Browser and publisher lifetimes
are mutually exclusive through menu admission guards.

DCE GET uses separate `/v1/dce/servers?limit=16`, exact family/network-version,
master signature/time and90-second freshness. Catalog checks actual boot bytes,
installed map and declared manifest CRC, independent of current LOCAL options.
Manifest structure/records are validated without rereading every asset; this is
only a precheck. Selected row applies advertised map/mode/score and enters the
existing DCE handshake and full selected-map file verification before gameplay.

Host publishes only after actual map admission and game link readiness. A
separate approved per-device Ed25519 identity signs PUT every30 seconds. Master
chooses candidate IPv4 from trusted HTTP ingress or operator per-key override,
then challenges the advertised game port. Client verifies the signed202 ticket
and121-byte master-signed UDP challenge before signing ACK. ACK uses the actual
game socket and observed challenge source. At most three ACKs per registration;
one bounded incoming and outgoing mailbox, crypto/TLS on worker only. The master
publishes only the proven UDP tuple, with90-second expiry. Leave drains a bounded
signed DELETE attempt; expiry handles loss. No registry inbound UDP port needed.

An HTTP tunnel is not a game route. Browser HOST requires a configured gateway
external port with real bind/forwarding; public or LAN reachability still needs
the master challenge. No fabricated public IP, native-invite substitution or
successful-publication claim is exposed when provisioning/proof fails.

Sources: OpenCE899219cc `port/linux/src/master_list.c` authenticated fetch,
`posix_update.c:update_https_request/read_memory_body`,
`p2p_lobby.c:listing_read/listing_signed`; pinned MbedTLS3.6.7 and
Monocypher4.0.3 retained with licenses/provenance. Build dependencies extracted
from immutable local Git objects by `make directory-deps` using OPENCE_SOURCE.

## Host listing lifetime (F-HOST-LISTING, 2026-11-04)

Modelled and code-read, no live or console proof. Row lives 90 s after accepted
ACK. Success: PUT every 30 s (signed ticket pins interval 30). Failure, or no
challenge 8 s after reply: retry 5, 8, 8, 8, 8, 8, 15, then 30 s; server allows one
PUT per 5 s. Newest challenge replaces an unread one. No PUT while free heap is
under 2 MiB + 64 KiB. TLS, VMU and crypto stay on worker, game thread only copies
121 bytes. Each attempt still spends fresh ratchet output and a higher sequence.
A long load blocks recv and ACK send, so a stall past the TTL shows a true gap.

`directory_publish_status()` is for the menu lane, game thread, no I/O. OFF,
STARTING, LISTED, RETRYING (row may live, see listed_s), FAILED (no config or
identity), EXPIRED. listed_s is a local estimate from last ACK sent; master never
confirms ACK. On EXPIRED show "listing expired, match still joinable by address";
address is net_link_ip/net_link_port. Renewal stays offline: seed validation never
extends its own window, no seed is spent, no DELETE can be signed, row ages out.

Registry unchanged. PerKeyServers 4 with a fresh instance per publisher: unclean
exits leave records up to 600 s, so a fifth restart gets 429 until sweep. Retry
recovers.

## Private device provisioning

KOS getentropy mixes RAM/time and remains unsuitable here. Local
`tools/net/provision_directory_seed.py` uses host OS CSPRNG to create a private,
unique HALONETR VMS. Install once on one VMU using existing VMU tooling.
Never publish/share, install on multiple devices, reinstall initial file, or
restore a used VMU snapshot. Hardware cannot prevent clone/rollback; rollback
repeats RNG state. This is an explicit limitation, not tamper-resistant storage.

Runtime uses HKDF-SHA256 (RFC5869) to separate next secret state from entropy.
VMU next state must write and exactly read back before entropy becomes usable.
Worker-only mutex serializes simultaneous consumers. Missing/corrupt state,
write/readback failure, exhausted counter or denied clock policy fails closed.
Private seed is never baked into a public/shared disc or logged.

`--trust-console-clock` explicitly attests console UTC clock correctness.
Default does NOT trust it. Provisioned time bounds and previous-use time detect
misuse/expiry; they do not manufacture trusted current UTC. Hardware clock and
VMU rollback remain assumptions/limitations. No device state installed here.

`tools/net/provision_directory_identity.py` creates a separate private HALONETK
VMS:232 bytes, one VMU block. Its104-byte body includes magic, OS-generated seed,
derived public key and SHA256 integrity digest; VMS CRC also checked. Runtime
derives and compares public identity before use. Only public key is printed for
operator approval. Browsing/joining needs HALONETR224 bytes/one block; hosting
needs both files/two blocks. No real identity generated or installed here.

`tools/net/configure_directory.py --family dce` creates public DIRDCE.CFG from HTTPS
origin, pinned Ed25519 public key and DER trust anchor. `--advertised-port P`
sets the operator-approved external game port, leaving local5150 unchanged;
zero uses actual game port. DCEDIR02 retains original46-byte header then adds
little-endian port2 bytes before hostname+DER. DCEDIR01 remains readable.
The tool refuses to overwrite; `--replace` makes the file again after a version bump.
`tools/net/net_version.py` (run by `make mp-disc`) stops an image whose staged config
version differs from source; a stage script calling mkdcdisc itself runs `--configs-only STAGE`.
`--family native` writes the legacy native config. Copy into private test
disc staging explicitly. No private credentials in config. Current profile
supports TLS1.2 ECDHE-ECDSA AES128GCM with P256/P384 certificate chains; an
incompatible server fails rather than weakening the profile. Trust anchor
rotation and clock/seed renewal require explicit provisioning.

## Native hold and protocol provenance

Native authenticated rows are invite discovery, NOT IP endpoints. Their
Ed25519 key converts to X25519, whose hash plus token forms the invite:
`p2p_lobby.c:269,717-728`; `p2p.c:2718 parse_invite`, `2793 join_invite`,
`2878 p2p_join_invite`, `2891 p2p_join_listing`. Native transport then uses broker
signaling, authenticated UDP tunnel and reliable TCP stream stand-ins. Existing
`opence_lobby_begin` currently takes direct IPv4/port only. Dedicated invite
adapter work must supply real authenticated transport to existing admission;
listing selection never bypasses handshake/content/roster/loaded gates.
Until adapter integration, native rows are correctly nonjoinable.

Custom DCE wire differs from native OpenCE. No native row is labeled custom
compatible. DCE directory extends upstream canonical OpenCE-Master-v1 request
authentication, in a separate namespace and family. The separate service owns
endpoint proof, allowlist and expiry. Public synthetic Go fixture is preserved
byte-for-byte in `tests/fixtures/dce_directory_vectors.json`:
SHA256 `5ff86c3489acd7c8f23b186e7cb163424f87ebbd4d2bdc7d8f0c89c0b874adf7`.
Fixture seeds are public test data, never deployment/provisioning identities.

## Validation and costs

Actual new host C TLS fetch returned HTTPS200 and verified current signed empty
master response; wrong pinned key refused, pre-cancel refused.280 C checks cover
HTTP fragmentation/chunking/refusal/bounds and actual HKDF/seed clock/write/
readback faults. Actual worker state source runs strict+ASan/UBSan with only
platform/network seams mocked, covering refresh/cancel/drain/protocol refusal
and sanitized display, catalog compatibility and selection expiry. Publisher
worker strict+ASan/UBSan covers early challenge before HTTP response, ACK retries,
external-port mapping, heartbeat, DELETE and missing identity/entropy/config.
Actual C Ed25519 authorization and UDP ACK match Go bytes exactly; signed list
and ticket, schema/time/bounds/tamper/duplicate fixtures pass. Menu selection
fixture confirms host settings replace LOCAL choices and normal asynchronous
admission/handshake still runs. Native direct admission regressions run strict, fast and
sanitizer modes. Real-font host browser previews cover both themes and states;
these use labeled synthetic rows, not claimed live populated listing.

All runtime/TLS/menu/socket changed translation units compile with KOS and
DCE_OPENCE=0. Campaign make dry-run commands remain unchanged. Isolated
runtime link includes real VMU/TLS/crypto and stub shared-link functions; it is
not a final game link or physical runtime. Parity source review PASS; Designer
browser layout PASS for both themes, including exact DREAMCAST MATCHES label and 1/2 and 2/2 DCE-first fixture renders.

| Measurement | Bytes | Evidence limit |
|---|---:|---|
| Isolated full directory probe text/data/BSS |255396/2644/17516|KOS link, not game ELF|
| Same empty KOS baseline |92072/2140/15408|Same compiler/link flags|
| Probe incremental resident total |165936|Includes retained KOS/libc support; actual game sharing differs|
| Menu/draw/network glue object delta |2274 text +1 BSS|Against820fa776, DCE_OPENCE=0|
| menu_t revision cache |4|In existing menu instance|
| Directory-owned static BSS |1828|1800 view plus owner pointers/lock/state|
| Browse job heap / host publisher heap |24508 /23004|Mutually exclusive, excludes allocator overhead|
| Active fetch fixed context heap |3988|Additional during HTTPS; dynamic TLS/socket/DNS excluded|
| Worker stack reservation |32768|One worker; no device high-water yet|
| UDP inbox/outbox |136 each|Included in publisher heap;121-byte payload each|
| mp_net_poll static stack delta |20|152→172; compiler frame, not total call chain|
| net_link_recv static stack delta |8|44→52; compiler frame|
| VRAM / AICA additions |0 /0|No new visual/audio assets|

Prior TLS-only host measurement27638-byte payload peak is a separate fixture,
not current whole-game peak. Current dynamic TLS/KOS allocator and physical
stack/heap high-water remain unqualified. No FPS, hardware, WAN or paired-game
acceptance inferred from these source/host/link checks.

## First-use VMU readiness gate (2026-11-04)

Existing JOIN/HOST cards now inspect the actual first detected VMU asynchronously.
Valid imported records resume the original action once; each new action rechecks,
so no permanent ready cache survives a card replacement. JOIN requires seed and
clock policy; HOST additionally requires its existing approved signing identity.
DIRECT CONNECT stays independent of VMU provisioning.

Validation is read-only: package CRC, record digest/counter, explicit clock policy
and derived host public key. No RNG consumption, reset, VMU writes, creation or
secret logging occurs in the gate. Actual TLS still performs its serialized
ratchet/write/readback at use. Integrity checks do not prove entropy provenance;
private state must come from trusted per-device provisioning.

Checking shows B BACK. Terminal errors show A CHECK VMU / B BACK: this retries
validation only, never pretends to create private state. KOS can reuse the same
slot pointer on hotplug, so explicit retry is required even if pointer identity
is unchanged. Navigation, Back and menu reset cancel pending actions before a
same-frame completion can resume them. Job generation and page/row/settings bind
completion to its original action. Worker drains before reuse.

Missing VMU, damaged/unreadable records, missing setup, insufficient import space,
clock mismatch and expired/missing clock policy are distinct. Valid existing
records remain usable on a full VMU. Renewing policy is separate from correcting
console time. There is no active A SET UP while secure physical import is absent.
Browser provisioning before Play belongs to its separate worker; physical trusted
local transfer and exact write/readback remain OPEN. No secret in a shared image.

KOS DCE_OPENCE=0 changed-TU comparison against a266363b: +3018 bytes text, +45 B
static BSS and +4 B in menu_t; data/VRAM/AICA0. One temporary16384-byte worker stack,
plus unmeasured KOS thread/VMU reader allocations. Platform-check compiler frame356 B,
setup-poll44 B; menu_net_tick remains36 B. These are object/static-frame figures,
not final linked-game heap fit or physical high-water evidence.

Actual C SHA256/Ed25519 record tests with VMU/package seams and worker lifecycle
run strict+ASan/UBSan; menu tests cover pending failures, cancel/navigation/reset,
same-pointer repair/retry and manual LAN bypass. Parity source PASS; Designer
approved eight states in both themes from synthetic real-font renders. No device
hotplug, secure transfer, game boot or paired-play acceptance is inferred.

## Post-fetch search read cadence (2026-11-04)

CODED, source-only. After signed directory fetch, boot fingerprint and catalog
prechecks now sleep1 ms every32 callbacks instead of yielding every callback.
One worker-local job pointer/counter spans boot and all catalog scans; cancellation
is checked every callback and again after sleep. All reads, CRCs, catalog contracts
and selected-match full admission remain unchanged, with no retained cache.
This changes post-fetch search only, not HOST's separate full game-data check.
It is not included in frozen build11 and has no measured runtime speed result.

OpenCE `source/networking/network_client_manager.c:1315-1344` rejects missing or
incompatible maps before precache. This KOS scheduling adaptation preserves that
contract, signed-directory trust and existing DCE compatibility/expiry policy.

Context layout8 B on SH-4, within existing32768 B worker stack; compiler stack/text
delta remains unmeasured pending SDK qualification. Job heap/static state,
VRAM and AICA delta0 B. Blocking disc latency remains unbounded.
Actual runtime plus shared reader passes strict and ASan/UBSan with independent
Python zlib boot/catalog oracles, changed bytes/CRC refusal, mid-batch cancellation,
cancellation during the boundary sleep, missing boot, malformed catalog and
drain/retry. Parity source review PASS. Hardware, emulator timing and image
acceptance remain OPEN; this is no claim to fix the observed long HOST check.
