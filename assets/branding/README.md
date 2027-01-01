# Blouse branding

Palette: **violent red `#F20D25`** on **black `#000000`**. Nothing else.

| File | Use |
|---|---|
| `blouse-icon.svg` / `.png` | Primary app icon: angular blood-red B with a blade slash on a black squircle. `assets/dev.blouse.Blouse.svg` is the installed copy used by the desktop entry. |
| `blouse-wordmark.svg` / `.png` | Horizontal wordmark: custom angular `BLOUSE` lettering, tagline, red blade underline. |
| `blouse-banner.svg` / `.png` | Wide brand banner: mark + wordmark + stack list + pre-alpha slop line. |

All sources are hand-built SVG (no gradients, no raster sources); PNGs are
`rsvg-convert` renders:

```sh
nix shell nixpkgs#librsvg -c bash -c '
  rsvg-convert -w 1024 -h 1024 blouse-icon.svg -o blouse-icon.png
  rsvg-convert -w 1600 -h 520 blouse-wordmark.svg -o blouse-wordmark.png
  rsvg-convert -w 1600 -h 900 blouse-banner.svg -o blouse-banner.png
'
```

The image-generation service failed during creation (`Invalid credential`), so
the marks were drawn directly as vector artwork instead.
