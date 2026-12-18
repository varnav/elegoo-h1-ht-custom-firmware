#!/bin/sh
# Regenerates h1_font_14/16/24 from LVGL v8.3.11's own Montserrat and FontAwesome sources
# (lvgl/scripts/built_in_font). Needs lv_font_conv; run from firmware/fonts.
#
# Compared with LVGL's built-in Montserrat fonts these add Cyrillic, keep only the
# symbols the firmware and keyboard use, and are RLE-compressed (LV_USE_FONT_COMPRESSED).
set -e
SRC=${LVGL_DIR:-../../lvgl}/scripts/built_in_font
TEXT=0x20-0x7E,0xB0,0x2022,0x401,0x410-0x44F,0x451
# HOME LEFT LIST OK PAUSE PLAY RIGHT SETTINGS STOP TINT, then the keyboard's
# BACKSPACE NEW_LINE KEYBOARD CLOSE.
SYMBOLS=61461,61523,61451,61452,61516,61515,61524,61459,61517,61507,62810,63650,61724,61453
# The home screen's tiny status icons, FIRE (heater) and WIND (fan), only at 14 px.
STATUS=61549,63278
for size in 14 16 24; do
    symbols=$SYMBOLS
    [ "$size" = 14 ] && symbols=$SYMBOLS,$STATUS
    lv_font_conv --bpp 4 --size "$size" --font "$SRC/Montserrat-Medium.ttf" -r "$TEXT" \
        --font "$SRC/FontAwesome5-Solid+Brands+Regular.woff" -r "$symbols" \
        --format lvgl --lv-include lvgl.h --force-fast-kern-format -o "h1_font_$size.c"
done
