#!/usr/bin/env bash
# backup_push.sh [BRANCH]   snapshot the whole working tree (tracked + untracked, .gitignore respected, dirty or not) as one commit on top of HEAD
# and force-push it to origin BRANCH (default backup/nightly). Never touches the current branch, the index or the working tree.
# Lead runs it every 30 minutes (user order 2026-11-16, after the T7 drive drop). Restore: git fetch origin backup/nightly; git checkout FETCH_HEAD -- <path>.
set -eu
cd "$(git rev-parse --show-toplevel)"
BR="${1:-backup/nightly}"
GD="$(git rev-parse --git-dir)"
export GIT_INDEX_FILE="$GD/backup.index"
trap 'rm -f "$GIT_INDEX_FILE"' EXIT
cp "$GD/index" "$GIT_INDEX_FILE"
git add -A >/dev/null 2>&1
TREE="$(git write-tree)"
HEAD_C="$(git rev-parse HEAD)"
if [ "$TREE" = "$(git rev-parse 'HEAD^{tree}')" ]; then
    COMMIT="$HEAD_C"
else
    COMMIT="$(git commit-tree "$TREE" -p "$HEAD_C" -m "backup snapshot $(date -u +%Y-%m-%dT%H:%MZ) on $(git branch --show-current)")"
fi
git push --force --quiet origin "$COMMIT:refs/heads/$BR"
echo "$(date -u +%Y-%m-%dT%H:%MZ) pushed $COMMIT to $BR (HEAD $HEAD_C)"
