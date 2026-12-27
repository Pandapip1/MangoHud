#!/usr/bin/env bash
# Usage: red-green.sh PARENT COMMIT COMMAND...
# Runs COMMAND in a worktree at PARENT, where it must fail, and at COMMIT, where it must pass.
# Run inside a queue job; it needs $QD_GCROOTS.
set -euo pipefail
parent=${1:?parent commit}
commit=${2:?commit}
shift 2
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
nix build --out-link "$QD_GCROOTS/python" nixpkgs#python3
export PATH="$QD_GCROOTS/python/bin:$PATH"
for rev in "$parent" "$commit"; do
  worktree="$root/.worktrees/red-green-$rev"
  git worktree add --detach "$worktree" "$rev"
  trap 'git worktree remove --force "$worktree"' EXIT
  status=0
  (cd "$worktree" && "$@") || status=$?
  git worktree remove --force "$worktree"
  trap - EXIT
  echo "$rev: exit status $status"
  if [ "$rev" = "$parent" ] && [ "$status" -eq 0 ]; then
    echo "expected a failure at $parent" >&2
    exit 1
  fi
  if [ "$rev" = "$commit" ] && [ "$status" -ne 0 ]; then
    exit "$status"
  fi
done
