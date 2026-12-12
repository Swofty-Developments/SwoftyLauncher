"""Every capacity port (native/src/core/capacity/ports_*.inc) against the KB build and Steam 1.0.145.

Runs hooks/port_images_test.cpp's program with the executables sigverify_test.py finds: the KB build is
$SWOFTY_STEAM_EXE, else work/exe/F1_25.exe of this checkout or of the repository a worktree belongs to; Steam 1.0.145
is $SWOFTY_STEAM_1_0_145_EXE, else sigverify.py's Steam path. Each must carry its PE timestamp from
native/src/core/runtime/build_proof.hpp; the ports of a build with no such executable are skipped, and with neither the
test skips. It fails first when a ports_*.inc is not included by port_images_test.cpp, so every new port file joins
the check.

    python3 -I native/test/port_images_test.py <port_images_test program>
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import sigverify_test  # noqa: E402

CAPACITY = os.path.join(sigverify_test.ROOT, 'native', 'src', 'core', 'capacity')
SOURCE = os.path.join(HERE, 'hooks', 'port_images_test.cpp')


def uncovered():
    text = open(SOURCE).read()
    files = sorted(f for f in os.listdir(CAPACITY) if f.startswith('ports_') and f.endswith('.inc'))
    return [f for f in files if f'#include "core/capacity/{f}"' not in text]


def images():
    stamps = sigverify_test.known_timestamps()
    found, notes = [], []
    kb = next((p for p in sigverify_test.kb_candidates() if os.path.isfile(p)), None)
    if not kb:
        notes.append('no KB build F1_25.exe (set SWOFTY_STEAM_EXE)')
    elif sigverify_test.pe_timestamp(kb) != stamps.get('kb'):
        notes.append(f'{kb} is not the KB build')
    else:
        found.append(f'kb={kb}')
    steam = sigverify_test.port_candidate()
    if not steam or not os.path.isfile(steam):
        notes.append('no Steam 1.0.145 F1_25.exe (set SWOFTY_STEAM_1_0_145_EXE)')
    elif sigverify_test.pe_timestamp(steam) != stamps.get('steam_1_0_145'):
        notes.append(f'{steam} is not Steam 1.0.145')
    else:
        found.append(f'steam_1_0_145={steam}')
    return found, notes


def main():
    if len(sys.argv) != 2:
        print(__doc__.strip().splitlines()[-1].strip())
        return 2
    missing = uncovered()
    if missing:
        print('FAIL port_images_test.cpp does not include ' + ', '.join(missing) +
              ': add a block for each in its plan\'s namespace and a group for its ports')
        return 1
    found, notes = images()
    for note in notes:
        print('note: ' + note)
    if not found:
        print('skipped: no executable for either build')
        return 0
    return subprocess.run([sys.argv[1]] + found).returncode


if __name__ == '__main__':
    sys.exit(main())
