#!/bin/bash
# Headless check of the terminal and its widget (no window, no GLFW/OpenGL needed).
set -e -o pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
IM=${IMGUI_DIR:-$HERE/../third_party/imgui}
# A built vtweather checkout next to this one (or VTWEATHER_DIR) adds a check that runs its map.
if [ -z "$VTWEATHER_DIR" ] && [ -x "$HERE/../../vtweather/build/vtweather" ]; then export VTWEATHER_DIR=$(cd "$HERE/../../vtweather" && pwd); fi
OUT=${TMPDIR:-/tmp}/imterm_test; mkdir -p "$OUT"
g++ -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-volatile -DIMTERM_BUILD_DIR="\"$HERE/../build\"" -I"$IM" "$HERE/headless_test.cpp" "$HERE/../source/terminal.cpp" "$HERE/../source/widgets_terminal.cpp" "$HERE/../source/radial_menu.cpp" "$HERE/../source/radial_config.cpp" "$HERE/../source/radial_editor.cpp" "$HERE"/../engine/src/vtparser.cpp "$HERE"/../engine/src/emulator.cpp "$HERE"/../engine/src/width.cpp \
    "$HERE/../source/screen4.cpp" "$HERE/../source/screen4_helper.cpp" "$IM"/imgui.cpp "$IM"/imgui_draw.cpp "$IM"/imgui_tables.cpp "$IM"/imgui_widgets.cpp -o "$OUT/headless_test" -lutil -lpthread
timeout 300 "$OUT/headless_test" 2>&1 | grep -v "^\[DEBUG\]"
