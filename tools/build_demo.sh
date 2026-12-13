#!/bin/bash
# Builds tools/imgui_demo (and tools/imterm_layer_send) by hand, against the Dear ImGui in third_party (or IMGUI_DIR).
set -e -o pipefail
HERE=$(cd "$(dirname "$0")" && pwd)
IM=${IMGUI_DIR:-$HERE/../third_party/imgui}
OUT=${1:-$HERE}
echo "building imgui_demo (ImGui and the demo: about a minute, and quiet until it is done) ..."
g++ -std=c++20 -O2 -Wall -Wextra -I"$IM" -I"$IM/backends" -I"$HERE/../imterm_remote" "$HERE/imgui_demo.cpp" "$HERE/../imterm_remote/imgui_impl_imterm.cpp" \
    "$IM"/imgui.cpp "$IM"/imgui_draw.cpp "$IM"/imgui_tables.cpp "$IM"/imgui_widgets.cpp "$IM"/imgui_demo.cpp \
    "$IM"/backends/imgui_impl_glfw.cpp "$IM"/backends/imgui_impl_opengl3.cpp -o "$OUT/imgui_demo" -lglfw -lGL
echo "building imterm_layer_send ..."
g++ -std=c++17 -O1 -Wall -Wextra -I"$HERE/../imterm_remote" "$HERE/imterm_layer_send.cpp" -o "$OUT/imterm_layer_send"
echo "built $OUT/imgui_demo and $OUT/imterm_layer_send"
