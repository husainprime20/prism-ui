#!/usr/bin/env bash
# tools/build_all.sh — configure, build and test PRISMGUI, then render the
# demo gallery. One command to go from a clean checkout to verified output.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
cd "$ROOT"

BUILD_TYPE="${BUILD_TYPE:-Debug}"
GENERATOR="Ninja"
if ! command -v ninja >/dev/null 2>&1; then
    GENERATOR="Unix Makefiles"
fi

echo "==> Configuring ($BUILD_TYPE, $GENERATOR)"
cmake -S . -B build -G "$GENERATOR" -DCMAKE_BUILD_TYPE="$BUILD_TYPE"

echo "==> Building"
cmake --build build --parallel

echo "==> Running tests"
cd build
ctest --output-on-failure
./bin/prism_tests
./bin/prism_c_abi_test

echo "==> Rendering demo gallery"
mkdir -p demo_out
./bin/immediate_demo --scale 2
./bin/retained_demo
./bin/c_demo
PRISMGUI_LIBRARY="$ROOT/build/libprismgui.so" PRISMGUI_ROOT="$ROOT" \
    python3 "$ROOT/examples/python_demo/demo.py"
PRISMGUI_LIBRARY="$ROOT/build/libprismgui.so" PRISMGUI_ROOT="$ROOT" \
    python3 "$ROOT/examples/cheat_panel/cheat_panel.py" --out demo_out

echo "==> Done. Frames are in build/demo_out/ and build/c_demo_frame.png"
