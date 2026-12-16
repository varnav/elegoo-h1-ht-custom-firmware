# Retro terminal theme (experiment)

**Status.** Parked experiment on branch `retro-theme-experiment`. It replaces the default look instead of adding a selectable theme.

## What it changes

- **Colours.** Green phosphor on near-black. Stop stays red.
- **Shapes.** Square corners. Panels that were rounded get a 1 px outline in `muted` at 60% opacity.
- **Font.** GNU Unifont from Ubuntu's `fonts-unifont` package, converted with `lv_font_conv` 1.5.2:

  ```sh
  lv_font_conv --font /usr/share/fonts/opentype/unifont/unifont.otf -r 0x20-0x7E -r 0xB0 \
    --size 16 --bpp 1 --format lvgl --no-compress --lv-include lvgl.h -o retro_16.c
  ```

  Size 32 is converted the same way. Version 1.5.2 has no fallback option, so `.fallback` was added to each font by hand: `retro_16` falls back to Montserrat 16 and `retro_32` to Montserrat 24 for LVGL symbols. Montserrat 14 and 16 text uses `retro_16`; Montserrat 24 text uses `retro_32`.

LVGL's own UNSCII 16 font was rejected: it is UNSCII 8 drawn at double size, so each character is 16 px wide and labels overflow.

## Palettes

| Name | Green | Amber |
| --- | --- | --- |
| `background` | `0x020a04` | `0x0a0600` |
| `rail` | `0x041208` | `0x130b00` |
| `card` | `0x07190c` | `0x1c1100` |
| `inactive` | `0x0d2a15` | `0x332000` |
| `pressed` | `0x1a4d27` | `0x5a3a00` |
| `accent` | `0x39ff6a` | `0xffb000` |
| `ink` | `0xa8ffbc` | `0xffd98a` |
| `muted` | `0x4cc46a` | `0xc48a2a` |
| `amber` | `0xffb347` | `0xff7a3c` |

The branch uses the green palette. Inline colours in `ui.cpp` were changed to match; the QR code's white quiet zone is unchanged.

## Measurements

- Fonts add 4,765 bytes of flash (`retro_16` 1,505, `retro_32` 3,260).
- `make preview` passes. Maximum LVGL heap use is 7,912 bytes, compared with 7,970 for the default look.

## Open items

- On the error log page, "Heater at error" overlaps the temperature, because the value is placed at a fixed position and monospaced text is wider.
- `retro_32` is larger than Montserrat 24 and is tight on the filament preset cards.
- To ship it as an option: keep both palettes in a table, add a theme setting to the Options page, store it in a spare option bit of the journal and rebuild the screens when it changes.
- Keep the style generic. Do not copy logos, names or screens from any film.
