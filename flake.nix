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
        darwin-tests = default.overrideAttrs (old: {
          pname = "mangohud-darwin-tests";
          mesonFlags = old.mesonFlags ++ [ "-Dtests=enabled" ];
          ninjaFlags = [
            "darwin/host_stats_test"
            "darwin/sensors_test"
          ];
          installPhase = ''
            mkdir -p $out/bin
            cp darwin/host_stats_test darwin/sensors_test $out/bin
          '';
        });
      };
      overlays.default = final: _: {
        mangohud = final.callPackage ./nix/package.nix { };
      };
    };
}
