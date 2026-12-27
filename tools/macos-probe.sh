#!/usr/bin/env bash
# Builds the darwin probes and runs each one outside the nix sandbox, printing its output.
set -euo pipefail
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
nix build --out-link "$QD_GCROOTS/probes" "$root#packages.aarch64-darwin.darwin-probes" -L
for probe in "$QD_GCROOTS"/probes/bin/*; do
  echo "== $(basename "$probe")"
  "$probe"
done
