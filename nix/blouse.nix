{ lib
, stdenv
, blood
, clang
, lld
, pkg-config
, autoPatchelfHook
, writeShellScript
, gtk4
, libadwaita
, webkitgtk_6_0
, pango
, cairo
, glib
, gdk-pixbuf
, graphene
, harfbuzz
, libsoup_3
, glib-networking
, gsettings-desktop-schemas
, adwaita-icon-theme
}:

let
  version = "0.1.0";
  ccWrapper = writeShellScript "blouse-clang" (builtins.readFile ./blood-cc.sh);
in
stdenv.mkDerivation {
  pname = "blouse-unwrapped";
  inherit version;

  src = lib.cleanSourceWith {
    src = ./..;
    filter = path: _type:
      let base = baseNameOf (toString path); in
      !(builtins.elem base [ "build" "result" "result-bin" "flake.lock" ])
      && !(lib.hasPrefix "result-" base)
      && base != ".git";
  };

  nativeBuildInputs = [
    blood
    clang
    lld
    pkg-config
    autoPatchelfHook
  ];

  buildInputs = [
    stdenv.cc.cc.lib
    gtk4
    libadwaita
    webkitgtk_6_0
    pango
    cairo
    glib
    gdk-pixbuf
    graphene
    harfbuzz
    libsoup_3
  ];

  dontConfigure = true;
  dontUseCmakeConfigure = true;

  buildPhase = ''
    runHook preBuild
    export HOME="$TMPDIR/home"
    mkdir -p "$HOME" "$TMPDIR/cache" "$TMPDIR/xdg"
    export XDG_CACHE_HOME="$TMPDIR/cache"
    export XDG_CONFIG_HOME="$TMPDIR/xdg/config"
    export XDG_DATA_HOME="$TMPDIR/xdg/data"
    export BLOOD_DB="$TMPDIR/blood-db"
    export BLOOD_PKG_CACHE="$TMPDIR/blood-pkgs"
    export BLOOD_OFFLINE=1
    export BLOOD_CC="${ccWrapper}"
    export LD_LIBRARY_PATH="$(pkg-config --libs-only-L gtk4 libadwaita-1 webkitgtk-6.0 pangocairo | sed 's/-L//g; s/ /:/g')''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
    blood --db "$BLOOD_DB" check
    blood --db "$BLOOD_DB" test --engine vm src
    blood --db "$BLOOD_DB" build blouse.main --release -o "$TMPDIR/blouse-bin"
    runHook postBuild
  '';

  installPhase = ''
    runHook preInstall
    install -Dm755 "$TMPDIR/blouse-bin" "$out/libexec/blouse/blouse"
    install -Dm644 share/blouse/page-helper.js "$out/share/blouse/page-helper.js"
    for f in themes/*.yaml; do
      install -Dm644 "$f" "$out/share/blouse/themes/$(basename "$f")"
    done
    install -Dm644 assets/dev.blouse.Blouse.desktop "$out/share/applications/dev.blouse.Blouse.desktop"
    install -Dm644 assets/dev.blouse.Blouse.metainfo.xml "$out/share/metainfo/dev.blouse.Blouse.metainfo.xml"
    install -Dm644 assets/dev.blouse.Blouse.svg "$out/share/icons/hicolor/scalable/apps/dev.blouse.Blouse.svg"
    for f in assets/branding/blouse-icon.svg assets/branding/blouse-icon.png \
             assets/branding/blouse-wordmark.svg assets/branding/blouse-wordmark.png \
             assets/branding/blouse-banner.svg assets/branding/blouse-banner.png \
             assets/branding/README.md; do
      install -Dm644 "$f" "$out/share/blouse/branding/$(basename "$f")"
    done
    runHook postInstall
  '';

  meta = with lib; {
    description = "Keyboard-first modal web browser (Blood core, GTK4/libadwaita, WebKitGTK)";
    homepage = "https://github.com/anomalyco/blood";
    license = licenses.isc;
    mainProgram = "blouse";
    platforms = platforms.linux;
  };
}
