# DCE directory request checkpoint, 2026-11-04

PARTLY. Isolated caller-owned request staging, not linked into any image.
No Find Games UI, HTTP client, crypto implementation, master JSON parser,
worker or endpoint configured. Embedded host-listing parser added below.
No commit, push, asset bake, numbered image, emulator or WAN test.

OpenCE source: `port/linux/src/master_list.c` keeps browser generation and
worker lifecycle; `master_url_allowed` constrains origins, list verification
uses pinned keys. `docs/master_protocol.md` defines OpenCE-Master-v1;
`port/web/site/servers.js` verifies master and host signatures. Existing native
direct join remains unchanged. DCE staging mirrors generation invalidation;
no native protocol implementation claimed.

`src/net/directory_request.c/h` stages at most 16 KiB exact response bytes and
16 rows. Oversized signed documents fail completely; no truncation. Cancel,
refresh, timeout and stale completion clear/refuse data. Generation never wraps.
Zero-initialized object defaults unavailable. Calls must occur on menu thread;
future worker queues results and never writes caller storage directly.

Security provider remains OPEN. `verified` is internal test/provider contract,
not cryptographic verification. Future provider must enforce HTTPS certificate
and hostname checks, pinned master Ed25519, host signatures, freshness, native
schema/build/network compatibility, no redirects or insecure fallback, and
cancel/drain ownership. No callback or menu may trust a network `verified` field.
Provider must bound its own TLS/parser/worker memory before integration.

Measured standalone SH-4 `-Os -std=c11`: request text 536 B, data/BSS 0 B.
Caller storage 17,812 B SH4 / 17,816 B host; compile-time assert keeps target
storage below 20 KiB.
Current linked cost 0 B because module deliberately excluded from MP makefile.
New VRAM/AICA 0 B. Future menu storage must reuse an approved arena or provide
offset; this checkpoint allocates no static state/heap and claims no free-RAM gate.

Validation: focused C lifecycle passes with ASan/UBSan and strict warnings;
SH-4 object compiles with strict warnings. Covers exact cap/overflow, rejected
verification, stale generations, cancellation, timer wrap, row-count cap,
unterminated row labels, null input and generation exhaustion. Windows
`tests.test_no_local_paths`: 2 pass. Initial WSL path-check attempt failed
because Linux git cannot resolve Windows worktree metadata; rerun passed on
Windows. No source revision or runtime performance changed.

Next: reviewed HTTPS/Ed25519 provider and real signed fixtures, measured total
TLS cost, approved caller storage reuse, designer-reviewed Find Games page,
native admission mapping, DreamPi/Flycast two-network join/lifecycle gates.

## Embedded listing parser checkpoint

`directory_listing.c/h`: exact 140..268-byte host listing from master response
`servers[].listing`, after base64 decode. Actual call chain in sibling
`tools/server-directory/client.mjs`: `native.verifyList` checks pinned master
signature over exact JSON bytes, then `native.readEntry` extracts listing, then
`native.decodeListing` checks embedded host signature. This C component covers
only that final binary parse/signature-provider boundary. It does not replace
outer master verification, JSON parsing, base64 decoding or signed expiry checks.

Truth: pinned OpenCE `port/linux/src/p2p_lobby.c` functions `listing_read`,
`listing_signed`; `port/web/site/servers.js` function `decodeListing`. Public
fixed vectors from opence-master-server commit
`a38bbbf7add066bce3ec429cc97717db75e0194c`, `testdata/vectors.json`, reduced to
public listing bytes and expected fields in tests. No operator/private keys.
Source and vectors sign eleven ASCII bytes `hceu-lobby-1` followed by exact
pre-signature listing bytes, without NUL. Protocol prose currently says twelve;
executable source and fixed vectors establish eleven.

Parser refuses missing verifier, closed listings, wrong network version,
invalid capacity, lengths or framing. Output stays zero on every refusal.
Names follow native NUL termination/nonprintable-to-question-mark sanitizing.
Password entries preserve sealed token separately and leave plain token zero.
Host signatures establish host identity/details, never public IP or gameplay
compatibility. No address is derived or synthesized; native invite/key conversion
and admission remain OPEN. Provider callback must reject small-order keys as
native `p2p_ed25519_verify` does, in addition to RFC8032 verification; no real
Dreamcast crypto provider shipped. Test callback uses host cryptography only.

Measured SH4 parser text673 B, data/BSS0 B; output212 B; compiler stack476 B
plus nested text-reader12 B (488 B known path), excluding provider/libc stack.
Combined standalone request+parser text1209 B; neither linked. Caller request
17812 B plus one separate output212 B plus known parser stack488 B totals18512 B
before caller/TLS/crypto/library costs. No heap, resident buffers, VRAM or AICA.
No claim full secure-provider RAM fits. Existing icon loan8960 B is too small;
storage reuse/offset must be approved before integration.

Validation: 7 focused tests pass, including real Ed25519 verification of fixed
public vectors, all byte mutations and truncations, wrong version/missing
provider, sealed-token separation, signed sanitation/capacity fixtures and
synthetic JSON-to-embedded-listing boundary. Sanitizer harness covers50,869
mutated length/input combinations plus normal/null cases; ASan/UBSan clean.
SH4 strict compile and diff-check pass. No actual populated hosted-response
fixture yet; synthetic envelope explicitly labelled. Parity scoped PASS: bounds, upstream vectors, fail-closed provider and zero linked cost. Scholar: campaign55/MP15 unchanged; runtime gates remain OPEN.
