#!/usr/bin/env bash
# Reads pictures as the mod does for VISE (tests/test_picture.cpp), with the objects of build.sh (run it first).
set -euo pipefail

here="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
out="$here/build"
"${CXX:-g++}" -std=c++20 -O1 -g -DUNICODE -D_UNICODE -DWIN32_LEAN_AND_MEAN -DNOMINMAX -Wno-unknown-pragmas \
    -I"$here/include" -I"$here/sdk" -I"$here/third_party" -I"$here/src" \
    "$here/tests/test_picture.cpp" "$out"/*.o -o "$out/test_picture" -lpthread
tmp="$(mktemp -d)"
trap 'rm -rf "$tmp"' EXIT
"$out/test_picture" "$here/../../assets/icons" "$tmp"
