#!/bin/bash
# Headless check of the terminal and its widget (no window, no GLFW/OpenGL needed).
set -e -o pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
IM=${IMGUI_DIR:-$HERE/../third_party/imgui}
# A built vtweather checkout next to this one (or VTWEATHER_DIR) adds a check that runs its map.
if [ -z "$VTWEATHER_DIR" ] && [ -x "$HERE/../../vtweather/build/vtweather" ]; then export VTWEATHER_DIR=$(cd "$HERE/../../vtweather" && pwd); fi
OUT=${TMPDIR:-/tmp}/imterm_test; mkdir -p "$OUT"
g++ -std=c++20 -O1 -g -Wall -Wextra -Werror -Wno-volatile -DIMTERM_BUILD_DIR="\"$HERE/../build\"" -I"$IM" -I"$HERE/../imterm_remote" "$HERE/headless_test.cpp" "$HERE/../source/terminal.cpp" "$HERE/../source/widgets_terminal.cpp" "$HERE/../source/radial_menu.cpp" "$HERE/../source/radial_config.cpp" "$HERE/../source/radial_editor.cpp" "$HERE/../source/imgui_layer.cpp" "$HERE"/../engine/src/vtparser.cpp "$HERE"/../engine/src/emulator.cpp "$HERE"/../engine/src/width.cpp \
    "$HERE/../source/screen4.cpp" "$HERE/../source/screen4_helper.cpp" "$IM"/imgui.cpp "$IM"/imgui_draw.cpp "$IM"/imgui_tables.cpp "$IM"/imgui_widgets.cpp -o "$OUT/headless_test" -lutil -lpthread
# The wire format's own pieces (base64, LZ4), under the sanitizers.
g++ -std=c++17 -O1 -g -Wall -Wextra -Werror -fsanitize=address,undefined -fno-sanitize-recover=undefined -I"$HERE/../imterm_remote" "$HERE/wire_tests.cpp" -o "$OUT/wire_tests"
"$OUT/wire_tests"
# The ImGui app the layer tests run in the console: the library and a small program, built against the same ImGui.
g++ -std=c++20 -O1 -Wall -Wextra -Werror -I"$IM" -I"$HERE/../imterm_remote" "$HERE/layer_probe.cpp" "$HERE/../imterm_remote/imgui_impl_imterm.cpp" \
    "$IM"/imgui.cpp "$IM"/imgui_draw.cpp "$IM"/imgui_tables.cpp "$IM"/imgui_widgets.cpp -o "$OUT/layer_probe"
# The starting point for new apps must keep compiling.
g++ -std=c++17 -Wall -Wextra -Werror -I"$IM" -I"$IM/backends" -I"$HERE/../imterm_remote" -fsyntax-only "$HERE/../imterm_remote/template/main.cpp"
export RELAY="$HERE/relay.py"
export LAYER_PROBE="$OUT/layer_probe"
timeout 600 "$OUT/headless_test" 2>&1 | grep -v "^\[DEBUG\]"
