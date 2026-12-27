# powermetrics: where CPU, GPU and ANE power come from

Static analysis of `/usr/bin/powermetrics` (macOS 27, Darwin 27.2.0, build dated Nov 6; arm64e slice, disassembled with radare2 6.2.6). powermetrics was not run.

## Entitlements
- com.apple.private.pmgr.nrg.reporting
- com.apple.private.clpc.reporting
- com.apple.private.applegraphicsdevicecontrol
- com.apple.system-task-ports.inspect

Only the first two plausibly gate energy reads. The check itself is not in the binary; it sits in the IOReport provider or kernel side, so it is not verified here.

## Linked code
- libIOReport, CoreFoundation, IOKit, Foundation, libobjc, libSystem.
- libpmsample and libpmenergy: only per-task and coalition "energy impact" (pm_energy_impact, pm_task_add_version and similar). Not used for rail power.
- No AppleSMC user client and no SMC key strings. No PP0b, PP7b or PPbb anywhere in the binary.
- IOReport calls imported: CopyChannelsInGroup, CopyChannelsWithID, CreateSubscription, CreateSamples, CreateSamplesDelta, Prune, MergeChannels, Iterate, ChannelGetChannelName/ID/DriverName, SimpleGetIntegerValue, ScaleValue, State*.

## Subscriptions (function 0x1000083f0, via IOReportCopyChannelsInGroup(group, subgroup))
- ("CPU Stats", "CPU Complex Performance States") and ("CPU Stats", "CPU Core Performance States"): residency only.
- ("Energy Model", NULL): all channels in the group.
- ("PMP", "Energy Counters"): PMP counters.
- ("SoC Stats", "Cluster Power States" or "Service States"): idle residency.
- ("GPU Stats", ...): GPU performance states.

## Energy channel matching (callback 0x10000a57c, runs for each channel of the Energy Model and PMP groups; the group is not checked, only the channel name)
- GPU: name "GPU Energy" (Energy Model) or "GPU" (PMP). Flag at 0x10001d012.
- ANE: names "ANE0", "ANE1", "ANE%u", "ANE_%u", "ANE0_%u", prefixed with "DIE_%u_" on multi-die. Summed across ANEs into one counter.
- DRAM: "DRAM", "DRAM_%u", "DRAM0_%u". DCS: "DCS", "DCS_%u", "DCS0_%u". These are not in the headline CPU/GPU/ANE figures.
- CPU, one cluster (cluster count == 1): "CPU Energy" or "CPU_Energy".
- CPU, per cluster (cluster type read from the device tree: IODeviceTree:/cpus/cpu%u properties cluster-type, cluster-id, die-cluster-id). Each cluster gets its own candidate-name table, tried in order with snprintf on the cluster index. Names for the E, M and P cluster types:
  - "DIE_%u_{E,M,P,MP,EM}ACC%u_CPU", "DIE_%u_{E,M,P,MP,EM}CPU%u", "DIE_%u_...ACC_CPU", "DIE_%u_...CPU"
  - "eCPUs Energy", "mCPUs Energy", "pCPUs Energy" and "ECPU Energy", "MCPU Energy", "PCPU Energy"
  - "EACC_CPU", "MACC_CPU", "PACC_CPU", "MPACC_CPU", "EMACC_CPU" (with %u forms "EACC%u_CPU", "PACC%u_CPU" ...)
  - "ECPU_NRG", "MCPU_NRG", "PCPU_NRG", "MPCPU_NRG", "EMCPU_NRG"
  - "EACC", "PACC", "HACC"
  - On a miss powermetrics prints "Update powermetrics for reading correct IOReporting channel".
- Bare "ECPU", "CPU", "EACC_CPM" and similar in the table at 0x100018c90 are the CPM (performance-state) channel names, not energy.

## Arithmetic (print function 0x10000925c, sampling callbacks 0x10000b268 and 0x10000b474)
- The delta sample from IOReportCreateSamplesDelta(prev, cur) is iterated. The value of each matched channel is read raw with IOReportSimpleGetIntegerValue(ch, 0). IOReportScaleValue is used only for bandwidth counters. No unit label is read: powermetrics assumes the energy values are mJ.
- CPU energy = sum over clusters of that cluster's energy channel value (add x22, x26, x22 at 0x100009a28).
- power = energy / (interval * sample_count / 1e9), printed with "%0.0f mW" (constant 1e9 at 0x10000f2b0). So mW = mJ per second, using the tool's measured interval (not the channel timestamps).
- "CPU Power", "GPU Power" and "ANE Power" are each computed independently. "Combined Power (CPU + GPU + ANE)" is (cpu + gpu + ane) / dt.
- There is no per-cluster "E-Cluster Power" or "P-Cluster Power" line in this binary. Per-cluster energy is only held internally ([cluster+0x90]). It can be shown by /usr/appleinternal/bin/powermetrics_internal, which is exec'd for some options and not analysed.
- No per-chip source preference between SMC and IOReport: IOReport only. The per-chip difference is the name table, chosen by cluster type and count.

## Answers
- Source of each figure: IOReport "Energy Model" (and PMP "Energy Counters") per-cluster channels summed for CPU; "GPU Energy" or "GPU" for GPU; "ANE*" for ANE.
- Entitlement relied on: com.apple.private.pmgr.nrg.reporting (and clpc.reporting). Enforcement location not found in the binary.
- Unentitled process: the same IOReport channels are visible by name, but your measurement says the CPU values read 0. Not verified here. powermetrics does no SMC fallback, so there is no entitlement-free path in it.
- Comparison with PP0b + PP7b + PPbb: powermetrics never touches SMC. In principle PP0b/PPbb are the SMC mirrors of the P and E cluster rails that the Energy Model PACC and EACC channels measure. Equality was not tested. PP7b (CPU SRAM) reads 0 here and has no counterpart in powermetrics' name tables, so powermetrics' CPU figure is the sum of cluster energy channels only.

## Not done
- Did not follow the kernel/IOReport-side entitlement check (dyld shared cache not searched).
- Did not run an unentitled IOReport probe to compare against SMC.
