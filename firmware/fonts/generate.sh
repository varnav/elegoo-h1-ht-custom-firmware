#!/bin/sh
# Writes the small fonts that only need a few characters, so they cost little flash.
# status_numbers_20: Montserrat Medium 20 px with digits, space, minus, degree sign, C and F,
# for the chamber temperature and fan speed in Home's status row, matching the 22 px icons.
# Needs lv_font_conv. Run from firmware/fonts: LVGL_DIR=../../lvgl sh generate.sh
set -e
LVGL_DIR=${LVGL_DIR:-../../lvgl}
lv_font_conv --no-compress --no-prefilter --bpp 4 --size 20 \
    --font "$LVGL_DIR/scripts/built_in_font/Montserrat-Medium.ttf" \
    -r 0x20,0x2D,0x30-0x39,0x43,0x46,0xB0 \
    --format lvgl --force-fast-kern-format -o status_numbers_20.c  # Named after the file.
