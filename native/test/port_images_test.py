"""Every capacity port (native/src/core/capacity/ports_*.inc) against the KB build and Steam 1.0.145.

Runs hooks/port_images_test.cpp's program with the KB build and Steam 1.0.145 that game_images.py names. Each must
carry its PE timestamp from native/src/core/runtime/build_proof.hpp; the ports of a build with no such executable are
skipped, and the test fails on the PC that keeps the images. It fails first when a ports_*.inc is not included by
port_images_test.cpp, so every new port file joins the check.

    python3 -I native/test/port_images_test.py <port_images_test program>
"""

import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import game_images  # noqa: E402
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
    for label, build in (('kb', 'kb'), ('steam-1.0.145', 'steam_1_0_145')):
        path = game_images.path(label)
        if not os.path.isfile(path):
            notes.append(f'no {label} F1_25.exe at {path}')
        elif sigverify_test.pe_timestamp(path) != stamps.get(build):
            notes.append(f'{path} is not {label}')
        else:
            found.append(f'{build}={path}')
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
    line, ok = game_images.verdict(len(found), 2, game_images.kept_here())
    print(line)
    if not ok:
        return 1
    return subprocess.run([sys.argv[1]] + found).returncode if found else 0


if __name__ == '__main__':
    sys.exit(main())
