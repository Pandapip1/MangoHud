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

## Done
- a6eb4613 [UNTESTED] set_current_thread_name (thread_name.cpp / thread_name_macos.cpp), 8 call sites moved into the thread bodies.

## Next (in order, one commit each)
1. MSG_NOSIGNAL: per-OS send flag helper for control.cpp (SO_NOSIGPIPE on macOS).
2. meson: add 'darwin' as a platform; split `is_unixy` list into common / linux-only (/proc, /sys, inotify, ftrace, nvml, drm) / macos files; drop -lGL, --version-script, --exclude-libs, -static-libstdc++ on darwin (use -exported_symbols_list); .dylib layer name in mangohud.json.in; with_x11/wayland/dbus off; mangohud-next off on darwin (coordinate with the other agent).
3. Shared-code overlap to flag to the other agent: src/vulkan.cpp includes mangohud-next/client/real_dlsym.h; src/meson.build builds ../mangohud-next/client/real_dlsym.c and ../mangohud-next/legacy_gpu_wrapper.
4. macOS stats files: cpu (host_processor_info), memory (host_statistics64, vm.swapusage), procmem (proc_pidinfo), io (proc_pid_rusage), net (getifaddrs), battery (IOPowerSources), gpu load/vram (Vulkan memory budget + AGX PerformanceStatistics), IOReport, SMC, notify (kqueue), keybinds (CGEventSourceKeyState + keycode table).
5. Test layer + harness; nix flake/package; global overlay.

## Open issues
- Invite 354400691 to PandapipBot sent; accepting it as PandapipBot was denied by the permission system, so nothing is pushed.
- Collaborator invite pending (guard hook blocked Pandapip1 token PUT; user asked).
- Not verified: nixpkgs vulkan-loader 1.4.363 honouring VK_ADD_LAYER_PATH for implicit layers; KK ICD path (see kk-dev-tools build.sh output).
- No build has been run yet.
