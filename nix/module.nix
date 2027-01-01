{ blouse }:

let
  mkModule = target: { config, lib, pkgs, ... }:
    let
      cfg = config.programs.blouse;
      wrapped = cfg.package.withPackages {
        inherit (cfg) plugins themes defaultTheme extraEnv;
      };
    in
    {
      options.programs.blouse = {
        enable = lib.mkEnableOption "Blouse, a keyboard-first modal web browser";

        package = lib.mkOption {
          type = lib.types.package;
          default = blouse;
          defaultText = lib.literalExpression "blouse";
          description = ''
            Blouse package to wrap. Must expose the `withPackages` passthru
            (the flake's `blouse` package does).
          '';
        };

        plugins = lib.mkOption {
          type = lib.types.listOf lib.types.package;
          default = [ ];
          example = [ ];
          description = "Lua plugin packages built with `mkPlugin` (for example the flake's `hello-plugin`) and exposed via `blouse.withPackages`.";
        };

        themes = lib.mkOption {
          type = lib.types.listOf lib.types.package;
          default = [ ];
          example = lib.literalExpression "[ (blouse.mkTheme { src = ./my-theme.yaml; }) ]";
          description = "Base16 theme packages built with `mkTheme`.";
        };

        defaultTheme = lib.mkOption {
          type = lib.types.nullOr lib.types.str;
          default = null;
          example = "gruvbox-material-dark-medium";
          description = ''
            Initial theme: an explicit Base16 theme name/slug, or `"system"`
            (the default when null) to follow the Adwaita system theme.
          '';
        };

        extraEnv = lib.mkOption {
          type = lib.types.attrsOf lib.types.str;
          default = { };
          example = { BLOUSE_DATA_DIR = "/custom/share/blouse"; };
          description = "Extra environment variables passed to the wrapped browser.";
        };
      };

      config = lib.mkIf cfg.enable (
        if target == "nixos"
        then { environment.systemPackages = [ wrapped ]; }
        else { home.packages = [ wrapped ]; }
      );
    };
in
{
  nixos = mkModule "nixos";
  homeManager = mkModule "homeManager";
}
