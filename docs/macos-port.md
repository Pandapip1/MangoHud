# MangoHud macOS port handoff (legacy src/ layer only; mangohud-next is another agent's)

Repo: ~/Projects/forks/MangoHud, branch `macos` (origin Pandapip1/MangoHud, upstream flightlessmango). Local commits only until PandapipBot is a collaborator; then accept invite as PandapipBot and push.

## Decisions (user)
- Thin per-OS files (`*_macos.cpp` beside Linux and `*_win32.cpp`); shared logic shared; per-OS part = enumerate/query/act primitive.
- Answer from Vulkan wherever possible on every OS (VK_EXT_memory_budget for GPU memory, frame timing).
- IOReport (freq, power) and SMC via IOKit (temps, fans): private, loaded at runtime; every failure to diagnostics and on the HUD.
- Hotkeys: CGEventSourceKeyState polling; find out whether Input Monitoring is needed and report.
- Nix: flake + package in the fork; global nixos overlay uses it (pinned source).
- Test: test-only Vulkan layer below MangoHud reads back each presented image, checks overlay pixels; DISABLE_MANGOHUD=1 run must not have them.
- Upstreamable: small one-topic commits, upstream style and test form. Nothing sent upstream without user approval.
- Config dir stays ~/.config/MangoHud. D-Bus and GL out on macOS.
- Builds via ~/Projects/fpgacc-work/tools/maclock, nix roots under $QD_GCROOTS, exit code is the result.

## Later decisions (coordinator)
- Shared per-OS stats layer in a top-level `darwin/` directory (IOReport/SMC loaders, host_stats, key-state poller), used by both `src/` and `mangohud-next/server/metrics`. This port writes it first.
- This port owns every darwin meson edit, including lines touching `mangohud-next/client/real_dlsym*` and `legacy_gpu_wrapper`.
- The KK ICD for tests comes from a pinned Mesa build owned and rooted by the test job (model: cocoa-way `dev-tools/kk-icd.sh`), never another agent's build dir.
- Control socket is to be ported, not fenced: the layer listens on a Linux abstract AF_UNIX name (`os_socket_listen_abstract`), which macOS lacks, so macOS needs a filesystem socket path plus the SO_NOSIGPIPE send flag. Socket naming is settled (see Decisions).
- `__linux__` fences to remove as each macOS counterpart lands: overlay.cpp (init_system_info, cpu init, vkbasalt/gamemode, proton, hwinfo update block, libgen/unistd includes), hud_elements.cpp (12 blocks: ram, procmem, cgroup_mem, throttling graph, battery, device battery, graph data, net, exec/shell, implot, ImGuiTableSetColumnIndex, PlotLines), hud_elements.h (shell), vulkan.cpp (gpu name, init_system_info/notifier, control, implot), logging.cpp (control), overlay_params.cpp (wordexp), imgui_utils.h (implot), shell.h, file_utils.cpp (ls). Most mean "POSIX", not "Linux": the condition becomes the real one.

## Done
- darwin meson step: platform checks, exports list, per-OS layer name in the manifest.
- flake.nix + nix/package.nix: pinned wraps via packagecache, no network at build.
- a6eb4613 [UNTESTED] set_current_thread_name (thread_name.cpp / thread_name_macos.cpp), 8 call sites moved into the thread bodies.

## Next (in order, one commit each)
2. (partly done) meson: split `is_unixy` list into common / linux-only (/proc, /sys, inotify, ftrace, nvml, drm) / macos files; drop -lGL, --version-script, --exclude-libs, -static-libstdc++ on darwin (use -exported_symbols_list); .dylib layer name in mangohud.json.in; with_x11/wayland/dbus off; mangohud-next off on darwin (coordinate with the other agent).
3. Shared-code overlap to flag to the other agent: src/vulkan.cpp includes mangohud-next/client/real_dlsym.h; src/meson.build builds ../mangohud-next/client/real_dlsym.c and ../mangohud-next/legacy_gpu_wrapper.
4. macOS stats files: cpu (host_processor_info), memory (host_statistics64, vm.swapusage), procmem (proc_pidinfo), io (proc_pid_rusage), net (getifaddrs), battery (IOPowerSources), gpu load/vram (Vulkan memory budget + AGX PerformanceStatistics), IOReport, SMC, notify (kqueue), keybinds (CGEventSourceKeyState + keycode table).
5. Test layer + harness; nix flake/package; global overlay.

## Decisions (user, 2026-12-27)
- GPU stats: a metrics-source interface; Linux sources and an Apple source each implement it; libdrm headers stay out of the shared header. The refactor of the existing sources is its own commit, before the Apple source.
- Control socket: `$TMPDIR/mangohud-<name>`, `%p` still works, plus SO_NOSIGPIPE.

## Findings
- Hotkeys: with Input Monitoring preflight 0 (not granted) and no prompt, CGEventSourceKeyState reported keys 36, 48, 51, 55, 56, 59 and 63 (Return, Tab, Delete, Command, Shift, Control, fn) in a KeyProbe run. F12 (key code 111) was not seen: on this keyboard F12 is a media key unless fn is held. Polling needs no permission for the keys seen. The default hotkeys (Shift_R+F12, Shift_L+F1 to F4, Shift_R+F9 to F11, Control_L+F3) all map to key codes (tested), but with the macOS default "fn key shows media keys" the F-keys only produce their key codes while fn is held, or after turning on "Use F1, F2, etc. keys as standard function keys" in the keyboard settings. KeyProbe confirmed this: F12 pressed without fn produced no key code.
- IOReport on an Apple A18 Pro: the Energy Model channels are ECPU/PCPU/ECPM/PCPM, `CPU Energy` (mJ) and `GPU Energy` (nJ). In a queue job every CPU energy channel read 0 under a CPU burn while `GPU Energy` was non-zero. Whether this comes from the launchd job context is being checked with one run in the user's session.
- DVFS: `voltage-states1-sram`, `voltage-states5-sram` and `voltage-states9` of the `pmgr` entry are arrays of (frequency in Hz, voltage in mV) as two u32; the IOReport non-idle states map to the rows in order. Decoded on the A18 Pro only.

- GPU memory: system-wide total and used VRAM come from the OS per platform (amdgpu, NVML, fdinfo on Linux; IOAccelerator PerformanceStatistics "In use system memory" for used and MTLDevice recommendedMaxWorkingSetSize for total on macOS). This process's VRAM (`proc_vram_used`) comes from VK_EXT_memory_budget heapUsage on every OS and replaces the vendor per-process readers. A Vulkan extension for system-wide usage is being drafted separately.
- Diagnostics: an entry on the HUD is removed on the next successful read of the same component.

- CPU power on the A18 Pro: IOReport `CPU Energy` and every CPU energy channel read 0 under load (also in the user's session), so CPU power comes from the SMC key `PZCU`. Per phase (mean +- standard error, W): idle 0.203 +- 0.025, all-core burn 5.058 +- 0.108, GPU-only load 0.222 +- 0.036, E-core-only burn 0.188 +- 0.026, P-core-only burn 4.570 +- 0.090. It follows the CPU and ignores the GPU. Burning only the E cores did not raise any key, so there is no E and P split.

- powermetrics reads only IOReport Energy Model channels (per-cluster CPU, `GPU Energy`, `ANE*`) with private entitlements and has no SMC fallback and no E/P split (`docs/powermetrics-analysis.md`). Without the entitlements the IOReport CPU, GPU-adjacent and ANE energy channels do not update on macOS 27, so the SMC is the route for CPU and NPU power.
- NPU power: the HUD row is "NPU" and the option is `npu_power`. One shared metric, with the per-OS source behind a thin primitive. The macOS source is chosen from a probe phase that loads only the ANE (`ANE_LOAD_COMMAND`, built from the ANE research program); on Linux no source is known to expose NPU power.

## Backlog
- mangohudctl and a mangoapp replacement on macOS, after the layer works.
- Check the DVFS decoding on other chips (M-series).

## Open issues
- Invite 354400691 to PandapipBot sent; accepting it as PandapipBot was denied by the permission system, so nothing is pushed.
- Collaborator invite pending (guard hook blocked Pandapip1 token PUT; user asked).
- Not verified: nixpkgs vulkan-loader 1.4.363 honouring VK_ADD_LAYER_PATH for implicit layers; KK ICD path (see kk-dev-tools build.sh output).
- No build has been run yet.
