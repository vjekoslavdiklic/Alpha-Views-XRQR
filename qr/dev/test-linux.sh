#!/bin/bash
# Whole-chain test without a headset: a simulated camera sees code 1, the app's code measures it, QRTracker receives it and the
# layer draws the cutout in the project's test harness. Needs cmake, g++, a JDK, python3 with numpy + opencv, and a Vulkan driver
# (Mesa lavapipe is fine). Usage: qr/dev/test-linux.sh [build folder]
set -euo pipefail
R=$(cd "$(dirname "$0")/../.." && pwd); B=${1:-$R/build}; T=$(mktemp -d); echo "Results in $T"
cmake -S "$R" -B "$B" -DAVXR_HARNESS=ON -DCMAKE_BUILD_TYPE=Release > "$T/cmake.txt"; cmake --build "$B" -j > "$T/build.txt"
g++ -std=c++17 -O2 -w "$R/qr/pc/QRTracker.cpp" -o "$T/qrtracker" -lpthread
Z=${ZXING_JAR:-$R/qr/quest-app/zxing-core-3.5.3.jar}; [ -f "$Z" ] || curl -fsSL -o "$Z" https://repo1.maven.org/maven2/com/google/zxing/core/3.5.3/core-3.5.3.jar
mkdir "$T/cls"; javac -nowarn -cp "$Z" -d "$T/cls" "$R/qr/quest-app/java/local/avxr/qr/QrPose.java" "$R"/qr/tests/*.java
java -cp "$Z:$T/cls" Tilt
run() { # name, yaw pitch x y z, then where it moves to (x)
    local D=$T/$1; mkdir -p "$D/data"; echo '1.0 0 0 0 1 1' > "$D/data/settings.cfg"; echo '0 1' > "$D/data/windows_AVXR_Harness.cfg"; cp "$R/qr/tests/equipment_1.eqp" "$D/data/"
    ALPHA_VIEWS_DIR=$D/data "$T/qrtracker" > "$D/tracker.txt" & local P=$!; sleep 1
    java -cp "$Z:$T/cls" Chain send $2 $3 $4 $5 $6 400 ${7:-} > "$D/camera.txt" & local J=$!; sleep 3
    (cd "$D"; ALPHA_VIEWS_DIR=$D/data HARNESS_NODEPTH=1 "$B/xr_harness" "$B/libXR_APILAYER_GMO_alpha_views_xr.so" vulkan out.png ${FRAMES:-450} > harness.txt)
    kill $J $P 2>/dev/null || true; wait $J $P 2>/dev/null || true; grep placed "$D/data/log.txt" || true
    python3 "$R/qr/tests/cmp.py" "$D" $2 $3 ${7:-$4} $5 $6 && echo "$1: PASS" || { echo "$1: FAIL"; exit 1; }
}
# Hand-placed models
mkdir "$T/place"; cp "$R/qr/tests/placed_1.eqp" "$T/place/"
g++ -std=c++17 -O2 -w -DLAYER_VERSION='"test"' $(for d in "$B"/_deps/openxr-src/include "$B"/deps/Vulkan-Headers-*/include "$B"/deps/openvr-*/headers "$B"/deps/DirectXMath-*/Inc "$B"/deps/stb "$B"/gestures "$R"/linux "$R"/spirv; do echo "-I$d"; done) "$R/qr/tests/place_test.cpp" -ldl -lpthread -o "$T/place_test"
"$T/place_test" "$T/place"
# A slow game that draws ahead, as MSFS does, while the head moves
mkdir "$T/game"; cp "$R/qr/tests/placed_1.eqp" "$T/game/"
g++ -std=c++17 -O2 -w -DLAYER_VERSION='"test"' $(for d in "$B"/_deps/openxr-src/include "$B"/deps/Vulkan-Headers-*/include "$B"/deps/openvr-*/headers "$B"/deps/DirectXMath-*/Inc "$B"/deps/stb "$B"/gestures "$R"/linux "$R"/spirv; do echo "-I$d"; done) "$R/qr/tests/game_test.cpp" -ldl -lpthread -o "$T/game_test"
"$T/game_test" "$T/game"
# The game recentres, or changes its space: cutouts must stay on the real items
g++ -std=c++17 -O2 -w -DLAYER_VERSION='"test"' $(for d in "$B"/_deps/openxr-src/include "$B"/deps/Vulkan-Headers-*/include "$B"/deps/openvr-*/headers "$B"/deps/DirectXMath-*/Inc "$B"/deps/stb "$B"/gestures "$R"/linux "$R"/spirv; do echo "-I$d"; done) "$R/qr/tests/jump_test.cpp" -ldl -lpthread -o "$T/jump_test"
for m in own blind room fast flip; do mkdir "$T/jump_$m"; cp "$R/qr/tests/placed_1.eqp" "$T/jump_$m/"; "$T/jump_test" "$T/jump_$m" $m | grep worst; done
# Found by shape, no codes: a mouse on a cluttered desk, moved part-way; then a desk without it
g++ -std=c++17 -O3 -w "$R/qr/tests/shape_feed.cpp" -o "$T/feed" -lpthread
shape() { # name, extra arguments for the feeder
    local D=$T/$1; mkdir -p "$D/data"; echo '1.0 0 0 0 1 1' > "$D/data/settings.cfg"; echo '0 1' > "$D/data/windows_AVXR_Harness.cfg"; "$T/feed" model "$D/data/placed_1.eqp"
    ALPHA_VIEWS_DIR=$D/data "$T/qrtracker" > "$D/tracker.txt" & local P=$!; sleep 1
    (cd "$D"; "$T/feed" send -0.06 -0.36 -0.52 0.3 ${SHAPE_COUNT:-90} ${@:2}) & local J=$!
    (cd "$D"; ALPHA_VIEWS_DIR=$D/data HARNESS_NODEPTH=1 "$B/xr_harness" "$B/libXR_APILAYER_GMO_alpha_views_xr.so" vulkan out.png ${SHAPE_FRAMES:-2000} > harness.txt)
    kill $J $P 2>/dev/null || true; wait $J $P 2>/dev/null || true; grep 'Shape' "$D/data/log.txt" || true
}
shape shape_moved 0.17
python3 "$R/qr/tests/cmp_shape.py" "$T/shape_moved" "$T/shape_moved/data/placed_1.eqp" 0.17 -0.36 -0.52 0.3 && echo "shape_moved: PASS"
shape shape_absent 0.17 absent; ! grep -q 'Shape' "$T/shape_absent/data/log.txt" && echo "shape_absent: PASS"
# The same from two cameras
TWO=1 SHAPE_COUNT=200 SHAPE_FRAMES=4600 shape shape_two 0.17
python3 "$R/qr/tests/cmp_shape.py" "$T/shape_two" "$T/shape_two/data/placed_1.eqp" 0.17 -0.36 -0.52 0.3 && echo "shape_two: PASS"; grep -m1 "Two cameras" "$T/shape_two/data/tracker_log.txt"
run still 0.25 -0.3 -0.12 -0.10 -0.62
run moved_then_hidden -0.5 -0.5 0.10 -0.05 -0.55 -0.14
