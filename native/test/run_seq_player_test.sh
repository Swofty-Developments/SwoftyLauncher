#!/usr/bin/env bash
# Builds src/core/hud/overlay/seq_player.cpp with seq_player_test.cpp for this machine and runs it: once with
# UndefinedBehaviorSanitizer, once with ThreadSanitizer (the decoder thread against the render thread's picks).
set -uo pipefail
SELF=$(readlink -f "$0")
cd "$(dirname "$SELF")"
. "$(dirname "$SELF")/lib/env.sh"
export ZIG_GLOBAL_CACHE_DIR=${ZIG_GLOBAL_CACHE_DIR:-$PWD/../build/zig-cache} ZIG_LOCAL_CACHE_DIR=${ZIG_LOCAL_CACHE_DIR:-$PWD/../build/zig-cache}
OUT=${1:-$PWD/../build/seq-player-test}
mkdir -p "$OUT"
CXX=(zig c++ -std=c++23 -O2 -g -Wall -Wextra -Werror -Wno-nullability-completeness -I../src -I../../packages/sdk/include -pthread)
SRC=(seq_player_test.cpp ../src/core/hud/overlay/seq_player.cpp)
"${CXX[@]}" -fsanitize=undefined -fno-sanitize-recover=all -o "$OUT/seq_player_test" "${SRC[@]}" || exit 1
"$OUT/seq_player_test" || exit 1
"${CXX[@]}" -fsanitize=thread -o "$OUT/seq_player_test_tsan" "${SRC[@]}" || exit 1
TSAN_OPTIONS=halt_on_error=1 "$OUT/seq_player_test_tsan" || exit 1
