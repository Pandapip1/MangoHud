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

## Backlog
- mangohudctl and a mangoapp replacement on macOS, after the layer works.
- GPU and CPU frequency: needs the DVFS tables in the `pmgr` registry entry, which differ per chip; decide how to read them before building.

## Open issues
- Invite 354400691 to PandapipBot sent; accepting it as PandapipBot was denied by the permission system, so nothing is pushed.
- Collaborator invite pending (guard hook blocked Pandapip1 token PUT; user asked).
- Not verified: nixpkgs vulkan-loader 1.4.363 honouring VK_ADD_LAYER_PATH for implicit layers; KK ICD path (see kk-dev-tools build.sh output).
- No build has been run yet.
