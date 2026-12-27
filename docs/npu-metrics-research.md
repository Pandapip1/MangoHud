# NPU metrics: what each OS can report

Research for the HUD "NPU" row. Sources were read on 2026-12-27; probes on this A18 Pro are marked.

## Candidate metrics and sources

| Metric | macOS (A18 Pro) | Linux Intel (intel_vpu) | Linux AMD (amdxdna) | Vulkan |
|---|---|---|---|---|
| Busy / utilisation | none found. `H11ANEIn` has no PerformanceStatistics. Only `IOPowerManagement` `CurrentPowerState` (0 off, 1 on) is visible, which says active or gated, not how busy | `npu_busy_time_us` (cumulative, 6.11); utilisation is the difference between two reads | fdinfo `drm-engine-npu` in ns (per process) | `VK_ARM_data_graph_neural_accelerator_statistics` on Arm hardware |
| Clock frequency | not exposed; the ANE has DVFS but no readable table or channel found | `freq/current_freq` in MHz, 0 when idle (7.2; older `npu_current_frequency_mhz`) | none documented | none |
| Memory used | none found | `npu_memory_utilization` in bytes (6.15) | fdinfo `drm-total-memory`, `drm-shared-memory` and driver keys `amdxdna_accel_driver-heap-alloc`, `-internal-alloc`, `-external-alloc` | none |
| Power | IOReport Energy Model `ANE` (mJ): reads 0 on macOS 27 without the private entitlement; SMC: no ANE key found, and PP0b carries ANE load on M4 | not documented | not documented | none |
| Temperature | none found | none documented | none documented | none |
| Active contexts or processes | none found | per process via DRM accel fdinfo | per process via fdinfo (`drm-client-id`, `drm-pdev`) | none |
| Throttle events | IORegistry IOReportLegend channels `ANE_THROTTLE_*_TRIG` (adaptive clock, dither, PPT, external triggers), counters not read yet | none | none | none |

## What was found locally on this machine
- IORegistry: `H11ANE` (class `H11ANEIn`, provider `ane,t8132exclave`, exclave proxy). Its properties are `IOPowerManagement` (DevicePowerState, CurrentPowerState 0/1, MaxPowerState 1), `DeviceProperties` (ANE version fields), `FirmwareLoaded`. No statistics dictionary like the GPU's `PerformanceStatistics`.
- IOReport Energy Model has a channel named `ANE` (unit mJ), 0 in both probe runs. The IORegistry legend lists AMC Stats channels `ANE AF RD`, `ANE AF WR`, `ANE DCS RD`, `ANE DCS WR` (fabric traffic counters) and the `ANE_THROTTLE_*` channels.
- powermetrics reads ANE power only from IOReport channels named `ANE`, `ANE0`, `ANE1` (see powermetrics-analysis.md).

## Vulkan
- `VK_ARM_data_graph_neural_accelerator_statistics` (added in Vulkan 1.4.350, depends on `VK_ARM_data_graph`) lets an application read data graph execution statistics from Arm neural accelerators. The statistics are requested per pipeline and per session (`VkDataGraphPipelineNeuralStatisticsCreateInfoARM`, `VkDataGraphPipelineSessionNeuralStatisticsCreateInfoARM`, modes STATISTICS0 and STATISTICS1), so they describe the application's own data graph work, not system-wide NPU use. The reference page itself could not be fetched (HTTP 403), so the counter list is not confirmed.
- A layer such as MangoHud could therefore report the per-process NPU work of the application it is loaded into on any driver that implements the extension, but not utilisation from other processes.

## Proposed metric set
1. Power (W): macOS SMC key from the ANE probe phase; Linux not available.
2. Busy (%): Intel `npu_busy_time_us` difference; AMD `drm-engine-npu` difference for this process; macOS CurrentPowerState only as active or idle.
3. Memory used (GiB): Intel `npu_memory_utilization`; AMD fdinfo `drm-total-memory`.
4. Clock (MHz): Intel `freq/current_freq`; others not available.
5. This process's NPU work through `VK_ARM_data_graph_neural_accelerator_statistics` where the driver supports it, as the Vulkan counterpart of `proc_vram_used`.

## Sources
- https://docs.kernel.org/ABI/testing/sysfs-driver-ivpu (via https://kernel.org/doc/Documentation/ABI/testing/sysfs-driver-ivpu)
- https://docs.kernel.org/accel/amdxdna/amdnpu.html
- https://phoronix.com/news/vulkan-1.4.350 ; https://docs.vulkan.org/refpages/latest/refpages/source/VkDataGraphPipelineNeuralStatisticsCreateInfoARM.html ; https://registry.khronos.org/vulkan/specs/latest/man/html/VK_ARM_data_graph.html
- https://maderix.substack.com/p/inside-the-m4-apple-neural-engine (ANE throttle and trigger channels, 0 mW when idle)
- docs/powermetrics-analysis.md and docs/smc-power-keys-research.md
