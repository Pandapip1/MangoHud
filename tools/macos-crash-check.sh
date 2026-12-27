#!/usr/bin/env bash
# Usage: macos-crash-check.sh BAD_COMMIT TEST
# Builds the darwin tests at BAD_COMMIT (flake taken from HEAD) and runs TEST with the malloc scribbler on: it must crash.
# Then builds HEAD and runs TEST the same way: it must pass. Run inside a queue job; it needs $QD_GCROOTS.
set -euo pipefail
bad=${1:?commit that must crash}
test_name=${2:?test binary name}
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
worktree="$root/.worktrees/crash-check-$bad"
git worktree add --detach "$worktree" "$bad"
trap 'git worktree remove --force "$worktree"' EXIT
git -C "$worktree" checkout "$(git rev-parse HEAD)" -- flake.nix flake.lock nix
nix build --out-link "$QD_GCROOTS/bad" "$worktree#packages.aarch64-darwin.darwin-tests" -L
status=0
MallocScribble=1 MallocPreScribble=1 "$QD_GCROOTS/bad/bin/$test_name" || status=$?
echo "$bad: exit status $status"
if [ "$status" -eq 0 ]; then
  echo "expected $test_name to crash at $bad" >&2
  exit 1
fi
nix build --out-link "$QD_GCROOTS/good" "$root#packages.aarch64-darwin.darwin-tests" -L
MallocScribble=1 MallocPreScribble=1 "$QD_GCROOTS/good/bin/$test_name"
