# Browser device storage

Play creates one private virtual memory card per browser profile and origin. An
exclusive Web Lock prevents concurrent tabs from writing it. The first card gets
a locally generated Ed25519 identity; its encrypted IndexedDB commit and exact
readback finish before any public-key enrollment request. Only the public key,
bounded challenge and signature leave the browser. The manifest's
`directoryMasterPublicKey` must equal the configured relay master pin.

Every full boot and Reset replaces HALONETR with 32 fresh OS-random bytes.
HALONETK remains stable. Both files use the actual game's VMS formats, one VMU
block each. A strict standard 128 KiB filesystem parser rejects invalid roots,
FAT chains, crosslinks, orphan allocations, duplicate names and full cards.
Other saves remain in their original blocks. There is no import/export interface.

The card is encrypted with a nonextractable AES-GCM key stored by IndexedDB
structured clone. Each changed checkpoint uses a fresh 12-byte nonce. Current
and previous validated encrypted snapshots are committed atomically; current
corruption fails visibly instead of silently restoring an older identity or RNG
state. This protects local storage bytes, not against compromised same-origin
JavaScript or browser-profile deletion. A cleared profile creates a new device.

The emulator flushes buffered stdio before MEMFS snapshots. Checkpoints require
two matching, structurally valid snapshots with valid owned VMS CRC/hash data.
Partial KOS FAT/directory transactions never replace the last valid snapshot.
Reset pauses at the final snapshot, commits/readbacks it and only then replaces
the runtime iframe. Persistence failure refuses Reset and leaves the runtime
available for retry. Periodic failures are visible. Abrupt browser/process
termination can lose changes since the last completed checkpoint; page shutdown
cannot guarantee an asynchronous IndexedDB commit.

Online setup is optional for offline Play. Missing or failed enrollment keeps
the RNG clock flag untrusted and reports online setup unavailable. A successful
authenticated, master-pinned enrollment supplies UTC plus a bounded monotonic
request interval. The Emscripten-only opt-in clock is set once before boot and
avoids Flycast's default local timezone offset. Full Reset obtains fresh clock
evidence and a fresh RNG seed. Provisioned mode refuses save-state restore.
Default and native Flycast behavior is unchanged.

## Qualification

The pinned VMU core actually booted b8 and accepted input. In separate isolated
headless runs with America/New_York and UTC browser timezones, a synthetic UTC
1793800000 produced actual KOS `_dc_boot_time` 1793800002 in both runs. The
address was resolved from the matching b8 ELF (`8c3fdea0`, eight bytes); actual
AICA RTC advanced without a timezone offset. These are clock-contract probes,
not a live enrollment or network test.

The authenticated local workerd utility then passed Play, input, full iframe
Reset, input again and mobile layout inspection. VMU readback established that
a foreign test save survived, HALONETK stayed identical and HALONETR changed.
The unconfigured backend left the clock flag zero. A separate actual browser
test verified lock refusal, encrypted current/previous snapshots, nonextractable
key, identity persistence across reload and refusal of a corrupted current
snapshot. Node tests include cross-realm iframe bytes, storage-failure Reset
refusal, in-progress FAT rejection and exact independent Python game-package and
Go enrollment-signature fixtures. Fixture seeds are explicitly public test data.

No new game image, live enrollment, guest DHCP, Host/Join, paired gameplay,
physical Dreamcast or audio-quality acceptance follows from these checks.
Guest networking remains unqualified. The existing two libc++ streambuf link
warnings and WebGL capability warnings remain recorded limitations.

## Storage and memory

Two files consume 1,024 bytes on the existing VMU. Current/previous AES-GCM
ciphertext is exactly 262,176 bytes plus 24 nonce bytes and browser key/record
metadata. The existing 128 KiB core card and MEMFS card are separate from this
persistent storage.

The new clock/provisioning fields measure 18 bytes of payload and a 24-byte
object span before final-link sharing/alignment: two doubles and two booleans.
The tested initial WASM memory remains 268,435,456 bytes. Dreamcast program RAM,
VRAM and AICA additions from this browser feature are zero.

Browser JavaScript keeps a 128 KiB current card and a 128 KiB comparison snapshot.
Changed commits additionally copy/encrypt/read back card buffers. Conservative
source accounting reaches roughly 1.125 MiB of card-sized buffers during a
changed checkpoint, plus small headers and crypto/IndexedDB/GC overhead. This
corrects the earlier 512–640 KiB proposal; it is not a measured browser heap
high-water or an enforced total-memory cap. Unchanged snapshots skip encryption
and storage writes.
