#!/usr/bin/env bash
# Runs the F1 Manager 2024 native tests on the programs native/test/manifest.py builds for them into the folder given
# as $1: the loader's gate, the core and its bridge on the host, and a check that native/f1m/core/sites.h is what
# native/f1m/re/db makes. The manifest also links swofty_std.dll for Windows, so the core's Windows side compiles. Run
# it as native/test/run_tests.sh f1m, which builds them first.
set -euo pipefail
SELF=$(readlink -f "$0")
cd "$(dirname "$SELF")/.."
[ -n "${SWOFTY_TEST_GRAPH:-}" ] || exec test/run_tests.sh f1m
OUT=$1
python3 f1m/tools/sites.py f1m/re/db "$OUT/sites.h"
if ! cmp -s "$OUT/sites.h" f1m/core/sites.h; then
    echo "f1m: native/f1m/core/sites.h is not what native/f1m/re/db makes; run" \
        "python3 native/f1m/tools/sites.py native/f1m/re/db native/f1m/core/sites.h" >&2
    exit 1
fi
echo "f1m: sites.h matches native/f1m/re/db"
"$OUT/f1m_gate_test"
"$OUT/f1m_core_test"
"$OUT/f1m_bridge_test"
"$OUT/f1m_live_test"
