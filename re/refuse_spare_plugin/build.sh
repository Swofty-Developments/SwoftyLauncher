#!/usr/bin/env bash
# Builds the test plugin, its stand-in game and the logic test into build/.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")"
mkdir -p build
export ZIG_GLOBAL_CACHE_DIR=$PWD/build/zig-cache ZIG_LOCAL_CACHE_DIR=$PWD/build/zig-cache
SH=../../native/third_party/safetyhook
CXX=(zig c++ -target x86_64-windows-gnu -std=c++23 -O2 -Wall -Wextra -Wno-missing-field-initializers -Isrc -I../../native/src -I../../packages/sdk/include -I$SH)

zig cc -target x86_64-windows-gnu -O2 -I$SH -c $SH/Zydis.c -o build/Zydis.o
zig c++ -target x86_64-windows-gnu -std=c++23 -O2 -I$SH -c $SH/safetyhook.cpp -o build/safetyhook.o
"${CXX[@]}" -shared -o build/swofty_refuse_spare.dll src/swofty_refuse_spare.cpp build/safetyhook.o build/Zydis.o -s
"${CXX[@]}" -o build/fake_game.exe test/fake_game.cpp build/safetyhook.o build/Zydis.o
zig c++ -std=c++23 -O2 -Wall -Wextra -Isrc -o build/refuse_logic_test test/refuse_logic_test.cpp
