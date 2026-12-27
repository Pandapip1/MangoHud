{
  inputs.nixpkgs.url = "https://releases.nixos.org/nixpkgs/nixpkgs-27.05pre1151133.c6886d43ba48/nixexprs.tar.zst?narHash=sha256-Pp3EfeqvOS99ah6ToPRxaZVO2Nim5IKTtqP9lajY4mE%3D";

  outputs =
    { self, nixpkgs }:
    let
      system = "aarch64-darwin";
      pkgs = nixpkgs.legacyPackages.${system};
    in
    {
      packages.${system} = rec {
        default = pkgs.callPackage ./nix/package.nix { };
        darwin-probes = default.overrideAttrs (old: {
          pname = "mangohud-darwin-probes";
          ninjaFlags = [
            "darwin/dvfs_probe"
            "darwin/smc_dump"
            "darwin/ane_channels_probe"
            "darwin/smc_power_probe"
          ];
          installPhase = ''
            mkdir -p $out/bin
            cp darwin/dvfs_probe darwin/smc_dump darwin/ane_channels_probe darwin/smc_power_probe $out/bin
          '';
        });
        darwin-key-probe = default.overrideAttrs (old: {
          pname = "mangohud-darwin-key-probe";
          ninjaFlags = [ "darwin/key_probe" ];
          installPhase = ''
            app=$out/Applications/KeyProbe.app/Contents
            mkdir -p $app/MacOS
            cp darwin/key_probe $app/MacOS/KeyProbe
            cat > $app/Info.plist <<'PLIST'
            <?xml version="1.0" encoding="UTF-8"?>
            <plist version="1.0"><dict>
              <key>CFBundleExecutable</key><string>KeyProbe</string>
              <key>CFBundleIdentifier</key><string>com.mangohud.keyprobe</string>
              <key>CFBundleName</key><string>KeyProbe</string>
              <key>CFBundlePackageType</key><string>APPL</string>
              <key>LSUIElement</key><true/>
            </dict></plist>
            PLIST
          '';
        });
        darwin-tests = default.overrideAttrs (old: {
          pname = "mangohud-darwin-tests";
          mesonFlags = old.mesonFlags ++ [ "-Dtests=enabled" ];
          ninjaFlags = [
            "darwin/host_stats_test"
            "darwin/sensors_test"
            "darwin/key_state_test"
            "darwin/process_gpu_test"
            "process_usage_test"
            "darwin/control_socket_test"
            "diagnostics_test"
          ];
          installPhase = ''
            mkdir -p $out/bin
            cp darwin/host_stats_test darwin/sensors_test darwin/key_state_test darwin/process_gpu_test process_usage_test darwin/control_socket_test diagnostics_test $out/bin
          '';
        });
      };
      packages.x86_64-linux.default = nixpkgs.legacyPackages.x86_64-linux.callPackage ./nix/package-linux.nix { };
      overlays.default = final: _: {
        mangohud = final.callPackage ./nix/package.nix { };
      };
    };
}
