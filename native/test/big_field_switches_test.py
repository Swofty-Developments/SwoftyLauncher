"""Every switch that a field past 26 cars turns on (BIG_FIELD_SWITCHES in core/runtime/env_switch.hpp) is read through
runtime::env_switch, which sees the field. A direct GetEnvironmentVariableA of such a switch sees only the environment,
so the plan it gates stays off for a player.

    python3 -I native/test/big_field_switches_test.py
"""

import glob
import os
import re
import unittest

CORE = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'src', 'core')
SWITCHES_FILE = os.path.join(CORE, 'runtime', 'env_switch.hpp')
OFF_ONLY = {
    ('relocate.cpp', 'name'),
    ('pit_lane.cpp', '"SWOFTY_CAP_PIT_SYSTEM"'),
}


def read(path):
    with open(path, encoding='utf-8') as f:
        return f.read()


def switches():
    text = read(SWITCHES_FILE)
    body = text[text.index('BIG_FIELD_SWITCHES[]'):]
    return set(re.findall(r'"(SWOFTY_\w+)"', body[:body.index('};')]))


def sources():
    for path in glob.glob(os.path.join(CORE, '**', '*'), recursive=True):
        if path.endswith(('.cpp', '.hpp', '.inc', '.inl')) and path != SWITCHES_FILE:
            yield os.path.basename(path), re.sub(r'//[^\n]*', '', read(path))


class Switches(unittest.TestCase):
    def test_listed_switches_are_read_through_env_switch(self):
        listed = switches()
        self.assertGreater(len(listed), 70)
        files = list(sources())
        shared = {name for _, text in files
                  for name, value in re.findall(r'inline constexpr const char \*(\w+)\s*=\s*"(\w+)"', text)
                  if value in listed}
        direct = []
        for file, text in files:
            names = shared | {n for n, v in re.findall(r'(?<![.\w])(\w+)\s*=\s*"(\w+)"', text) if v in listed}
            for arg in re.findall(r'\bGetEnvironmentVariableA\(\s*([^,()]+?)\s*,', text):
                gates = arg.strip('"') in listed or arg in names or (arg.endswith('.env') and file != 'relocate.cpp')
                if gates and (file, arg) not in OFF_ONLY:
                    direct.append(f'{file}: {arg}')
        self.assertEqual(direct, [])


if __name__ == '__main__':
    unittest.main()
