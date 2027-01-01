{ lib
, stdenvNoCC
, fetchurl
, autoPatchelfHook
, makeWrapper
, stdenv
, clang
, lld
, binutils
, libGL
, libxkbcommon
, wayland
, libX11
, zlib
, openssl
}:

let
  version = "0.0.30";

  sources = {
    x86_64-linux = {
      url = "https://github.com/anomalyco/blood/releases/download/v${version}/blood-${version}-linux-x86_64.tar.gz";
      hash = "sha256-Y0cJpd89zqC2kirW1IxCbP6SmH8UV8ShPmeKtJFc8as=";
    };
    aarch64-linux = {
      url = "https://github.com/anomalyco/blood/releases/download/v${version}/blood-${version}-linux-arm64.tar.gz";
      hash = "sha256-23VckSod5UFSuhy3vrzAz3JmNWQW308p5lDfO66Wo4c=";
    };
  };

  source = sources.${stdenvNoCC.hostPlatform.system}
    or (throw "blood ${version}: unsupported system ${stdenvNoCC.hostPlatform.system}");
in
stdenvNoCC.mkDerivation {
  pname = "blood";
  inherit version;

  src = fetchurl { inherit (source) url hash; };

  nativeBuildInputs = [ autoPatchelfHook makeWrapper ];
  buildInputs = [
    stdenv.cc.cc.lib
    libGL
    libxkbcommon
    wayland
    libX11
    zlib
    openssl
  ];

  dontBuild = true;
  dontConfigure = true;
  sourceRoot = ".";

  # The release archive is a self-contained toolchain snapshot: `blood` at
  # the root plus `std-store/`, which must stay next to the compiler.
  installPhase = ''
    runHook preInstall
    mkdir -p $out/libexec/blood $out/bin
    cp -r ./blood ./std-store $out/libexec/blood/
    chmod +x $out/libexec/blood/blood
    makeWrapper $out/libexec/blood/blood $out/bin/blood \
      --prefix PATH : ${lib.makeBinPath [ clang lld binutils ]}
    runHook postInstall
  '';

  # Release binaries are LLVM-based and may need patchelf on some hosts.
  appendRunpaths = [ "${libGL}/lib" ];

  meta = with lib; {
    description = "Blood programming language compiler (pinned release)";
    homepage = "https://github.com/anomalyco/blood";
    license = licenses.mit;
    mainProgram = "blood";
    sourceProvenance = with sourceTypes; [ binaryNativeCode ];
    platforms = [ "x86_64-linux" "aarch64-linux" ];
  };
}
