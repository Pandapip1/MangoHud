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
  source ? lib.cleanSource ./..,
  mesonFlags ? [ ],
}:
let
  wrapFile =
    name: { url, hash }:
    {
      inherit name;
      path = fetchurl {
        inherit url;
        sha256 = hash;
      };
    };
  packagecache = [
    (wrapFile "imgui-1.92.5.tar.gz" {
      url = "https://github.com/ocornut/imgui/archive/refs/tags/v1.92.5.tar.gz";
      hash = "0eb50fe9aeba1a51f96b5843c7f630a32ed2e9362d693c61b87e4fa870cf826d";
    })
    (wrapFile "implot-0.17.tar.gz" {
      url = "https://github.com/epezent/implot/archive/refs/tags/v0.17.tar.gz";
      hash = "0aa3ff4fb97e553608e6758e77980eedf01745628fe6c025e647f941ae674127";
    })
    (wrapFile "vulkan-headers-1.4.346.tar.gz" {
      url = "https://github.com/KhronosGroup/Vulkan-Headers/archive/v1.4.346.tar.gz";
      hash = "5bb77f5d7b460e255a9e51affc00d64354986b55cf577d8eab28529cad01fc80";
    })
    (wrapFile "vulkan-utility-libraries-1.4.346.tar.gz" {
      url = "https://github.com/KhronosGroup/Vulkan-Utility-Libraries/archive/v1.4.346.tar.gz";
      hash = "372eb525103ecb4e3a04d030b2a9778ebc67853bbdc82ce6747de3757d432ad9";
    })
    (wrapFile "spdlog-1.14.1.tar.gz" {
      url = "https://github.com/gabime/spdlog/archive/refs/tags/v1.14.1.tar.gz";
      hash = "1586508029a7d0670dfcb2d97575dcdc242d3868a259742b69f100801ab4e16b";
    })
    (wrapFile "spdlog_1.14.1-1_patch.zip" {
      url = "https://wrapdb.mesonbuild.com/v2/spdlog_1.14.1-1/get_patch";
      hash = "ae878e732330ea1048f90d7e117c40c0cd2a6fb8ae5492c7955818ce3aaade6c";
    })
  ];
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
  buildInputs = [ vulkan-loader ];

  postUnpack = ''
    mkdir -p "$sourceRoot/subprojects/packagecache"
    ${lib.concatMapStringsSep "\n" (
      f: "cp ${f.path} \"$sourceRoot/subprojects/packagecache/${f.name}\""
    ) packagecache}
  '';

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
