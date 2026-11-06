# Chupathingy POC: preserved checkpoint, 2026-11-06

This is an experimental source checkpoint, not a playable crossplay build.
Originally prepared against feature/chupathingy-crossplay-spike at 57b600ba.
Published on top of b974fe9ada3f57ebb54c2f94dcf5417d7f9a5127, preserving the
newer CI and recovered native authority/prediction/report modules. The three
modified base-file Git blobs matched the current remote exactly. No older
level/menu/network stack was restored over Build 14.

## Implemented

- A bounded C lifecycle controller composing the existing native session codec.
  It preserves explicit OFF behavior and requires separate content verification,
  real map loading, world synchronization and completed-tick callbacks.
- Host-only UDP discovery and TCP admission using that C codec, with name,
  endpoint, capacity, nonce, frame, timeout and receive-budget checks.
- Explicit admission layouts for network 32 (116-byte framed join and
  13,120-byte settings) and network 41 (350-byte framed join and 13,136-byte
  settings). This is admission-format support, NOT simulation compatibility.
- A default-OFF build fragment requiring MP_OPENCE=1. It is not yet included
  from mk/mp.mk, and no menu/gameplay integration is claimed.
- Tests for opt-in OFF/no-network, malformed/refused replies, fragmented settings,
  reconnect, stale lifecycle receipts and build gates.

## Re-run evidence

24 Python unittest cases passed again in the local Linux container before
publication, with no skips. The suite includes C compilation with GCC strict,
GCC fast-math, Clang strict, and Clang AddressSanitizer/UndefinedBehaviorSanitizer,
plus real loopback UDP/TCP exchanges with explicitly SYNTHETIC hosts. These are
not Chupathingy-process, Flycast or Dreamcast results. A test named for v32 means
synthetic wire-layout coverage, not a real Chupathingy binary.

    python -m unittest discover -s tests -p 'test_chupathingy_flow.py' -v
    python -m unittest discover -s tests -p 'test_chupathingy_admission.py' -v

## Not completed

- Production binding to the current Build 14 menu, level loop and native
  world/authority/weapon/prediction modules; review of preserved checkpoints.
- Version-specific gameplay for network 32. The lifecycle intentionally refuses
  a full-game path for 32; admission alone is allowed.
- Real Chupathingy-host admission with user-owned maps, shared movement/combat,
  inventory, death/respawn, scoring, match end and reconnect.
- SH-4 linked-size and runtime memory/CPU measurements; real BBA/DreamPi play.
- Full-regression testing and independent project review.
- Central FEATURE_GAPS/index integration. This checkpoint must NOT be merged or
  called finished until its row and references accompany actual integration.

No DCE v7 protocol or campaign source is changed. No release image, version bump,
service deployment, account provisioning, downloaded Halo data, or copied
third-party implementation is included. Runtime OFF object identity for the
modified native codec is not yet measured; do not infer it from host tests.

The saved archive's source and test files are preserved byte-for-byte; only this
note was updated to record publication rather than an unpushed local state.
The branch update is a normal fast-forward, never a force push. Main and Build 14
are not updated by this checkpoint.
