#!/usr/bin/env bash
# Regenerates the LVGL fonts in src/ui/fonts from the TTFs in assets/fonts.
# Requires: npm i -g lv_font_conv
#
#   text_*  : Barlow Semi Condensed Medium, printable ASCII + degree sign + LVGL symbols
#   num_*   : Barlow Semi Condensed SemiBold, digits and punctuation only (big readouts)
#
# The UI picks the closest size at run time from the screen resolution (see ui/theme.cpp),
# so add or remove sizes here and in theme.cpp together.
set -euo pipefail
cd "$(dirname "$0")/.."

OUT=src/ui/fonts
FONTS=assets/fonts
mkdir -p "$OUT"

# Same symbol set as LVGL's built-in Montserrat fonts (LV_SYMBOL_*)
SYMS="61441,61448,61451,61452,61453,61457,61459,61461,61465,61468,61473,61478,61479,61480,61502,61507,61512,61515,61516,61517,61521,61522,61523,61524,61543,61544,61550,61552,61553,61556,61559,61560,61561,61563,61587,61589,61636,61637,61639,61641,61664,61671,61674,61683,61724,61732,61787,61931,62016,62017,62018,62019,62020,62087,62099,62212,62189,62810,63426,63650"

TEXT_SIZES="11 13 15 17 20 24 28 32"
NUM_SIZES="28 36 44 52 64 80 100 124 144"

for s in $TEXT_SIZES; do
  echo "text $s"
  lv_font_conv --no-compress --no-prefilter --bpp 4 --size "$s" \
    --font "$FONTS/BarlowSemiCondensed-Medium.ttf" -r 0x20-0x7E,0xB0 \
    --font "$FONTS/FontAwesome5-Solid+Brands+Regular.woff" -r "$SYMS" \
    --format lvgl --lv-include lvgl.h --lv-font-name "font_text_$s" \
    -o "$OUT/font_text_$s.c" --force-fast-kern-format
done

for s in $NUM_SIZES; do
  echo "num $s"
  lv_font_conv --no-compress --no-prefilter --bpp 4 --size "$s" \
    --font "$FONTS/BarlowSemiCondensed-SemiBold.ttf" -r 0x20,0x25,0x2B-0x3A \
    --format lvgl --lv-include lvgl.h --lv-font-name "font_num_$s" \
    -o "$OUT/font_num_$s.c"
done
echo done
