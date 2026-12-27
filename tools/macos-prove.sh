#!/usr/bin/env bash
# Usage: macos-prove.sh FAILING_COMMIT PACKAGE
# Builds the flake package (test binaries in bin/, run here outside the nix sandbox for IOKit access) at FAILING_COMMIT (must fail) and at HEAD (must pass).
# The failing tree takes flake.nix from HEAD, so only the code under test differs.
# Run inside a queue job: macos-prove.sh needs $QD_GCROOTS.
set -euo pipefail
failing=${1:?commit that must fail}
package=${2:?flake package}
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
worktree="$root/.worktrees/prove-$package"
git worktree add --detach "$worktree" "$failing"
git -C "$worktree" checkout "$(git rev-parse HEAD)" -- flake.nix flake.lock
trap 'git worktree remove --force "$worktree"' EXIT
if (cd "$worktree" && nix build --out-link "$QD_GCROOTS/before" ".#packages.aarch64-darwin.$package" -L); then
  echo "expected a failure at $failing but it built" >&2
  exit 1
fi
nix build --out-link "$QD_GCROOTS/after" "$root#packages.aarch64-darwin.$package" -L
failed=0
for test in "$QD_GCROOTS"/after/bin/*; do
  echo "== $(basename "$test")"
  "$test" || { echo "FAILED: $(basename "$test") exited $?"; failed=1; }
done
exit "$failed"
