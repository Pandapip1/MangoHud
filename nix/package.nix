{
  lib,
  stdenv,
  fetchurl,
  meson,
  ninja,
  pkg-config,
  glslang,
  python3Packages,
  vulkan-loader,
  libxkbcommon,
  source ? lib.cleanSource ./..,
  mesonFlags ? [ ],
}:
let
  wraps = import ./wraps.nix { inherit lib fetchurl; };
in
stdenv.mkDerivation {
  pname = "mangohud";
  version = "0.8.5-rc2-macos";
  src = source;

  nativeBuildInputs = [
    meson
    ninja
    pkg-config
    glslang
    python3Packages.python
    python3Packages.mako
  ];
  buildInputs = [ vulkan-loader libxkbcommon ];

  inherit (wraps) postUnpack;

  mesonFlags = [
    "-Dwith_x11=disabled"
    "-Dwith_wayland=disabled"
    "-Dwith_dbus=disabled"
    "-Dwith_nvml=disabled"
    "-Dwith_xnvctrl=disabled"
    "-Dmangoplot=disabled"
    "-Dinclude_doc=false"
    "-Dwith_mangohud_next=false"
  ] ++ mesonFlags;

  meta = {
    description = "Vulkan overlay layer (macOS port)";
    platforms = lib.platforms.darwin;
  };
}
