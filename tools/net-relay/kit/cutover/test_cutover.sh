#!/usr/bin/env bash
# Local rehearsal with fake files, a fake PC directory process and a shim for the server. No network.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
T=$(mktemp -d); trap 'pkill -f "$T/fake-directory" 2>/dev/null || true; rm -rf "$T"' EXIT
mkdir -p "$T/state" "$T/run" "$T/remote/private" "$T/remote/kit"
echo SECRETKEYMATERIAL > "$T/state/master.key"
echo '[{"public_key":"ed25519:aa","candidate_ip":"192.0.2.1"},{"public_key":"ed25519:bb"}]' > "$T/state/approved.json"
echo db > "$T/run/dce-nonces.db"; echo id > "$T/run/dce-nonces.db.dce-identity"
touch "$T/remote/kit/install.sh" "$T/k"
printf '#!/bin/sh\nwhile :; do sleep 1; done\n' > "$T/fake-directory"; chmod +x "$T/fake-directory"
cat > "$T/shim" <<XE
#!/usr/bin/env bash
if [ -n "\${FAIL_INSTALL:-}" ] && [[ "\$*" == *"install.sh directory"* ]]; then exit 7; fi
[[ "\$*" == systemctl* ]] && { echo stopped >> "$T/remote/stopped"; exit 0; }
[[ "\$*" == *"install.sh directory"* ]] && { echo up > "$T/remote/up"; exit 0; }
bash -c "\$*"
XE
chmod +x "$T/shim"
cat > "$T/env" <<XE
DOMAIN=example.org; SSH_TARGET=x; SSH_KEY=$T/k; PC_STATE=$T/state; PC_RUN=$T/run; PC_MATCH=$T/fake-directory
XE
export CUTOVER_ENV=$T/env CUTOVER_WORK=$T/work NONCE_WAIT=0 SSH_SHIM=$T/shim REMOTE_PRIVATE=$T/remote/private REMOTE_KIT=$T/remote/kit VERIFY_CMD=true
start() { setsid nohup "$T/fake-directory" >/dev/null 2>&1 </dev/null & sleep 0.5; }
fail() { echo "FAIL $1"; exit 1; }

# Without a shim the host key must be pinned; nothing runs otherwise.
out=$(env -u SSH_SHIM SSH_KNOWN_HOSTS= bash "$here/directory.sh" cutover 2>&1) && fail 'ran with no pinned host key'
grep -q SSH_KNOWN_HOSTS <<<"$out" || fail "no host key message: $out"
grep -q accept-new "$here/directory.sh" && fail 'accept-new is back'

# Good cutover.
start
out=$(bash "$here/directory.sh" cutover 2>&1) || fail "cutover: $out"
pgrep -f "$T/fake-directory" >/dev/null && fail 'PC directory still running'
[ -f "$T/remote/up" ] || fail 'server not started'
cmp -s "$T/state/master.key" "$T/remote/private/master.key" || fail 'key differs'
grep -q candidate_ip "$T/remote/private/approved.json" && fail 'candidate_ip moved'
grep -q candidate_ip "$T/state/approved.json" || fail 'PC approvals changed'
grep -q SECRETKEYMATERIAL <<<"$out" && fail 'key printed'
grep -rq SECRETKEYMATERIAL "$T/work" && fail 'key in work files'

# Manual rollback restarts with the same arguments.
out=$(bash "$here/directory.sh" rollback 2>&1) || fail "rollback: $out"
pgrep -f "$T/fake-directory" >/dev/null || fail 'PC directory not restarted'
[ -f "$T/remote/stopped" ] || fail 'server not stopped'

# Corrupted copy: hash failure rolls back on its own.
pkill -f "$T/fake-directory" || true; sleep 0.3; start
rm -f "$T/remote/stopped"
cp "$T/shim" "$T/shim.good"
python3 -c "import sys;p=sys.argv[1];t=open(p).read().replace('bash -c \"\$*\"','[[ \"\$*\" == *sha256sum* ]] && exit 1; bash -c \"\$*\"');open(p,'w').write(t)" "$T/shim"
if bash "$here/directory.sh" cutover >/dev/null 2>&1; then fail 'bad hash passed'; fi
pgrep -f "$T/fake-directory" >/dev/null || fail 'no auto rollback on hash failure'
cp "$T/shim.good" "$T/shim"

# Install failure rolls back on its own.
pkill -f "$T/fake-directory" || true; sleep 0.3; start
if FAIL_INSTALL=1 bash "$here/directory.sh" cutover >/dev/null 2>&1; then fail 'bad install passed'; fi
pgrep -f "$T/fake-directory" >/dev/null || fail 'no auto rollback on install failure'
echo 'cutover rehearsal PASS'
