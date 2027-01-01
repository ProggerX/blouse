/* Blouse page-side helper. Runs in the isolated "blouse" script world at
 * document start. Blood controls it through window.__blouse; it reports key
 * events back with postMessage. Keep this file dependency-free ES2017-compatible. */
(function () {
  "use strict";

  var HINT_CHARS = "asdfghjklqwertyuiopzxcvbnm";
  var cfg = {
    hints: [
      { bg: "#3584e4", fg: "#ffffff" },
      { bg: "#e01b24", fg: "#ffffff" },
      { bg: "#e5a50a", fg: "#000000" },
      { bg: "#26a269", fg: "#ffffff" }
    ],
    fontFamily: "monospace",
    fontSize: "15px"
  };

  function post(msg) {
    try {
      if (window.webkit && window.webkit.messageHandlers && window.webkit.messageHandlers.blouse) {
        window.webkit.messageHandlers.blouse.postMessage(msg);
      }
    } catch (e) {
      /* Page navigated or handler is unavailable. */
    }
  }

  /* ---- colors ---- */
  function setColors(next) {
    if (!next || typeof next !== "object") return;
    if (Array.isArray(next.hints) && next.hints.length > 0) {
      var list = [];
      for (var i = 0; i < next.hints.length; i++) {
        var h = next.hints[i];
        if (h && /^#[0-9a-fA-F]{6}$/.test(h.bg) && /^#[0-9a-fA-F]{6}$/.test(h.fg)) {
          list.push({ bg: h.bg, fg: h.fg });
        }
      }
      if (list.length > 0) cfg.hints = list;
    }
    if (typeof next.fontFamily === "string" && /^[A-Za-z0-9 _.,-]+$/.test(next.fontFamily)) {
      cfg.fontFamily = next.fontFamily;
    }
    if (typeof next.fontSize === "string" && /^[0-9]+px$/.test(next.fontSize)) {
      cfg.fontSize = next.fontSize;
    }
  }

  /* ---- scrolling (rAF target chasing inside the web process) ---- */
  var targetY = null;
  var targetX = null;
  var rafId = 0;

  function maxScrollY() {
    return Math.max(0, document.documentElement.scrollHeight - window.innerHeight);
  }
  function maxScrollX() {
    return Math.max(0, document.documentElement.scrollWidth - window.innerWidth);
  }
  function clamp(v, lo, hi) {
    return v < lo ? lo : (v > hi ? hi : v);
  }
  function stepPx() {
    return Math.max(48, Math.round(window.innerHeight * 0.07));
  }
  function ensureTarget() {
    if (targetY === null) {
      targetY = window.scrollY;
      targetX = window.scrollX;
    }
  }
  function kick() {
    if (!rafId) rafId = requestAnimationFrame(tickScroll);
  }
  function tickScroll() {
    rafId = 0;
    if (targetY === null) return;
    var maxY = maxScrollY();
    var maxX = maxScrollX();
    var ty = clamp(targetY, 0, maxY);
    var tx = clamp(targetX === null ? window.scrollX : targetX, 0, maxX);
    var curY = window.scrollY;
    var curX = window.scrollX;
    var dy = ty - curY;
    var dx = tx - curX;
    if (Math.abs(dy) < 0.6 && Math.abs(dx) < 0.6) {
      window.scrollTo(tx, ty);
      targetY = null;
      targetX = null;
      return;
    }
    var nextY = curY + dy * 0.32;
    var nextX = curX + dx * 0.32;
    if (Math.abs(ty - nextY) < 0.55) nextY = ty;
    if (Math.abs(tx - nextX) < 0.55) nextX = tx;
    window.scrollTo(nextX, nextY);
    rafId = requestAnimationFrame(tickScroll);
  }
  function scrollSteps(steps) {
    ensureTarget();
    targetY = clamp(targetY + steps * stepPx(), 0, maxScrollY());
    kick();
  }
  function scrollHalf(direction) {
    ensureTarget();
    targetY = clamp(targetY + direction * window.innerHeight * 0.45, 0, maxScrollY());
    kick();
  }
  function scrollPage(direction) {
    ensureTarget();
    targetY = clamp(targetY + direction * window.innerHeight * 0.86, 0, maxScrollY());
    kick();
  }
  function scrollEdge(which) {
    ensureTarget();
    targetY = which === "bottom" ? maxScrollY() : 0;
    kick();
  }
  function scrollHorizontal(direction) {
    ensureTarget();
    targetX = clamp(targetX + direction * stepPx(), 0, maxScrollX());
    kick();
  }
  function scrollCancel() {
    if (rafId) {
      cancelAnimationFrame(rafId);
      rafId = 0;
    }
    targetY = null;
    targetX = null;
  }
  window.addEventListener("wheel", function () { scrollCancel(); }, { passive: true, capture: true });

  /* ---- hints ---- */
  var hintState = null;
  var HINT_SELECTOR = [
    "a[href]", "area[href]", "button", "input:not([type=hidden])", "select",
    "textarea", "summary", "[onclick]", '[role="link"]', '[role="button"]',
    '[tabindex]:not([tabindex="-1"])'
  ].join(",");

  function isHintVisible(el) {
    var r = el.getBoundingClientRect();
    if (r.width < 2 || r.height < 2) return false;
    if (r.bottom < 0 || r.top > window.innerHeight || r.right < 0 || r.left > window.innerWidth) return false;
    var s = window.getComputedStyle(el);
    if (!s || s.visibility === "hidden" || s.display === "none") return false;
    if (parseFloat(s.opacity || "1") === 0) return false;
    return true;
  }

  function hintLabelFor(index, len) {
    var n = HINT_CHARS.length;
    var out = "";
    var v = index;
    for (var i = 0; i < len; i++) {
      out = HINT_CHARS.charAt(v % n) + out;
      v = Math.floor(v / n);
    }
    return out;
  }

  function hintCandidates() {
    var all = document.querySelectorAll(HINT_SELECTOR);
    var result = [];
    for (var i = 0; i < all.length; i++) {
      var el = all[i];
      if (el.disabled) continue;
      if (el.tagName === "INPUT" && (el.type === "hidden" || el.type === "button" || el.type === "submit" || el.type === "reset")) continue;
      if (!isHintVisible(el)) continue;
      result.push(el);
      if (result.length >= 26 * 26 * 26) break;
    }
    return result;
  }

  function positionHintNodes() {
    if (!hintState) return;
    hintState.raf = 0;
    for (var i = 0; i < hintState.targets.length; i++) {
      var t = hintState.targets[i];
      if (!t.visible) continue;
      var r = t.el.getBoundingClientRect();
      var x = clamp(r.left, 0, Math.max(0, window.innerWidth - 28));
      var y = clamp(r.top, 0, Math.max(0, window.innerHeight - 20));
      t.node.style.left = x + "px";
      t.node.style.top = y + "px";
    }
  }
  function scheduleHintPosition() {
    if (!hintState || hintState.raf) return;
    hintState.raf = requestAnimationFrame(positionHintNodes);
  }

  function cleanupHints() {
    if (!hintState) return;
    if (hintState.raf) cancelAnimationFrame(hintState.raf);
    document.removeEventListener("keydown", onHintKeydown, true);
    window.removeEventListener("scroll", scheduleHintPosition, true);
    window.removeEventListener("resize", scheduleHintPosition, true);
    if (hintState.host && hintState.host.parentNode) hintState.host.parentNode.removeChild(hintState.host);
    hintState = null;
  }

  function refreshHintVisibility() {
    if (!hintState) return;
    var prefix = hintState.typed;
    for (var i = 0; i < hintState.targets.length; i++) {
      var t = hintState.targets[i];
      var match = t.label.indexOf(prefix) === 0;
      t.visible = match;
      t.node.style.display = match ? "" : "none";
    }
  }

  function pickHint(t) {
    var el = t.el;
    var newTab = hintState.newTab;
    cleanupHints();
    var href = null;
    if (el.tagName === "A" || el.tagName === "AREA") {
      href = el.href || null;
    } else {
      var a = el.closest ? el.closest("a[href]") : null;
      if (a) href = a.href || null;
    }
    if (href) {
      post("hint-pick\n" + (newTab ? "1" : "0") + "\n" + href);
    } else {
      try { el.click(); } catch (e) {}
      post("hint-done");
    }
  }

  function cancelHints(notify) {
    cleanupHints();
    if (notify) post("hint-cancel");
  }

  function onHintKeydown(e) {
    if (!hintState) return;
    if (e.key === "Escape") {
      e.preventDefault();
      e.stopPropagation();
      cancelHints(true);
      return;
    }
    if (e.key === "Backspace") {
      e.preventDefault();
      e.stopPropagation();
      if (hintState.typed.length > 0) {
        hintState.typed = hintState.typed.slice(0, -1);
        refreshHintVisibility();
      }
      return;
    }
    if (!e.key || e.key.length !== 1 || e.ctrlKey || e.altKey || e.metaKey) return;
    var ch = e.key.toLowerCase();
    if (HINT_CHARS.indexOf(ch) < 0) {
      e.preventDefault();
      e.stopPropagation();
      return;
    }
    e.preventDefault();
    e.stopPropagation();
    hintState.typed += ch;
    var remaining = [];
    for (var i = 0; i < hintState.targets.length; i++) {
      var t = hintState.targets[i];
      if (t.label.indexOf(hintState.typed) === 0) remaining.push(t);
    }
    if (remaining.length === 0) {
      cancelHints(true);
      return;
    }
    refreshHintVisibility();
    if (hintState.typed.length >= hintState.labelLen) {
      var chosen = remaining[0];
      for (var j = 0; j < remaining.length; j++) {
        if (remaining[j].label === hintState.typed) { chosen = remaining[j]; break; }
      }
      pickHint(chosen);
    }
  }

  function hintsStart(newTab) {
    cleanupHints();
    scrollCancel();
    var els = hintCandidates();
    if (els.length === 0) {
      post("hint-none");
      return;
    }
    var n = HINT_CHARS.length;
    var len = 1;
    var cap = n;
    while (cap < els.length) { len++; cap *= n; }
    if (els.length > cap) els = els.slice(0, cap);

    var host = document.createElement("div");
    host.id = "__blouse_hints";
    host.style.cssText = "all: initial; position: fixed; left: 0; top: 0; width: 0; height: 0; z-index: 2147483647; pointer-events: none;";
    var shadow = host.attachShadow ? host.attachShadow({ mode: "open" }) : host;
    var targets = [];
    for (var i = 0; i < els.length; i++) {
      var node = document.createElement("div");
      var palette = cfg.hints[i % cfg.hints.length];
      var label = hintLabelFor(i, len);
      node.textContent = label;
      node.style.position = "fixed";
      node.style.left = "0px";
      node.style.top = "0px";
      node.style.background = palette.bg;
      node.style.color = palette.fg;
      node.style.fontFamily = cfg.fontFamily;
      node.style.fontSize = cfg.fontSize;
      node.style.lineHeight = "1.35";
      node.style.padding = "0 4px";
      node.style.borderRadius = "4px";
      node.style.fontWeight = "600";
      node.style.whiteSpace = "pre";
      node.style.pointerEvents = "none";
      node.style.boxSizing = "border-box";
      shadow.appendChild(node);
      targets.push({ el: els[i], label: label, node: node, visible: true });
    }
    (document.documentElement || document.body).appendChild(host);
    hintState = {
      targets: targets,
      typed: "",
      labelLen: len,
      newTab: !!newTab,
      host: host,
      shadow: shadow,
      raf: 0
    };
    refreshHintVisibility();
    positionHintNodes();
    document.addEventListener("keydown", onHintKeydown, true);
    window.addEventListener("scroll", scheduleHintPosition, true);
    window.addEventListener("resize", scheduleHintPosition, true);
  }

  /* ---- editable-focus detection for auto insert mode ---- */
  function isEditable(el) {
    if (!el || el.nodeType !== 1) return false;
    var tag = el.tagName;
    if (tag === "TEXTAREA") return !el.disabled && !el.readOnly;
    if (tag === "SELECT") return !el.disabled;
    if (tag === "INPUT") {
      var type = (el.getAttribute("type") || "text").toLowerCase();
      if (["button", "submit", "reset", "checkbox", "radio", "file", "image", "range", "color", "hidden"].indexOf(type) >= 0) return false;
      return !el.disabled && !el.readOnly;
    }
    if (el.isContentEditable) return true;
    return el.getAttribute && el.getAttribute("role") === "textbox";
  }
  document.addEventListener("focusin", function (e) {
    if (hintState) return;
    if (isEditable(e.target)) post("editable-focus");
  }, true);
  document.addEventListener("focusout", function () {
    setTimeout(function () {
      if (!isEditable(document.activeElement)) post("editable-blur");
    }, 0);
  }, true);

  window.__blouse = {
    setColors: setColors,
    scrollSteps: scrollSteps,
    scrollHalf: scrollHalf,
    scrollPage: scrollPage,
    scrollEdge: scrollEdge,
    scrollHorizontal: scrollHorizontal,
    scrollCancel: scrollCancel,
    hintsStart: hintsStart,
    hintsCancel: function () { cancelHints(false); }
  };
})();
