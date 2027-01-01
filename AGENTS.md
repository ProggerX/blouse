# AGENTS.md — Blouse

> **Slop warning.** Blouse is experimental, mostly AI-generated "vibecoded
> slop" with minimal human review, and pre-alpha. Keep the README warning
> banner and honest limitations section intact. Do not present it as
> production-ready, audited, or fully tested; call out unverified performance,
> missing edge cases and security caveats in every final report.

Blouse is a keyboard-first, modal web browser in the spirit of qutebrowser:
a Blood core, a modern GTK4/libadwaita shell, WebKitGTK 6.0 content, Lua
extensions, and a Base16-themed UI with vertical tabs. Package name and binary:
`blouse`.

## Non-negotiable rules

### Nix for everything

- Never install tools, compilers, libraries, plugins, or themes imperatively.
  No `curl | sh`, no `pip install`, no manual copies into `/usr` or `~/.local`.
- All dependencies, the Blood compiler, the C shim build, tests, benchmarks,
  and runnable browser come from this repo's flake. Use `nix develop`,
  `nix build`, and `nix flake check`. Run project executables through Nix.
- Blood is pinned in `nix/blood.nix`. Do not depend on a system `blood`.
- Plugins and themes are first-class Nix packages. Never tell users to drop
  files into config directories by hand. Use the flake library helpers and
  `blouse.withPackages` (or the NixOS/home-manager module) instead.
- Keep the flake pure. No `import <nixpkgs>`, no network access at build time,
  no undeclared env vars, no writing outside `$out`/`$TMPDIR` in builds.

### Language boundary

- Browser logic is written in **Blood** (`src/`): modes, keys, commands,
  completion, tabs, history, bookmarks, quickmarks, downloads, sessions,
  config, Lua hosting, URL handling, and all policy.
- A thin C shim (`native/`) exists only for what Blood cannot call cleanly:
  GObject/GtkWidget/WebKitGTK construction, signal trampolines, owning the
  GLib main loop, and forwarding input/WebKit events across the C ABI.
  No browser logic in C. Keep the exported C ABI small and documented.
- The engine boundary is backend-neutral. Core code talks to an engine
  interface, never directly to WebKit/GTK types. `FakeEngine` tests stay
  green without a display or WebKit.

### Performance contract

Performance is a gating feature, not a later optimization.

- The GTK/WebKit UI thread must never block on disk, SQLite, network,
  history queries, downloads, config loading, or Lua. Use Blood workers/tasks
  and message the UI thread with results.
- Never ship workarounds that disable WebKit hardware rendering/compositing
  (`WEBKIT_DISABLE_COMPOSITING_MODE`, `WEBKIT_DISABLE_DMABUF_RENDERER`) as
  defaults. Diagnose driver issues instead.
- Startup path: build the Adwaita shell, render initial chrome, and call
  `blouse_present_window()` before constructing the first `WebKitWebView`
  (WebKit lazily spawns its processes on first view). Do not move WebKit view
  creation back ahead of window presentation.
- Keep the Adwaita icon-theme pin in `build_window()` unless replacing it with
  embedded icons. Large third-party icon themes without `icon-theme.cache`
  caused multi-second icon enumeration on first paint. Use only standard
  Adwaita symbolic icons in chrome.
- `BLOUSE_STARTUP_TRACE=1` emits `[startup …]` (Blood) and `[c …]` (shim)
  stage timings; use it before optimizing startup. Budget: window visible
  within ~0.7s and first page title within ~1.5s on a warm local cache.
- Scrolling and hint overlays run inside the page via an injected helper.
  Blood sends intent; it does not do one IPC round-trip per frame. Hints are
  computed once per activation in a single overlay and removed on exit.
- Completion is debounced, cancellation-safe, and computed off-thread; large
  histories must not delay keystrokes.
- Each Lua plugin runs on its own worker thread with bounded VM limits and
  message-passing APIs. A slow or crashing plugin cannot stall keys or paint.
- Keep chrome cheap: a small number of flat GTK widgets, one bottom panel,
  no per-keystroke CSS restyling or deep widget trees.
- Do not claim a performance win without benchmark numbers. The benchmark
  gate compares Blouse against Epiphany/WebKitGTK on the corpus in
  `bench/pages/`; shell-added latency must stay inside the budgets in
  `bench/README.md`. Fix shell regressions before adding features.

### UI contract

Blouse follows the GNOME Human Interface Guidelines
(https://developer.gnome.org/hig/) and Adwaita conventions, styled with
Base16. The following are hard requirements for chrome surfaces, internal
pages, prompts, completion lists, hint labels, and dialogs:

- **Modern Adwaita chrome with vertical tabs.** Use native libadwaita/GTK4
  structure: `AdwApplicationWindow`, `AdwToolbarView` with an `AdwHeaderBar`,
  and `AdwOverlaySplitView` with a persistent, collapsible **vertical tab
  sidebar** on the start side. Do not use a horizontal tab strip. The sidebar
  is always available (collapses adaptively / via the header bar button);
  do not hide it merely because there is one tab. Rows show a favicon and
  title. The sidebar must be able to **shrink to an icons-only rail**
  (56px, labels and close buttons hidden, tooltips carry titles): cycle
  expanded → icons-only → hidden via `F9`, the header bar button,
  `:sidebar-toggle`, or set directly with
  `:sidebar-mode <expanded|compact|hidden>`. The expanded ↔ icons-only
  transition must be animated (rail width and title revealers together over
  ~220ms) — never a hard snap. Row height, padding and icon position must stay
  constant during the transition: do not hide/rebuild rows at the end or let
  titles ellipsize to "..." and then resize the tile vertically. Hidden ↔
  expanded can be immediate.
- **Rounded, per GNOME HIG.** Use Adwaita geometry: 6px radii for controls
  and hover/selected rows, 12px for contained panels/popovers, the standard
  6/12/18/24px spacing scale where grouping needs it. Do not over-round or
  nest containers decoratively.
- **Flat fills, no custom decoration.** No gradients, custom drop shadows,
  blur, translucency, or decorative borders. Window/overlay elevation comes
  from standard GTK/libadwaita styling only. Selection and emphasis use
  solid Base16 fills, text color, or standard Adwaita states.
- **Text-first content, symbolic system icons only where standard.** Page
  content dominates. Chrome actions use standard symbolic icons from the
  icon theme (sidebar toggle, new tab, close tab, window controls, menu)
  with accessible tooltips; no custom illustrations, emoji, or marketing
  graphics. Mode labels in the command/status panel remain plain text such
  as `[N]`, `[I]`, `[CMD]`.
- **Typography per HIG, kept minimal.** Native chrome (header bar, vertical
  tabs, menus) uses the system UI font and standard GTK style classes
  (`body`, `caption`, `heading`) — no hard-coded sizes or weights for those.
  The page-overlay/command family — bottom status/command/completion panel
  and hint labels — uses one monospace family and one size. Avoid extra font
  sizes, italics, and all-caps.
- **Minimal, purposeful layout.** Top: compact header bar (sidebar toggle,
  page title, new-tab/menu actions, window controls). Start: vertical tabs.
  Center: page, edge to edge. Bottom: one bottom panel for status, command
  input, completion, find, downloads, and confirmations. No permanent URL
  toolbar. Use spacing intentionally (HIG scale); no filler spacers and no
  wrapper containers without a layout or accessibility purpose.
- **Accessible by construction.** Maintain visible focus states, keyboard
  operation, labels/tooltips for icon buttons, sufficient contrast, and
  non-color-only active/selected indicators (e.g. list selection state, not
  just a different hue). Respect HIG keyboard conventions where they do not
  conflict with modal bindings.
- **Internal/error pages** are flat Base16 surfaces with plain text and at
  most the standard title/body style classes; no cards or illustration
  collages. Third-party pages are never restyled by default.

### Adwaita integration

Blouse is a first-class GTK4/libadwaita application:

- Use `AdwApplication` and `AdwApplicationWindow` (C shim) with a stable
  reverse-DNS app id (`dev.blouse.Blouse`), `GtkApplication` lifecycle,
  `AdwToolbarView` + `AdwHeaderBar`, and `AdwOverlaySplitView` for vertical
  tabs. Use native Adwaita widgets for chrome wherever practical.
- Follow system dark/light preference from `AdwStyleManager` until the user
  selects an explicit Base16 scheme or forced variant. Never hard-code
  `gtk-application-prefer-dark-theme`.
- Use XDG desktop portals for file choosers and other desktop services.
  Ship `.desktop`, AppStream metainfo, and icons installed through Nix.
- Respect GNOME accessibility (focus, labels, list selection, screen-reader
  text) and IME through native GTK/WebKit input paths.
- In-window chrome is themed by Base16 through libadwaita CSS variables and
  targeted CSS (colors, radii, spacing), not by replacing widgets with
  bespoke non-accessible controls. Rebuild only when structure changes, never
  per keystroke.

### GNOME HIG references

Use these when making UI decisions:

- UI styling: https://developer.gnome.org/hig/guidelines/ui-styling.html
- Typography: https://developer.gnome.org/hig/guidelines/typography.html
- Tabs: https://developer.gnome.org/hig/patterns/nav/tabs.html
- Sidebars: https://developer.gnome.org/hig/patterns/nav/sidebars.html
- Browsing: https://developer.gnome.org/hig/patterns/nav/browsing.html
- Keyboard: https://developer.gnome.org/hig/guidelines/keyboard.html
- Accessibility: https://developer.gnome.org/hig/guidelines/accessibility.html
- Libadwaita style classes / CSS variables: https://gnome.pages.gitlab.gnome.org/libadwaita/doc/1-latest/style-classes.html

Follow the HIG's standard tab shortcuts too: Ctrl+T new tab, Ctrl+W close
tab, Ctrl+PageUp/Down or Ctrl+Tab switch tabs, Ctrl+Home/End first/last,
Alt+1–9 select tab (keep modal single-key bindings as well).

### Base16 themes

- Support both common Base16 YAML dialects: legacy builder (`scheme`,
  `author`, top-level `base00`..`base0F`) and Tinted Theming
  (`system: base16`, `name`, `variant`, nested `palette`). Hex `#` is
  optional; validate every slot; preserve metadata.
- Every chrome, hint, find, completion, internal-page, and dialog color comes
  from the 16 palette slots through role mappings. No hardcoded UI colors.
- Runtime switching (`:colorscheme name|path`), reload, and a plugin event are
  required. All UI redraws without restart.
- Base16 applies to Blouse UI and internal pages only. Recoloring third-party
  sites is a Lua plugin, never default browser behavior.
- **Default theme is Adwaita system** (`system`): follow libadwaita's
  light/dark style and system accent color, with no Base16 palette override.
  Bundled Base16 schemes (`arroz-con-dulce` light and
  `gruvbox-material-dark-medium` dark, plus packaged themes) are opt-in and
  take precedence when explicitly selected.
- "System" mode follows libadwaita's dark/light preference and accent color;
  an explicit scheme wins over the system preference. Selecting `system`
  again clears the override at runtime without restart.

### Lua extensions

- Use Blood's pure-Blood `lua` package (Lua 5.1 subset, no `io`/`os`/
  `debug`/`package`/coroutines). Do not link a C Lua.
- One VM per plugin on a dedicated worker thread; no shared mutable Lua state.
  UI↔worker communication goes through the shim's thread-safe worker queues as
  line-oriented text messages; workers never touch GTK or App state directly.
  Step/depth/table/memory limits are mandatory (currently 2M steps, 128 depth,
  40k tables, 16 MiB). A slow or crashing plugin must not block keys or paint.
- Plugin packages declare a manifest (`plugin.toml`: `name`, `version`, `api`,
  `entry`, optional `description`) and run `entry` after a built-in Lua
  prelude. Current API:
  `blouse.command(name, handler_name, description)`,
  `blouse.keymap("normal", seq, command_line)`,
  `blouse.on("load-finished", handler_name)`,
  `blouse.status(text, style)`, `blouse.open(url)`, `blouse.tab_open(url)`,
  `blouse.error(text)`. Handlers are **global function names** (strings);
  command handlers receive `(args, count)`, event handlers receive the URL.
  Reserved next slots (not yet implemented): prompts, completion providers,
  per-plugin storage, read-only theme colors, page DOM/CSS access. Privileged
  operations must be capability-gated when added.
- Plugins are Nix packages built with `mkPlugin` and wired into the wrapper
  with `withPackages`/`withPlugins`; runtime discovery from
  `BLOUSE_PLUGIN_PATH` is how wrapped builds find them. User-level imperative
  plugin installation is not a supported workflow.
- `share/blouse/page-helper.js` runs in the isolated `"blouse"` script world
  and exposes `window.__blouse` (scroll, hints, editable focus detection). It
  must stay dependency-free and report via
  `window.webkit.messageHandlers.blouse.postMessage` text messages.

## Repository layout

```
flake.nix                 flake outputs, packages, dev shell, checks, modules
nix/blood.nix             pinned Blood compiler release
nix/blouse.nix            Blouse derivation (Blood build + C shim)
nix/wrappers.nix          mkPlugin, mkTheme, withPackages, wrapper paths
nix/module.nix            NixOS / home-manager module
native/blouse_gtk.c       thin GTK4/libadwaita/WebKitGTK C shim (C ABI)
native/blouse_gtk.h       C ABI shared with Blood
src/                      Blood package (single namespace `blouse`, src "src")
  shim.blood              C ABI, event/mode/row constants, Workers service
  app.blood               App/Tab state, tabs, URL open, themes, hints, history helpers
  keys.blood              key token normalization, default keymap (+ plugin bindings)
  commands.blood          ex-command parsing and execution
  prompt.blood            prompt editing, completion, submission
  ui.blood                Adwaita chrome/tabs/bottom panel render state
  theme.blood             Base16 YAML parsing, lookup, loading
  url.blood               URL normalization, search fallback, encoding
  plugins.blood           plugin discovery, Lua VM workers, wire protocol, effects
  main.blood              entry point, argument/env loading, event loop, worker scope
  *_tests.blood           pure tests (run with --engine vm in Nix builds)
share/blouse/page-helper.js  isolated-world scroll/hints/editable helper
native/blouse_gtk.[ch]    GTK4/libadwaita/WebKitGTK shim; worker message queues
nix/blood-cc.sh           BLOOD_CC wrapper injecting pkg-config flags
vendor/lua/               pinned pkg/lua from Blood v0.0.30 (MIT)
themes/                   bundled Base16 YAML schemes
plugins/hello/            in-tree example Lua plugin
bench/                    benchmark pages, harness, budgets, results notes
assets/                   desktop file, metainfo, icon
```

There is no separate GTK widget tree for chrome beyond the Adwaita shell:
header bar + `AdwOverlaySplitView` (sidebar tab list / GtkStack of
WebKitWebViews) + one bottom `GtkDrawingArea` rendered with Cairo/Pango. Any
future FakeEngine/headless tests should keep engine policy in Blood.

## Build and test

All commands are run from the repo root through Nix:

```sh
nix develop                              # pinned Blood, GTK4, libadwaita, WebKitGTK, clang
nix build .#blouse                      # runnable wrapped browser (system theme)
nix build .#example                     # wrapper with hello plugin + themes (arroz default)
nix build .#blood                       # pinned Blood toolchain
nix flake check                         # packages, wrappers, plugin/theme examples
blood check                             # inside nix develop, package root
blood test --engine vm src              # pure tests (VM engine; no display/libs needed)
blood lint
blood build blouse.main --dev -o /tmp/blouse
```

The Nix build compiles the C shim through `BLOOD_CC` (see
`nix/blood-cc.sh`), runs `blood check`, runs the pure tests with
`--engine vm` (native cohort binaries need the GTK runtime libraries, which is
why the Nix build uses the VM lane), builds `blouse.main --release`, installs
assets, and fixes RPATH with `autoPatchelfHook`. Native `blood test` works in
`nix develop` because the shell exports the library paths.

Use the local flake package for experiments. Never add a tool to the host
system to make a test pass; add it to `flake.nix`/`nix/` and re-enter the
shell. When fetching flakes and the configured substituters time out, pass
`--option substituters https://cache.nixos.org`.

## Blood conventions

- Version pinned: Blood 0.0.30 (pre-alpha; no back compatibility). Read
  `blood guide` / `blood map` rather than guessing APIs; pin behavior in tests.
- Follow Blood naming and ownership style: `pub`/`priv` explicit, no `let mut`,
  bare parameters borrow, `move` for ownership, trailing closures, no
  semicolons, `//` comments only.
- Never slice a `str` with raw byte offsets unless they are known UTF-8
  boundaries. Titles, plugin effects and status text can contain em dashes,
  Cyrillic, emoji, etc.; walk with `std.text.decode_char` / `.chars()` and
  append with `std.text.push_char`. A byte-wise `s[i..i+1]` slice traps with
  `utf8_boundary` (this crashed on `page.ghc.su`'s em-dash title).
- Pure core tests run without a display. C shim tests and WebKit smoke tests
  are separate Nix checks (headless/offscreen where possible).
- Never commit generated build output, benchmark scores from ad-hoc machines,
  or vendored C libraries that Nix can provide.

## Definition of done

- `nix flake check` passes (or the failing check is documented in the final
  report with output).
- Core tests cover new modes/commands/state transitions.
- New UI matches the UI contract and has a Base16 mapping test; no literal
  colors outside the theme module and bundled schemes.
- New plugins/themes work through the Nix wrapper sample, not just local files.
- Performance-sensitive work includes benchmark evidence or is covered by an
  existing budget test.
- README/AGENTS updated when commands, APIs, or plugin contracts change.
