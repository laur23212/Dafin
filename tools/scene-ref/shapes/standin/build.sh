#!/bin/sh
# Compiles SceneShapes.cpp against the test-only Qt stand-in and runs the tier A comparison.
#   tools/scene-ref/shapes/standin/build.sh        (from anywhere; needs only g++)
set -e
HERE=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$HERE/../../../.." && pwd)
OUT=${TMPDIR:-/tmp}/check_geometry
g++ -std=c++17 -O1 -Wall -Wextra -ffp-contract=off -fno-fast-math -I"$HERE" -I"$ROOT/src" \
    "$HERE/check_geometry.cpp" "$ROOT/src/core/scene/SceneShapes.cpp" -o "$OUT"
"$OUT" "$ROOT"
