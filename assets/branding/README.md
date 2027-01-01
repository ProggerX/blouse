# Blouse logo

Palette: **violent red `#F20D25`** on **black `#000000`**.

One small mark: an angular blood-red blouse garment (V-neck, short sleeves,
button placket, shoulder darts) with a diagonal blade slash on a black squircle.
It is a direct visual pun on the browser's name.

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
