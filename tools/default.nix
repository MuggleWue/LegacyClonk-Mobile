{
  pkgs ? import <nixpkgs> {},
  lib ? pkgs.lib,

  content ? null, # path to content repository
}:

pkgs.stdenv.mkDerivation {
  name = "legacyclonk";

  src = builtins.filterSource (path: type: ! builtins.elem (baseNameOf path) [
    ".git" # leave out .git as it changes often in ways that do not affect the build
    "default.nix" # default.nix might change, but the only thing that matters is what it evaluates to, and nix takes care of that
    "result" # build result is irrelevant
    "build"
  ]) ./..;

  enableParallelInstalling = false;

  nativeBuildInputs = with pkgs; [ cmake pkg-config ];

  dontStrip = true;

  buildInputs = with pkgs; [
    openssl
    curl
    fmt
    freetype
    iconv
    libjpeg
    glew
    libpng
    SDL2
    SDL2_mixer
    miniupnpc
    zlib
    (spdlog.overrideAttrs (final: prev: {
      cmakeFlags = prev.cmakeFlags ++ [
        (lib.cmakeBool "SPDLOG_FMT_EXTERNAL" false)
        (lib.cmakeBool "SPDLOG_USE_STD_FORMAT" true)
      ];
    }))
  ];

  cmakeBuildType = "RelWithDebInfo";

  cmakeFlags = [
    (lib.cmakeBool "USE_SYSTEM_SPDLOG" true)
  ];

  postBuild = ''
    for path in ../planet/*.c4g ${lib.optionalString (content != null) "${content}/*.c4?"}
    do
      group=$(basename "$path")
      echo "$group"
      cp -rt . "$path"
      chmod -R +w "$group"
      ./c4group "$group" -p
    done
  '';

  installPhase = ''
    runHook preInstall

    mkdir -p "$out"
    cp -t "$out" clonk c4group *.c4?

    runHook postInstall
  '';
}
