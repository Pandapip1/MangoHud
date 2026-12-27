# Proposal: one "this process" metric group

Status: proposal, no code. The group shows how much of each resource the process MangoHud is loaded into uses. A metric is absent on an OS that cannot supply it. Each metric has one shared reading and one thin per-OS primitive, as for the device-wide metrics.

| Metric | Shared value | Linux source | macOS source | Existing option |
|---|---|---|---|---|
| CPU % | process CPU time difference over wall time | `/proc/self/stat` utime + stime | `proc_pidinfo(PROC_PIDTASKINFO)` `pti_total_user` + `pti_total_system`, converted with the mach timebase | none |
| GPU busy % | GPU engine time difference over wall time | DRM fdinfo `drm-engine-*` of the process's DRM file descriptors | IORegistry `IOAccelerator` user clients created by the pid (`IOUserClientCreator` "pid N, ..."): `AppUsage` entries with `accumulatedGPUTime` (ns), read with `ioreg` rules, no entitlement | none |
| GPU memory | used device-local memory | `VK_EXT_memory_budget` `heapUsage` (decided) | the same | `proc_vram` |
| RAM | resident set size | `/proc/self/statm` (exists) | `proc_pidinfo` (exists) | `procmem` |
| NPU work | data graph execution statistics | `VK_ARM_data_graph_neural_accelerator_statistics`, only where the driver implements it | the same | none |
| NPU throttle | throttle trigger state | none known | `ANE_THROTTLE_*_TRIG` IOReport channels, if readable without the entitlement (checked by the probe 8000blg) | none |

## Observed on this Mac
- `ioreg -c IOAccelerator` lists user clients with `IOUserClientCreator = "pid N, ..."` and, below them, `AppUsage = ({"API"="Metal","lastSubmittedTime"=...,"accumulatedGPUTime"=...},...)`. `accumulatedGPUTime` is cumulative, so GPU busy for a pid is the sum over its clients' entries, differenced over the sampling interval.

## Decisions (user, 2026-12-27)
- CPU % is a percentage of all cores. Option names: keep `procmem` and `proc_vram`, add `proc_cpu` and `proc_gpu`, and `proc_npu` once a source exists. Each per-process value sits beside its device-wide row.
- Linux GPU busy for the process follows the engine rule of the device-wide GPU load of the same driver (mangohud-next/server/metrics/gpu: amdgpu `gfx`, i915 and xe `render`, panfrost `fragment` and `vertex-tiler`, msm `gpu`). No preset or layout switch changes the engine, so none is added. NVIDIA has no fdinfo and shows no process GPU busy.
- Per-process NPU is absent for now: a layer cannot read the Vulkan statistics without rewriting the application's create-infos. It is revisited when a driver implements the statistics INFO property.

## Questions (answered)
1. CPU %: of one core (so up to 100% times the core count) or of all cores?
2. GPU busy on Linux: DRM fdinfo has one counter per engine (gfx, compute, copy, video). Show the busiest engine, or the sum capped at 100%?
3. Names: keep `procmem` and `proc_vram`, and add `proc_cpu`, `proc_gpu` and `proc_npu`? Or move all of them under a common prefix?
4. (Answered from `vulkan_core.h` 1.4.363, see below.) NPU work from Vulkan: answered, see the section.
5. Should the group be one HUD block with its own heading, or rows next to the matching device-wide rows?

## What `VK_ARM_data_graph_neural_accelerator_statistics` defines (vulkan_core.h 1.4.363)
- Feature `dataGraphNeuralAcceleratorStatistics`.
- `VkDataGraphPipelineNeuralStatisticsCreateInfoARM.allowNeuralStatistics` (VkBool32) at pipeline creation.
- `VkDataGraphPipelineSessionNeuralStatisticsCreateInfoARM.mode`: `DISABLED`, `STATISTICS0` or `STATISTICS1` at session creation.
- Session bind point `VK_DATA_GRAPH_PIPELINE_SESSION_BIND_POINT_NEURAL_ACCELERATOR_STATISTICS_ARM`: memory the application binds to the session, which receives the statistics.
- Pipeline property `VK_DATA_GRAPH_PIPELINE_PROPERTY_NEURAL_ACCELERATOR_STATISTICS_INFO_ARM`, read with `vkGetDataGraphPipelinePropertiesARM`: it describes the statistics layout.
- The Vulkan Docs appendix says only "getting data graph execution statistics for Arm neural accelerators". No counter names, units or a busy value are fixed by the header; the layout is vendor-defined through the INFO property.

## Answer to Q4
- Nothing in the extension maps to an "NPU busy" percentage. The statistics exist only for pipelines and sessions the application created with `allowNeuralStatistics` and a statistics mode, and with memory bound by the application. A layer would have to rewrite the application's create-infos and bind its own memory, which is invasive, and it would have to parse a layout that each vendor defines.
- Proposal: leave the Vulkan NPU row out until a driver implements the extension (KK, if it does) and its INFO property can be read; keep "NPU work" in the group as not available, and do not add `proc_npu` yet.
