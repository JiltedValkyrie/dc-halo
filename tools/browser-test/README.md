# Halo browser test utility

One page, shared tester login, automatic pinned image preparation, Play/Reset, keyboard/gamepad controls and diagnostic download. No account database, lobby, chat, spectators or replacement Halo protocol.

**The b9 local Worker probe passed authenticated image preparation, boot, menu input, automatic device enrollment and trusted VMU clock setup. The production Ethernet adapter connected its authenticated gateway before the first guest frame. Guest DHCP, directory TLS and Host/Join remain unqualified: the probe did not reach the intended JOIN page and emitted no guest Ethernet frames. Earlier VMU-core qualification passed full Reset with stable identity, fresh RNG and preserved saves. Audio underruns and existing core WebGL capability warnings remain.**

## Local checks

Node 22+: `npm test`. No runtime dependencies or install needed.

Optional actual workerd/R2 check: set `MINIFLARE_MODULE` to an installed Miniflare entry-point file URL, then `node tests/runtime-smoke.mjs`. This test uses synthetic bytes and disposes its local workers. `MINIFLARE_DATE` optionally selects an older local binary's supported date; report that limitation rather than claiming production-date acceptance.

Public access: the committed `wrangler.jsonc` sets `PUBLIC_ACCESS` to `0`, so a plain deploy asks for the password. A public deployment opts in on its own deploy line: `npx wrangler@4.131.1 deploy --config wrangler.jsonc --var PUBLIC_ACCESS:1`. Wrangler replaces the Worker's plain variables on every deploy, so **a deployment that is public today must use that line on each deploy, or it goes private**. The secrets stay in place either way.

With `PUBLIC_ACCESS=1` the page needs no password and hands each browser a session. New sessions are limited to 20 a minute per IPv4 address or IPv6 /64 (`SESSION_LIMIT` binding, or a per-instance count if it is absent). `/files/*` still needs a valid session cookie. The gateway allows 2 leases per client and 10 new leases a minute per client (`HALO_GATEWAY_LEASES_PER_CLIENT`, `HALO_GATEWAY_LEASE_RATE`). These limits slow anonymous use of the bucket; they do not make it private: anyone who opens the page can read what the page reads. Upload only files you are willing to serve to any visitor while public.

Cloudflare packaging: installed Wrangler `deploy --dry-run --config wrangler.jsonc --outdir .wrangler/qualification`. No deployment performed by tests. Wrangler local preview needs ignored `.dev.vars` with `TEST_USERNAME` and `TEST_PASSWORD`; username uses 1–64 letters/digits/underscore/dash, password uses 16–256 printable ASCII characters. Use unique randomly generated deployment password. No default credentials. Browser presents a shared username/password sign-in form backed by a secure HttpOnly session cookie; HTTP Basic remains fallback.

When a server update lands, anonymous sign-ups go in the directory's public key pool. The gateway marks its keys `public` unless the launcher sets `HALO_ENROLLMENT_CLASS=operator`.

## Private deployment preparation

Lead supplies approved hostname, secret values and private files before deployment. Keep secrets in Wrangler secrets, never public configuration. Rotate shared password when team access changes. Basic fallback credentials may remain until the browser profile/session closes; this utility does not offer individual accounts or revocation.

`assets.run_worker_first: true` makes login run before **every** static route. User-approved workers.dev hosting enabled; preview URLs disabled. Worker also gates `/files/*` in both modes: Basic or a session when private, a session when public; optional `TEST_FILES` R2 binding must point at a private bucket with public access/custom-domain access disabled. Do not add public object URLs. Deployment configuration binds TEST_FILES to the dedicated private halo-dce-private-test bucket. Verify r2.dev access remains disabled and no bucket custom domain exists before uploading private files. Runtime files and private images never belong in Git.

Upload an approved `build.json` to that private bucket only after exact-image qualification. Schema:

```json
{
  "schema": 1,
  "status": "ready",
  "build": "<approved-alphanumeric-dot-underscore-dash-label>",
  "commit": "<40-lowercase-hex-source-commit>",
  "image": {
    "path": "/files/<approved-image>.cdi",
    "bytes": 1,
    "sha256": "<64-lowercase-hex-image-hash>"
  }
}
```

Example contains placeholders, not valid pins. Maximum selected image 128 MiB; larger builds need reviewed memory handling. Page checks byte count and SHA-256 before passing bytes to runtime. Browser temporarily holds image bytes and hashing/loading copies; final2 measured 256 MiB of WASM memory, excluding image copies and browser overhead. Mobile performance remains unmeasured. Missing manifest falls back to explicit pending state. The page downloads the authenticated pinned image automatically; no local file picker remains.

Image paths accept a single alphanumeric-leading basename with internal dots,
underscores and dashes, such as `halo-dce-v0.55-b9-mp0.15-PARITYTEST.cdi`.
Traversal, nested paths, URL/query syntax and `..` are rejected. Optional
`directoryMasterPublicKey` must match the actual image's directory master pin
before browser enrollment is trusted.

Runtime integration uses `public/runtime-adapter.mjs` and a disposable same-origin `runtime-frame.html`. `runtime-config.mjs` pins private JS/WASM bytes; JavaScript uses SRI and WASM is SHA-256 verified before instantiation. Reset destroys the old frame/audio context and boots the same verified image. Keep private core files outside Git. Guest-network support must be qualified before exposing Join. Reports contain build/hash, bounded event codes and numeric runtime/audio summaries; no serial dump, input stream, address or credentials.

Source audit and remaining gates: [browser test track](../../docs/archive/multiplayer/BROWSER_TEST_UTILITY.md).

After login the page automatically downloads and verifies the pinned image with progress. Play is only for starting a qualified emulator/audio; no CDI download click or file picker. One verified image is cached in IndexedDB by hash and reverified on reuse; each visit first requires a fresh authenticated manifest. Cache failure falls back to downloading. Clear site data to remove the cached private image.

## Device and guest transport lifecycle

[VMU storage](VMU.md) creates a persistent local identity, encrypts validated card
snapshots and generates a fresh RNG seed for every full boot. The production
adapter requests one authenticated same-origin gateway lease before starting
the core, pauses immediately after initialization, then connects the socket
before resuming guest execution. A nonzero startup frame count refuses online
activation. Reset, failure and page teardown close transport and revoke its
lease; late lease responses cannot restart a stopped core. Missing gateway
configuration leaves offline Play available.

Gateway authentication is shown separately from guest validation. Capability
remains `guestNetwork:false`. Numeric diagnostics include startup frames,
guest-device/transport readiness and frame/drop counts, never packet contents,
addresses, lease tokens or keys. The latest full Node suite passes 73 tests;
the local b9 runtime evidence is detailed in the browser test track. No paired
automation or additional headless probing is active.

## VMU screen

Every session, host or guest, shows VMU 1's LCD in the game picture's lower right at 2x, in the core's default colours. It uses the pinned core's own options (`reicast_vmu1_screen_*`, set in `public/runtime-frame.mjs`), so no core rebuild and no game change. Local headless check on the mp030 image reached menus, not a match.
