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
  libdrm,
  libx11,
  wayland,
  wayland-scanner,
  dbus,
  libGL,
  source ? lib.cleanSource ../.,
}:
let
  wraps = import ./wraps.nix { inherit lib fetchurl; };
in
stdenv.mkDerivation {
  pname = "mangohud-linux-check";
  version = "0.8.5-rc2-macos";
  src = source;

  nativeBuildInputs = [
    meson
    ninja
    pkg-config
    glslang
    wayland-scanner
    python3Packages.python
    python3Packages.mako
  ];
  buildInputs = [
    vulkan-loader
    libxkbcommon
    libdrm
    libx11
    wayland
    dbus
    libGL
  ];

  inherit (wraps) postUnpack;

  mesonFlags = [
    "-Dwith_xnvctrl=disabled"
    "-Dwith_mangohud_next=false"
    "-Dtests=enabled"
    "-Dmangoplot=disabled"
    "-Dinclude_doc=false"
  ];

  doCheck = true;
  checkPhase = ''
    meson test --no-rebuild --print-errorlogs
  '';

  meta.platforms = lib.platforms.linux;
}
