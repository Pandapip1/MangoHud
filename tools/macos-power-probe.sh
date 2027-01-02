#!/usr/bin/env bash
# Builds the darwin probes and runs smc_power_probe once, logging what else the queue is running.
# Submit with MACLOCK_THREADS=N-N, N being all cores, so the CPU gate keeps other jobs away while it runs.
set -euo pipefail
: "${QD_GCROOTS:?run inside a queue job}"
root=$(git rev-parse --show-toplevel)
queue="$HOME/Projects/fpgacc-work/queue-mac"
nix build --out-link "$QD_GCROOTS/probes" "$root#packages.aarch64-darwin.darwin-probes" -L
kk_dev_tools="${KK_DEV_TOOLS:-$HOME/Projects/mesa/.worktrees/dev-tools/kk-dev-tools}"
ane_source="$kk_dev_tools/research-ane-ml/private/probe.m"
mkdir -p "$QD_GCROOTS/ane-results"
/usr/bin/clang -fobjc-arc -framework Foundation -framework IOSurface -framework Metal -o "$QD_GCROOTS/ane_load" "$ane_source"
export ANE_LOAD_COMMAND="$QD_GCROOTS/ane_load $QD_GCROOTS/ane-results numerics > /dev/null"
echo "queue running at start:"
ls "$queue/running"
echo "load average: $(sysctl -n vm.loadavg)"
"$QD_GCROOTS/probes/bin/smc_power_probe"
echo "ANE IOReport channels under ANE load:"
"$QD_GCROOTS/probes/bin/ane_channels_probe"
echo "queue running at end:"
ls "$queue/running"
