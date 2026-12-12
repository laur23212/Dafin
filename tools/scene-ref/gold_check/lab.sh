#!/bin/sh
# Builds a stand-alone check against the test-only Qt stand-in (qtlab/) and Pillow's own FreeType
# and HarfBuzz (the versions the reference draws with):  ./lab.sh draft91_check
set -e
cd "$(dirname "$0")"
R=$(cd ../../.. && pwd)
PL=$(python3 -c "import PIL,os;print(os.path.join(os.path.dirname(os.path.dirname(PIL.__file__)),'pillow.libs'))")
FT=$(ls "$PL"/libfreetype-*.so* | head -1); HB=$(ls "$PL"/libharfbuzz-*.so* | head -1)
g++ -std=c++20 -O2 -march=native -Wall -Wno-unused-function -DSCENE_FONTS="\"$R/scene-fonts\"" -I qtlab -I "$R/src" -I /usr/include/freetype2 "$1.cpp" -o "$1" \
  "$FT" "$HB" -Wl,-rpath,"$PL"
