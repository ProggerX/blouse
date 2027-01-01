{
  description = "Blouse — a keyboard-first, modal web browser in Blood on GTK4/libadwaita and WebKitGTK";

  inputs = {
    nixpkgs.url = "github:NixOS/nixpkgs/nixos-26.11";
  };

  outputs = { self, nixpkgs }:
    let
      systems = [ "x86_64-linux" "aarch64-linux" ];
      forAllSystems = f: nixpkgs.lib.genAttrs systems (system: f (import nixpkgs { inherit system; }));
      blouseLibFor = pkgs:
        let
          blood = pkgs.callPackage ./nix/blood.nix { };
          blouse-unwrapped = pkgs.callPackage ./nix/blouse.nix { inherit blood; };
        in
        import ./nix/wrappers.nix { inherit pkgs blouse-unwrapped; };
      packagesFor = pkgs:
        let
          blood = pkgs.callPackage ./nix/blood.nix { };
          blouse-unwrapped = pkgs.callPackage ./nix/blouse.nix { inherit blood; };
          blouseLib = blouseLibFor pkgs;
          hello-plugin = blouseLib.mkPlugin {
            name = "hello";
            src = ./plugins/hello;
            description = "Example Blouse Lua plugin (command, keymap, load event)";
          };
          arroz-theme = blouseLib.mkTheme {
            name = "arroz-con-dulce";
            src = ./themes/arroz-con-dulce.yaml;
          };
          gruvbox-theme = blouseLib.mkTheme {
            name = "gruvbox-material-dark-medium";
            src = ./themes/gruvbox-material-dark-medium.yaml;
          };
          example = blouseLib.withPackages {
            plugins = [ hello-plugin ];
            themes = [ arroz-theme gruvbox-theme ];
            defaultTheme = "arroz-con-dulce";
          };
        in
        {
          inherit blood blouse-unwrapped hello-plugin arroz-theme gruvbox-theme example;
          blouse = blouseLib.default;
          default = blouseLib.default;
        };
    in
    {
      packages = forAllSystems packagesFor;

      # Per-system helpers: mkPlugin, mkTheme, withPackages, default.
      blouseLib = forAllSystems blouseLibFor;

      overlays.default = final: prev:
        let
          system = final.stdenv.hostPlatform.system;
          p = self.packages.${system};
        in
        {
          blood = p.blood;
          blouse = p.blouse;
          blouse-unwrapped = p.blouse-unwrapped;
          blouseLib = self.blouseLib.${system};
          hello-plugin = p.hello-plugin;
          arroz-theme = p.arroz-theme;
        };

      nixosModules.default = { config, lib, pkgs, ... }:
        (import ./nix/module.nix {
          blouse = self.packages.${pkgs.stdenv.hostPlatform.system}.blouse;
        }).nixos { inherit config lib pkgs; };

      homeManagerModules.default = { config, lib, pkgs, ... }:
        (import ./nix/module.nix {
          blouse = self.packages.${pkgs.stdenv.hostPlatform.system}.blouse;
        }).homeManager { inherit config lib pkgs; };

      checks = forAllSystems (pkgs:
        let p = self.packages.${pkgs.stdenv.hostPlatform.system}; in
        {
          default = p.blouse;
          example-package = p.example;
          hello-plugin = p.hello-plugin;
        });

      devShells = forAllSystems (pkgs:
        let
          deps = [
            pkgs.gtk4
            pkgs.libadwaita
            pkgs.webkitgtk_6_0
            pkgs.pango
            pkgs.cairo
            pkgs.glib
            pkgs.gdk-pixbuf
            pkgs.glib-networking
            pkgs.gsettings-desktop-schemas
          ];
        in
        {
          default = pkgs.mkShell {
            packages = [
              (pkgs.callPackage ./nix/blood.nix { })
              pkgs.pkg-config
              pkgs.clang
              pkgs.lld
              pkgs.binutils
              pkgs.nodejs
            ];
            buildInputs = deps;
            shellHook = ''
              export BLOUSE_DEV_ROOT="$PWD"
              export BLOUSE_DATA_DIR="$PWD/share/blouse"
              export BLOUSE_THEME_PATH="$PWD/themes"
              export BLOUSE_PLUGIN_PATH="$PWD/plugins"
              export BLOOD_CC="$PWD/nix/blood-cc.sh"
              export GIO_EXTRA_MODULES="${pkgs.glib-networking}/lib/gio/modules"
              export GSETTINGS_SCHEMA_DIR="${pkgs.gsettings-desktop-schemas}/share/gsettings-schemas/${pkgs.gsettings-desktop-schemas.name}/glib-2.0/schemas"
              export LD_LIBRARY_PATH="$(pkg-config --libs-only-L gtk4 libadwaita-1 webkitgtk-6.0 pangocairo | sed 's/-L//g; s/ /:/g')''${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
            '';
          };
        });
    };
}
