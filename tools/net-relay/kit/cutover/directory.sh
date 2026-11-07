#!/usr/bin/env bash
# USER RUNS THIS, in a visible window, inside WSL as root. Moves the live directory to the server.
#   directory.sh cutover   stop PC directory, copy state, verify by hash, start server services
#   directory.sh rollback  stop server services, restart PC directory with its untouched state
# Settings come from a private env file, $CUTOVER_ENV: DOMAIN, SSH_TARGET, SSH_KEY, PC_STATE (holds master.key
# and approved.json), PC_RUN (holds dce-nonces.db and its marker), PC_MATCH (pgrep pattern of the PC directory).
# SSH_KNOWN_HOSTS names a file holding the server's host key, checked out of band, e.g. from the provider's console:
#   ssh-keyscan is NOT enough on its own; compare `ssh-keygen -lf <file>` with the fingerprint the server shows.
# Key material is piped, never printed or logged. PC files are copied, not removed, so rollback has them.
set -euo pipefail
action=${1:?cutover or rollback}
. "${CUTOVER_ENV:?set CUTOVER_ENV}"
work=${CUTOVER_WORK:-/root/work/net-relay/cutover}
wait_seconds=${NONCE_WAIT:-61}
if [ -z "${SSH_SHIM:-}" ]; then
  [ -s "${SSH_KNOWN_HOSTS:-}" ] || { echo 'set SSH_KNOWN_HOSTS to a file with the pinned server host key' >&2; exit 2; }
fi
mkdir -p "$work"; chmod 700 "$work"
key=$(mktemp -p /dev/shm); chmod 600 "$key"; cat "$SSH_KEY" > "$key"
upload=$(mktemp -d -p /dev/shm)
cleanup() { rm -rf "$upload"; rm -f "$key"; }
trap cleanup EXIT
R() { if [ -n "${SSH_SHIM:-}" ]; then "$SSH_SHIM" "$@"; else ssh -i "$key" -o BatchMode=yes -o StrictHostKeyChecking=yes -o UserKnownHostsFile="$SSH_KNOWN_HOSTS" -o GlobalKnownHostsFile=/dev/null "$SSH_TARGET" "$@"; fi; }
private=${REMOTE_PRIVATE:-/var/lib/halo/private}
kit=${REMOTE_KIT:-/root/halo-kit}

pc_start() {
  [ -s "$work/pc-directory.cmd" ] || { echo 'no saved PC command: nothing to restart' >&2; return 1; }
  if pgrep -f "$PC_MATCH" >/dev/null; then echo 'PC directory already running'; return 0; fi
  mapfile -d '' args < "$work/pc-directory.cmd"
  setsid nohup env -i PATH=/usr/bin:/bin "${args[@]}" >> "$work/pc-directory.log" 2>&1 < /dev/null &
  sleep 1
  pgrep -f "$PC_MATCH" >/dev/null || { echo 'PC directory did not start' >&2; return 1; }
  echo 'PC directory running with its original state'
}

rollback() {
  echo 'Rollback: stopping server directory'
  R "systemctl stop halo-ingress halo-directory" || echo 'Server not reachable. Check it is stopped before going on.' >&2
  # One master key must not be live twice. Nonces only matter for this window.
  sleep "$wait_seconds"
  pc_start
}

verify() {
  if [ -n "${VERIFY_CMD:-}" ]; then $VERIFY_CMD; return; fi
  headers=$(curl -sS -D - -o /dev/null --max-time 20 "https://directory.$DOMAIN/v1/dce/servers?limit=1")
  grep -q '^HTTP/[0-9.]* 200' <<<"$headers" && grep -qi '^signature: ed25519=' <<<"$headers"
}

cutover() {
  R "test -d $private && test -f $kit/install.sh"
  for f in "$PC_STATE/master.key" "$PC_STATE/approved.json" "$PC_RUN/dce-nonces.db" "$PC_RUN/dce-nonces.db.dce-identity"; do
    [ -s "$f" ] || { echo "missing $(basename "$f")" >&2; exit 2; }
  done
  pid=$(pgrep -f "$PC_MATCH" | head -1)
  [ -n "$pid" ] || { echo 'PC directory is not running' >&2; exit 2; }
  cp "/proc/$pid/cmdline" "$work/pc-directory.cmd"
  trap 'status=$?; if [ $status -ne 0 ]; then echo "Failed. Rolling back."; rollback || true; fi; cleanup; exit $status' EXIT
  echo 'Stopping PC directory'
  kill -TERM "$pid"
  for _ in $(seq 50); do kill -0 "$pid" 2>/dev/null || break; sleep 0.2; done
  if kill -0 "$pid" 2>/dev/null; then echo 'PC directory did not stop' >&2; exit 3; fi
  cp -p "$PC_STATE/master.key" "$PC_RUN/dce-nonces.db" "$PC_RUN/dce-nonces.db.dce-identity" "$upload/"
  for extra in dce-nonces.db-wal dce-nonces.db-shm; do [ ! -s "$PC_RUN/$extra" ] || cp -p "$PC_RUN/$extra" "$upload/"; done
  # Test candidate_ip rows stay behind. A public server has no use for them.
  python3 - "$PC_STATE/approved.json" "$upload/approved.json" <<'PY'
import json,sys
rows=json.load(open(sys.argv[1]))
for row in rows:row.pop('candidate_ip',None)
json.dump(rows,open(sys.argv[2],'w'),indent=1)
PY
  (cd "$upload" && sha256sum * > "$work/upload.sha256"; chmod 600 "$work/upload.sha256")
  tar -C "$upload" -cf - . | R "tar -C $private -xf - --no-same-owner"
  R "cd $private && sha256sum -c --quiet --status -" < "$work/upload.sha256"
  echo 'Hashes match'
  R "cd $kit && bash install.sh directory $DOMAIN" > "$work/install-directory.log" 2>&1
  for _ in 1 2 3 4 5; do verify && break; sleep 3; done
  verify
  echo 'Server directory answers with a signed list. PC copies kept for rollback.'
}

case $action in
  cutover) cutover ;;
  rollback) rollback ;;
  *) echo 'cutover or rollback' >&2; exit 2 ;;
esac
