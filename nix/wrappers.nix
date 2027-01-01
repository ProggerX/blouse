{ pkgs, blouse-unwrapped }:

let
  inherit (pkgs) lib;
  base = blouse-unwrapped;

  safeName = s: lib.replaceStrings [ "/" " " ":" "\t" "\n" ] [ "-" "-" "-" "-" "-" ] s;

  # Package a directory containing plugin.toml + Lua sources as a Blouse plugin.
  mkPlugin = { name ? null, src, version ? "0.0.0", description ? null }:
    let
      pluginName = if name != null then name else baseNameOf (toString src);
      safe = safeName pluginName;
    in
    pkgs.stdenvNoCC.mkDerivation {
      pname = "${safe}-blouse-plugin";
      inherit version src;
      dontConfigure = true;
      dontBuild = true;
      installPhase = ''
        runHook preInstall
        dest="$out/share/blouse/plugins/${safe}"
        mkdir -p "$dest"
        cp -r . "$dest/"
        chmod -R u+w "$dest"
        if [ ! -f "$dest/plugin.toml" ]; then
          echo "mkPlugin ${safe}: src must contain plugin.toml" >&2
          exit 1
        fi
        runHook postInstall
      '';
      passthru = {
        inherit pluginName;
        isBlousePlugin = true;
      };
      meta = {
        description = if description != null then description else "Blouse Lua plugin ${safe}";
        license = lib.licenses.isc;
      };
    };

  # Package one Base16 YAML file as a theme.
  mkTheme = { name ? null, src, description ? null }:
    let
      baseName = baseNameOf (toString src);
      stripped = lib.removeSuffix ".yaml" (lib.removeSuffix ".yml" baseName);
      themeName = safeName (if name != null then name else stripped);
    in
    pkgs.stdenvNoCC.mkDerivation {
      pname = "${themeName}-blouse-theme";
      version = "0.0.0";
      inherit src;
      dontUnpack = true;
      dontConfigure = true;
      dontBuild = true;
      installPhase = ''
        runHook preInstall
        install -Dm644 "$src" "$out/share/blouse/themes/${themeName}.yaml"
        runHook postInstall
      '';
      passthru = {
        inherit themeName;
        isBlouseTheme = true;
      };
      meta = {
        description = if description != null then description else "Base16 theme ${themeName} for Blouse";
        license = lib.licenses.isc;
      };
    };

  # Wrapped browser with declarative theme/plugin/config environment.
  # Use through `blouse.withPackages { plugins = [...]; themes = [...]; }`.
  withPackages = { plugins ? [], themes ? [], defaultTheme ? null, extraEnv ? {} }:
    let
      pluginPaths = map (p: "${p}/share/blouse/plugins/${p.pluginName}") plugins;
      themeDirs = [ "${base}/share/blouse/themes" ] ++ map (t: "${t}/share/blouse/themes") themes;
      schemaBase = "${pkgs.gsettings-desktop-schemas}/share/gsettings-schemas/${pkgs.gsettings-desktop-schemas.name}";
      env = {
        BLOUSE_DATA_DIR = "${base}/share/blouse";
        BLOUSE_THEME_PATH = lib.concatStringsSep ":" themeDirs;
        GIO_EXTRA_MODULES = "${pkgs.glib-networking}/lib/gio/modules";
        GSETTINGS_SCHEMA_DIR = "${schemaBase}/glib-2.0/schemas";
      }
      // lib.optionalAttrs (pluginPaths != [ ]) {
        BLOUSE_PLUGIN_PATH = lib.concatStringsSep ":" pluginPaths;
      }
      // lib.optionalAttrs (defaultTheme != null && defaultTheme != "system") {
        BLOUSE_THEME = defaultTheme;
      }
      // extraEnv;
      envArgs = lib.concatMap (name: [ "--set" name (toString env.${name}) ]) (builtins.attrNames env);
      wrapArgs = envArgs ++ [
        "--prefix" "XDG_DATA_DIRS" ":" "${pkgs.adwaita-icon-theme}/share:${pkgs.gsettings-desktop-schemas}/share/gsettings-schemas/${pkgs.gsettings-desktop-schemas.name}"
        "--suffix" "PATH" ":" (lib.makeBinPath [ pkgs.xdg-utils ])
      ];
    in
    pkgs.runCommand "blouse-${base.version}-wrapped" {
      nativeBuildInputs = [ pkgs.makeWrapper ];
      passthru = {
        inherit plugins themes defaultTheme env mkPlugin mkTheme;
        unwrapped = base;
        withPlugins = more: withPackages {
          inherit defaultTheme extraEnv;
          plugins = plugins ++ more;
          themes = themes;
        };
        withThemes = more: withPackages {
          inherit defaultTheme extraEnv;
          plugins = plugins;
          themes = themes ++ more;
        };
        withPackages = args: withPackages (args // {
          plugins = plugins ++ (args.plugins or [ ]);
          themes = themes ++ (args.themes or [ ]);
          defaultTheme = args.defaultTheme or defaultTheme;
        });
      };
    } ''
      mkdir -p "$out/bin"
      makeWrapper ${base}/libexec/blouse/blouse "$out/bin/blouse" ${lib.escapeShellArgs wrapArgs}
      ln -s ${base}/share "$out/share"
      ln -s ${base}/libexec "$out/libexec"
    '';

  default = withPackages { };
in
{
  inherit mkPlugin mkTheme withPackages default;
  blouse = default;
}
