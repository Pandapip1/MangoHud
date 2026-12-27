#!/usr/bin/env bash
# Usage: each-commit.sh SYSTEM BASE
# Builds the package of SYSTEM (aarch64-darwin or x86_64-linux) at every commit after BASE, taking the
# package definition and nixpkgs pin from HEAD. On x86_64-linux only the commits that touch shared code are built.
# Run inside a queue job; it needs $QD_GCROOTS.
set -euo pipefail
system=${1:?aarch64-darwin or x86_64-linux}
base=${2:?commit before the first one to check}
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
case "$system" in
  aarch64-darwin) package=package.nix; flags='mesonFlags = [ "-Dtests=enabled" ];'; override='.overrideAttrs (_: { installPhase = "touch $out"; })' ;;
  x86_64-linux) package=package-linux.nix; flags=''; override='' ;;
  *) echo "unknown system $system" >&2; exit 2 ;;
esac
platform_only='(_macos\.|^darwin/|^tests/darwin/|^docs/|^nix/|^flake|^tools/)'
for commit in $(git rev-list --reverse "$base"..HEAD); do
  if [ "$system" = x86_64-linux ] && ! git show --name-only --format= "$commit" | grep -Evq "$platform_only"; then
    echo "skip $commit (macOS-only files)"
    continue
  fi
  worktree="$root/.worktrees/each-$system-$commit"
  git worktree add --detach "$worktree" "$commit"
  trap 'git worktree remove --force "$worktree"' EXIT
  echo "== $commit $(git log -1 --format=%s "$commit")"
  nix build --impure --out-link "$QD_GCROOTS/each" -L --expr "
    let
      flake = builtins.getFlake \"path:$root\";
      pkgs = flake.inputs.nixpkgs.legacyPackages.$system;
    in
    (pkgs.callPackage $root/nix/$package { source = pkgs.lib.cleanSource $worktree; $flags })$override"
  git worktree remove --force "$worktree"
  trap - EXIT
done
