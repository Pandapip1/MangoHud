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
        darwin-host-stats-test = default.overrideAttrs (old: {
          pname = "mangohud-darwin-host-stats-test";
          mesonFlags = old.mesonFlags ++ [ "-Dtests=enabled" ];
          ninjaFlags = [ "darwin/host_stats_test" ];
          doCheck = true;
          __darwinAllowLocalNetworking = true;
          mesonCheckFlags = [ "--suite" "MangoHud" ];
          installPhase = "touch $out";
        });
      };
      overlays.default = final: _: {
        mangohud = final.callPackage ./nix/package.nix { };
      };
    };
}
