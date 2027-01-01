# Blouse logo

Palette: **violent red `#F20D25`** on **black `#000000`**.

One small mark: a neat, feminine A-line blouse/dress (V-neck, cap sleeves,
cinched waist, buttons, pleated skirt) on a bolted black plate. Four slotted
red bolt heads sit in the corners — an ULTRAKILL-style industrial touch. It is
a direct visual pun on the browser's name.

- `blouse-logo.svg` — vector source.
- `blouse-logo.png` — 1024px render.
- `assets/dev.blouse.Blouse.svg` — installed app icon (same artwork).

PNG render:

```sh
nix shell nixpkgs#librsvg -c \
  rsvg-convert -w 1024 -h 1024 assets/branding/blouse-logo.svg -o assets/branding/blouse-logo.png
```

The image-generation service failed during creation (`Invalid credential`), so
the logo was drawn directly as vector artwork instead.
