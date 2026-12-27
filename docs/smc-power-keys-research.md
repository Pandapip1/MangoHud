# SMC power keys on Apple silicon

Prior work on which SMC keys report CPU power, collected on 2026-12-27 for the macOS port. The meanings are community-derived, not Apple documentation. The probe results for the A18 Pro are in `docs/macos-port.md`.

| Key | Claimed meaning | Source |
|---|---|---|
| PP0b | P-cluster rail. Also carries ANE load. Flat when only E cores run. Updates about 1 Hz | https://github.com/exelban/stats/issues/3621 ; https://github.com/sbryngelson/ANEForge/issues/289 |
| PP7b | CPU SRAM, follows the P cluster | stats #3621 |
| PPbb | E-cluster rail | stats #3621 |
| PZC0 | Whole SoC including the GPU on several chips (11 W on a GPU-only load with the CPU at 0.23 W on a base M4). Do not use for CPU power | stats #3621 |
| PZCU | No published source | none found |
| PSTR | Total system power | https://asahilinux.org/docs/hw/soc/smc/ |

- CPU power is PP0b + PP7b + PPbb. On a base M4 the sum was within about 5 to 14% of the reference (stats #3621).
- PP0b updates at about 1 Hz, so power should be measured over windows of 10 s or more. A 2.5 s window was off by up to 76% and a 10 s window by up to 4.4% (stats #3621).
- macOS 27 stopped the IOReport Energy Model counters from updating without the private entitlement `com.apple.private.pmgr.nrg.reporting`, which is why the CPU energy channels read 0 (https://raw.githubusercontent.com/vladkens/macmon/main/readme.md).
- `sudo powermetrics -s cpu_power` keeps that entitlement and is the cross-check.
