# App icon source

The app icon (`psxrecomp.ico`, `psxrecomp.png`, `psxrecomp.svg`) is our own drawing. `tools/icon/draw_icon.py` draws it
from plain shapes (circles, lines, polygons and blurs). It reads no image, and no logo, cover art or other game artwork
is used in it.

- **Design:** a motorcycle and its rider seen from the front, leaning into a bend, with a pink glow on a dark rounded
  square. It shows no bike or rider of the game.
- **Sizes:** the `.ico` holds 16, 24, 32, 48, 64, 128 and 256 px. The 16 and 24 px images use a bolder bike with fewer
  parts, so it stays readable. `psxrecomp.png` (window icon and AppImage icon) is 512 px, because linuxdeploy rejects
  larger AppImage icons. `psxrecomp.svg` wraps a 256 px image, since the artwork is raster.

The repository holds no official logo, cover or box art. Road Rash belongs to its respective owners. This is an
unofficial, noncommercial fan port with no affiliation with them.

## Regenerating

Run from this repository's root, with Pillow installed:

```bash
python -I tools/icon/draw_icon.py --out assets --preview icon-preview.png
```

The output is the same on every run.
