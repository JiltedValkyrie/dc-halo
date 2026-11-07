# One user per service (S3-25)

Before: the gateway (libslirp, internet-reachable through the page), the relay, sign-up and ingress all ran as `halo`, the user that owns the directory's master signing key. A bug in any of them could read that key.

After:

| Service | User | Extra groups | Reads or writes |
|---|---|---|---|
| halo-directory | `halo` | none | `private/` (master.key, approved.json, nonce db, directory.flags, its own relay.key and enrollment.token). Unit paths unchanged. |
| halo-gateway | `halo-gateway` | halo-signup | `gateway/` |
| halo-relay | `halo-relay` | none | `relay/` |
| halo-enroll | `halo-enroll` | halo-signup | `enroll/`, `signup/` |
| halo-ingress | `halo-ingress` | none | `ingress/` |

All paths are under `/var/lib/halo`, which becomes `root:root 755`. `private/` stays `halo 700`. Each network service also sets `InaccessiblePaths=/var/lib/halo/private`.

Shared files:
- `signup/` (`root:halo-signup 2770`, services run with `UMask=0007`): revoked.txt (read), public-enroll.json and its lock (read and write).
- Shared secrets are copied, not shared: the relay key is in `private/` and `relay/`; the enrollment token is in `private/`, `gateway/` and `enroll/`, each mode 600. Changing one means changing all its copies.

`revoke_key.py` now appends to `signup/revoked.txt`.

## What this does not close

The gateway and sign-up services still hold the operator enrollment token. A compromised gateway can no longer sign directory replies or read approvals, but it could still call the operator enrollment API, including with class `operator`. Closing that takes a directory change: a token limited to class `public`. The directory lives in its own repository, so this is reported, not done here.

## Apply (owner only)

1. Upload the new kit and payload to the server, and copy the payload files to `/opt/halo` (root-owned).
2. `bash migrate-users.sh check`
3. `bash migrate-users.sh apply`. It backs up to `/root/halo-backup-users-<UTC>`, stops all five services (live matches and listings drop; a listing returns within one publish cycle), moves files, installs units, starts what was enabled, and fails if any network service can read master.key.
4. Check: a directory read, a browser session, a sign-up, `journalctl -u halo-gateway -n 20`.

The kit's `worker.sh` reads the new key paths. Worker secrets do not change, because the key values do not change.

## Rollback

`bash migrate-users.sh rollback /root/halo-backup-users-<UTC>`, then put the old payload files back if they were replaced in step 1. It restores `/var/lib/halo` and the units as they were at the backup, so any sign-up since then is lost (a new key signs up again). The extra users stay and do nothing.

## Not run

`migrate-users.sh` has passed `bash -n` and a host test of its file table only. It has not run on a server or in a container with systemd.
