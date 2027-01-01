# Blouse

<p align="center">
  <img src="assets/branding/blouse-logo.png" alt="Blouse logo" width="96" height="96">
</p>

> [!WARNING]
> **Vibecoded slop.** This project was generated almost entirely by an AI coding
> agent with minimal human review. Expect sloppy code, missing edge cases, bugs,
> security issues, and questionable design decisions. Read, audit, and test
> everything before trusting it. It is pre-alpha, not production software, and
> comes with no warranty.

A keyboard-first, modal web browser in the spirit of qutebrowser — written in
[Blood](https://github.com/anomalyco/blood), hosted by GTK4/libadwaita, rendering
with WebKitGTK 6.0, extended with sandboxed Lua plugins, and themed with
Base16. Default theme is the live **Adwaita system theme**; Base16 schemes are
opt-in.

> Status: early, usable alpha. The browser opens pages, tabs, hints, find,
> command completion, themes, clipboard, downloads and Lua plugins work; see
> [Known limitations](#known-limitations).

## What works

- **Modal normal mode** with counts (`3j`), sequences (`gg`, `gt`, `gT`), and a
  configurable keymap.
- **Modern Adwaita shell**: `AdwApplicationWindow`, `AdwToolbarView` +
  `AdwHeaderBar`, `AdwOverlaySplitView` with **vertical tabs**.
- **Vertical tab sidebar** with favicons (fallback symbolic icon) and three
  states cycled by `F9` / `:sidebar-toggle`:
  - expanded: favicon + title + close button
  - **compact: icons only** (56px rail; tooltips carry titles)
  - hidden
  - expanded ↔ icons-only is animated: rail width and the title group animate
    together over ~220ms; row height and icon position stay constant, so
    nothing jumps or grows vertically.
- **In-page hints** (`f`, `F`): one overlay, flat rounded labels, typed prefix
  filtering, follow in current or new tab, Escape cancels. Runs in an isolated
  script world, so Blood does no per-key IPC.
- **Page-side smooth scrolling** (`j/k/h/l`, `gg/G`, Ctrl-d/u/f/b) using a
  target-chasing rAF loop inside the web process.
- **Command line** (`:`) with completion for commands, themes, recent URLs and
  plugin commands; **open prompts** (`o`, `O`, `go`) with history completion;
  **find** (`/`, `n`, `N`).
- **Tabs**: new, close, next/prev, first/last, select by index/Alt-1..9,
  new-window links from pages, middle-button-free textual UI.
- **Themes**: full Base16 YAML support (legacy builder and Tinted Theming
  dialects), bundled `arroz-con-dulce` (light) and
  `gruvbox-material-dark-medium` (dark), runtime switching (`:colorscheme`),
  load from file path, Adwaita system default. Switching never restarts.
- **Lua plugins**: one VM per plugin on its own worker thread, sandboxed Lua
  5.1 (no `io`/`os`/`debug`/`package`/coroutines), step/depth/table/memory
  limits, commands, normal-mode keymaps, `load-finished` events, status/open
  effects, and worker crash/limit isolation.
- **Adwaita integration**: app id `dev.blouse.Blouse`, system light/dark and
  accent color, symbolic icons, tooltips/accessible labels, XDG desktop entry,
  AppStream metainfo and scalable icon, GIO TLS modules and GSettings schemas
  wired by Nix.
- **Nix-first delivery**: pinned Blood compiler, GTK/WebKit development
  environment, runnable wrapper, `mkPlugin`/`mkTheme`/`withPackages` package
  helpers, NixOS and Home Manager modules.

## Quick start (Nix)

Everything is built and run through the flake; nothing is installed
imperatively.

```sh
# run the default browser (Adwaita system theme)
nix run . -- https://example.org/

# build the wrapped browser
nix build .#blouse

# build with the example Lua plugin and bundled Base16 themes,
# defaulting to arroz-con-dulce
nix build .#example
./result/bin/blouse https://example.org/

# development shell: pinned Blood, clang/lld, GTK4, libadwaita, WebKitGTK
nix develop
blood check
blood test --engine vm src
blood run blouse.main -- https://example.org/
```

`blood build` in the dev shell uses `BLOOD_CC=$PWD/nix/blood-cc.sh`, which
injects the system GTK/libadwaita/WebKitGTK flags from `pkg-config`; Blood's
`Ffi.Link` fields cannot express pkg-config lookups directly.

## Key bindings (normal mode)

| Keys | Action |
|---|---|
| `j` `k` `h` `l` | scroll down/up/left/right |
| `gg` `G` | scroll to top/bottom |
| `Ctrl-d` `Ctrl-u` | half page down/up |
| `Ctrl-f` `Ctrl-b`, `Space` / `Shift-Space` | page down/up |
| `H` / `L` | back / forward |
| `r`, `Ctrl-r` | reload |
| `Ctrl-x` | stop loading |
| `f` / `F` | hints in current tab / new tab |
| `i` | insert mode (also automatic when a page input gains focus) |
| `Esc` | back to normal / clear pending keys / stop loading |
| `:` | command prompt |
| `o` / `O` | open URL in current / new tab |
| `go` | edit current URL |
| `/` `n` `N` | find, next match, previous match |
| `t` / `d` | new tab / close tab |
| `gt` `gT` `g0` `g$` | next, previous, first, last tab |
| `Alt-1`..`Alt-9` | select tab |
| `Ctrl-t` / `Ctrl-w` | new / close tab (GNOME HIG shortcuts) |
| `Ctrl-Tab` / `Ctrl-PageDown` | next tab |
| `Ctrl-Shift-Tab` / `Ctrl-PageUp` | previous tab |
| `Ctrl-Home` / `Ctrl-End` | first / last tab |
| `y` / `p` / `P` | yank URL / open clipboard / open clipboard in new tab |
| `+` `=` `-` | zoom in / zoom out |
| `F9` | cycle sidebar: expanded → icons only → hidden |
| `F11` | toggle fullscreen |
| `Ctrl-q` | quit |

Counts multiply scroll commands and are passed to plugin commands.

## Commands (`:`)

`open [url]`, `tab-new [url]`, `tab-close`, `tab-next`, `tab-prev`,
`tab-first`, `tab-last`, `tab-select N`, `back`, `forward`, `reload`, `stop`,
`scroll-down/up/left/right/top/bottom/half-down/half-up/page-down/page-up`,
`insert`, `hint`, `hint-new-tab`, `find [text]`, `find-next`, `find-prev`,
`yank-url`, `open-clipboard`, `open-clipboard-new-tab`, `zoom-in`, `zoom-out`,
`sidebar-toggle`, `sidebar-mode <expanded|compact|hidden>`, `fullscreen-toggle`,
`colorscheme [system|name|path.yaml]`, `cancel`, `quit`, plus plugin commands.

URLs are guessed: explicit schemes pass through; host-like input becomes
`https://` (localhost/loopback becomes `http://`); everything else searches
DuckDuckGo. `about:about` opens the project's GitHub repository
(https://github.com/ProggerX/blouse).

## Themes (Base16)

Default is **`system`**: libadwaita light/dark and the system accent color.
`--theme <name|path.yaml>` or `BLOUSE_THEME` selects an explicit Base16 scheme
at startup; `:colorscheme <system|name|path.yaml>` switches at runtime.

Supported YAML:

- Legacy builder: `scheme`, `author`, top-level `base00`..`base0F`.
- Tinted Theming: `system: base16`, `name`, `slug`, `author`, `variant`,
  nested `palette`.

Hex values may include `#`. Missing/malformed slots, invalid variants and
non-base16 systems are rejected with a message. Themes are discovered from
colon-separated `BLOUSE_THEME_PATH` directories. No hardcoded UI colors are
used: chrome, panel, hints and error accents all resolve from Base16 roles
(through libadwaita named colors) or the live Adwaita system palette.

Base16 styles the browser UI and internal pages only. Recoloring third-party
websites is deliberately not built in — a Lua plugin can do it later via
`blouse.eval`/page styling hooks once exposed.

Bundled schemes: `themes/arroz-con-dulce.yaml` (light),
`themes/gruvbox-material-dark-medium.yaml` (dark). Both are available as
explicit choices and as Nix theme packages.

## Lua plugins

Plugins are packages, not files dropped into a config directory. A plugin
directory contains `plugin.toml` and Lua sources:

```toml
name = "hello"
version = "0.1.0"
api = 1
entry = "init.lua"
```

```lua
local last_url = "none"

blouse.command("hello", "on_hello", "Say hello")
blouse.keymap("normal", "gh", "hello keymap")
blouse.on("load-finished", "on_load")

function on_load(url)
  last_url = url
end

function on_hello(args, count)
  blouse.status("hello " .. (args ~= "" and args or "world") .. " (last: " .. last_url .. ")", "accent")
end
```

Handlers are **global function names** (strings), called by Blood with plain
arguments. Available API in the sandbox:

| Call | Effect |
|---|---|
| `blouse.command(name, handler_name, description)` | register `:name`; handler called as `handler(args_string, count)` |
| `blouse.keymap("normal", seq, command_line)` | bind a normal-mode key sequence to any command line |
| `blouse.on("load-finished", handler_name)` | called as `handler(url)` when a tab finishes loading |
| `blouse.status(text, style)` | set bottom status; style: `status`, `accent`, `muted`, `warning`, `error`, `success` |
| `blouse.open(url)` / `blouse.tab_open(url)` | navigate current tab / open new tab |
| `blouse.error(text)` | show an error status |

Each plugin runs in its own worker thread and Lua VM with limits: 2,000,000
steps, depth 128, 40,000 tables, 16 MiB. The sandbox has no filesystem, network,
process, `io`, `os`, `debug` or `package`. Commands/effects cross to the UI as
queued messages; a slow or crashing plugin cannot block keys or painting.

Included sample: `plugins/hello` (exposed as `packages.<system>.hello-plugin`
and included in `packages.<system>.example`). Future API slots reserved for
prompts, completion providers, storage and read-only theme colors; see
`AGENTS.md`.

## Nix packaging and library wrappers

The flake's `blouse` package exposes first-class wrappers:

```nix
{
  inputs.blouse.url = "github:you/blouse"; # or path:.
  outputs = { blouse, nixpkgs, ... }: let
    system = "x86_64-linux";
    pkgs = nixpkgs.legacyPackages.${system};
    lib = blouse.blouseLib.${system};

    myTheme = lib.mkTheme { src = ./my-theme.yaml; };
    myPlugin = lib.mkPlugin { name = "my-plugin"; src = ./plugins/my-plugin; };
    browser = lib.withPackages {
      themes = [ myTheme ];
      plugins = [ myPlugin (blouse.packages.${system}.hello-plugin) ];
      defaultTheme = "my-theme"; # or "system"
    };
  in {
    packages.${system}.default = browser;
    # or use the NixOS / Home Manager modules below
  };
}
```

Or via the package passthru:

```nix
blouse.packages.x86_64-linux.blouse.withPackages {
  plugins = [ blouse.packages.x86_64-linux.hello-plugin ];
  themes = [ blouse.packages.x86_64-linux.arroz-theme ];
  defaultTheme = "arroz-con-dulce";
}
# also: .withPlugins [...], .withThemes [...], .mkPlugin, .mkTheme
```

- `mkPlugin { name ? null, src, version ? "0.0.0", description ? null }`
  packages a directory containing `plugin.toml` and Lua files into
  `$out/share/blouse/plugins/<name>`.
- `mkTheme { name ? null, src, description ? null }` packages one Base16 YAML
  into `$out/share/blouse/themes/<name>.yaml`.
- `withPackages { plugins ? [], themes ? [], defaultTheme ? null, extraEnv ? {} }`
  builds a wrapper that sets `BLOUSE_PLUGIN_PATH`, `BLOUSE_THEME_PATH`,
  `BLOUSE_THEME` (when not `system`), `BLOUSE_DATA_DIR`, GIO modules and
  GSettings schemas. Themes/plugins stay referenced by the wrapper; no files
  are copied into your home directory.

### NixOS / Home Manager

```nix
{
  imports = [ blouse.nixosModules.default ]; # or homeManagerModules.default
  programs.blouse = {
    enable = true;
    plugins = [ blouse.packages.x86_64-linux.hello-plugin ];
    themes = [ blouse.packages.x86_64-linux.arroz-theme ];
    defaultTheme = "arroz-con-dulce"; # null/"system" = Adwaita system theme
  };
}
```

`programs.blouse.package` can override the base package (must expose
`withPackages`); `extraEnv` adds environment variables.

## Performance

The shell is designed to stay out of WebKit's way:

- GTK main loop only processes events; tests and pure logic are separate.
- Keys that don't change chrome (scrolling, zoom) do no panel rebuild.
- Scrolling is target-chasing rAF inside the page; repeated `j`/`k` adjust a
  target, no per-frame IPC.
- Hints are built once per activation in one shadow-root overlay and removed on
  exit.
- Plugin VMs run on worker threads behind message queues; bounded steps mean a
  plugin cannot spin forever.
- Chrome rows are rebuilt only when tabs/favicons/structure change; the bottom
  panel is a single Cairo/Pango widget.

Startup is optimized for time-to-window:

- The Adwaita shell and initial chrome are rendered and presented **before**
  the first `WebKitWebView` is constructed (WebKit lazily initializes its
  processes on first view).
- The icon theme is pinned to `Adwaita` (which ships a compiled
  `icon-theme.cache`) and chrome uses only its standard symbolic icons. Large
  third-party icon themes without a cache were scanning thousands of
  directories and adding multi-second delays on first paint.
- Run with `BLOUSE_STARTUP_TRACE=1` to print `[startup +Nms]` and `[c +Nms]`
  stage timings. On the bring-up machine (Nix, niri/Wayland, warm cache) the
  window is visible at ~0.55–0.75 s and `page.ghc.su` reaches its title at
  ~1.4 s.

The benchmark gate and comparison method (against Epiphany/WebKitGTK on long
pages) live in [`bench/README.md`](bench/README.md). Results are not yet
recorded in the repo; run the harness on your machine before drawing
conclusions.

## Repository layout

```
flake.nix                  packages, wrappers/lib, overlay, modules, checks, dev shell
nix/blood.nix              pinned Blood compiler release (v0.0.30)
nix/blouse.nix              Blouse build: Blood check/tests, release build, C shim, assets
nix/wrappers.nix            mkPlugin, mkTheme, withPackages, withPlugins, withThemes
nix/module.nix              NixOS + Home Manager modules
nix/blood-cc.sh             BLOOD_CC wrapper injecting pkg-config flags
native/blouse_gtk.[ch]      GTK4/libadwaita/WebKitGTK shim + worker queues
src/                        Blood core, modal input, commands, themes, Lua host
share/blouse/page-helper.js isolated-world page helper (scroll, hints, editable)
vendor/lua/                 pinned pkg/lua from Blood v0.0.30 (MIT)
themes/                     bundled Base16 YAML schemes
plugins/hello/              example Lua plugin
bench/                      benchmark pages and comparison procedure
assets/                     desktop file, AppStream metainfo, app icon
assets/branding/            red/black blouse logo (SVG + PNG)
```

## Development

```sh
nix develop --command blood check
nix develop --command blood test --engine vm src
nix develop --command blood lint
nix develop --command blood build blouse.main --dev -o /tmp/blouse
nix build .#blouse .#example
nix flake check
```

Tests cover Base16 parsing (both dialects, errors, selection), URL
normalization, key token normalization/default keymap, and history/title
helpers. Tests run in the Nix build via the VM engine (pure code only). The C
shim is syntax-checked by compiling in the Nix build; end-to-end GUI smoke
tests were performed manually with `wtype` + `grim` under niri.

## Known limitations

- Single window; no session restore/session manager yet.
- History persists only URLs (top 200) under `$XDG_STATE_HOME/blouse/history`;
  no history UI yet. Bookmarks/quickmarks are not implemented yet.
- No config file yet; startup uses environment variables (`BLOUSE_THEME`,
  `BLOUSE_THEME_PATH`, `BLOUSE_PLUGIN_PATH`, `BLOUSE_DATA_DIR`) and CLI flags
  (`--theme`).
- Content blockers, permission prompts, certificate error UI, caret mode and
  download manager UI are not implemented; downloads auto-save to the user's
  download directory and report status.
- WebKit's stock error page is shown on load failures; it is not yet Base16
  styled.
- Lua API is intentionally small (commands/keymaps/load-finished/status/open/
  tab_open/error); prompts, storage, completion providers, page DOM access and
  site recoloring plugins are future work.
- No browser-extension (WebExtension/Chrome) compatibility; Lua is the
  extension model.
- PDF viewer and media codec availability depend on the system WebKitGTK
  build/GStreamer plugins.

## Branding

Violent red `#F20D25` on black `#000000`. One small logo: a neat, feminine
A-line blouse/dress (V-neck, cap sleeves, cinched waist, buttons, pleated
skirt) on a bolted black plate, with four slotted red bolts in ULTRAKILL-ish
industrial style — a direct visual pun on the name. Source and PNG live in
[`assets/branding/`](assets/branding/README.md); the installed app icon is
`assets/dev.blouse.Blouse.svg`.

## License

ISC — see [`LICENSE`](LICENSE). `vendor/lua` is third-party code from the
MIT-licensed Blood project (see `vendor/lua/LICENSE`); the pinned Blood compiler
and its standard library fetched by Nix retain their own MIT license.
