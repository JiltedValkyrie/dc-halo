# Console online setup: design (F-MP-CONSOLE-ID, 2026-11-05)

User 11-05: real Dreamcast + real VMU must reach FIND MATCH over DreamPi or BBA. Today HALONETK, HALONETR and trusted clock come only from browser tool or Flycast kit.

**Choice: in-game SET UP on console.** PC path rejected: moving VMS files to real VMU needs extra hardware most players lack, and a PC file invites copy and restore of seed (rollback repeats RNG).
Build flag `DIRECTORY_CONSOLE_SETUP`, default 0. Wording approved 11-05, panel fit being checked. Off: every object same as before.

## Flow

1. FIND MATCH, no HALONETR: card offers A SET UP.
2. (#271, her order 2026-11-10, replaces the wiggle gather) No gather screen, no percent, no wait: the key pool is made silently once the link is up. B still cancels, nothing written.
3. Link up (DreamPi or BBA). One TLS GET `/v1/dce/servers?limit=1`, certificate time flags ignored for this request only.
4. Master-signed `master.time` = UTC. Clock set in RAM only (`dc_boot_time`). Console RTC never written.
5. HKDF makes key seed and ratchet seed. Write HALONETK (new file only), readback. Write HALONETR, readback.
6. POST public key to `/v1/public-enrollment/challenge`, sign proof, POST `register`. Failure keeps VMU, JOIN still works. HOST tries PUT first: a 403 enrolls once, then one more PUT; an approved key spends nothing.
7. Recheck VMU, resume original action.

Every later power-on: first online action runs step 3-4 without asking (record flag 2). Ratchet first, write and readback, then use.

## Hard parts

**(a) Entropy. SUPERSEDED by #271 (her order): the credit rules below no longer run. The pool is the same SHA-256 hash, now of timers (TMU ns, ms), RTC, stack address, the console ID (syscall_sysinfo_id, the 64-bit ID in the flash) and any pad samples seen while the link comes up (a free bonus, never a gate); HKDF as before; saved to the VMU once. Leftover risk: someone who knows the power-on time can narrow the guess space; the key is per VMU file (a different VMU = a new identity). KOS exposes no VMU serial; the vmufs root has only a format time. Original text:** KOS getentropy stays unsuitable (RAM + time). Pool = SHA-256 over controller samples (buttons, triggers, stick, TMU ns), plus uncredited: RTC, uptime, stack bytes, VMU timing, link address.
Credit only from player input: changed sample, not same delta as last, 1/2 bit each. Need 256 samples (128 bits credited) and x and y spread >= 64. Estimate, not proof. Stick samples tied to 60 Hz maple poll, so timing adds little; ADC low bits and human path carry it.
Root = HKDF(pool). TLS bytes and key bytes come from separate HKDF labels, so TLS output never reveals key material short of guessing pool.
Later sync: ratchet old secret + fresh uncredited jitter. No gather.

**Server entropy: not used as secret.** Only salt: SHA-256 of signed reply body enters HKDF. Dedicated endpoint adds little: first TLS is keyed from same pool, so anyone able to guess the pool also reads "secret" server bytes off the wire.
- Hostile server: cannot choose or predict key (HKDF with unknown root). It knows the salt, so salt gives zero secrecy from it. It can lie about time, see (b). It never gets private key or seed.
- Salt does separate two consoles with same pool (cloned emulator state), since time differs.
- Weak pool (scripted input, emulator replay): key guessable offline from public key. Limit: attacker gets that device's listing identity only. Ed25519 signing is deterministic: bad RNG later cannot leak key.

**(b) Time.** Console clock usually local time or wrong, sometimes dead battery. Certificate check would fail, so one request skips only EXPIRED and FUTURE flags. Chain to pinned anchor and hostname still required. Time = `master.time` inside body signed by pinned master (same fields as Flycast kit check).
- No client nonce in list, so reply can replay. Needs cert key valid at some past time for this host + old signed list. Result: stale clock, then normal strict TLS fails or list rows look expired. Fails closed. Floor: utc >= record last-use (flag 2) refuses older time.
- Optional server hardening later: nonce echo. Not required.
- Clock lives in RAM. Wrong RTC never blocks. Other software and BIOS clock untouched.

**(c) Enrollment.** Public key + proof only. Reply is TLS-trusted, not master-signed: `public_enroll.py` re-serialises JSON and drops Signature headers. Forged OK only means later HOST gets 403. Console signs only the exact six-line domain text, after checking master key id, key id and field shapes.

**(d) VMU.** `vmufs_write` without overwrite for HALONETK; never replaced. Valid or corrupt K: never touched. Corrupt K: HOST refuses, player removes file in BIOS menu. HALONETR: new, or replaced only when it fails integrity, always with fresh gather (never old bytes). Free-block check before any network. Full card with 1 free: R only, JOIN works, HOST reports full. Other saves untouched by API. Device change mid-job: refuse. Exact readback before use. vmufs is not atomic: power loss leaves a corrupt file, handled above.

**(e) Renewal.** Flag 2 window (30 days) rewritten every sync, so active player never expires. Long-idle card: signed time reopens window; ratchet state integrity only. Flag 1 (browser, kit): behaviour unchanged, including offline renewal. Key does not expire. Revoked key: HOST refused, JOIN works.

**(f) Memory.** Gather state and job on heap only while running, menu only, never in match. Same TLS worker as FIND MATCH (32 KiB stack, TLS peak about 28 KiB). Refuses under 256 KiB free. On, MP ELF, SERIAL_VERBOSE image: text +8,468 B, BSS -22,976 B, `_end` -14,016 B. Offset: `campaign_opening_bsp` probe (22,972 B) moves to heap for that campaign load check only; alloc failure answers CAMPAIGN_NONE. Campaign ELF untouched. Job heap about 25 KiB plus TLS peak.

## What server needs

- Stage `later-stages.sh enrollment` live on directory host. A relayed JOIN needs an approved key too (relay.go relayJoin): a 403 on PUT .../join enrolls once and tries one more PUT, as HOST does (real console 11-05: setup looked done, the server had no key, the join got "No answer from the host").
- No new route. Caddy snippet already maps `/v1/public-enrollment/*`.
- Limits unchanged: 10/min and 3 new keys/day per address, 100/day total. Shared DreamPi NAT counts as one address.

## Trust limits (say plainly)

VMU clone or restore repeats RNG: hardware cannot stop it. Owner of the console can extract key. Per-address limit is only sybil bound. Disc must carry DIRDCE.CFG with master pin and anchor; anchor rotation needs new disc.

## Proof so far

Host: tests/test_directory_console.py (strict, ASan/UBSan, Python oracle for files and proof). KOS: tests/directory_console_kos_probe.c on hidden Flycast, real vmufs, throwaway VMU, simulated server. Panel stills of each state: wording fits; offer line wraps to 2 lines.
Not run: real TLS GET and POST from the game, real gather, console, DreamPi, BBA.
Panel draws only note and footer. Approved 11-05: gather percent at end of the note line. Samples count half, each axis a quarter; 100 only when all thresholds are met. Pad moved without one axis stops below 100 until that axis moves.
