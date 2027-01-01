# Performance gate

The shell must not make WebKitGTK feel slower than GNOME Web/Epiphany on the
same pages. This directory holds the benchmark corpus and the comparison
procedure. No results are recorded here yet; run it on the target machine
before claiming performance.

## Corpus

`bench/pages/` (regenerate with `sh bench/pages/generate.sh`):

- `baseline.html` — small control page for startup/chrome overhead.
- `long-article.html` — ~4,500 paragraphs plus 900 headings; repeated `j`, `k`,
  `Ctrl-d`, `Ctrl-u`, `gg`, `G`.
- `wide-table.html` — 6,000-row sticky-header table; repeated scrolling and
  find (`/`) queries.
- `infinite.html` — scroll-triggered DOM growth (adds 200 rows per load);
  scroll to ~20k rows.

## Reference setup

```sh
# Blouse, wrapped build
nix build .#blouse
./result/bin/blouse "file://$PWD/bench/pages/long-article.html"

# Native WebKitGTK reference (GNOME Web)
nix shell nixpkgs#epiphany -c epiphany "file://$PWD/bench/pages/long-article.html"
```

Use the same machine, display server, WebKitGTK version, GPU and compositor.
Close other heavy apps; run each browser alone. Test both the default Adwaita
system theme and one Base16 theme (`--theme arroz-con-dulce`) to confirm the
theme switch adds no scrolling cost.

## Procedure

For each page and browser:

1. Open cold, wait for load, record time-to-first-contentful-paint if
   available (WebKit inspector / compositor timing) and RSS after load
   (`ps -o rss= -p <ui-pid>` plus web process children).
2. Hold `j` (or scroll continuously) for 10 seconds through dense regions;
   note dropped/stuttering frames and whether input visibly lags.
3. Run `Ctrl-d`/`Ctrl-u` and `gg`/`G` 20 times each on the long article.
4. On the table, scroll top→bottom→top five times and run `/Row 5999`.
5. On the infinite feed, scroll until >10,000 rows exist; repeat `gg`/`G` and
   check UI responsiveness.
6. Repeat with a second tab open and background tab loaded.
7. For Blouse, also check `top -H -p <ui-pid>`: the UI thread should be mostly
   idle while scrolling (page-side rAF does the work); no long blocking in
   event handling.

Record per case: qualitative frame pacing (smooth / occasional hitches /
stutter), perceived key-to-motion latency, peak RSS, and any UI freezes >100 ms.
Attach the WebKitGTK version and GPU/driver.

## Budgets (shell-added cost)

- **Scrolling:** Blouse must stay within the same perceived smoothness class as
  Epiphany on the same page; no shell-induced dropped frames during continuous
  `j`/`k` on `long-article.html` or `wide-table.html`.
- **Chrome events:** non-scroll chrome updates (mode change, completion row
  change, tab title) target < 16.7 ms on the UI thread, including Pango draw;
  no layout of the WebKit view.
- **Scrolling keys:** normal-mode `j`/`k` handling does no panel rebuild, no
  toolbar/tab rebuild, and no synchronous disk/DB/Lua work on the UI thread.
- **Completion:** 200 recent URLs, typing must feel immediate; recompute is
  synchronous today but allocation-light and capped at 20 rows. If history
  grows beyond 1,000 entries it must move to a worker/cache before shipping.
- **Plugins:** command handlers run on worker threads with step/memory limits;
  UI key handling never waits for a plugin. A plugin taking the full step
  budget may delay its own effects but must not stall scrolling or typing.
- **Startup:** no synchronous plugin execution on the UI thread; reading theme
  and plugin files at startup is small and bounded (≤ 16 plugins, ≤ 200
  history URLs). No network access on startup.
- **Memory:** Blouse UI process target < 100 MB RSS excluding WebKit web/network
  processes, measured on `baseline.html`.

## Current gaps in the harness

- Frame pacing is currently assessed manually/with compositor tooling; there
  is no automated frame-time capture or CI perf gate yet.
- HTTPS was unreachable in the bring-up environment (direct TLS timed out), so
  only local-file and HTTP smoke tests were verified; re-run with real sites.
- The infinite feed and table pages are synthetic; add any real page that
  reproduces the qutebrowser lag you see before changing the engine strategy.
