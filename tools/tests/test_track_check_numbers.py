"""The AI gate number check of track_check.py, on documents built here: python3 tools/tests/test_track_check_numbers.py"""
import os, sys, unittest

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..'))
from track_check import Node, bad_gate_numbers  # noqa: E402


def track(position='12.5', normal='-1.5e-30', length='850'):
    gate = Node('gate', {'id': '3'}, [
        Node('position', dict(x=position, y='0', z='-25000.5')),
        Node('normal', dict(x='1', y=normal, z='0')),
        Node('waypoints', {}, [Node('waypoint', dict(id='4', length=length))]),
    ])
    return Node('track', {}, [Node('gates', {}, [gate])])


class GateNumbers(unittest.TestCase):
    def test_usable_numbers_pass(self):
        self.assertEqual(bad_gate_numbers(track()), [])
        self.assertEqual(bad_gate_numbers(track(position='1000000', length=' -7.25 ')), [])

    def test_unusable_numbers_are_named(self):
        for value in ('nan', '-nan(ind)', 'inf', '1.#QNAN0', '1e39', '-2500000'):
            self.assertEqual(bad_gate_numbers(track(position=value)), [f'gate 3 position x "{value}"'])
            self.assertEqual(bad_gate_numbers(track(normal=value)), [f'gate 3 normal y "{value}"'])
            self.assertEqual(bad_gate_numbers(track(length=value)), [f'gate 3 waypoint 4 length "{value}"'])


if __name__ == '__main__':
    unittest.main()
