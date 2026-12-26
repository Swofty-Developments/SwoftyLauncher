#!/usr/bin/env bash
# Runs the logic test, then the plugin in the stand-in game under Wine, once per case.
set -euo pipefail
cd "$(dirname "$(readlink -f "$0")")/../build"
./refuse_logic_test
export WINEPREFIX=$PWD/prefix WINEDEBUG=-all WINEDLLOVERRIDES="mscoree,mshtml=;winemenubuilder.exe=d"
N=SWOFTY_TEST_REFUSE_SPARE_BLOCKS G=SWOFTY_GRAPHICS_HEAP_SPARE
one() { local name=$1; shift; echo "== $name"; env -u $N -u $G "$@" timeout 120 wine fake_game.exe "$name"; }
one armed $N=3
one unset
one zero $N=0
one too-many $N=21
one guard-off $N=3 $G=0
one no-core $N=3
echo "all six cases ran"
